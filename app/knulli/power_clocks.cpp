// SPDX-License-Identifier: GPL-3.0-only
//
// Capping the RK3566's CPU (cpufreq) and GPU (Mali devfreq) while a game runs.
// Every value the system had is written to a small backup file before the cap
// is applied, so a game that is killed — and LunaONE with it — leaves nothing
// behind: the next start-up restores it. A reboot clears both the clamps and
// the backup, which lives in /tmp.
#include "power_clocks.hpp"

#include <algorithm>
#include <cctype>
#include <cstdlib>
#include <filesystem>
#include <fstream>
#include <functional>
#include <glob.h>
#include <iterator>

namespace lunaone::knulli
{
namespace
{
constexpr const char* kBackupPath = "/tmp/lunaone-power-clocks.bak";

std::string ReadText(const std::string& path)
{
    std::ifstream file(path);
    std::string text;
    if (file) std::getline(file, text);
    while (!text.empty() && (text.back() == '\n' || text.back() == '\r' || text.back() == ' ' || text.back() == '\t'))
        text.pop_back();
    return text;
}

bool WriteText(const std::string& path, const std::string& text)
{
    std::ofstream file(path);
    if (!file) return false;
    file << text;
    return file.good();
}

std::vector<std::string> Glob(const char* pattern)
{
    std::vector<std::string> paths;
    glob_t results {};
    if (glob(pattern, 0, nullptr, &results) == 0)
    {
        for (std::size_t index = 0; index < results.gl_pathc; ++index) paths.emplace_back(results.gl_pathv[index]);
        globfree(&results);
    }
    return paths;
}

std::string Lower(std::string text)
{
    std::transform(text.begin(), text.end(), text.begin(), [](unsigned char c) { return static_cast<char>(std::tolower(c)); });
    return text;
}

// The clock rows are for the RK3566 (and its RK3568 sibling) alone.
bool IsRockchip()
{
    for (const char* path : {"/proc/device-tree/compatible", "/sys/firmware/devicetree/base/compatible"})
    {
        std::ifstream file(path, std::ios::binary);
        if (!file) continue;
        const std::string text = Lower(std::string(std::istreambuf_iterator<char>(file), {}));
        if (text.find("rk3566") != std::string::npos || text.find("rk3568") != std::string::npos) return true;
    }
    return false;
}

// The CPU's maximum-frequency knobs: one per cpufreq policy (policy0 covers the
// RK3566's four cores).
std::vector<std::string> CpuMaxPaths()
{
    std::vector<std::string> paths;
    for (const auto& policy : Glob("/sys/devices/system/cpu/cpufreq/policy*"))
    {
        std::error_code error;
        if (std::filesystem::exists(policy + "/scaling_max_freq", error)) paths.push_back(policy + "/scaling_max_freq");
    }
    return paths;
}

// The GPU's: the devfreq device whose name or path mentions the GPU (Mali).
std::vector<std::string> GpuMaxPaths()
{
    std::vector<std::string> paths;
    for (const auto& device : Glob("/sys/class/devfreq/*"))
    {
        const std::string name = Lower(ReadText(device + "/name"));
        const std::string path = Lower(device);
        if (name.find("gpu") == std::string::npos && path.find("gpu") == std::string::npos) continue;
        std::error_code error;
        if (std::filesystem::exists(device + "/max_freq", error)) paths.push_back(device + "/max_freq");
    }
    return paths;
}

std::vector<int> ReadFrequenciesMhz(const std::string& path, long per_mhz)
{
    std::vector<int> values;
    std::ifstream file(path);
    long value = 0;
    while (file >> value)
        if (value > 0) values.push_back(static_cast<int>(value / per_mhz));
    std::sort(values.begin(), values.end(), std::greater<>());
    values.erase(std::unique(values.begin(), values.end()), values.end());
    return values;
}

std::string Parent(const std::string& path) { return path.substr(0, path.rfind('/')); }

using Saved = std::vector<std::pair<std::string, std::string>>;

void WriteBackup(const Saved& saved)
{
    std::ofstream file(kBackupPath);
    if (!file) return;
    for (const auto& [path, value] : saved) file << path << '\t' << value << '\n';
}

Saved ReadBackup()
{
    Saved saved;
    std::ifstream file(kBackupPath);
    std::string line;
    while (std::getline(file, line))
    {
        const auto tab = line.find('\t');
        if (tab == std::string::npos) continue;
        saved.emplace_back(line.substr(0, tab), line.substr(tab + 1));
    }
    return saved;
}

void Restore(const Saved& saved)
{
    for (const auto& [path, value] : saved) WriteText(path, value);
}
} // namespace

std::vector<int> AvailableCpuMhz()
{
    if (!IsRockchip()) return {};
    const auto paths = CpuMaxPaths();
    if (paths.empty()) return {};
    const std::string directory = Parent(paths.front());
    auto values = ReadFrequenciesMhz(directory + "/scaling_available_frequencies", 1000);
    const int top = std::atoi(ReadText(directory + "/cpuinfo_max_freq").c_str()) / 1000;
    if (top > 0 && std::find(values.begin(), values.end(), top) == values.end()) values.push_back(top);
    std::sort(values.begin(), values.end(), std::greater<>());
    values.erase(std::unique(values.begin(), values.end()), values.end());
    return values;
}

std::vector<int> AvailableGpuMhz()
{
    if (!IsRockchip()) return {};
    const auto paths = GpuMaxPaths();
    if (paths.empty()) return {};
    return ReadFrequenciesMhz(Parent(paths.front()) + "/available_frequencies", 1000000);
}

void RestoreLeftoverPowerClocks()
{
    std::error_code error;
    if (!std::filesystem::exists(kBackupPath, error)) return;
    Restore(ReadBackup());
    std::filesystem::remove(kBackupPath, error);
}

PowerClocks::PowerClocks(int cpu_mhz, int gpu_mhz)
{
    if (cpu_mhz <= 0 && gpu_mhz <= 0) return;
    for (const auto& path : CpuMaxPaths())
        if (const std::string value = ReadText(path); !value.empty()) saved_.emplace_back(path, value);
    for (const auto& path : GpuMaxPaths())
        if (const std::string value = ReadText(path); !value.empty()) saved_.emplace_back(path, value);
    if (saved_.empty()) return;
    // Save before writing: a crash between the two still restores at next start.
    WriteBackup(saved_);
    if (cpu_mhz > 0)
        for (const auto& path : CpuMaxPaths()) WriteText(path, std::to_string(static_cast<long>(cpu_mhz) * 1000));
    if (gpu_mhz > 0)
        for (const auto& path : GpuMaxPaths()) WriteText(path, std::to_string(static_cast<long>(gpu_mhz) * 1000000));
}

PowerClocks::~PowerClocks()
{
    if (saved_.empty()) return;
    Restore(saved_);
    std::error_code error;
    std::filesystem::remove(kBackupPath, error);
}
} // namespace lunaone::knulli
