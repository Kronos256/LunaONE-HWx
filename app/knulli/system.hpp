// SPDX-License-Identifier: GPL-3.0-only
// LunaONE for KNULLI handhelds: the connection and battery shown in the
// library's header and in the technical overlay.
#pragma once

#include <cstdio>
#include <filesystem>
#include <fstream>
#include <string>

namespace lunaone::knulli
{
// "Wi-Fi" or "LAN" for the interface of the default route.
inline std::string NetworkLabel()
{
    std::ifstream routes("/proc/net/route");
    std::string line;
    std::getline(routes, line);
    while (std::getline(routes, line))
    {
        char name[64] = {};
        unsigned long destination = 1;
        if (std::sscanf(line.c_str(), "%63s %lx", name, &destination) == 2 && destination == 0)
            return std::filesystem::exists(std::filesystem::path("/sys/class/net") / name / "wireless") ? "Wi-Fi" : "LAN";
    }
    return {};
}

// The handheld's battery in percent (its power supply of type "Battery"), or -1.
inline int BatteryPercent()
{
    std::error_code error;
    for (const auto& entry : std::filesystem::directory_iterator("/sys/class/power_supply", error))
    {
        std::string type;
        std::ifstream(entry.path() / "type") >> type;
        if (type != "Battery") continue;
        int value = -1;
        std::ifstream(entry.path() / "capacity") >> value;
        if (value >= 0 && value <= 100) return value;
    }
    return -1;
}
} // namespace lunaone::knulli
