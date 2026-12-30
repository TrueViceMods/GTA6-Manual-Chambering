#pragma once
#include "chamber_core.hpp"
#include <cstdint>
namespace chambering::live {
// Original auxiliary effects, played non-spatially on Windows. No game
// assets, external script, or global game audio modifications are needed.
bool play_foley(WeaponClass cls, uint32_t hash) noexcept;
void stop_foley() noexcept;
void release_foley() noexcept;
}
