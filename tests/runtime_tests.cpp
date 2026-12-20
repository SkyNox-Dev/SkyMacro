#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#include "../src/engine.hpp"
#include "../src/profiles.hpp"

#include <atomic>
#include <chrono>
#include <string>
#include <thread>

int main() {
    using namespace sky;
    std::wstring result;
    if (!Engine::check_syntax(profiles::default_script(), result)) return 1;
    // The built-in default Lua profile is byte-for-byte identical to the supplied canonical profile.
    const std::string expected_profile = R"lua(EnablePrimaryMouseButtonEvents(true)

function OnEvent(event, arg)
    -- Sonsuz döngü ile sürekli olayları kontrol et
    while true do
        -- Caps Lock açıkken script aktif olur
        if IsKeyLockOn("capslock") then
            -- Sol mouse tuşu basılıysa recoil kontrolü başlar
            if IsMouseButtonPressed(1) then
                local sideSwitch = true -- Yana kaydırma yönünü değiştirmek için değişken
                repeat
                    -- Dikey geri tepme (recoil) kontrolü
                    MoveMouseRelative(0, 8) -- Aşağı çekme
                    Sleep(15)

                    -- Yana recoil kontrolü: sağa ve sola dönüşümlü kaydırma
                    if sideSwitch then
                        MoveMouseRelative(1, 0) -- Hafif sağa
                    else
                        MoveMouseRelative(-1, 0) -- Hafif sola
                    end
                    sideSwitch = not sideSwitch -- Her turda yön değiştir

                    Sleep(15) -- Stabil hareket için bekleme süresi
                until not IsMouseButtonPressed(1) -- Sol tık bırakılınca döngü durur
            end
        end
        Sleep(1) -- CPU'yu yormamak için ana döngüde kısa bekleme
    end
end
)lua";
    if (profiles::default_script() != expected_profile) return 19;
    if (Engine::check_syntax("function OnEvent(", result)) return 2;
    if (!profiles::valid_name(L"My automation 2")) return 3;
    if (profiles::valid_name(L"../outside")) return 4;
    if (profiles::valid_name(L" bad ")) return 5;
    if (profiles::from_utf8(profiles::to_utf8(L"SkyMacro")) != L"SkyMacro") return 6;

    Engine engine([](const std::wstring&) {});
    engine.enable(false);  // No Windows input can be generated in this test.
    engine.set_caps_lock(false);
    engine.set_raw_mouse_available(true);
    for (unsigned button = 1; button <= 5; ++button) {
        engine.set_mouse_button(button, true);
        if (!engine.mouse_button_pressed(button)) return 11;
        engine.set_mouse_button(button, false);
        if (engine.mouse_button_pressed(button)) return 12;
    }
    if (engine.mouse_button_pressed(0) || engine.mouse_button_pressed(6)) return 13;
    engine.observe_raw_mouse_event();
    if (engine.metrics().raw_mouse_events != 1) return 14;
    engine.set_raw_mouse_available(false);
    engine.start(profiles::default_script());
    bool ran = false;
    for (int i = 0; i < 200; ++i) {
        std::this_thread::sleep_for(std::chrono::milliseconds(10));
        if (engine.metrics().sleep_calls > 2) { ran = true; break; }
    }
    if (!ran) { engine.stop(); return 7; }
    const auto before = std::chrono::steady_clock::now();
    engine.stop();
    const auto elapsed = std::chrono::duration_cast<std::chrono::milliseconds>(
        std::chrono::steady_clock::now() - before).count();
    if (elapsed > 500) return 8;
    if (engine.metrics().attempts != 0) return 9;
    if (engine.running()) return 10;

    std::atomic<bool> entered_long_sleep{false};
    Engine long_sleep([&entered_long_sleep](const std::wstring& msg) {
        if (msg == L"entered_long_sleep") entered_long_sleep.store(true);
    });
    long_sleep.start("function OnEvent(event, arg) if event == 'PROFILE_ACTIVATED' then SkyLog('entered_long_sleep'); Sleep(60000) end end");
    bool inside_sleep = false;
    for (int i = 0; i < 100; ++i) {
        if (entered_long_sleep.load()) { inside_sleep = true; break; }
        std::this_thread::sleep_for(std::chrono::milliseconds(5));
    }
    if (!inside_sleep) { long_sleep.stop(); return 15; }
    const auto stop_start = std::chrono::steady_clock::now();
    long_sleep.stop();
    if (std::chrono::steady_clock::now() - stop_start > std::chrono::milliseconds(500)) return 16;

    // Regression: an infinite PROFILE_ACTIVATED Lua loop must observe physical
    // state changes from an independent C++ producer without serial OnEvent
    // delivery. This exercises the real Lua engine, not a decision shim.
    std::atomic<bool> observed_button{false};
    Engine continuous([&observed_button](const std::wstring& msg) {
        if (msg == L"observed_button") observed_button.store(true, std::memory_order_release);
    });
    continuous.enable(false); // Test is input-observation only; no SendInput.
    continuous.set_raw_mouse_available(true);
    continuous.start(
        "function OnEvent(event, arg)\n"
        " if event == 'PROFILE_ACTIVATED' then\n"
        "  while true do\n"
        "   if IsMouseButtonPressed(1) then SkyLog('observed_button') end\n"
        "   Sleep(1)\n"
        "  end\n"
        " end\n"
        "end");
    for (int i = 0; i < 100 && continuous.metrics().sleep_calls < 2; ++i)
        std::this_thread::sleep_for(std::chrono::milliseconds(5));
    if (continuous.metrics().sleep_calls < 2) { continuous.stop(); return 17; }

    const auto button_start = std::chrono::steady_clock::now();
    continuous.set_mouse_button(1, true);
    while (!observed_button.load(std::memory_order_acquire) &&
           std::chrono::steady_clock::now() - button_start < std::chrono::milliseconds(500))
        std::this_thread::sleep_for(std::chrono::milliseconds(1));
    continuous.set_mouse_button(1, false);
    const bool observed = observed_button.load(std::memory_order_acquire);
    continuous.stop();
    if (!observed) return 18;

    return 0;
}
