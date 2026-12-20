#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#include "../src/raw_input_capture.hpp"

#include <atomic>
#include <thread>

int main() {
    sky::Engine engine([](const std::wstring&) {});
    engine.enable(false); // Tests never synthesize OS input.
    engine.set_raw_mouse_available(true);
    sky::RawInputCapture receiver(engine); // No device registration in this test.

    RAWINPUT mouse{};
    mouse.header.dwType = RIM_TYPEMOUSE;
    mouse.header.dwSize = sizeof(mouse);
    const struct Button { USHORT down; USHORT up; unsigned number; } buttons[] = {
        {RI_MOUSE_LEFT_BUTTON_DOWN, RI_MOUSE_LEFT_BUTTON_UP, 1},
        {RI_MOUSE_RIGHT_BUTTON_DOWN, RI_MOUSE_RIGHT_BUTTON_UP, 2},
        {RI_MOUSE_MIDDLE_BUTTON_DOWN, RI_MOUSE_MIDDLE_BUTTON_UP, 3},
        {RI_MOUSE_BUTTON_4_DOWN, RI_MOUSE_BUTTON_4_UP, 4},
        {RI_MOUSE_BUTTON_5_DOWN, RI_MOUSE_BUTTON_5_UP, 5}
    };
    for (const auto& button : buttons) {
        mouse.data.mouse.usButtonFlags = button.down;
        receiver.process_packet(mouse);
        if (!engine.mouse_button_pressed(button.number)) return 1;
        mouse.data.mouse.usButtonFlags = button.up;
        receiver.process_packet(mouse);
        if (engine.mouse_button_pressed(button.number)) return 2;
    }
    const auto baseline = engine.metrics().raw_mouse_events;
    if (baseline != 10 || engine.metrics().raw_left_presses != 1) return 3;

    // High polling-rate traffic and button transitions use the production
    // translation path, but never send input to Windows or to a game.
    constexpr unsigned bursts = 160000;
    std::atomic<bool> done{false};
    std::jthread producer([&] {
        RAWINPUT packet{};
        packet.header.dwType = RIM_TYPEMOUSE;
        packet.header.dwSize = sizeof(packet);
        for (unsigned i = 0; i < bursts; ++i) {
            packet.data.mouse.usButtonFlags = i == 100
                ? RI_MOUSE_LEFT_BUTTON_DOWN
                : i == bursts - 100 ? RI_MOUSE_LEFT_BUTTON_UP : 0;
            receiver.process_packet(packet);
        }
        done.store(true, std::memory_order_release);
    });
    bool observed_press = false;
    while (!done.load(std::memory_order_acquire)) {
        if (engine.mouse_button_pressed(1)) observed_press = true;
        std::this_thread::yield();
    }
    producer.join();
    if (engine.mouse_button_pressed(1)) return 4;
    if (engine.metrics().raw_mouse_events != baseline + bursts) return 5;
    if (engine.metrics().raw_left_presses != 2) return 6;

    // Wrong HID class / truncated records must not alter physical state.
    mouse.header.dwType = RIM_TYPEHID;
    mouse.data.mouse.usButtonFlags = RI_MOUSE_LEFT_BUTTON_DOWN;
    receiver.process_packet(mouse);
    if (engine.mouse_button_pressed(1)) return 7;
    mouse.header.dwType = RIM_TYPEMOUSE;
    mouse.header.dwSize = sizeof(RAWINPUTHEADER);
    receiver.process_packet(mouse);
    if (engine.mouse_button_pressed(1)) return 8;
    if (engine.metrics().raw_mouse_events != baseline + bursts) return 9;

    (void)observed_press; // Race-dependent observation is not a pass condition.
    return 0;
}
