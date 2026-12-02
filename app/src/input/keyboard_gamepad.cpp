// SPDX-License-Identifier: GPL-3.0-only
#include "input/keyboard_gamepad.hpp"

#include <algorithm>
#include <cstdlib>

namespace lunanx::input
{
namespace
{
std::string Lower(std::string key)
{
    // Shift and Caps Lock change letters, not the control they hold.
    if (key.size() == 1 && key[0] >= 'A' && key[0] <= 'Z')
        key[0] = static_cast<char>(key[0] - 'A' + 'a');
    return key;
}

// Beyond this, a controller stick counts as moved.
constexpr int kStickDeadZone = 7000;
} // namespace

void KeyboardGamepad::SetMovementKeys(const std::array<std::string, 4>& keys)
{
    for (std::size_t i = 0; i < keys.size(); ++i)
        movement_[i] = keys[i].empty() ? std::string() : Lower(keys[i]);
}

int KeyboardGamepad::ControlOf(const std::string& name) const
{
    const auto key = Lower(name);
    if (key == "ArrowUp") return kUp;
    if (key == "ArrowLeft") return kLeft;
    if (key == "ArrowDown") return kDown;
    if (key == "ArrowRight") return kRight;
    for (int i = 0; i < 4; ++i)
        if (!movement_[i].empty() && key == movement_[i])
            return kUp + i;
    if (key == " ") return kFaceA;
    if (key == "Escape" || key == "Backspace") return kFaceB;
    if (key == "x") return kFaceX;
    if (key == "y") return kFaceY;
    if (key == "Enter") return kMenu;
    if (key == "Tab") return kView;
    // The Q place: « a » on a French keyboard, where « q » moves left.
    if (key == (movement_[1] == "q" ? "a" : "q")) return kLb;
    if (key == "e") return kRb;
    // The number row: 1 and 3, or what they are without Shift in French.
    if (key == "1" || key == "&") return kLt;
    if (key == "3" || key == "\"") return kRt;
    return -1;
}

bool KeyboardGamepad::Key(const std::string& key, bool down)
{
    const int control = ControlOf(key);
    if (control < 0)
        return false;
    const auto name = Lower(key);
    const auto held = std::find_if(held_.begin(), held_.end(), [&](const auto& entry) { return entry.first == name; });
    if (down && held == held_.end())
        held_.emplace_back(name, control);
    else if (!down && held != held_.end())
        held_.erase(held);
    return true;
}

GamepadState KeyboardGamepad::State() const
{
    std::array<bool, kCount> on {};
    for (const auto& [key, control] : held_)
        on[control] = true;
    GamepadState state;
    const int x = (on[kRight] ? 1 : 0) - (on[kLeft] ? 1 : 0);
    const int y = (on[kUp] ? 1 : 0) - (on[kDown] ? 1 : 0);
    // Full tilt, and the same length on a diagonal.
    const int reach = x && y ? 23170 : 32767;
    state.left_x = static_cast<std::int16_t>(x * reach);
    state.left_y = static_cast<std::int16_t>(y * reach);
    const std::pair<Control, std::uint16_t> buttons[] = {
        {kFaceA, kA}, {kFaceB, kB}, {kFaceX, kX}, {kFaceY, kY}, {kMenu, kStart}, {kView, kBack},
        {kLb, kLeftShoulder}, {kRb, kRightShoulder}};
    for (const auto& [control, bit] : buttons)
        if (on[control])
            state.buttons |= bit;
    state.left_trigger = on[kLt] ? 255 : 0;
    state.right_trigger = on[kRt] ? 255 : 0;
    return state;
}

void KeyboardGamepad::Release()
{
    held_.clear();
}

std::string UsKeyName(int usage)
{
    if (usage >= 0x04 && usage <= 0x1d)
        return std::string(1, static_cast<char>('a' + usage - 0x04));
    if (usage >= 0x1e && usage <= 0x26)
        return std::string(1, static_cast<char>('1' + usage - 0x1e));
    switch (usage)
    {
    case 0x27: return "0";
    case 0x28: return "Enter";
    case 0x29: return "Escape";
    case 0x2a: return "Backspace";
    case 0x2b: return "Tab";
    case 0x2c: return " ";
    case 0x4f: return "ArrowRight";
    case 0x50: return "ArrowLeft";
    case 0x51: return "ArrowDown";
    case 0x52: return "ArrowUp";
    case 0x58: return "Enter";
    default: return {};
    }
}

GamepadState PreferController(const GamepadState& controller, const GamepadState& keyboard)
{
    GamepadState merged = controller;
    merged.buttons = controller.buttons | keyboard.buttons;
    merged.left_trigger = std::max(controller.left_trigger, keyboard.left_trigger);
    merged.right_trigger = std::max(controller.right_trigger, keyboard.right_trigger);
    const auto moved = [](int x, int y) { return std::abs(x) > kStickDeadZone || std::abs(y) > kStickDeadZone; };
    if (!moved(controller.left_x, controller.left_y))
    {
        merged.left_x = keyboard.left_x;
        merged.left_y = keyboard.left_y;
    }
    if (!moved(controller.right_x, controller.right_y))
    {
        merged.right_x = keyboard.right_x;
        merged.right_y = keyboard.right_y;
    }
    return merged;
}
} // namespace lunanx::input
