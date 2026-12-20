#define WIN32_LEAN_AND_MEAN
#define NOMINMAX
#include "engine.hpp"
#include "mouse_output.hpp"
#include "mouse_button_merge.hpp"

extern "C" {
#include "lua.h"
#include "lauxlib.h"
#include "lualib.h"
}

#include <algorithm>
#include <chrono>
#include <memory>
#include <stdexcept>
#include <string_view>

namespace sky {
namespace {

std::wstring wide(const std::string& value) {
    if (value.empty()) return {};
    const int count = MultiByteToWideChar(CP_UTF8, MB_ERR_INVALID_CHARS,
                                         value.data(), static_cast<int>(value.size()), nullptr, 0);
    if (!count) return L"Invalid UTF-8 output";
    std::wstring result(static_cast<std::size_t>(count), L'\0');
    MultiByteToWideChar(CP_UTF8, MB_ERR_INVALID_CHARS, value.data(),
                        static_cast<int>(value.size()), result.data(), count);
    return result;
}

std::wstring error_string(lua_State* lua) {
    const char* error = lua_tostring(lua, -1);
    return error ? wide(error) : L"Unknown Lua error";
}

// Comparable per-source, monotonic button transition stamps. The low bit
// retains the pressed state so a reader never pairs different transitions.
std::uint64_t button_edge_stamp(bool pressed) noexcept {
    const auto ns = std::chrono::duration_cast<std::chrono::nanoseconds>(
        std::chrono::steady_clock::now().time_since_epoch()).count();
    return (static_cast<std::uint64_t>(ns) << 1) | (pressed ? 1u : 0u);
}

} // namespace

struct Engine::Session {
    Engine& engine;
    std::stop_token stop;
    lua_State* lua = nullptr;
    HANDLE timer = nullptr;
    bool precise_timer = false;

    ~Session() { if (timer) CloseHandle(timer); }

    bool cancelled() const noexcept { return stop.stop_requested(); }

    static Session& self(lua_State* state) {
        return *static_cast<Session*>(lua_touserdata(state, lua_upvalueindex(1)));
    }

    static int enabled_events(lua_State*) { return 0; }

    static int is_lock_on(lua_State* state) {
        const char* key = luaL_checkstring(state, 1);
        std::string_view name(key);
        int virtual_key = 0;
        if (name == "capslock") virtual_key = VK_CAPITAL;
        else if (name == "numlock") virtual_key = VK_NUMLOCK;
        else if (name == "scrolllock") virtual_key = VK_SCROLL;
        else return luaL_error(state, "unsupported key lock name");
        const bool toggled = virtual_key == VK_CAPITAL
            ? self(state).engine.caps_lock_.load()
            : (GetKeyState(virtual_key) & 1) != 0;
        lua_pushboolean(state, toggled);
        return 1;
    }

    static int is_mouse_pressed(lua_State* state) {
        const int button = static_cast<int>(luaL_checkinteger(state, 1));
        if (button < 1 || button > 5) return luaL_error(state, "mouse button must be 1 through 5");
        lua_pushboolean(state, self(state).engine.mouse_button_pressed(static_cast<unsigned>(button)));
        return 1;
    }

    static int is_key_pressed(lua_State* state) {
        const int code = static_cast<int>(luaL_checkinteger(state, 1));
        if (code < 1 || code > 254) return luaL_error(state, "invalid virtual key code");
        lua_pushboolean(state, (GetAsyncKeyState(code) & 0x8000) != 0);
        return 1;
    }

    static int move_mouse(lua_State* state) {
        Session& session = self(state);
        const lua_Integer x = luaL_checkinteger(state, 1);
        const lua_Integer y = luaL_checkinteger(state, 2);
        if (x < -32768 || x > 32767 || y < -32768 || y > 32767)
            return luaL_error(state, "mouse movement out of range");
        if (session.cancelled() || !session.engine.enabled()) {
            lua_pushboolean(state, 0);
            return 1;
        }
        INPUT input = relative_mouse_input(static_cast<LONG>(x), static_cast<LONG>(y));
        const auto before = std::chrono::steady_clock::now();
        const UINT sent = SendInput(1, &input, sizeof(input));
        const DWORD error = sent == 1 ? 0 : GetLastError();
        const auto elapsed = std::chrono::duration_cast<std::chrono::microseconds>(
            std::chrono::steady_clock::now() - before).count();
        {
            std::lock_guard lock(session.engine.data_mutex_);
            Metrics& m = session.engine.metrics_;
            ++m.attempts;
            if (sent == 1) ++m.accepted;
            else ++m.rejected;
            m.max_sendinput_us = std::max(m.max_sendinput_us,
                                         static_cast<std::uint64_t>(std::max<std::int64_t>(0, elapsed)));
            m.last_win32_error = error;
            if (sent == 1) {
                const auto press_ns = session.engine.last_left_press_ns_.exchange(0, std::memory_order_relaxed);
                if (press_ns > 0) {
                    const auto now_ns = std::chrono::duration_cast<std::chrono::nanoseconds>(
                        std::chrono::steady_clock::now().time_since_epoch()).count();
                    if (now_ns >= press_ns && now_ns - press_ns < 5000000000LL) {
                        const auto latency = static_cast<std::uint64_t>((now_ns - press_ns) / 1000);
                        m.last_press_to_send_us = latency;
                        m.worst_press_to_send_us = std::max(m.worst_press_to_send_us, latency);
                        session.engine.press_to_send_samples_[
                            session.engine.press_count_++ % Engine::kLatencyWindow] = latency;
                    }
                }
            }
        }
        lua_pushboolean(state, sent == 1);
        return 1;
    }

    static int sleep(lua_State* state) {
        Session& session = self(state);
        const lua_Integer duration = luaL_checkinteger(state, 1);
        if (duration < 0 || duration > 60000) return luaL_error(state, "Sleep range: 0..60000 ms");
        const auto before = std::chrono::steady_clock::now();
        const auto deadline = before + std::chrono::milliseconds(duration);
        while (!session.cancelled()) {
            const auto now = std::chrono::steady_clock::now();
            if (now >= deadline) break;
            const auto remaining_us = std::chrono::duration_cast<std::chrono::microseconds>(deadline - now).count();
            const auto slice_us = std::min<std::int64_t>(remaining_us + 1, 20000);
            bool waited = false;
            if (session.timer) {
                LARGE_INTEGER due{};
                due.QuadPart = -std::max<LONGLONG>(1, static_cast<LONGLONG>(slice_us) * 10);
                if (SetWaitableTimer(session.timer, &due, 0, nullptr, nullptr, FALSE)) {
                    waited = WaitForSingleObject(session.timer, INFINITE) == WAIT_OBJECT_0;
                }
            }
            if (!waited) Sleep(static_cast<DWORD>(std::max<std::int64_t>(1, (slice_us + 999) / 1000)));
        }
        const auto elapsed = std::chrono::duration_cast<std::chrono::milliseconds>(
            std::chrono::steady_clock::now() - before).count();
        {
            std::lock_guard lock(session.engine.data_mutex_);
            Metrics& m = session.engine.metrics_;
            ++m.sleep_calls;
            const auto actual = static_cast<std::uint64_t>(std::max<std::int64_t>(0, elapsed));
            m.last_sleep_elapsed_ms = actual;
            if (!session.cancelled()) {
                if (actual > static_cast<std::uint64_t>(duration))
                    m.worst_sleep_overrun_ms = std::max(m.worst_sleep_overrun_ms,
                        actual - static_cast<std::uint64_t>(duration));
                const auto actual_us = std::chrono::duration_cast<std::chrono::microseconds>(
                    std::chrono::steady_clock::now() - before).count();
                const auto overrun_us = std::max<std::int64_t>(
                    0, actual_us - static_cast<std::int64_t>(duration) * 1000);
                session.engine.sleep_overrun_samples_[
                    session.engine.sleep_count_++ % Engine::kLatencyWindow] =
                    static_cast<std::uint64_t>(overrun_us);
            }
        }
        if (session.cancelled()) return luaL_error(state, "__SKY_STOP__");
        return 0;
    }

    static int log(lua_State* state) {
        Session& session = self(state);
        const char* value = luaL_checkstring(state, 1);
        session.engine.report(wide(value));
        return 0;
    }

    static int time_ms(lua_State* state) {
        lua_pushinteger(state, static_cast<lua_Integer>(GetTickCount64()));
        return 1;
    }

    static void hook(lua_State* state, lua_Debug*) {
        Session* session = *static_cast<Session**>(lua_getextraspace(state));
        if (session && session->cancelled()) luaL_error(state, "__SKY_STOP__");
    }

    void bind(const char* name, lua_CFunction function) {
        lua_pushlightuserdata(lua, this);
        lua_pushcclosure(lua, function, 1);
        lua_setglobal(lua, name);
    }

    void setup() {
        luaL_openlibs(lua);
        // The editor is for automation, not arbitrary process or filesystem execution.
        for (const char* name : {"io", "os", "package", "debug", "dofile", "loadfile"}) {
            lua_pushnil(lua);
            lua_setglobal(lua, name);
        }
        bind("EnablePrimaryMouseButtonEvents", &enabled_events);
        bind("IsKeyLockOn", &is_lock_on);
        bind("IsMouseButtonPressed", &is_mouse_pressed);
        bind("IsKeyPressed", &is_key_pressed);
        bind("MoveMouseRelative", &move_mouse);
        bind("Sleep", &sleep);
        bind("SkyLog", &log);
        bind("GetRunningTime", &time_ms);
        *static_cast<Session**>(lua_getextraspace(lua)) = this;
        lua_sethook(lua, &hook, LUA_MASKCOUNT, 5000);
    }

    void call_event(const char* event, int argument) {
        lua_getglobal(lua, "OnEvent");
        if (!lua_isfunction(lua, -1)) { lua_pop(lua, 1); return; }
        lua_pushstring(lua, event);
        lua_pushinteger(lua, argument);
        if (lua_pcall(lua, 2, 0, 0) != LUA_OK) {
            const auto message = error_string(lua);
            lua_pop(lua, 1);
            if (!cancelled()) engine.status(L"Lua runtime: " + message);
            // A runtime failure stops this profile without consuming keyboard events.
            throw std::runtime_error("Lua event failed");
        }
    }
};

Engine::Engine(Report report) : report_(std::move(report)) {}

void Engine::set_mouse_button(unsigned button, bool pressed) noexcept {
    if (button < 1 || button > 5) return;
    const unsigned bit = 1u << (button - 1);
    const unsigned previous = pressed
        ? mouse_button_mask_.fetch_or(bit, std::memory_order_acq_rel)
        : mouse_button_mask_.fetch_and(~bit, std::memory_order_acq_rel);
    // Publish each physical Raw Input transition with state and timestamp.
    // Duplicate high-poll-rate reports do not create artificial edges.
    if (((previous & bit) != 0) != pressed) {
        raw_button_edges_[button - 1].store(button_edge_stamp(pressed),
                                             std::memory_order_release);
        if (button == 1) {
            if (pressed) {
                const auto ns = std::chrono::duration_cast<std::chrono::nanoseconds>(
                    std::chrono::steady_clock::now().time_since_epoch()).count();
                last_left_press_ns_.store(ns, std::memory_order_release);
                raw_left_presses_.fetch_add(1, std::memory_order_relaxed);
            } else last_left_press_ns_.store(0, std::memory_order_release);
        }
    }
}

bool Engine::mouse_button_pressed(unsigned button) const noexcept {
    if (button < 1 || button > 5) return false;
    const int keys[] = {VK_LBUTTON, VK_RBUTTON, VK_MBUTTON, VK_XBUTTON1, VK_XBUTTON2};
    const unsigned index = button - 1;
    const bool os_pressed = (GetAsyncKeyState(keys[index]) & 0x8000) != 0;
    // The Lua polling thread records transitions from Windows independently.
    // A Raw Input message can arrive after Windows already saw the press.
    auto os_edge = win32_button_edges_[index].load(std::memory_order_acquire);
    while (((os_edge & 1u) != 0) != os_pressed) {
        const auto next = button_edge_stamp(os_pressed);
        if (win32_button_edges_[index].compare_exchange_weak(
                os_edge, next, std::memory_order_acq_rel, std::memory_order_acquire)) {
            os_edge = next;
            break;
        }
    }
    if (!raw_mouse_available_.load(std::memory_order_acquire)) return os_pressed;
    const auto raw_edge = raw_button_edges_[index].load(std::memory_order_acquire);
    const bool raw_pressed = (raw_edge & 1u) != 0;
    // Track discrepancies between the independently observed button states.
    if (button == 1) {
        const auto now = std::chrono::duration_cast<std::chrono::nanoseconds>(
            std::chrono::steady_clock::now().time_since_epoch()).count();
        if (raw_pressed != os_pressed) {
            raw_os_disagreements_.fetch_add(1, std::memory_order_relaxed);
            std::int64_t started = raw_os_disagreement_started_ns_.load(std::memory_order_relaxed);
            if (started == 0) {
                raw_os_disagreement_started_ns_.compare_exchange_strong(
                    started, now, std::memory_order_relaxed);
            } else if (now >= started) {
                const auto age = static_cast<std::uint64_t>((now - started) / 1000);
                auto longest = longest_raw_os_disagreement_us_.load(std::memory_order_relaxed);
                while (age > longest && !longest_raw_os_disagreement_us_.compare_exchange_weak(
                    longest, age, std::memory_order_relaxed)) {}
            }
        } else {
            raw_os_disagreement_started_ns_.store(0, std::memory_order_relaxed);
        }
    }
    return merged_mouse_button_state(os_edge, raw_edge);
}
Engine::~Engine() { stop(); }

void Engine::report(const std::wstring& message) {
    if (report_) report_(message);
}

void Engine::status(const std::wstring& message) {
    {
        std::lock_guard lock(data_mutex_);
        last_status_ = message;
    }
    report_(message);
}

Metrics Engine::metrics() const {
    std::lock_guard lock(data_mutex_);
    Metrics result = metrics_;
    result.raw_mouse_events = raw_mouse_events_.load(std::memory_order_relaxed);
    result.raw_left_presses = raw_left_presses_.load(std::memory_order_relaxed);
    result.raw_buffered_records = raw_buffered_records_.load(std::memory_order_relaxed);
    result.raw_buffer_batches = raw_buffer_batches_.load(std::memory_order_relaxed);
    result.raw_read_errors = raw_read_errors_.load(std::memory_order_relaxed);
    result.raw_os_disagreement_samples = raw_os_disagreements_.load(std::memory_order_relaxed);
    result.longest_raw_os_disagreement_us = longest_raw_os_disagreement_us_.load(std::memory_order_relaxed);
    result.press_to_send_samples = static_cast<std::uint64_t>(press_count_);
    const auto p95 = [](const auto& values, std::size_t count) {
        if (!count) return std::uint64_t{0};
        auto sorted = values;
        const std::size_t window_count = std::min(count, sorted.size());
        std::sort(sorted.begin(), sorted.begin() + window_count);
        const std::size_t rank = (window_count * 95 + 99) / 100 - 1;
        return sorted[rank];
    };
    result.press_to_send_p95_us = p95(press_to_send_samples_, press_count_);
    result.sleep_overrun_p95_us = p95(sleep_overrun_samples_, sleep_count_);
    return result;
}

std::wstring Engine::last_status() const {
    std::lock_guard lock(data_mutex_);
    return last_status_;
}

bool Engine::check_syntax(const std::string& script, std::wstring& result) {
    lua_State* lua = luaL_newstate();
    if (!lua) { result = L"Lua allocation failed"; return false; }
    const int code = luaL_loadbuffer(lua, script.data(), script.size(), "SkyMacro");
    result = code == LUA_OK ? L"Lua syntax: OK" : error_string(lua);
    lua_close(lua);
    return code == LUA_OK;
}

void Engine::stop() {
    if (worker_.joinable()) {
        worker_.request_stop();
        worker_.join();
    }
    running_ = false;
}

void Engine::start(std::string script) {
    stop();
    {
        std::lock_guard lock(data_mutex_);
        metrics_ = {};
        press_to_send_samples_ = {};
        sleep_overrun_samples_ = {};
        press_count_ = 0;
        sleep_count_ = 0;
        last_status_ = L"Starting Lua";
    }
    raw_os_disagreements_.store(0, std::memory_order_relaxed);
    longest_raw_os_disagreement_us_.store(0, std::memory_order_relaxed);
    raw_os_disagreement_started_ns_.store(0, std::memory_order_relaxed);
    worker_ = std::jthread([this, script = std::move(script)](std::stop_token token) {
        run(token, script);
    });
}

void Engine::run(std::stop_token token, std::string script) {
    running_ = true;
    if (!SetThreadPriority(GetCurrentThread(), THREAD_PRIORITY_TIME_CRITICAL)) {
        status(L"Lua worker: highest scheduling priority could not be enabled");
        running_ = false;
        return;
    }
    lua_State* lua = luaL_newstate();
    if (!lua) {
        status(L"Lua memory allocation failed");
        running_ = false;
        return;
    }
    Session session{*this, token, lua};
    session.timer = CreateWaitableTimerExW(nullptr, nullptr, CREATE_WAITABLE_TIMER_HIGH_RESOLUTION, TIMER_ALL_ACCESS);
    session.precise_timer = session.timer != nullptr;
    if (!session.timer)
        session.timer = CreateWaitableTimerExW(nullptr, nullptr, 0, TIMER_ALL_ACCESS);
    {
        std::lock_guard lock(data_mutex_);
        metrics_.high_resolution_timer = session.precise_timer;
    }
    session.setup();
    // Lua scripts may implement an OnEvent callback or simply run top-level code.
    const int compiled = luaL_loadbuffer(lua, script.data(), script.size(), "SkyProfile");
    if (compiled != LUA_OK) {
        status(L"Lua syntax: " + error_string(lua));
    } else if (lua_pcall(lua, 0, 0, 0) != LUA_OK) {
        if (!token.stop_requested()) status(L"Lua startup: " + error_string(lua));
    } else {
        status(L"Lua profile running");
        try {
            session.call_event("PROFILE_ACTIVATED", 0);
            bool old_left = mouse_button_pressed(1);
            bool old_caps = (GetKeyState(VK_CAPITAL) & 1) != 0;
            while (!token.stop_requested()) {
                const bool left = mouse_button_pressed(1);
                const bool caps = (GetKeyState(VK_CAPITAL) & 1) != 0;
                if (left != old_left) session.call_event(left ? "MOUSE_BUTTON_PRESSED" : "MOUSE_BUTTON_RELEASED", 1);
                if (caps != old_caps) session.call_event("CAPSLOCK_CHANGED", caps ? 1 : 0);
                old_left = left;
                old_caps = caps;
                Sleep(5);
            }
        } catch (const std::runtime_error&) {
            // Error already recorded by Session::call_event.
        }
    }
    lua_close(lua);
    running_ = false;
}

} // namespace sky
