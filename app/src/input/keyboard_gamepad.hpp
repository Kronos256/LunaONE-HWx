// SPDX-License-Identifier: GPL-3.0-only
// The keyboard as a controller, for the many Luna games that only take one:
//   left stick   arrows, and the W A S D places (Z Q S D on a French keyboard)
//   A            Space            B      Escape, Backspace
//   X            X                Y      Y
//   Menu         Enter            View   Tab
//   LB, RB       the Q and E places (A and E on a French keyboard)
//   LT, RT       1 and 3 on the number row
// A connected controller keeps priority: its sticks win as soon as they move,
// and the buttons of both count.
#pragma once

#include "input/luna_input_encoder.hpp"

#include <array>
#include <string>
#include <vector>

namespace lunanx::input
{
class KeyboardGamepad
{
  public:
    // Up, left, down, right: the keys at the W, A, S and D places of the
    // keyboard in use, as the platform names them ("z", "q", "s", "d" in French).
    void SetMovementKeys(const std::array<std::string, 4>& keys);
    // True when the key belongs to the controller: it then does not go to the
    // game as a key. A key repeat changes nothing.
    bool Key(const std::string& key, bool down);
    GamepadState State() const;
    // Lets go of every key.
    void Release();

  private:
    enum Control { kUp, kLeft, kDown, kRight, kFaceA, kFaceB, kFaceX, kFaceY, kMenu, kView, kLb, kRb, kLt, kRt, kCount };
    int ControlOf(const std::string& key) const;

    std::array<std::string, 4> movement_ {"w", "a", "s", "d"};
    // The keys held, each with its control: two keys may hold the same one.
    std::vector<std::pair<std::string, int>> held_;
};

// The key at a place of the keyboard, named as on a US one, as games expect
// (HID usage page 7: 0x04 is the A place). Empty for keys LunaONE leaves alone.
std::string UsKeyName(int hid_usage);

// The controller in hand first: its sticks when they move, its triggers when
// pressed further, and the buttons of both.
GamepadState PreferController(const GamepadState& controller, const GamepadState& keyboard);
} // namespace lunanx::input
