#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#include <initializer_list>
#include "mouse_output.hpp"

int main() {
    for (const LONG x : {-32768L, -1L, 0L, 1L, 32767L}) {
        for (const LONG y : {-32768L, -1L, 0L, 1L, 32767L}) {
            const INPUT event = sky::relative_mouse_input(x, y);
            if (event.type != INPUT_MOUSE) return 1;
            if (event.mi.dx != x || event.mi.dy != y) return 2;
            if (event.mi.dwFlags != (MOUSEEVENTF_MOVE | MOUSEEVENTF_MOVE_NOCOALESCE)) return 3;
            if (event.mi.mouseData != 0 || event.mi.time != 0 || event.mi.dwExtraInfo != 0) return 4;
        }
    }
    return 0;
}
