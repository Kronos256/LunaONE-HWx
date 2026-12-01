// SPDX-License-Identifier: GPL-3.0-only
#pragma once

#include "input/luna_input_encoder.hpp"

namespace lunaone::android
{
// The controller in hand; sent together with the on-screen one.
void SetPhysicalGamepad(lunanx::input::GamepadState state);
// A touch screen, where the settings list the on-screen controller rows.
bool TouchScreen();
}
