// SPDX-License-Identifier: GPL-3.0-only
#pragma once

#import <AppKit/AppKit.h>

#include "input/luna_input_encoder.hpp"

#include <array>
#include <string>

namespace lunaone::apple
{
// A key event as Luna expects it: the browser's KeyboardEvent.key ("a", "A",
// "Enter", "ArrowUp"…) and its location. False for keys LunaONE does not send,
// such as Command, which is the Windows key on Luna's cloud PC.
bool LunaKey(NSEvent* event, std::string& key, lunanx::input::KeyLocation& location);

// A modifier from NSEventTypeFlagsChanged: its name, location and new state.
bool LunaModifier(NSEvent* event, std::string& key, lunanx::input::KeyLocation& location, bool& down);

// Luna's number for a mouse button: 1 left, 2 middle, 3 right, 4 back, 5 forward.
int LunaMouseButton(NSEvent* event);

// The keys at the W, A, S and D places of the keyboard layout in use ("z",
// "q", "s", "d" on a French one): each arrow also holds its key in game.
std::array<std::string, 4> ArrowMovementKeys();

// ⌃⌥⇧ with a letter: LunaONE's own shortcuts while a game has the keyboard.
bool IsLunaShortcut(NSEvent* event, char letter);
}
