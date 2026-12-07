// SPDX-License-Identifier: GPL-3.0-only
#include "input/touch_gamepad.hpp"

#include "core/i18n.hpp"

#include <algorithm>
#include <charconv>
#include <climits>
#include <cmath>
#include <limits>
#include <string_view>

namespace lunanx::input
{
namespace
{
std::int16_t Axis(float value)
{
    return static_cast<std::int16_t>(std::lround(std::clamp(value, -1.0f, 1.0f) * 32767));
}

long Magnitude(std::int16_t x, std::int16_t y)
{
    return static_cast<long>(x) * x + static_cast<long>(y) * y;
}

// How a stick answers the thumb. The left one moves the player: its centre is
// where the thumb lands, it reaches full speed in 60 % of its radius, and the
// smallest intended push already passes the dead zone games give the left
// stick (about a fifth of its travel), so that walking starts at once. The
// right one aims, as it did: fixed centre, full radius, no floor.
struct StickResponse
{
    bool floating;
    float travel, dead_zone, floor;
};

StickResponse ResponseOf(int side)
{
    return side == 1 ? StickResponse {true, 0.6f, 0.05f, 0.22f} : StickResponse {false, 1.0f, 0.0f, 0.0f};
}

// Each direction spans 60 degrees either side of its axis, so diagonals take
// the 30 degrees between two of them and a thumb resting near an arm stays on it.
std::uint16_t DpadDirections(const TouchShape& shape, float x, float y)
{
    const float dx = x - shape.x, dy = y - shape.y;
    const float length = std::hypot(dx, dy);
    if (length < shape.w * 0.2f)
        return 0;
    std::uint16_t held = 0;
    if (dx / length > 0.5f) held |= kDpadRight;
    if (dx / length < -0.5f) held |= kDpadLeft;
    if (dy / length > 0.5f) held |= kDpadDown;
    if (dy / length < -0.5f) held |= kDpadUp;
    return held;
}

// The parts of the controller the editor moves one by one, by their name in
// the saved layout. A, B, X and Y are parts of their own, and so are the
// show/hide and « ABC » buttons.
constexpr std::array<std::string_view, 16> kGroups {"lt", "lb",     "rt", "rb", "dpad", "lstick", "l3",     "y",
                                                    "x",  "b",      "a",  "rstick", "r3", "menu", "toggle", "abc"};
enum Group
{
    kGroupLT,
    kGroupLB,
    kGroupRT,
    kGroupRB,
    kGroupDpad,
    kGroupLeftStick,
    kGroupL3,
    kGroupY,
    kGroupX,
    kGroupB,
    kGroupA,
    kGroupRightStick,
    kGroupR3,
    kGroupMenu,
    kGroupToggle,
    kGroupKeyboard
};
// Show/hide and « ABC » move and resize, but are never hidden: show/hide
// leads to the editor, and the settings hide « ABC ».
bool Hideable(int group)
{
    return group >= 0 && group != kGroupToggle && group != kGroupKeyboard;
}
// In the editor, a button at 0 % still shows enough to be found and moved.
constexpr int kEditorButtonOpacity = 30;
// Layouts saved before V1.3 moved and hid A, B, X and Y together, as "abxy".
constexpr std::string_view kLegacyFace = "abxy";
// A part is a fifth to twice its usual size.
constexpr int kMinScale = 20, kMaxScale = 200;

// How far a shape reaches from its centre, across and down.
void Reach(const TouchShape& s, float& x, float& y)
{
    if (s.kind == TouchShape::Kind::Pill)
    {
        x = s.w / 2;
        y = s.h / 2;
    }
    else
    {
        x = y = s.w;
    }
}

// UTF-8 characters in a label, for the width of its button.
float Characters(const std::string& text)
{
    return static_cast<float>(std::ranges::count_if(text, [](char c) {
        return (static_cast<unsigned char>(c) & 0xC0) != 0x80;
    }));
}

int Number(std::string_view text, int low, int high, bool& ok)
{
    int value = 0;
    const auto [end, error] = std::from_chars(text.data(), text.data() + text.size(), value);
    ok = ok && error == std::errc() && end == text.data() + text.size() && value >= low && value <= high;
    return value;
}
} // namespace

GamepadState MergeGamepads(const GamepadState& a, const GamepadState& b)
{
    GamepadState merged = a;
    merged.buttons = a.buttons | b.buttons;
    merged.left_trigger = std::max(a.left_trigger, b.left_trigger);
    merged.right_trigger = std::max(a.right_trigger, b.right_trigger);
    if (Magnitude(b.left_x, b.left_y) > Magnitude(a.left_x, a.left_y))
    {
        merged.left_x = b.left_x;
        merged.left_y = b.left_y;
    }
    if (Magnitude(b.right_x, b.right_y) > Magnitude(a.right_x, a.right_y))
    {
        merged.right_x = b.right_x;
        merged.right_y = b.right_y;
    }
    return merged;
}

void TouchGamepad::Layout(float width, float height, float safe_left, float safe_top, float safe_right,
                          float safe_bottom, float max_unit)
{
    // The same size again keeps the fingers; a new one (the screen turned)
    // lets go of them.
    if (laid_out_ && width == width_ && height == height_ && safe_left == safe_left_ && safe_top == safe_top_ &&
        safe_right == safe_right_ && safe_bottom == safe_bottom_ && max_unit == max_unit_)
        return;
    width_ = width;
    height_ = height;
    safe_left_ = safe_left;
    safe_top_ = safe_top;
    safe_right_ = safe_right;
    safe_bottom_ = safe_bottom;
    max_unit_ = max_unit;
    laid_out_ = true;
    Cancel();
    Arrange();
}

void TouchGamepad::SetSize(int percent)
{
    int nearest = 100, distance = INT_MAX;
    for (const int size : kTouchSizes)
        if (std::abs(size - percent) < distance)
        {
            nearest = size;
            distance = std::abs(size - percent);
        }
    if (nearest == size_)
        return;
    size_ = nearest;
    fingers_.clear();
    if (laid_out_)
        Arrange();
}

void TouchGamepad::SetOpacity(int percent)
{
    int nearest = 60, distance = INT_MAX;
    for (const int opacity : kTouchOpacities)
        if (std::abs(opacity - percent) < distance)
        {
            nearest = opacity;
            distance = std::abs(opacity - percent);
        }
    if (nearest == opacity_)
        return;
    opacity_ = nearest;
    if (laid_out_ && editing_)
        Arrange();
}

bool TouchGamepad::Customized() const
{
    return !custom_.empty() || std::ranges::any_of(hidden_, [](bool hidden) { return hidden; });
}

void TouchGamepad::LoadLayout(const std::string& text)
{
    static_assert(sizeof(hidden_) / sizeof(hidden_[0]) == kGroups.size());
    custom_.clear();
    hidden_.fill(false);
    std::string_view rest = text;
    while (!rest.empty())
    {
        const auto end = rest.find(';');
        const auto entry = rest.substr(0, end);
        rest = end == std::string_view::npos ? std::string_view() : rest.substr(end + 1);
        // "hide=dpad,rstick": the parts hidden in game.
        if (entry.starts_with("hide="))
        {
            auto names = entry.substr(5);
            while (!names.empty())
            {
                const auto comma = names.find(',');
                const auto name = names.substr(0, comma);
                const auto found = std::ranges::find(kGroups, name);
                if (found != kGroups.end() && Hideable(static_cast<int>(found - kGroups.begin())))
                    hidden_[static_cast<std::size_t>(found - kGroups.begin())] = true;
                if (name == kLegacyFace)
                    for (const int face : {kGroupY, kGroupX, kGroupB, kGroupA})
                        hidden_[static_cast<std::size_t>(face)] = true;
                names = comma == std::string_view::npos ? std::string_view() : names.substr(comma + 1);
            }
            continue;
        }
        // "w-dpad=2100,4500,120": orientation, part, then x, y and size.
        const auto equals = entry.find('=');
        if (equals == std::string_view::npos || equals < 3 || (entry[0] != 'w' && entry[0] != 't') || entry[1] != '-')
            continue;
        // "abxy" stays as it is until Arrange shares it out between the
        // four buttons.
        const auto part = entry.substr(2, equals - 2);
        if (std::ranges::find(kGroups, part) == kGroups.end() && part != kLegacyFace)
            continue;
        const auto values = entry.substr(equals + 1);
        const auto first = values.find(',');
        const auto second = first == std::string_view::npos ? first : values.find(',', first + 1);
        if (second == std::string_view::npos)
            continue;
        bool ok = true;
        Placement placement;
        placement.x = Number(values.substr(0, first), 0, 10000, ok);
        placement.y = Number(values.substr(first + 1, second - first - 1), 0, 10000, ok);
        placement.scale = Number(values.substr(second + 1), kMinScale, kMaxScale, ok);
        if (ok)
            custom_[std::string(entry.substr(0, equals))] = placement;
    }
    fingers_.clear();
    if (laid_out_)
        Arrange();
}

std::string TouchGamepad::SaveLayout() const
{
    std::string text;
    for (const auto& [key, placement] : custom_)
    {
        if (!text.empty())
            text += ';';
        text += key + '=' + std::to_string(placement.x) + ',' + std::to_string(placement.y) + ',' +
                std::to_string(placement.scale);
    }
    std::string hidden;
    for (std::size_t group = 0; group < kGroups.size(); ++group)
        if (hidden_[group])
            hidden += (hidden.empty() ? "" : ",") + std::string(kGroups[group]);
    if (!hidden.empty())
        text += (text.empty() ? "hide=" : ";hide=") + hidden;
    return text;
}

bool TouchGamepad::Wide() const
{
    return width_ - safe_left_ - safe_right_ >= height_ - safe_top_ - safe_bottom_;
}

std::string TouchGamepad::Key(int group) const
{
    return std::string(Wide() ? "w-" : "t-") + std::string(kGroups.at(static_cast<std::size_t>(group)));
}

void TouchGamepad::Arrange()
{
    const float left = safe_left_, right = width_ - safe_right_, top = safe_top_, bottom = height_ - safe_bottom_;
    // The controls fill a band 100 units high at the bottom of the screen: the
    // whole height of a phone held sideways, the lower part of a tablet. The
    // size setting shrinks them towards the corners, or lets them grow on a
    // screen that has room.
    const float fit = std::min((bottom - top) / 100, (right - left) / 150);
    const float base = std::max(0.5f, std::min(fit, max_unit_));
    const float scale = static_cast<float>(size_) / 100;
    const float unit = std::max(0.5f, scale <= 1 ? base * scale : std::min(max_unit_ * scale, std::max(fit, base)));
    const float band = bottom - 100 * unit, centre = (left + right) / 2;
    std::vector<Item> items;
    const auto add = [&](Control control, TouchShape::Kind kind, float x, float y, float w, float h,
                         std::string label, std::uint16_t button, int side, int group) {
        Item item;
        item.control = control;
        item.shape.kind = kind;
        item.shape.x = x;
        item.shape.y = y;
        item.shape.w = w * unit;
        item.shape.h = h * unit;
        item.shape.label = std::move(label);
        item.button = button;
        item.side = side;
        item.group = group;
        item.shape.masked = group >= 0 && hidden_[static_cast<std::size_t>(group)];
        items.push_back(std::move(item));
    };
    // Positions in units: x from the left or right edge of the safe area, y
    // from the top of the band. They follow the usual touch layout of cloud
    // gaming: D-pad above the left stick, A B X Y above the right one.
    const auto lx = [&](float x) { return left + x * unit; };
    const auto rx = [&](float x) { return right - x * unit; };
    const auto y = [&](float value) { return band + value * unit; };
    using Kind = TouchShape::Kind;
    add(Control::Trigger, Kind::Pill, lx(28), y(8), 20, 9.5f, "LT", 0, 1, kGroupLT);
    add(Control::Button, Kind::Pill, lx(51), y(10), 20, 9.5f, "LB", kLeftShoulder, 0, kGroupLB);
    add(Control::Trigger, Kind::Pill, rx(28), y(8), 20, 9.5f, "RT", 0, 2, kGroupRT);
    add(Control::Button, Kind::Pill, rx(51), y(10), 20, 9.5f, "RB", kRightShoulder, 0, kGroupRB);
    add(Control::DPad, Kind::DPad, lx(41), y(37), 19, 12.5f, "", 0, 0, kGroupDpad);
    add(Control::Stick, Kind::Stick, lx(51), y(76), 17, 7.5f, "", 0, 1, kGroupLeftStick);
    add(Control::Button, Kind::Circle, lx(25), y(84), 7, 0, "LS", kLeftThumb, 0, kGroupL3);
    add(Control::Face, Kind::Circle, rx(35), y(23), 6.8f, 0, "Y", kY, 0, kGroupY);
    add(Control::Face, Kind::Circle, rx(49), y(37), 6.8f, 0, "X", kX, 0, kGroupX);
    add(Control::Face, Kind::Circle, rx(21), y(37), 6.8f, 0, "B", kB, 0, kGroupB);
    add(Control::Face, Kind::Circle, rx(35), y(51), 6.8f, 0, "A", kA, 0, kGroupA);
    add(Control::Stick, Kind::Stick, rx(36), y(76), 17, 7.5f, "", 0, 2, kGroupRightStick);
    add(Control::Button, Kind::Circle, rx(10), y(85), 7, 0, "RS", kRightThumb, 0, kGroupR3);
    // View and Menu sit between the sticks when there is room (a phone on its
    // side, a tablet), otherwise between the D-pad and A B X Y (a phone held
    // upright), where nothing else is.
    const bool narrow = (right - left) / unit < 166;
    const float menu_y = narrow ? y(24) : y(84);
    add(Control::Button, Kind::Circle, centre - 7.5f * unit, menu_y, 5.5f, 0, "<", kBack, 0, kGroupMenu);
    add(Control::Button, Kind::Circle, centre + 7.5f * unit, menu_y, 5.5f, 0, ">", kStart, 0, kGroupMenu);
    // Show/hide: small, at the top of the screen, clear of the game's
    // corners, and as large whatever the size setting so that it stays easy
    // to find. Beside it, « ABC » opens the on-screen keyboard. Show/hide
    // comes last, so that it is drawn over the rest.
    if (keyboard_button_)
        add(Control::Keyboard, Kind::Pill, centre + 16 * base, top + 5 * base, 11 * base / unit, 5.2f * base / unit,
            "ABC", 0, 0, kGroupKeyboard);
    add(Control::Toggle, Kind::Toggle, centre, top + 5 * base, 3.6f * base / unit, 0, "", 0, 0, kGroupToggle);

    // Moves the items of one part to a placement, kept whole on screen.
    const auto place = [&](std::vector<Item>& list, const auto& member, const Placement& placement) {
        float anchor_x = 0, anchor_y = 0, extent_x = 0, extent_y = 0;
        int count = 0;
        for (const auto& item : list)
            if (member(item))
            {
                anchor_x += item.shape.x;
                anchor_y += item.shape.y;
                ++count;
            }
        if (count == 0)
            return;
        anchor_x /= static_cast<float>(count);
        anchor_y /= static_cast<float>(count);
        for (const auto& item : list)
            if (member(item))
            {
                float reach_x = 0, reach_y = 0;
                Reach(item.shape, reach_x, reach_y);
                extent_x = std::max(extent_x, std::abs(item.shape.x - anchor_x) + reach_x);
                extent_y = std::max(extent_y, std::abs(item.shape.y - anchor_y) + reach_y);
            }
        const float s = static_cast<float>(placement.scale) / 100;
        float x = left + (right - left) * static_cast<float>(placement.x) / 10000;
        float y_at = top + (bottom - top) * static_cast<float>(placement.y) / 10000;
        x = right - left > 2 * extent_x * s ? std::clamp(x, left + extent_x * s, right - extent_x * s) : centre;
        y_at = bottom - top > 2 * extent_y * s ? std::clamp(y_at, top + extent_y * s, bottom - extent_y * s)
                                               : (top + bottom) / 2;
        for (auto& item : list)
            if (member(item))
            {
                item.shape.x = x + (item.shape.x - anchor_x) * s;
                item.shape.y = y_at + (item.shape.y - anchor_y) * s;
                item.shape.w *= s;
                item.shape.h *= s;
            }
    };
    // A layout saved when A, B, X and Y moved together: each button takes
    // the place and size it had in that block, as a part of its own.
    if (const auto legacy = custom_.find((Wide() ? "w-" : "t-") + std::string(kLegacyFace)); legacy != custom_.end())
    {
        auto moved = items;
        place(moved, [](const Item& item) { return item.control == Control::Face; }, legacy->second);
        for (const auto& item : moved)
            if (item.control == Control::Face && !custom_.contains(Key(item.group)))
                custom_[Key(item.group)] = PlacementAt(item.shape.x, item.shape.y, legacy->second.scale);
        custom_.erase(legacy);
    }
    // The parts moved or resized in the editor.
    for (int group = 0; group < static_cast<int>(kGroups.size()); ++group)
    {
        const auto found = custom_.find(Key(group));
        if (found != custom_.end())
            place(items, [group](const Item& item) { return item.group == group; }, found->second);
    }

    const auto tool = [&](Control control, Kind kind, float x, float y_at, float w, float h, std::string label,
                          int which, TouchShape::Role role) {
        Item item;
        item.control = control;
        item.shape.kind = kind;
        item.shape.x = x;
        item.shape.y = y_at;
        item.shape.w = w;
        item.shape.h = h;
        item.shape.label = std::move(label);
        item.shape.role = role;
        item.button = static_cast<std::uint16_t>(which);
        items.push_back(std::move(item));
    };
    if (editing_)
    {
        // The editor: two lines of help, − size +, − opacity +, then Reset and
        // Done, at the usual size whatever the size setting. At the top of the
        // screen when the controls leave room above them (a tablet, a phone
        // held upright), otherwise between the two halves, under the shoulder
        // buttons.
        // With a part selected, the last row hides or shows it; otherwise it
        // resets everything. Show/hide and « ABC » selected, the opacity row
        // is theirs.
        const bool part = selected_ >= 0;
        const auto reset = part ? Tr(hidden_[static_cast<std::size_t>(selected_)] ? "Afficher" : "Masquer")
                                : Tr("Réinitialiser");
        const auto done = Tr("Terminé");
        const int percent = selected_ < 0 ? size_ : PlacementOf(selected_).scale;
        const int shown_opacity = selected_ == kGroupToggle     ? toggle_opacity_
                                  : selected_ == kGroupKeyboard ? keyboard_opacity_
                                                                : opacity_;
        const auto width_of = [](const std::string& label) { return std::clamp(Characters(label) * 2.4f + 9, 22.0f, 48.0f); };
        const float reset_width = width_of(reset), done_width = width_of(done);
        // As wide whichever label the last row shows, so that the panel keeps
        // its size when a part is selected.
        const float first_width = std::max({width_of(Tr("Réinitialiser")), width_of(Tr("Masquer")), width_of(Tr("Afficher"))});
        const float widest = std::max(12 + 30 + 12 + 2 * 4.0f, first_width + done_width + 3);
        // Above, it starts under show/hide and « ABC ».
        const bool above = band - top >= 61 * base;
        const float room = above ? right - left : right - left - 2 * 62 * unit;
        const float t = std::clamp(room / (widest + 4), 0.5f, base);
        const float top_of = above ? top + 11 * base : band + 17 * unit;
        const auto line = [&](float at, const char* french) {
            tool(Control::None, Kind::Text, centre, top_of + at * t, std::max(room, 60 * t) - 2 * t, 3.4f * t, Tr(french), 0,
                 TouchShape::Role::Tool);
        };
        line(2.5f, selected_ < 0 ? "Touche une commande pour la déplacer" : "Glisse-la pour la déplacer");
        line(7.5f, selected_ < 0 ? "− et + : taille de toute la manette" : "− et + ou deux doigts : sa taille");
        const auto pill = [&](int which, const std::string& label, float x, float y_at, float width, TouchShape::Role role) {
            tool(Control::Tool, Kind::Pill, x, top_of + y_at * t, width * t, 10 * t, label, which, role);
        };
        const auto stepper = [&](int fewer, int more, const std::string& value, float y_at) {
            pill(fewer, "−", centre - 25 * t, y_at, 12, TouchShape::Role::Tool);
            tool(Control::None, Kind::Text, centre, top_of + y_at * t, 30 * t, 4.4f * t, value, 0, TouchShape::Role::Tool);
            pill(more, "+", centre + 25 * t, y_at, 12, TouchShape::Role::Tool);
        };
        stepper(kSmaller, kLarger, Tr("Taille") + " " + std::to_string(percent) + " %", 16.5f);
        stepper(kFainter, kStronger, Tr("Opacité") + " " + std::to_string(shown_opacity) + " %", 28.5f);
        const float pair = reset_width + done_width + 3;
        if (!part || Hideable(selected_))
            pill(part ? kHide : kReset, reset, centre - pair * t / 2 + reset_width * t / 2, 41, reset_width,
                 TouchShape::Role::Tool);
        pill(kDone, done, centre + pair * t / 2 - done_width * t / 2, 41, done_width, TouchShape::Role::Primary);
    }
    items_ = std::move(items);
    unit_ = unit;
}

std::size_t TouchGamepad::Find(float x, float y) const
{
    std::size_t best = items_.size();
    float best_score = std::numeric_limits<float>::max();
    for (std::size_t i = 0; i < items_.size(); ++i)
    {
        const auto& item = items_[i];
        if (item.control == Control::None || (!editing_ && !visible_ && item.control != Control::Toggle) ||
            (!editing_ && item.shape.masked))
            continue;
        const auto& s = item.shape;
        const float dx = x - s.x, dy = y - s.y;
        // How far the point is, as a share of the control's reach: below 1 on
        // the control, up to the margin a thumb may miss by.
        float score = 0, reach = 0;
        switch (s.kind)
        {
        case TouchShape::Kind::Pill:
            score = std::max(std::abs(dx) / (s.w / 2 + s.h * 0.3f), std::abs(dy) / (s.h / 2 + s.h * 0.3f));
            reach = 1;
            break;
        case TouchShape::Kind::DPad:
            score = std::hypot(dx, dy) / s.w;
            reach = 1.25f;
            break;
        case TouchShape::Kind::Stick:
            score = std::hypot(dx, dy) / s.w;
            reach = 1.35f;
            break;
        case TouchShape::Kind::Circle:
            score = std::hypot(dx, dy) / s.w;
            reach = item.control == Control::Face ? 1.55f : 1.4f;
            break;
        case TouchShape::Kind::Toggle:
            // Small to look at, but as easy to hit as the other buttons.
            score = std::hypot(dx, dy) / s.w;
            reach = 2.1f;
            break;
        case TouchShape::Kind::Text:
            continue;
        }
        // The editor's own buttons come first.
        if (item.control == Control::Tool && score <= reach)
            return i;
        if (score <= reach && score < best_score)
        {
            best = i;
            best_score = score;
        }
    }
    return best;
}

void TouchGamepad::StickVector(const Item& item, const Finger& finger, float& dx, float& dy) const
{
    const auto response = ResponseOf(item.side);
    const float origin_x = response.floating ? finger.origin_x : item.shape.x;
    const float origin_y = response.floating ? finger.origin_y : item.shape.y;
    const float reach = item.shape.w * response.travel;
    dx = (finger.x - origin_x) / reach;
    dy = (finger.y - origin_y) / reach;
    const float length = std::hypot(dx, dy);
    if (length > 1)
    {
        dx /= length;
        dy /= length;
    }
}

void TouchGamepad::StickOutput(const Item& item, float& dx, float& dy)
{
    const auto response = ResponseOf(item.side);
    const float length = std::hypot(dx, dy);
    if (length <= response.dead_zone || length == 0)
    {
        dx = dy = 0;
        return;
    }
    const float scaled = response.floor + (1 - response.floor) * (length - response.dead_zone) / (1 - response.dead_zone);
    dx *= scaled / length;
    dy *= scaled / length;
}

std::size_t TouchGamepad::NearestFace(float x, float y, std::size_t fallback) const
{
    std::size_t best = fallback;
    float best_score = 1.6f;
    for (std::size_t i = 0; i < items_.size(); ++i)
    {
        // A finger slides on to the buttons shown in game only.
        if (items_[i].control != Control::Face || items_[i].shape.masked)
            continue;
        const auto& s = items_[i].shape;
        const float score = std::hypot(x - s.x, y - s.y) / s.w;
        if (score < best_score)
        {
            best = i;
            best_score = score;
        }
    }
    return best;
}

bool TouchGamepad::Hits(float x, float y) const
{
    return editing_ || Find(x, y) < items_.size();
}

void TouchGamepad::Anchor(int group, float& x, float& y) const
{
    x = y = 0;
    int count = 0;
    for (const auto& item : items_)
        if (item.group == group)
        {
            x += item.shape.x;
            y += item.shape.y;
            ++count;
        }
    if (count)
    {
        x /= static_cast<float>(count);
        y /= static_cast<float>(count);
    }
}

TouchGamepad::Placement TouchGamepad::PlacementOf(int group) const
{
    const auto found = custom_.find(Key(group));
    if (found != custom_.end())
        return found->second;
    // Where it is now, at its usual size.
    float x = 0, y = 0;
    Anchor(group, x, y);
    return PlacementAt(x, y, 100);
}

TouchGamepad::Placement TouchGamepad::PlacementAt(float x, float y, int scale) const
{
    const float left = safe_left_, right = width_ - safe_right_, top = safe_top_, bottom = height_ - safe_bottom_;
    Placement placement;
    placement.x = static_cast<int>(std::lround(std::clamp((x - left) / std::max(1.0f, right - left), 0.0f, 1.0f) * 10000));
    placement.y = static_cast<int>(std::lround(std::clamp((y - top) / std::max(1.0f, bottom - top), 0.0f, 1.0f) * 10000));
    placement.scale = std::clamp(scale, kMinScale, kMaxScale);
    return placement;
}

void TouchGamepad::Place(int group, float x, float y, int scale)
{
    custom_[Key(group)] = PlacementAt(x, y, scale);
    Arrange();
}

void TouchGamepad::StartEditing()
{
    if (editing_)
        return;
    editing_ = true;
    selected_ = -1;
    Cancel();
    if (laid_out_)
        Arrange();
}

void TouchGamepad::Act(int which)
{
    switch (which)
    {
    case kSmaller:
    case kLarger:
    {
        const bool larger = which == kLarger;
        if (selected_ >= 0)
        {
            // The selected part, by tens of percent.
            auto placement = PlacementOf(selected_);
            const int scale = larger ? (placement.scale / 10 + 1) * 10 : ((placement.scale + 9) / 10 - 1) * 10;
            placement.scale = std::clamp(scale, kMinScale, kMaxScale);
            custom_[Key(selected_)] = placement;
        }
        else
        {
            // The whole controller, through the sizes the settings offer.
            const auto at = std::ranges::find(kTouchSizes, size_) - kTouchSizes.begin();
            const auto next = std::clamp<std::ptrdiff_t>(at + (larger ? 1 : -1), 0,
                                                         static_cast<std::ptrdiff_t>(kTouchSizes.size()) - 1);
            size_ = kTouchSizes[static_cast<std::size_t>(next)];
        }
        break;
    }
    case kFainter:
    case kStronger:
    {
        if (selected_ == kGroupToggle || selected_ == kGroupKeyboard)
        {
            // Show/hide or « ABC », down to 0 %.
            int& value = selected_ == kGroupToggle ? toggle_opacity_ : keyboard_opacity_;
            const auto at = std::ranges::find(kTouchButtonOpacities, value) - kTouchButtonOpacities.begin();
            const auto next = std::clamp<std::ptrdiff_t>(at + (which == kStronger ? 1 : -1), 0,
                                                         static_cast<std::ptrdiff_t>(kTouchButtonOpacities.size()) - 1);
            value = kTouchButtonOpacities[static_cast<std::size_t>(next)];
            break;
        }
        // The whole controller, through the opacities the settings offer.
        const auto at = std::ranges::find(kTouchOpacities, opacity_) - kTouchOpacities.begin();
        const auto next = std::clamp<std::ptrdiff_t>(at + (which == kStronger ? 1 : -1), 0,
                                                     static_cast<std::ptrdiff_t>(kTouchOpacities.size()) - 1);
        opacity_ = kTouchOpacities[static_cast<std::size_t>(next)];
        break;
    }
    case kHide:
        if (Hideable(selected_))
            hidden_[static_cast<std::size_t>(selected_)] = !hidden_[static_cast<std::size_t>(selected_)];
        break;
    case kReset:
        // This orientation back to the usual places, size and opacity, and
        // every part shown.
        hidden_.fill(false);
        for (auto it = custom_.begin(); it != custom_.end();)
            it = it->first.starts_with(Wide() ? "w-" : "t-") ? custom_.erase(it) : std::next(it);
        size_ = 100;
        opacity_ = 60;
        toggle_opacity_ = keyboard_opacity_ = 60;
        selected_ = -1;
        break;
    case kDone:
        editing_ = false;
        selected_ = -1;
        visible_ = true;
        Cancel();
        break;
    default:
        break;
    }
    Arrange();
}

bool TouchGamepad::Begin(std::uint64_t finger, float x, float y, double now)
{
    if (editing_)
    {
        const auto index = Find(x, y);
        if (index < items_.size() && items_[index].control == Control::Tool)
        {
            tool_fingers_[finger] = {items_[index].button, x, y};
            return true;
        }
        if (drag_.active)
        {
            // A second finger resizes the part the first one holds.
            if (!pinch_.active)
            {
                pinch_.finger = finger;
                pinch_.active = true;
                pinch_.x = x;
                pinch_.y = y;
                pinch_.distance = std::max(1.0f, std::hypot(x - drag_.x, y - drag_.y));
                pinch_.scale = PlacementOf(selected_).scale;
            }
            return true;
        }
        if (index < items_.size() && items_[index].group >= 0)
        {
            selected_ = items_[index].group;
            drag_.finger = finger;
            drag_.active = true;
            drag_.start_x = drag_.x = x;
            drag_.start_y = drag_.y = y;
            Anchor(selected_, drag_.anchor_x, drag_.anchor_y);
        }
        else
        {
            selected_ = -1;
        }
        Arrange();
        return true;
    }
    const auto item = Find(x, y);
    if (item >= items_.size())
        return false;
    Finger tracked;
    tracked.item = item;
    tracked.origin_x = x;
    tracked.origin_y = y;
    tracked.since = now;
    if (items_[item].control == Control::Face)
    {
        tracked.face = item;
        tracked.on_face = true;
    }
    Track(tracked, x, y);
    fingers_[finger] = tracked;
    return true;
}

void TouchGamepad::Track(Finger& finger, float x, float y)
{
    finger.x = x;
    finger.y = y;
    const auto& item = items_[finger.item];
    // A thumb slides from one face button to the next, as on a controller.
    if (item.control == Control::Face)
    {
        const auto face = NearestFace(x, y, items_.size());
        finger.on_face = face < items_.size();
        if (finger.on_face)
            finger.face = face;
    }
    else if (Holdable(item))
    {
        // Leaving the button cancels its tap and its long press.
        const float dx = std::abs(x - item.shape.x), dy = std::abs(y - item.shape.y);
        const bool away = item.control == Control::Toggle ? std::hypot(dx, dy) > item.shape.w * 2
                                                          : dx > item.shape.w / 2 + item.shape.h || dy > item.shape.h * 1.5f;
        finger.strayed = finger.strayed || away;
    }
}

void TouchGamepad::EditMove(std::uint64_t finger, float x, float y)
{
    if (const auto found = tool_fingers_.find(finger); found != tool_fingers_.end())
    {
        found->second.x = x;
        found->second.y = y;
        return;
    }
    if (drag_.active && finger == drag_.finger)
    {
        drag_.x = x;
        drag_.y = y;
    }
    else if (pinch_.active && finger == pinch_.finger)
    {
        pinch_.x = x;
        pinch_.y = y;
    }
    else
    {
        return;
    }
    int scale = PlacementOf(selected_).scale;
    if (pinch_.active)
        scale = static_cast<int>(std::lround(static_cast<float>(pinch_.scale) *
                                             std::hypot(pinch_.x - drag_.x, pinch_.y - drag_.y) / pinch_.distance));
    Place(selected_, drag_.anchor_x + drag_.x - drag_.start_x, drag_.anchor_y + drag_.y - drag_.start_y, scale);
}

void TouchGamepad::Move(std::uint64_t finger, float x, float y)
{
    if (editing_)
    {
        EditMove(finger, x, y);
        return;
    }
    const auto found = fingers_.find(finger);
    if (found != fingers_.end())
        Track(found->second, x, y);
}

TouchEvent TouchGamepad::End(std::uint64_t finger, double now)
{
    if (editing_)
    {
        if (const auto found = tool_fingers_.find(finger); found != tool_fingers_.end())
        {
            const auto lifted = found->second;
            tool_fingers_.erase(found);
            // Acts only when the finger lifts on the button it pressed.
            const auto index = Find(lifted.x, lifted.y);
            if (index >= items_.size() || items_[index].control != Control::Tool || items_[index].button != lifted.tool)
                return TouchEvent::None;
            Act(lifted.tool);
            return lifted.tool == kDone ? TouchEvent::EditFinished : TouchEvent::None;
        }
        Drop(finger);
        return TouchEvent::None;
    }
    const auto found = fingers_.find(finger);
    if (found == fingers_.end())
        return TouchEvent::None;
    const Finger lifted = found->second;
    fingers_.erase(found);
    const auto& item = items_[lifted.item];
    if (!Holdable(item) || lifted.strayed)
        return TouchEvent::None;
    if (now - lifted.since >= kHoldSeconds)
    {
        StartEditing();
        return TouchEvent::EditStarted;
    }
    if (item.control == Control::Keyboard)
        return TouchEvent::Keyboard;
    SetVisible(!visible_);
    return TouchEvent::Toggled;
}

bool TouchGamepad::Holdable(const Item& item) const
{
    return item.control == Control::Toggle || item.control == Control::Keyboard;
}

bool TouchGamepad::Hold(double now)
{
    if (editing_)
        return false;
    for (const auto& [id, finger] : fingers_)
        if (Holdable(items_[finger.item]) && !finger.strayed && now - finger.since >= kHoldSeconds)
        {
            StartEditing();
            return true;
        }
    return false;
}

void TouchGamepad::Drop(std::uint64_t finger)
{
    fingers_.erase(finger);
    tool_fingers_.erase(finger);
    if (drag_.active && drag_.finger == finger)
        drag_.active = pinch_.active = false;
    if (pinch_.active && pinch_.finger == finger)
        pinch_.active = false;
}

void TouchGamepad::Cancel()
{
    fingers_.clear();
    tool_fingers_.clear();
    drag_.active = pinch_.active = false;
}

void TouchGamepad::SetKeyboardButton(bool shown)
{
    if (shown == keyboard_button_)
        return;
    keyboard_button_ = shown;
    fingers_.clear();
    if (laid_out_)
        Arrange();
}

void TouchGamepad::SetButtonOpacities(int toggle, int keyboard)
{
    if (std::ranges::find(kTouchButtonOpacities, toggle) != kTouchButtonOpacities.end())
        toggle_opacity_ = toggle;
    if (std::ranges::find(kTouchButtonOpacities, keyboard) != kTouchButtonOpacities.end())
        keyboard_opacity_ = keyboard;
}

void TouchGamepad::SetVisible(bool visible)
{
    if (visible == visible_)
        return;
    visible_ = visible;
    fingers_.clear();
}

GamepadState TouchGamepad::State() const
{
    GamepadState state;
    if (editing_)
        return state;
    for (const auto& [id, finger] : fingers_)
    {
        const auto& item = items_[finger.item];
        switch (item.control)
        {
        case Control::Button:
            state.buttons |= item.button;
            break;
        case Control::Trigger:
            (item.side == 1 ? state.left_trigger : state.right_trigger) = 255;
            break;
        case Control::DPad:
            state.buttons |= DpadDirections(item.shape, finger.x, finger.y);
            break;
        case Control::Face:
            if (finger.on_face)
                state.buttons |= items_[finger.face].button;
            break;
        case Control::Stick:
        {
            float dx = 0, dy = 0;
            StickVector(item, finger, dx, dy);
            StickOutput(item, dx, dy);
            // The screen counts y downwards; the controller counts up as positive.
            (item.side == 1 ? state.left_x : state.right_x) = Axis(dx);
            (item.side == 1 ? state.left_y : state.right_y) = Axis(-dy);
            break;
        }
        case Control::Keyboard:
        case Control::Toggle:
        case Control::Tool:
        case Control::None:
            break;
        }
    }
    return state;
}

std::vector<TouchShape> TouchGamepad::Shapes() const
{
    std::vector<TouchShape> shapes;
    for (std::size_t i = 0; i < items_.size(); ++i)
    {
        const auto& item = items_[i];
        auto shape = item.shape;
        shape.knob_x = shape.x;
        shape.knob_y = shape.y;
        if (item.control == Control::Toggle || item.control == Control::Keyboard)
        {
            const int own = item.control == Control::Toggle ? toggle_opacity_ : keyboard_opacity_;
            shape.opacity = editing_ ? std::max(own, kEditorButtonOpacity) : own;
        }
        if (editing_)
        {
            shape.selected = item.group >= 0 && item.group == selected_;
            if (item.control == Control::Tool)
                for (const auto& [id, finger] : tool_fingers_)
                    shape.pressed = shape.pressed || (finger.tool == item.button && Find(finger.x, finger.y) == i);
            shapes.push_back(std::move(shape));
            continue;
        }
        if ((!visible_ && item.control != Control::Toggle) || item.shape.masked)
            continue;
        for (const auto& [id, finger] : fingers_)
        {
            if (item.control == Control::Face)
            {
                shape.pressed = shape.pressed || (finger.on_face && finger.face == i);
                continue;
            }
            if (finger.item != i)
                continue;
            shape.pressed = true;
            if (item.control == Control::Stick)
            {
                float dx = 0, dy = 0;
                StickVector(item, finger, dx, dy);
                shape.knob_x = shape.x + dx * shape.w;
                shape.knob_y = shape.y + dy * shape.w;
            }
            else if (item.control == Control::DPad)
            {
                shape.dpad |= DpadDirections(shape, finger.x, finger.y);
            }
        }
        shapes.push_back(std::move(shape));
    }
    return shapes;
}
} // namespace lunanx::input
