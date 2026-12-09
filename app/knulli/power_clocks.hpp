// SPDX-License-Identifier: GPL-3.0-only
#pragma once

#include <string>
#include <utility>
#include <vector>

namespace lunaone::knulli
{
// The CPU and the GPU frequencies the RK3566 offers, in MHz, highest first, so
// Settings can cap them. Empty on any other machine (the H700, a desktop): the
// rows are only shown where a cap means something.
std::vector<int> AvailableCpuMhz();
std::vector<int> AvailableGpuMhz();

// A game that was killed leaves the clock capped; this puts back the values a
// previous run saved, then forgets them. Call once, at start-up.
void RestoreLeftoverPowerClocks();

// Caps the CPU and the GPU clock for as long as it lives, and restores the
// system's own values when it goes — or, after a crash, at the next start-up.
// A value of 0 leaves that clock alone. Applies to the RK3566 only.
class PowerClocks
{
  public:
    PowerClocks(int cpu_mhz, int gpu_mhz);
    ~PowerClocks();
    PowerClocks(const PowerClocks&) = delete;
    PowerClocks& operator=(const PowerClocks&) = delete;

  private:
    std::vector<std::pair<std::string, std::string>> saved_;
};
} // namespace lunaone::knulli
