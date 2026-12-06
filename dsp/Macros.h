#pragma once

namespace timox::scfx {
// Size of the hidden parameter pool exposed to the host (IDs 1..kMacroCount, after kWet = 0).
// Changing it changes the parameter list seen by hosts: choose it once.
inline constexpr unsigned kMacroCount = 16;
// Projects and presets written before the pool grew stored exactly this many values (MAC1 block).
inline constexpr unsigned kLegacyMacroCount = 4;
// Sliders shown at once in the Direct editor; the other macros are reached by paging.
inline constexpr unsigned kMacroSlots = 4;
}
