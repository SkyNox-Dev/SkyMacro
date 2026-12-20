#pragma once

#define WIN32_LEAN_AND_MEAN
#include <windows.h>

namespace sky {

// Preserve each requested relative movement in the legacy Win32 mouse queue.
// This changes WM_MOUSEMOVE coalescing; it does not synthesize hardware Raw Input.
inline INPUT relative_mouse_input(LONG x, LONG y) noexcept {
    INPUT event{};
    event.type = INPUT_MOUSE;
    event.mi.dx = x;
    event.mi.dy = y;
    event.mi.dwFlags = MOUSEEVENTF_MOVE | MOUSEEVENTF_MOVE_NOCOALESCE;
    return event;
}
} // namespace sky
