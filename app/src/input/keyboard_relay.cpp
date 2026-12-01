// SPDX-License-Identifier: GPL-3.0-only
#include "input/keyboard_relay.hpp"

#include <algorithm>

namespace lunanx::input
{
namespace
{
const char* const kArrows[] = {"ArrowUp", "ArrowLeft", "ArrowDown", "ArrowRight"};
}

bool KeyboardRelay::Chord(const std::string& key, bool down)
{
    bool* held = key == " " ? &space_held_ : key == "Escape" ? &escape_held_ : nullptr;
    if (!held)
        return false;
    const bool other = key == " " ? escape_held_ : space_held_;
    const bool chord = down && other && !*held;
    *held = down;
    return chord;
}

bool KeyboardRelay::Direct(const std::string& key) const
{
    return std::find(held_.begin(), held_.end(), std::make_pair(key, KeyLocation::Standard)) != held_.end();
}

bool KeyboardRelay::ThroughArrow(const std::string& key) const
{
    for (std::size_t i = 0; i < arrow_keys_.size(); ++i)
        if (arrow_held_[i] && arrow_keys_[i] == key)
            return true;
    return false;
}

std::vector<KeyboardRelay::Event> KeyboardRelay::Key(const std::string& key, KeyLocation location, bool down)
{
    std::vector<Event> events;
    if (key.empty())
        return events;
    const bool standard = location == KeyLocation::Standard;
    for (std::size_t i = 0; i < arrow_keys_.size(); ++i)
    {
        if (!standard || key != kArrows[i] || arrow_keys_[i].empty() || arrow_held_[i] == down)
            continue;
        arrow_held_[i] = down;
        if (down || (!Direct(arrow_keys_[i]) && !ThroughArrow(arrow_keys_[i])))
            events.push_back({arrow_keys_[i], KeyLocation::Standard, down});
    }
    const auto held = std::find(held_.begin(), held_.end(), std::make_pair(key, location));
    if (down && held == held_.end())
        held_.emplace_back(key, location);
    else if (!down && held != held_.end())
        held_.erase(held);
    // A key an arrow still holds stays down when its own key lets go.
    if (!down && standard && ThroughArrow(key))
        return events;
    events.push_back({key, location, down});
    return events;
}

std::vector<KeyboardRelay::Event> KeyboardRelay::ReleaseAll()
{
    std::vector<Event> events;
    for (const auto& [key, location] : held_)
        events.push_back({key, location, false});
    for (std::size_t i = 0; i < arrow_keys_.size(); ++i)
        if (arrow_held_[i] && !Direct(arrow_keys_[i]))
        {
            const bool repeated = std::any_of(events.begin(), events.end(), [&](const Event& event) {
                return event.key == arrow_keys_[i] && event.location == KeyLocation::Standard;
            });
            if (!repeated)
                events.push_back({arrow_keys_[i], KeyLocation::Standard, false});
        }
    held_.clear();
    arrow_held_ = {};
    space_held_ = escape_held_ = false;
    return events;
}
} // namespace lunanx::input
