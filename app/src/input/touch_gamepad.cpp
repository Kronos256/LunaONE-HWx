// SPDX-License-Identifier: GPL-3.0-only
#include "input/touch_gamepad.hpp"

#include <algorithm>
#include <cmath>
#include <limits>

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
    const float left = safe_left, right = width - safe_right, top = safe_top, bottom = height - safe_bottom;
    const float unit = std::max(0.5f, std::min({(bottom - top) / 100, (right - left) / 150, max_unit}));
    // The controls fill a band 100 units high at the bottom of the screen: the
    // whole height of a phone held sideways, the lower part of a tablet.
    const float band = bottom - 100 * unit, centre = (left + right) / 2;
    std::vector<Item> items;
    const auto add = [&](Control control, TouchShape::Kind kind, float x, float y, float w, float h,
                         std::string label, std::uint16_t button = 0, int side = 0) {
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
        items.push_back(std::move(item));
    };
    // Positions in units: x from the left or right edge of the safe area, y
    // from the top of the band. They follow the usual touch layout of cloud
    // gaming: D-pad above the left stick, A B X Y above the right one.
    const auto lx = [&](float x) { return left + x * unit; };
    const auto rx = [&](float x) { return right - x * unit; };
    const auto y = [&](float value) { return band + value * unit; };
    using Kind = TouchShape::Kind;
    add(Control::Trigger, Kind::Pill, lx(28), y(8), 20, 9.5f, "LT", 0, 1);
    add(Control::Button, Kind::Pill, lx(51), y(10), 20, 9.5f, "LB", kLeftShoulder);
    add(Control::Trigger, Kind::Pill, rx(28), y(8), 20, 9.5f, "RT", 0, 2);
    add(Control::Button, Kind::Pill, rx(51), y(10), 20, 9.5f, "RB", kRightShoulder);
    add(Control::DPad, Kind::DPad, lx(41), y(37), 19, 12.5f, "");
    add(Control::Stick, Kind::Stick, lx(51), y(76), 17, 7.5f, "", 0, 1);
    add(Control::Button, Kind::Circle, lx(25), y(84), 7, 0, "LS", kLeftThumb);
    add(Control::Face, Kind::Circle, rx(35), y(23), 6.8f, 0, "Y", kY);
    add(Control::Face, Kind::Circle, rx(49), y(37), 6.8f, 0, "X", kX);
    add(Control::Face, Kind::Circle, rx(21), y(37), 6.8f, 0, "B", kB);
    add(Control::Face, Kind::Circle, rx(35), y(51), 6.8f, 0, "A", kA);
    add(Control::Stick, Kind::Stick, rx(36), y(76), 17, 7.5f, "", 0, 2);
    add(Control::Button, Kind::Circle, rx(10), y(85), 7, 0, "RS", kRightThumb);
    // View and Menu sit between the sticks when there is room (a phone on its
    // side, a tablet), otherwise between the D-pad and A B X Y (a phone held
    // upright), where nothing else is.
    const bool narrow = (right - left) / unit < 166;
    const float menu_y = narrow ? y(24) : y(84);
    add(Control::Button, Kind::Circle, centre - 7.5f * unit, menu_y, 5.5f, 0, "<", kBack);
    add(Control::Button, Kind::Circle, centre + 7.5f * unit, menu_y, 5.5f, 0, ">", kStart);
    // Show/hide: small, at the top of the screen, clear of the game's corners.
    add(Control::Toggle, Kind::Toggle, centre, top + 5 * unit, 3.6f, 0, "");

    // A new size (the screen turned) lets go of every finger.
    const bool same = items.size() == items_.size() &&
                      std::equal(items.begin(), items.end(), items_.begin(), [](const Item& a, const Item& b) {
                          return a.shape.x == b.shape.x && a.shape.y == b.shape.y && a.shape.w == b.shape.w;
                      });
    if (same)
        return;
    items_ = std::move(items);
    unit_ = unit;
    fingers_.clear();
}

std::size_t TouchGamepad::Find(float x, float y) const
{
    std::size_t best = items_.size();
    float best_score = std::numeric_limits<float>::max();
    for (std::size_t i = 0; i < items_.size(); ++i)
    {
        const auto& item = items_[i];
        if (!visible_ && item.control != Control::Toggle)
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
        }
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
        if (items_[i].control != Control::Face)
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
    return Find(x, y) < items_.size();
}

bool TouchGamepad::Begin(std::uint64_t finger, float x, float y)
{
    const auto item = Find(x, y);
    if (item >= items_.size())
        return false;
    Finger tracked;
    tracked.item = item;
    tracked.origin_x = x;
    tracked.origin_y = y;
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
    // A thumb slides from one face button to the next, as on a controller.
    if (items_[finger.item].control == Control::Face)
    {
        const auto face = NearestFace(x, y, items_.size());
        finger.on_face = face < items_.size();
        if (finger.on_face)
            finger.face = face;
    }
}

void TouchGamepad::Move(std::uint64_t finger, float x, float y)
{
    const auto found = fingers_.find(finger);
    if (found != fingers_.end())
        Track(found->second, x, y);
}

bool TouchGamepad::End(std::uint64_t finger)
{
    const auto found = fingers_.find(finger);
    if (found == fingers_.end())
        return false;
    const Finger lifted = found->second;
    fingers_.erase(found);
    const auto& item = items_[lifted.item];
    if (item.control != Control::Toggle ||
        std::hypot(lifted.x - item.shape.x, lifted.y - item.shape.y) > item.shape.w * 2)
        return false;
    SetVisible(!visible_);
    return true;
}

void TouchGamepad::Drop(std::uint64_t finger)
{
    fingers_.erase(finger);
}

void TouchGamepad::Cancel()
{
    fingers_.clear();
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
        case Control::Toggle:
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
        if (!visible_ && item.control != Control::Toggle)
            continue;
        auto shape = item.shape;
        shape.knob_x = shape.x;
        shape.knob_y = shape.y;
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
