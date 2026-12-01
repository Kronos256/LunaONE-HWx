// SPDX-License-Identifier: GPL-3.0-only
// What the keyboard sends to the game: each key, the key at the W, A, S or D
// place that an arrow also holds, since many PC games move only with those,
// and Space + Escape, which leaves the game.
#pragma once

#include "input/luna_input_encoder.hpp"

#include <array>
#include <string>
#include <utility>
#include <vector>

namespace lunanx::input
{
class KeyboardRelay
{
  public:
    struct Event
    {
        std::string key;
        KeyLocation location = KeyLocation::Standard;
        bool down = false;
    };

    // Up, left, down, right: the keys at the W, A, S and D places of the
    // keyboard in use ("z", "q", "s", "d" on a French one). Empty: arrows go alone.
    void SetArrowKeys(std::array<std::string, 4> keys) { arrow_keys_ = std::move(keys); }
    // True when this press completes Space + Escape, whichever came first. A
    // key repeat never counts twice.
    bool Chord(const std::string& key, bool down);
    // The events to send for a key, with its arrow's key. A key held both
    // directly and through an arrow stays down until both let go.
    std::vector<Event> Key(const std::string& key, KeyLocation location, bool down);
    // Lets go of everything still held.
    std::vector<Event> ReleaseAll();

  private:
    bool Direct(const std::string& key) const;
    bool ThroughArrow(const std::string& key) const;

    std::vector<std::pair<std::string, KeyLocation>> held_;
    std::array<std::string, 4> arrow_keys_;
    std::array<bool, 4> arrow_held_ {};
    bool space_held_ = false, escape_held_ = false;
};
} // namespace lunanx::input
