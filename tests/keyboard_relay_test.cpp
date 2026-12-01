// SPDX-License-Identifier: GPL-3.0-only
// What the keyboard sends to the game: arrows that also hold their W, A, S
// or D key, a key held both ways, Space + Escape to leave, and letting go.
#include "input/keyboard_relay.hpp"

#include <cassert>
#include <cstdio>

using namespace lunanx::input;

namespace
{
bool Is(const std::vector<KeyboardRelay::Event>& events, std::initializer_list<KeyboardRelay::Event> expected)
{
    if (events.size() != expected.size())
        return false;
    auto it = expected.begin();
    for (const auto& event : events)
    {
        if (event.key != it->key || event.location != it->location || event.down != it->down)
            return false;
        ++it;
    }
    return true;
}
} // namespace

int main()
{
    const auto standard = KeyLocation::Standard;
    KeyboardRelay relay;
    // Without arrow keys set, an arrow goes alone.
    assert(Is(relay.Key("ArrowUp", standard, true), {{"ArrowUp", standard, true}}));
    assert(Is(relay.Key("ArrowUp", standard, false), {{"ArrowUp", standard, false}}));

    // A French keyboard: the arrows also hold Z, Q, S and D.
    relay.SetArrowKeys({"z", "q", "s", "d"});
    assert(Is(relay.Key("ArrowUp", standard, true), {{"z", standard, true}, {"ArrowUp", standard, true}}));
    // A key repeat sends the arrow again, not its key.
    assert(Is(relay.Key("ArrowUp", standard, true), {{"ArrowUp", standard, true}}));
    assert(Is(relay.Key("ArrowUp", standard, false), {{"z", standard, false}, {"ArrowUp", standard, false}}));
    assert(Is(relay.Key("ArrowLeft", standard, true), {{"q", standard, true}, {"ArrowLeft", standard, true}}));
    assert(Is(relay.Key("ArrowLeft", standard, false), {{"q", standard, false}, {"ArrowLeft", standard, false}}));
    // The keypad's arrows stay as they are.
    assert(Is(relay.Key("ArrowDown", KeyLocation::Numpad, true), {{"ArrowDown", KeyLocation::Numpad, true}}));
    assert(Is(relay.Key("ArrowDown", KeyLocation::Numpad, false), {{"ArrowDown", KeyLocation::Numpad, false}}));

    // Z held directly and through the up arrow: down until both let go.
    assert(Is(relay.Key("z", standard, true), {{"z", standard, true}}));
    assert(Is(relay.Key("ArrowUp", standard, true), {{"z", standard, true}, {"ArrowUp", standard, true}}));
    assert(Is(relay.Key("z", standard, false), {}));
    assert(Is(relay.Key("ArrowUp", standard, false), {{"z", standard, false}, {"ArrowUp", standard, false}}));
    assert(Is(relay.Key("ArrowUp", standard, true), {{"z", standard, true}, {"ArrowUp", standard, true}}));
    assert(Is(relay.Key("z", standard, true), {{"z", standard, true}}));
    assert(Is(relay.Key("ArrowUp", standard, false), {{"ArrowUp", standard, false}}));
    assert(Is(relay.Key("z", standard, false), {{"z", standard, false}}));

    // Space + Escape, in either order; a repeat does not count twice, and
    // each key alone does nothing special.
    assert(!relay.Chord(" ", true) && !relay.Chord(" ", true));
    assert(relay.Chord("Escape", true));
    assert(!relay.Chord("Escape", true));
    assert(!relay.Chord("Escape", false) && !relay.Chord(" ", false));
    assert(!relay.Chord("Escape", true) && relay.Chord(" ", true));
    assert(!relay.Chord(" ", false) && !relay.Chord("Escape", false));
    assert(!relay.Chord("Escape", true) && !relay.Chord("Escape", false) && !relay.Chord(" ", true));
    assert(!relay.Chord("a", true));

    // Letting go of everything: the keys, then what the arrows held.
    relay.Key("a", standard, true);
    relay.Key("ArrowRight", standard, true);
    assert(Is(relay.ReleaseAll(), {{"a", standard, false}, {"ArrowRight", standard, false}, {"d", standard, false}}));
    assert(relay.ReleaseAll().empty());
    // After that, the chord starts from nothing held.
    assert(!relay.Chord("Escape", true));

    std::puts("Arrows with their W/A/S/D keys, keys held both ways, Space + Escape and letting go: passed");
    return 0;
}
