#pragma once

#include <windows.h>

#include <array>
#include <atomic>
#include <cstdint>
#include <functional>
#include <mutex>
#include <string>
#include <thread>

namespace sky {

struct Metrics {
    std::uint64_t attempts = 0;
    std::uint64_t accepted = 0;
    std::uint64_t rejected = 0;
    std::uint64_t sleep_calls = 0;
    std::uint64_t worst_sleep_overrun_ms = 0;
    std::uint64_t last_sleep_elapsed_ms = 0;
    std::uint64_t max_sendinput_us = 0;
    std::uint64_t raw_mouse_events = 0;
    std::uint64_t raw_left_presses = 0;
    std::uint64_t raw_buffered_records = 0;
    std::uint64_t raw_buffer_batches = 0;
    std::uint64_t raw_read_errors = 0;
    std::uint64_t raw_os_disagreement_samples = 0;
    std::uint64_t longest_raw_os_disagreement_us = 0;
    std::uint64_t press_to_send_samples = 0;
    std::uint64_t press_to_send_p95_us = 0;
    std::uint64_t sleep_overrun_p95_us = 0;
    std::uint64_t last_press_to_send_us = 0;
    std::uint64_t worst_press_to_send_us = 0;
    bool high_resolution_timer = false;
    DWORD last_win32_error = 0;
};

class Engine {
public:
    using Report = std::function<void(const std::wstring&)>;

    explicit Engine(Report report);
    ~Engine();
    Engine(const Engine&) = delete;
    Engine& operator=(const Engine&) = delete;

    void start(std::string script);
    void stop();
    void enable(bool value) noexcept { enabled_.store(value); }
    void set_caps_lock(bool value) noexcept { caps_lock_.store(value); }
    void set_raw_mouse_available(bool value) noexcept { raw_mouse_available_.store(value); }
    void set_mouse_button(unsigned button, bool pressed) noexcept;
    void observe_raw_mouse_event() noexcept { raw_mouse_events_.fetch_add(1, std::memory_order_relaxed); }
    void observe_raw_buffer_batch(unsigned count) noexcept {
        raw_buffer_batches_.fetch_add(1, std::memory_order_relaxed);
        raw_buffered_records_.fetch_add(count, std::memory_order_relaxed);
    }
    void observe_raw_read_error() noexcept { raw_read_errors_.fetch_add(1, std::memory_order_relaxed); }
    [[nodiscard]] bool mouse_button_pressed(unsigned button) const noexcept;
    [[nodiscard]] bool enabled() const noexcept { return enabled_.load(); }
    [[nodiscard]] bool running() const noexcept { return running_.load(); }
    [[nodiscard]] Metrics metrics() const;
    [[nodiscard]] std::wstring last_status() const;
    static bool check_syntax(const std::string& script, std::wstring& result);

private:
    struct Session;
    void run(std::stop_token token, std::string script);
    void report(const std::wstring& message);
    void status(const std::wstring& message);

    mutable std::mutex data_mutex_;
    Metrics metrics_{};
    std::wstring last_status_ = L"Idle";
    std::jthread worker_;
    std::atomic<bool> enabled_{true};
    std::atomic<bool> caps_lock_{false};
    std::atomic<bool> raw_mouse_available_{false};
    std::atomic<unsigned> mouse_button_mask_{0};
    // Lock-free transition stamps for the independent Raw Input and Win32 paths.
    std::array<std::atomic<std::uint64_t>, 5> raw_button_edges_{};
    mutable std::array<std::atomic<std::uint64_t>, 5> win32_button_edges_{};
    std::atomic<std::uint64_t> raw_mouse_events_{0};
    std::atomic<std::uint64_t> raw_left_presses_{0};
    std::atomic<std::uint64_t> raw_buffered_records_{0};
    std::atomic<std::uint64_t> raw_buffer_batches_{0};
    std::atomic<std::uint64_t> raw_read_errors_{0};
    mutable std::atomic<std::uint64_t> raw_os_disagreements_{0};
    mutable std::atomic<std::uint64_t> longest_raw_os_disagreement_us_{0};
    mutable std::atomic<std::int64_t> raw_os_disagreement_started_ns_{0};
    static constexpr std::size_t kLatencyWindow = 256;
    std::array<std::uint64_t, kLatencyWindow> press_to_send_samples_{};
    std::array<std::uint64_t, kLatencyWindow> sleep_overrun_samples_{};
    std::size_t press_count_ = 0;
    std::size_t sleep_count_ = 0;
    std::atomic<std::int64_t> last_left_press_ns_{0};
    std::atomic<bool> running_{false};
    Report report_;
};

} // namespace sky
