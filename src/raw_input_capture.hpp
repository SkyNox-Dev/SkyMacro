#pragma once

#define WIN32_LEAN_AND_MEAN
#include <windows.h>

#include "engine.hpp"
#include "macro.hpp"

#include <atomic>
#include <future>
#include <thread>

namespace sky {

// Raw Input is received on a dedicated message thread. The editor, painting,
// file dialogs and profile operations cannot delay physical button updates.
class RawInputCapture {
public:
    explicit RawInputCapture(Engine& engine) noexcept;
    ~RawInputCapture();

    RawInputCapture(const RawInputCapture&) = delete;
    RawInputCapture& operator=(const RawInputCapture&) = delete;

    [[nodiscard]] bool start();
    void stop() noexcept;
    [[nodiscard]] bool active() const noexcept { return active_.load(); }

    // Production packet translation is deliberately testable without hardware.
    void process_packet(const RAWINPUT& input) noexcept;

private:
    void run(std::promise<bool> ready) noexcept;
    void drain_pending() noexcept;
    void process_handle(HRAWINPUT input) noexcept;
    static LRESULT CALLBACK window_proc(HWND window, UINT message, WPARAM wp, LPARAM lp);

    Engine& engine_;
    CapsLockLatch caps_;
    std::jthread worker_;
    std::atomic<HWND> window_{nullptr};
    std::atomic<bool> active_{false};
};

} // namespace sky
