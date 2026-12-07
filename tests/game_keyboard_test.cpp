// SPDX-License-Identifier: GPL-3.0-only
// The on-screen keyboard during a game: L1 + L2 + R1 + R2 opens and closes
// it; while it is open the controller types instead of playing; what it types
// leaves as keys; a tap types the key under the finger.
#include "ui/game_keyboard.hpp"

#include <cassert>
#include <chrono>

using namespace lunanx;
using namespace lunanx::ui;
using namespace std::chrono_literals;

namespace
{
input::GamepadState Pad(std::uint16_t buttons, int lt = 0, int rt = 0)
{
    input::GamepadState pad;
    pad.buttons = buttons;
    pad.left_trigger = static_cast<std::uint8_t>(lt);
    pad.right_trigger = static_cast<std::uint8_t>(rt);
    return pad;
}

const auto kChord = Pad(input::kLeftShoulder | input::kRightShoulder, 255, 255);
} // namespace

int main()
{
    auto now = GameKeyboard::Clock::time_point {} + 1h;
    std::vector<TypedKey> typed;
    GameKeyboard keyboard("fr");
    const auto tick = [&](const input::GamepadState& pad) {
        now += 16ms;
        return keyboard.Update(pad, now, typed);
    };

    // Closed: the game gets the controller.
    assert(!tick(Pad(input::kA)));
    assert(!tick(Pad(0)));
    assert(!keyboard.Open());

    // The chord opens it; nothing reaches the game until it is let go, and
    // after that the controller types.
    const auto revision = keyboard.Revision();
    assert(tick(kChord));
    assert(keyboard.Open() && keyboard.Revision() != revision);
    assert(tick(Pad(input::kLeftShoulder)));
    assert(tick(Pad(0)));
    assert(typed.empty());

    // French layout: « a » first, « z » to its right.
    assert(tick(Pad(input::kA)));
    assert(tick(Pad(0)));
    assert(typed.size() == 1 && typed[0].key == "a" && !typed[0].shift);
    tick(Pad(input::kDpadRight));
    tick(Pad(0));
    tick(Pad(input::kA));
    tick(Pad(0));
    assert(typed.size() == 2 && typed[1].key == "z");

    // Y is Shift: one capital, then lower case again.
    tick(Pad(input::kY));
    tick(Pad(0));
    tick(Pad(input::kA));
    tick(Pad(0));
    assert(typed.size() == 3 && typed[2].key == "Z" && typed[2].shift);
    tick(Pad(input::kA));
    tick(Pad(0));
    assert(typed.size() == 4 && typed[3].key == "z" && !typed[3].shift);

    // B deletes, X is a space; what the game got shows in the field.
    tick(Pad(input::kB));
    tick(Pad(0));
    tick(Pad(input::kX));
    tick(Pad(0));
    assert(typed.size() == 6 && typed[4].key == "Backspace" && typed[5].key == " ");
    assert(keyboard.View(input::ControllerFamily::Xbox, false, false).text == "azZ ");

    // A held direction repeats after a pause: right four times within a second.
    const auto column = keyboard.View(input::ControllerFamily::Xbox, false, false).column;
    tick(Pad(input::kDpadRight));
    for (int i = 0; i < 40; ++i) tick(Pad(input::kDpadRight));
    tick(Pad(0));
    assert(keyboard.View(input::ControllerFamily::Xbox, false, false).column > column + 2);

    // The stick moves too.
    input::GamepadState stick;
    stick.left_y = -30000;
    tick(stick);
    tick(Pad(0));
    assert(keyboard.View(input::ControllerFamily::Xbox, false, false).row == 2);

    // Menu sends Enter and closes; the game gets the controller once Menu is let go.
    typed.clear();
    assert(tick(Pad(input::kStart)));
    assert(!keyboard.Open());
    assert(typed.size() == 1 && typed[0].key == "Enter");
    assert(tick(Pad(input::kStart)));
    assert(!tick(Pad(0)));
    assert(!tick(Pad(input::kA)));
    assert(typed.size() == 1);

    // The chord again opens, and closes without Enter.
    tick(Pad(0));
    assert(tick(kChord));
    tick(Pad(0));
    assert(keyboard.Open());
    assert(tick(kChord));
    assert(!keyboard.Open());
    assert(tick(Pad(0)) == false);
    assert(typed.size() == 1);

    // The hint names the controller's buttons.
    tick(kChord);
    tick(Pad(0));
    const auto view = keyboard.View(input::ControllerFamily::PlayStation, false, false);
    assert(view.hint.find("✕") != std::string::npos && view.hint.find("L1 + L2 + R1 + R2") != std::string::npos);

    // Taps: the layout fits the view, and a tap on a key types it.
    const auto layout = LayoutGameKeyboard(view.rows, 1280, 720);
    assert(layout.left >= 0 && layout.left + layout.width <= 1280 && layout.top > 0 && layout.top + layout.height <= 720);
    assert(layout.height <= 720 * 0.63f);
    const auto& key = layout.keys[1]; // « 2 » on the row of digits
    typed.clear();
    assert(keyboard.Tap(key.x + key.width / 2, key.y + key.height / 2, 1280, 720, typed));
    assert(typed.size() == 1 && typed[0].key == "2");
    assert(!keyboard.Tap(640, 10, 1280, 720, typed));
    assert(typed.size() == 1);
    // A small phone screen in portrait still fits.
    const auto narrow = LayoutGameKeyboard(view.rows, 390, 844);
    assert(narrow.left >= 0 && narrow.left + narrow.width <= 390);

    assert((SplitCharacters("é1Ж") == std::vector<std::string> {"é", "1", "Ж"}));
    return 0;
}
