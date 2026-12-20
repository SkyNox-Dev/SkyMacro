#define WIN32_LEAN_AND_MEAN
#define NOMINMAX
#include "raw_input_capture.hpp"

#include <array>
#include <cstddef>
#include <cstdint>
#include <new>
#include <vector>
#include <utility>

namespace sky {
namespace {
constexpr wchar_t kCaptureWindowClass[] = L"SkyMacroRawInputThreadWindow";
constexpr std::size_t kBatchBytes = 32768;
constexpr UINT kMaxDynamicBatchBytes = 1048576;

void apply_mouse(Engine& engine, const RAWMOUSE& mouse) noexcept {
    engine.observe_raw_mouse_event();
    const USHORT flags = mouse.usButtonFlags;
    const struct Button { USHORT down; USHORT up; unsigned number; } buttons[] = {
        {RI_MOUSE_LEFT_BUTTON_DOWN, RI_MOUSE_LEFT_BUTTON_UP, 1},
        {RI_MOUSE_RIGHT_BUTTON_DOWN, RI_MOUSE_RIGHT_BUTTON_UP, 2},
        {RI_MOUSE_MIDDLE_BUTTON_DOWN, RI_MOUSE_MIDDLE_BUTTON_UP, 3},
        {RI_MOUSE_BUTTON_4_DOWN, RI_MOUSE_BUTTON_4_UP, 4},
        {RI_MOUSE_BUTTON_5_DOWN, RI_MOUSE_BUTTON_5_UP, 5}
    };
    for (const auto& button : buttons) {
        if (flags & button.down) engine.set_mouse_button(button.number, true);
        if (flags & button.up) engine.set_mouse_button(button.number, false);
    }
}
} // namespace

RawInputCapture::RawInputCapture(Engine& engine) noexcept
    : engine_(engine),
      caps_((GetKeyState(VK_CAPITAL) & 1) != 0,
            (GetAsyncKeyState(VK_CAPITAL) & 0x8000) != 0) {
    engine_.set_caps_lock(caps_.toggled());
}

RawInputCapture::~RawInputCapture() { stop(); }

bool RawInputCapture::start() {
    if (worker_.joinable()) return active();
    std::promise<bool> ready;
    auto future = ready.get_future();
    worker_ = std::jthread([this, ready = std::move(ready)](std::stop_token) mutable {
        run(std::move(ready));
    });
    const bool success = future.get();
    if (!success) stop();
    return success;
}

void RawInputCapture::stop() noexcept {
    if (!worker_.joinable()) return;
    worker_.request_stop();
    HWND window = window_.load(std::memory_order_acquire);
    if (window) PostMessageW(window, WM_CLOSE, 0, 0);
    worker_.join();
    active_.store(false, std::memory_order_release);
    engine_.set_raw_mouse_available(false);
}

void RawInputCapture::process_packet(const RAWINPUT& input) noexcept {
    if (input.header.dwType == RIM_TYPEMOUSE &&
        input.header.dwSize >= sizeof(RAWINPUTHEADER) + sizeof(RAWMOUSE)) {
        apply_mouse(engine_, input.data.mouse);
    } else if (input.header.dwType == RIM_TYPEKEYBOARD &&
               input.header.dwSize >= sizeof(RAWINPUTHEADER) + sizeof(RAWKEYBOARD) &&
               input.data.keyboard.VKey == VK_CAPITAL) {
        caps_.key_event((input.data.keyboard.Flags & RI_KEY_BREAK) == 0);
        engine_.set_caps_lock(caps_.toggled());
    }
}

void RawInputCapture::process_handle(HRAWINPUT source) noexcept {
    RAWINPUT input{};
    UINT size = sizeof(input);
    const UINT got = GetRawInputData(source, RID_INPUT, &input, &size, sizeof(RAWINPUTHEADER));
    if (got != static_cast<UINT>(-1) && got >= sizeof(RAWINPUTHEADER))
        process_packet(input);
    else
        engine_.observe_raw_read_error();
}

void RawInputCapture::drain_pending() noexcept {
    alignas(RAWINPUT) std::array<std::byte, kBatchBytes> local{};
    // Bounded per-dispatch work preserves WM_CLOSE responsiveness under
    // continuous 4-8 kHz traffic. Remaining WM_INPUT messages stay queued.
    for (unsigned batch = 0; batch < 32; ++batch) {
        UINT bytes = static_cast<UINT>(local.size());
        UINT count = GetRawInputBuffer(reinterpret_cast<PRAWINPUT>(local.data()),
                                       &bytes, sizeof(RAWINPUTHEADER));
        const std::byte* records = local.data();
        std::size_t capacity = local.size();
        std::vector<RAWINPUT> dynamic;
        if (count == static_cast<UINT>(-1)) {
            if (GetLastError() != ERROR_INSUFFICIENT_BUFFER ||
                bytes == 0 || bytes > kMaxDynamicBatchBytes) {
                engine_.observe_raw_read_error();
                break;
            }
            // Bounded overflow path for bursty 4-8 kHz input devices.
            try {
                dynamic.resize((bytes + sizeof(RAWINPUT) - 1) / sizeof(RAWINPUT));
            } catch (const std::bad_alloc&) {
                engine_.observe_raw_read_error();
                break;
            }
            capacity = dynamic.size() * sizeof(RAWINPUT);
            bytes = static_cast<UINT>(capacity);
            count = GetRawInputBuffer(dynamic.data(), &bytes, sizeof(RAWINPUTHEADER));
            if (count == static_cast<UINT>(-1)) {
                engine_.observe_raw_read_error();
                break;
            }
            records = reinterpret_cast<const std::byte*>(dynamic.data());
        }
        if (count == 0) break;
        engine_.observe_raw_buffer_batch(count);
        const std::byte* cursor = records;
        std::size_t remaining = capacity;
        for (UINT index = 0; index < count; ++index) {
            if (remaining < sizeof(RAWINPUTHEADER)) {
                engine_.observe_raw_read_error();
                break;
            }
            const auto* packet = reinterpret_cast<const RAWINPUT*>(cursor);
            const std::size_t packet_size = packet->header.dwSize;
            if (packet_size < sizeof(RAWINPUTHEADER) || packet_size > remaining) {
                engine_.observe_raw_read_error();
                break;
            }
            process_packet(*packet);
            const std::size_t stride =
                (packet_size + sizeof(void*) - 1) & ~(sizeof(void*) - 1);
            if (stride > remaining) break;
            cursor += stride;
            remaining -= stride;
        }
    }
}

LRESULT CALLBACK RawInputCapture::window_proc(HWND window, UINT message, WPARAM wp, LPARAM lp) {
    if (message == WM_NCCREATE) {
        const auto* create = reinterpret_cast<CREATESTRUCTW*>(lp);
        SetWindowLongPtrW(window, GWLP_USERDATA, reinterpret_cast<LONG_PTR>(create->lpCreateParams));
    }
    auto* owner = reinterpret_cast<RawInputCapture*>(GetWindowLongPtrW(window, GWLP_USERDATA));
    switch (message) {
    case WM_INPUT:
        if (owner) {
            owner->process_handle(reinterpret_cast<HRAWINPUT>(lp));
            owner->drain_pending();
        }
        return DefWindowProcW(window, message, wp, lp);
    case WM_CLOSE:
        DestroyWindow(window);
        return 0;
    case WM_DESTROY:
        PostQuitMessage(0);
        return 0;
    default:
        return DefWindowProcW(window, message, wp, lp);
    }
}

void RawInputCapture::run(std::promise<bool> ready) noexcept {
    if (!SetThreadPriority(GetCurrentThread(), THREAD_PRIORITY_TIME_CRITICAL)) {
        ready.set_value(false);
        return;
    }
    WNDCLASSW cls{};
    cls.lpfnWndProc = &RawInputCapture::window_proc;
    cls.hInstance = GetModuleHandleW(nullptr);
    cls.lpszClassName = kCaptureWindowClass;
    if (!RegisterClassW(&cls) && GetLastError() != ERROR_CLASS_ALREADY_EXISTS) {
        ready.set_value(false);
        return;
    }
    HWND window = CreateWindowExW(0, kCaptureWindowClass, L"", 0,
                                   0, 0, 0, 0, HWND_MESSAGE,
                                   nullptr, cls.hInstance, this);
    if (!window) {
        ready.set_value(false);
        UnregisterClassW(kCaptureWindowClass, cls.hInstance);
        return;
    }
    window_.store(window, std::memory_order_release);
    RAWINPUTDEVICE devices[2]{};
    devices[0] = RAWINPUTDEVICE{0x01, 0x02, RIDEV_INPUTSINK, window};
    devices[1] = RAWINPUTDEVICE{0x01, 0x06, RIDEV_INPUTSINK, window};
    const bool registered = RegisterRawInputDevices(devices, 2, sizeof(RAWINPUTDEVICE)) != FALSE;
    if (registered) {
        engine_.set_raw_mouse_available(true);
        active_.store(true, std::memory_order_release);
    }
    ready.set_value(registered);
    if (registered) {
        MSG msg{};
        while (GetMessageW(&msg, nullptr, 0, 0) > 0) {
            TranslateMessage(&msg);
            DispatchMessageW(&msg);
        }
        RAWINPUTDEVICE remove[2]{};
        remove[0] = RAWINPUTDEVICE{0x01, 0x02, RIDEV_REMOVE, nullptr};
        remove[1] = RAWINPUTDEVICE{0x01, 0x06, RIDEV_REMOVE, nullptr};
        RegisterRawInputDevices(remove, 2, sizeof(RAWINPUTDEVICE));
    } else {
        DestroyWindow(window);
    }
    active_.store(false, std::memory_order_release);
    engine_.set_raw_mouse_available(false);
    window_.store(nullptr, std::memory_order_release);
    UnregisterClassW(kCaptureWindowClass, cls.hInstance);
}

} // namespace sky
