#include "../src/mouse_button_merge.hpp"

#include <cstdint>

namespace {
constexpr std::uint64_t edge(std::uint64_t clock, bool down) noexcept {
    return (clock << 1) | (down ? 1u : 0u);
}
}

int main() {
    using sky::merged_mouse_button_state;
    // Agreement of both sources always has the agreed result.
    if (merged_mouse_button_state(edge(10, false), edge(20, false))) return 1;
    if (!merged_mouse_button_state(edge(10, true), edge(20, true))) return 2;

    // Win32 sees a physical press first: no waiting for Raw Input delivery.
    if (!merged_mouse_button_state(edge(100, true), edge(20, false))) return 3;
    // Raw Input sees a press first: no waiting for Win32 observation.
    if (!merged_mouse_button_state(edge(20, false), edge(100, true))) return 4;

    // Release from either source must take effect before the slower source.
    if (merged_mouse_button_state(edge(200, false), edge(100, true))) return 5;
    if (merged_mouse_button_state(edge(100, true), edge(200, false))) return 6;

    // The delayed source catches up; the chosen state stays stable.
    if (merged_mouse_button_state(edge(200, false), edge(220, false))) return 7;
    if (!merged_mouse_button_state(edge(200, true), edge(220, true))) return 8;

    // Raw-only input still works when GetAsyncKeyState has never seen a press.
    if (!merged_mouse_button_state(0, edge(100, true))) return 9;
    if (merged_mouse_button_state(0, edge(200, false))) return 10;

    // A Win32-only press likewise works without a Raw Input button report.
    if (!merged_mouse_button_state(edge(100, true), 0)) return 11;
    if (merged_mouse_button_state(edge(200, false), 0)) return 12;

    // A simultaneous disagreement resolves consistently to Win32.
    if (!merged_mouse_button_state(edge(100, true), edge(100, false))) return 13;
    if (merged_mouse_button_state(edge(100, false), edge(100, true))) return 14;

    // Complete press-release-press progression without sleeping.
    if (!merged_mouse_button_state(edge(100, true), edge(90, false))) return 15;
    if (!merged_mouse_button_state(edge(100, true), edge(120, true))) return 16;
    if (merged_mouse_button_state(edge(150, false), edge(120, true))) return 17;
    if (merged_mouse_button_state(edge(150, false), edge(160, false))) return 18;
    if (!merged_mouse_button_state(edge(170, true), edge(160, false))) return 19;
    return 0;
}
