#pragma once

#include <optional>

namespace sky {

struct InputState {
    bool caps_lock_on = false;
    bool left_mouse_down = false;
};

struct RelativeMotion {
    int x = 0;
    int y = 0;
    constexpr bool operator==(const RelativeMotion&) const = default;
};

class CapsLockLatch {
public:
    constexpr CapsLockLatch(bool toggled, bool currently_down) noexcept
        : toggled_(toggled), down_(currently_down) {}

    constexpr void key_event(bool pressed) noexcept {
        if (pressed && !down_) toggled_ = !toggled_;
        down_ = pressed;
    }
    [[nodiscard]] constexpr bool toggled() const noexcept { return toggled_; }

private:
    bool toggled_;
    bool down_;
};

// Default motion parameters, independent of UI refresh timing.
inline constexpr unsigned kIntervalMs = 15;
inline constexpr RelativeMotion kMotion{0, 8};

[[nodiscard]] constexpr std::optional<RelativeMotion> decide_motion(
    InputState input, bool enabled) noexcept {
    if (!enabled || !input.caps_lock_on || !input.left_mouse_down) return std::nullopt;
    return kMotion;
}

} // namespace sky
