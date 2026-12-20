#include "../src/macro.hpp"

int main() {
    using namespace sky;
    static_assert(kIntervalMs == 15);
    static_assert(kMotion == RelativeMotion{0, 8});
    static_assert(!decide_motion({false, false}, true).has_value());
    static_assert(!decide_motion({false, true}, true).has_value());
    static_assert(!decide_motion({true, false}, true).has_value());
    static_assert(decide_motion({true, true}, true) == RelativeMotion{0, 8});
    static_assert(!decide_motion({true, true}, false).has_value());

    CapsLockLatch latch(false, false);
    if (latch.toggled()) return 1;
    latch.key_event(true);
    if (!latch.toggled()) return 2;
    latch.key_event(true);
    if (!latch.toggled()) return 3;
    latch.key_event(false);
    if (!latch.toggled()) return 4;
    latch.key_event(true);
    if (latch.toggled()) return 5;
    latch.key_event(false);
    CapsLockLatch initially_on(true, false);
    if (!initially_on.toggled()) return 6;
    for (int caps = 0; caps != 2; ++caps)
        for (int left = 0; left != 2; ++left)
            for (int enabled = 0; enabled != 2; ++enabled) {
                const auto move = decide_motion({caps != 0, left != 0}, enabled != 0);
                if (move.has_value() != static_cast<bool>(caps && left && enabled)) return 7;
                if (move && !(*move == RelativeMotion{0, 8})) return 8;
            }
}
