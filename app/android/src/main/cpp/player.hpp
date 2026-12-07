// SPDX-License-Identifier: GPL-3.0-only

#pragma once

#include "core/playback_preferences.hpp"
#include "input/luna_input_encoder.hpp"
#include "luna/luna_client.hpp"
#include "ui/game_keyboard.hpp"

#include <android/native_window.h>

#include <cstdint>
#include <optional>
#include <string>

namespace lunaone::android
{
void UpdateGamepad(lunanx::input::GamepadState state);
// A keyboard key for the game being played (KeyboardEvent.key).
void QueueKey(std::string key, bool down);
// The on-screen keyboard of the game being played (L1 + L2 + R1 + R2):
// nothing outside a game or while it is closed.
std::optional<lunanx::ui::GameKeyboardView> GameKeyboard(lunanx::input::ControllerFamily family);
std::uint64_t GameKeyboardRevision();
// A finger on it, in the player's pixels. False when it is not on the keyboard.
bool TapGameKeyboard(float x, float y, float width, float height, float max_unit);
// « ABC » on the on-screen controller: opens or closes it.
void ToggleGameKeyboard();
void Play(const lunanx::luna::LunaClient& client, lunanx::luna::Game game, ANativeWindow* surface,
          const lunanx::PlaybackPreferences& settings, const std::string& decoder,
          const std::function<bool()>& cancelled,
          const std::function<void(const std::string&)>& status,
          const std::function<void(const std::string&)>& metrics);
}
