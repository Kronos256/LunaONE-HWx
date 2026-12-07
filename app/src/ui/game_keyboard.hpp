// SPDX-License-Identifier: GPL-3.0-only
// The on-screen keyboard during a game: L1 + L2 + R1 + R2 (LB + LT + RB + RT)
// shows it over the picture, in the layout of the interface language. The
// controller then types instead of playing: each key goes to the game as a
// key of a real keyboard, for a name or a message. Drawn once here, through
// the small canvas each player provides.
#pragma once

#include "input/controller_labels.hpp"
#include "input/luna_input_encoder.hpp"
#include "ui/virtual_keyboard.hpp"

#include <algorithm>
#include <chrono>
#include <cstddef>
#include <cstdint>
#include <memory>
#include <string>
#include <vector>

namespace lunanx::ui
{
// What the players draw: a copy, taken under the session's lock.
struct GameKeyboardView
{
    std::vector<std::vector<VirtualKey>> rows;
    std::size_t row = 0, column = 0;
    bool shifted = false;
    // What was typed since the keyboard opened, as the game received it.
    std::string text;
    // The buttons that type, delete, close…, named as the controller shows them.
    std::string hint;
};

// Where the keyboard sits in a view of width × height, for drawing and taps.
// A key is at most `max_unit` wide (76 points; more pixels on a dense screen).
struct GameKeyboardLayout
{
    struct Key
    {
        float x = 0, y = 0, width = 0, height = 0;
        std::size_t row = 0, column = 0;
    };
    float left = 0, top = 0, width = 0, height = 0, unit = 0;
    // The line showing what was typed, and the hint below the keys.
    float field_top = 0, field_height = 0, hint_y = 0;
    std::vector<Key> keys;
};

GameKeyboardLayout LayoutGameKeyboard(const std::vector<std::vector<VirtualKey>>& rows, float width, float height,
                                      float max_unit = 76);

// A key typed for the game, named as a browser's KeyboardEvent.key ("a", "É",
// " ", "Backspace", "Enter"), and whether Shift goes with it.
struct TypedKey
{
    std::string key;
    bool shift = false;
};

class GameKeyboard
{
  public:
    using Clock = std::chrono::steady_clock;

    explicit GameKeyboard(std::string language) : language_(std::move(language)) {}

    // A controller report, with A/B and X/Y as the player set them. Returns
    // true when the game must not get it: while the keyboard is open, and
    // until every button that opened or closed it is let go. The keys typed
    // are added to `typed`.
    bool Update(const input::GamepadState& pad, Clock::time_point now, std::vector<TypedKey>& typed);
    // A finger or a click at (x, y) in a view of width × height: types the
    // key there. False when it lands outside the keyboard.
    bool Tap(float x, float y, float width, float height, std::vector<TypedKey>& typed, float max_unit = 76);

    bool Open() const { return keys_ != nullptr; }
    void Close();
    // Opens or closes it without the chord: « ABC » on a touch screen.
    void Toggle();
    GameKeyboardView View(input::ControllerFamily family, bool swap_ab, bool swap_xy) const;
    // Changes with everything the keyboard shows, so that players redraw it.
    std::uint64_t Revision() const { return revision_; }

  private:
    void Show();
    void Press(std::vector<TypedKey>& typed);
    void Type(const std::string& key, bool shift, std::vector<TypedKey>& typed);

    std::string language_;
    std::unique_ptr<VirtualKeyboard> keys_;
    std::string text_;
    std::uint64_t revision_ = 0;
    std::uint32_t previous_ = 0;
    bool chord_held_ = false;
    // After opening or closing: wait until the controller is let go.
    bool latched_ = false;
    std::uint32_t repeat_bit_ = 0;
    Clock::time_point repeat_at_ {};
};

// The keys of a text, one by one, as typed on a keyboard.
std::vector<std::string> SplitCharacters(const std::string& text);

namespace keyboard_paint
{
// Colours are 0xAARRGGBB, as the players' canvases take them.
constexpr std::uint32_t kPanel = 0xeb120e1fu, kPanelEdge = 0x40ffffffu, kKey = 0xff2a2340u, kKeyEdge = 0x26ffffffu,
                        kFocus = 0xff7c4dffu, kShift = 0xff4a3a80u, kField = 0xff0b0916u, kText = 0xffffffffu,
                        kSecondary = 0xb3ffffffu;

// The end of `text` that fits in `width`, after an ellipsis.
template <class Canvas> std::string Tail(Canvas& canvas, const std::string& text, float size, float width)
{
    if (canvas.TextWidth(text, size) <= width) return text;
    auto characters = SplitCharacters(text);
    std::string shown;
    for (auto it = characters.rbegin(); it != characters.rend(); ++it)
    {
        if (canvas.TextWidth("…" + *it + shown, size) > width) break;
        shown = *it + shown;
    }
    return "…" + shown;
}

template <class Canvas> void Label(Canvas& canvas, const std::string& text, float x, float y, float size, float width,
                                   std::uint32_t color)
{
    if (text.empty()) return;
    const float needed = canvas.TextWidth(text, size);
    canvas.Text(text, x, y, needed > width && needed > 0 ? std::max(6.0f, size * width / needed) : size, color);
}
} // namespace keyboard_paint

// Draws the keyboard at the bottom of a view of width × height. Canvas has
// RoundRect(left, top, width, height, radius, fill, stroke, line),
// Text(text, centre x, centre y, size, colour) and TextWidth(text, size).
template <class Canvas>
void PaintGameKeyboard(Canvas& canvas, const GameKeyboardView& view, float width, float height, float max_unit = 76)
{
    using namespace keyboard_paint;
    const auto layout = LayoutGameKeyboard(view.rows, width, height, max_unit);
    if (layout.keys.empty()) return;
    const float u = layout.unit;
    canvas.RoundRect(layout.left, layout.top, layout.width, layout.height, u * 0.3f, kPanel, kPanelEdge,
                     std::max(1.0f, u * 0.02f));
    // What the game received, its end if it is long.
    const float field_left = layout.left + u * 0.3f, field_width = layout.width - u * 0.6f;
    canvas.RoundRect(field_left, layout.field_top, field_width, layout.field_height, u * 0.18f, kField, kKeyEdge,
                     std::max(1.0f, u * 0.02f));
    const float text_size = u * 0.36f;
    canvas.Text(Tail(canvas, view.text + "▏", text_size, field_width - u * 0.4f), field_left + field_width / 2,
                layout.field_top + layout.field_height / 2, text_size, kText);
    for (const auto& key : layout.keys)
    {
        const auto& item = view.rows[key.row][key.column];
        const bool focused = key.row == view.row && key.column == view.column;
        const bool active = item.kind == KeyKind::Shift && view.shifted;
        canvas.RoundRect(key.x, key.y, key.width, key.height, u * 0.14f, focused ? kFocus : active ? kShift : kKey,
                         focused ? kText : kKeyEdge, focused ? std::max(1.5f, u * 0.04f) : std::max(1.0f, u * 0.02f));
        Label(canvas, item.label, key.x + key.width / 2, key.y + key.height / 2, item.span > 1 ? u * 0.3f : u * 0.4f,
              key.width - u * 0.16f, kText);
    }
    Label(canvas, view.hint, layout.left + layout.width / 2, layout.hint_y, u * 0.24f, layout.width - u * 0.4f,
          kSecondary);
}
} // namespace lunanx::ui
