#pragma once

#include <cstdint>

namespace sky {

// Every observed button transition is encoded as (steady_clock_ns << 1) | down.
// In a temporary Raw/Win32 disagreement, the most recently *observed*
// transition wins; neither source is permanently excluded by registration.
[[nodiscard]] constexpr bool merged_mouse_button_state(
    std::uint64_t win32_edge, std::uint64_t raw_edge) noexcept {
    const bool os_down = (win32_edge & 1u) != 0;
    const bool raw_down = (raw_edge & 1u) != 0;
    if (os_down == raw_down) return os_down;
    return (raw_edge >> 1) > (win32_edge >> 1) ? raw_down : os_down;
}

} // namespace sky
