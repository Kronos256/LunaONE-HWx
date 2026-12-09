// SPDX-License-Identifier: GPL-3.0-only
// LunaONE for KNULLI handhelds: a game in full screen, decoded in software
// (FFmpeg) and shown by SDL, with the built-in controls and sound.
#pragma once

#include "canvas.hpp"
#include "input/luna_input_encoder.hpp"
#include "luna/luna_client.hpp"

#include <SDL.h>

#include <atomic>
#include <chrono>
#include <string>

namespace lunaone::knulli
{
// Set from the SIGTERM/SIGINT handler. ROCKNIX's exit hotkey sends SIGTERM and
// then SIGKILL five seconds later, so a game must stop and put everything (the
// clock caps, the controller mapping…) back before the process dies.
extern std::atomic<bool> Terminating;

struct Screen
{
    SDL_Window* window;
    SDL_Renderer* renderer;
    Fonts& fonts;
    // The folder of the program: fonts, logo, mappings.
    std::string folder;
};

// The way out on a handheld without sticks (no L3 + R3 + RB): MENU, or SELECT
// and START held together for a second. MENU counts only when it is not
// SELECT itself, as on handhelds whose hotkey is SELECT. SELECT + START let
// go sooner turns the technical info on or off in game.
class LeaveButtons
{
  public:
    // True once, when the buttons ask to leave.
    bool Update(SDL_GameController* controller, const lunanx::input::GamepadState& state);
    // True once after SELECT + START pressed together and let go within the
    // second.
    bool TakeTap();
    // SELECT and START went down together and are not both up yet: the game
    // does not get them.
    bool Chord() const { return chord_; }
    void Reset();

  private:
    std::chrono::steady_clock::time_point held_since_ {};
    bool holding_ = false, menu_was_down_ = false, fired_ = false, tapped_ = false, chord_ = false;
};

// Plays until the game ends or the player leaves; throws with the reason when
// the game could not start or stopped with an error.
void Play(Screen& screen, const lunanx::luna::LunaClient& client, const lunanx::luna::Game& game);
} // namespace lunaone::knulli
