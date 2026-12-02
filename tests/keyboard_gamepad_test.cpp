// SPDX-License-Identifier: GPL-3.0-only
// The keyboard as a controller: arrows and ZQSD move the left stick, Space is
// A, Enter Menu, X and Y their buttons, a key repeat changes nothing, and a
// controller in hand keeps priority.
#include "input/keyboard_gamepad.hpp"

#include <cassert>

using namespace lunanx::input;

int main()
{
    KeyboardGamepad pad;
    // A French keyboard: Z Q S D at the W A S D places.
    pad.SetMovementKeys({"z", "q", "s", "d"});
    assert(pad.Key("ArrowDown", true));
    assert(pad.State().left_y == -32767 && pad.State().left_x == 0 && pad.State().buttons == 0);
    // Down is never B.
    assert(!(pad.State().buttons & kB));
    // An arrow and its letter hold the same direction; letting one go keeps it.
    assert(pad.Key("s", true));
    assert(pad.Key("ArrowDown", false));
    assert(pad.State().left_y == -32767);
    assert(pad.Key("s", false));
    assert(pad.State().left_y == 0);
    // A diagonal keeps the stick's length.
    assert(pad.Key("z", true) && pad.Key("D", true));
    assert(pad.State().left_x == 23170 && pad.State().left_y == 23170);
    pad.Key("z", false);
    pad.Key("d", false);
    // Space A, Enter Menu, Escape B, X X, Y Y, Tab View.
    assert(pad.Key(" ", true) && pad.State().buttons == kA);
    assert(pad.Key(" ", true) && pad.State().buttons == kA);
    pad.Key(" ", false);
    assert(pad.State().buttons == 0);
    assert(pad.Key("Enter", true) && pad.State().buttons == kStart);
    pad.Key("Enter", false);
    assert(pad.Key("Escape", true) && pad.State().buttons == kB);
    pad.Key("Escape", false);
    assert(pad.Key("x", true) && pad.Key("Y", true) && pad.State().buttons == (kX | kY));
    pad.Release();
    assert(pad.State().buttons == 0);
    // In French, A is LB (Q moves left), E RB, & and " the triggers.
    assert(pad.Key("a", true) && pad.State().buttons == kLeftShoulder);
    assert(pad.Key("q", true) && pad.State().left_x == -32767);
    assert(pad.Key("&", true) && pad.State().left_trigger == 255);
    pad.Release();
    // In English, Q is LB and A moves left.
    pad.SetMovementKeys({"w", "a", "s", "d"});
    assert(pad.Key("q", true) && pad.State().buttons == kLeftShoulder);
    assert(pad.Key("a", true) && pad.State().left_x == -32767);
    pad.Release();
    // Other keys stay keys.
    assert(!pad.Key("k", true) && !pad.Key("F1", true) && !pad.Key("Shift", true));

    // The controller in hand wins its sticks; buttons of both count.
    GamepadState controller;
    controller.left_x = 20000;
    controller.buttons = kB;
    GamepadState keyboard;
    keyboard.left_x = -32767;
    keyboard.right_y = 32767;
    keyboard.buttons = kA;
    auto merged = PreferController(controller, keyboard);
    assert(merged.left_x == 20000 && merged.right_y == 32767 && merged.buttons == (kA | kB));
    // A resting controller stick leaves the keyboard's.
    controller.left_x = 3000;
    merged = PreferController(controller, keyboard);
    assert(merged.left_x == -32767);

    // US places of HID usages, as an iPad keyboard reports them.
    assert(UsKeyName(0x04) == "a" && UsKeyName(0x1a) == "w" && UsKeyName(0x2c) == " " && UsKeyName(0x51) == "ArrowDown");
    assert(UsKeyName(0x1e) == "1" && UsKeyName(0x27) == "0" && UsKeyName(0xe1).empty());
    return 0;
}
