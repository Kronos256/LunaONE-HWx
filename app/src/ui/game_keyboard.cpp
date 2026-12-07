// SPDX-License-Identifier: GPL-3.0-only
#include "ui/game_keyboard.hpp"

#include "core/i18n.hpp"

#include <cmath>

namespace lunanx::ui
{
namespace
{
using namespace std::chrono_literals;

// A stick pushed past half way counts as the D-pad.
constexpr int kStickDirection = 16000;

std::uint32_t Directions(const input::GamepadState& pad)
{
    std::uint32_t bits = pad.buttons;
    if (pad.left_y > kStickDirection) bits |= input::kDpadUp;
    if (pad.left_y < -kStickDirection) bits |= input::kDpadDown;
    if (pad.left_x < -kStickDirection) bits |= input::kDpadLeft;
    if (pad.left_x > kStickDirection) bits |= input::kDpadRight;
    return bits;
}

bool Released(const input::GamepadState& pad)
{
    return Directions(pad) == 0 && pad.left_trigger < 32 && pad.right_trigger < 32;
}

bool Continuation(char byte) { return (static_cast<unsigned char>(byte) & 0xc0) == 0x80; }
} // namespace

std::vector<std::string> SplitCharacters(const std::string& text)
{
    std::vector<std::string> characters;
    for (const char byte : text)
    {
        if (Continuation(byte) && !characters.empty()) characters.back() += byte;
        else characters.emplace_back(1, byte);
    }
    return characters;
}

GameKeyboardLayout LayoutGameKeyboard(const std::vector<std::vector<VirtualKey>>& rows, float width, float height,
                                      float max_unit)
{
    GameKeyboardLayout layout;
    if (rows.empty() || width <= 0 || height <= 0) return layout;
    int widest = 0;
    for (const auto& row : rows)
    {
        int units = 0;
        for (const auto& key : row) units += key.span;
        widest = std::max(widest, units);
    }
    // In key units: a margin, the typed text, the rows of keys, the hint.
    const float key_height = 0.86f, gap = 0.12f, field = 0.8f, hint = 0.55f, margin = 0.3f;
    const float units_high = margin + field + gap * 2 + rows.size() * (key_height + gap) + hint + margin;
    const float units_wide = widest + 2 * margin;
    // At most 62 % of the height, so the game still shows above it.
    const float unit = std::min({width * 0.96f / units_wide, height * 0.62f / units_high, max_unit});
    layout.unit = unit;
    layout.width = units_wide * unit;
    layout.height = units_high * unit;
    layout.left = (width - layout.width) / 2;
    layout.top = height - layout.height - std::min(unit * 0.4f, height * 0.02f);
    layout.field_top = layout.top + margin * unit;
    layout.field_height = field * unit;
    float y = layout.field_top + (field + gap * 2) * unit;
    for (std::size_t r = 0; r < rows.size(); ++r)
    {
        int units = 0;
        for (const auto& key : rows[r]) units += key.span;
        float x = layout.left + (layout.width - units * unit) / 2;
        for (std::size_t c = 0; c < rows[r].size(); ++c)
        {
            const float span = static_cast<float>(rows[r][c].span);
            layout.keys.push_back({x + gap * unit / 2, y, span * unit - gap * unit, key_height * unit, r, c});
            x += span * unit;
        }
        y += (key_height + gap) * unit;
    }
    layout.hint_y = y + hint * unit / 2;
    return layout;
}

void GameKeyboard::Show()
{
    keys_ = std::make_unique<VirtualKeyboard>(language_);
    text_.clear();
    ++revision_;
}

void GameKeyboard::Close()
{
    if (!keys_) return;
    keys_.reset();
    text_.clear();
    latched_ = true;
    ++revision_;
}

void GameKeyboard::Toggle()
{
    if (keys_) Close();
    else Show();
    // Whatever the controller holds then waits to be let go.
    latched_ = true;
}

void GameKeyboard::Type(const std::string& key, bool shift, std::vector<TypedKey>& typed)
{
    typed.push_back({key, shift});
    if (key == "Backspace") VirtualKeyboard::Backspace(text_);
    else if (key != "Enter") text_ += key;
    ++revision_;
}

// The focused key: a character, space and delete go to the game; shift and
// the alphabet change the keyboard; OK sends Enter and closes it.
void GameKeyboard::Press(std::vector<TypedKey>& typed)
{
    const auto& key = keys_->Rows()[keys_->Row()][keys_->Column()];
    switch (key.kind)
    {
    case KeyKind::Character:
    {
        std::string ignored;
        const auto label = key.label;
        const bool shift = keys_->Shifted();
        keys_->Press(ignored);
        Type(label, shift, typed);
        return;
    }
    case KeyKind::Space: Type(" ", false, typed); return;
    case KeyKind::Backspace: Type("Backspace", false, typed); return;
    case KeyKind::Submit:
        Type("Enter", false, typed);
        Close();
        return;
    case KeyKind::Shift:
    case KeyKind::Layout:
    {
        std::string ignored;
        keys_->Press(ignored);
        ++revision_;
        return;
    }
    }
}

bool GameKeyboard::Update(const input::GamepadState& pad, Clock::time_point now, std::vector<TypedKey>& typed)
{
    const bool chord = VirtualKeyboardChord(pad);
    if (chord && !chord_held_)
    {
        chord_held_ = true;
        if (keys_) Close();
        else Show();
        latched_ = true;
    }
    else if (!chord && chord_held_ && !(pad.buttons & (input::kLeftShoulder | input::kRightShoulder)) &&
             pad.left_trigger < 128 && pad.right_trigger < 128)
    {
        chord_held_ = false;
    }
    if (latched_)
    {
        if (!Released(pad))
        {
            previous_ = Directions(pad);
            return true;
        }
        latched_ = false;
    }
    if (!keys_) return false;

    const std::uint32_t buttons = Directions(pad);
    const std::uint32_t pressed = buttons & ~previous_;
    previous_ = buttons;
    const std::pair<std::uint32_t, std::pair<int, int>> moves[] = {{input::kDpadUp, {0, -1}},
                                                                    {input::kDpadDown, {0, 1}},
                                                                    {input::kDpadLeft, {-1, 0}},
                                                                    {input::kDpadRight, {1, 0}}};
    for (const auto& [bit, step] : moves)
    {
        if (pressed & bit)
        {
            repeat_bit_ = bit;
            repeat_at_ = now + 420ms;
        }
        else if (!((buttons & bit) && repeat_bit_ == bit && now >= repeat_at_))
        {
            continue;
        }
        else
        {
            repeat_at_ = now + 110ms;
        }
        keys_->Move(step.first, step.second);
        ++revision_;
    }
    if (pressed & input::kA) Press(typed);
    else if (pressed & input::kB) Type("Backspace", false, typed);
    else if (pressed & input::kX) Type(" ", false, typed);
    else if (pressed & input::kY)
    {
        keys_->ToggleShift();
        ++revision_;
    }
    else if (pressed & input::kStart)
    {
        Type("Enter", false, typed);
        Close();
    }
    return true;
}

bool GameKeyboard::Tap(float x, float y, float width, float height, std::vector<TypedKey>& typed, float max_unit)
{
    if (!keys_) return false;
    const auto layout = LayoutGameKeyboard(keys_->Rows(), width, height, max_unit);
    if (x < layout.left || x > layout.left + layout.width || y < layout.top || y > layout.top + layout.height)
        return false;
    for (const auto& key : layout.keys)
        if (x >= key.x && x <= key.x + key.width && y >= key.y && y <= key.y + key.height)
        {
            keys_->Focus(key.row, key.column);
            Press(typed);
            break;
        }
    return true;
}

GameKeyboardView GameKeyboard::View(input::ControllerFamily family, bool swap_ab, bool swap_xy) const
{
    GameKeyboardView view;
    if (!keys_) return view;
    view.rows = keys_->Rows();
    view.row = keys_->Row();
    view.column = keys_->Column();
    view.shifted = keys_->Shifted();
    view.text = text_;
    using input::PadButton;
    const auto name = [family](PadButton button) { return input::PadButtonName(family, button); };
    view.hint = name(swap_ab ? PadButton::B : PadButton::A) + "  " + Tr("Saisir") + "    " +
                name(swap_ab ? PadButton::A : PadButton::B) + "  " + Tr("Effacer") + "    " +
                name(swap_xy ? PadButton::Y : PadButton::X) + "  " + Tr("Espace") + "    " +
                name(swap_xy ? PadButton::X : PadButton::Y) + "  " + Tr("Maj") + "    " +
                name(PadButton::Menu) + "  " + Tr("Valider") + "    " + input::KeyboardChordName(family) + "  " +
                Tr("Fermer");
    return view;
}
} // namespace lunanx::ui
