// SPDX-License-Identifier: GPL-3.0-only
// The on-screen controller's editor (input/touch_gamepad): its card stays put
// while the size changes, moves after a finger is held 3 s on it, and keeps
// its place in the saved layout without counting as a change of the controls.
// Taken from NxNow V0.2i.
#include "input/touch_gamepad.hpp"

#include <cassert>
#include <cmath>
#include <string>

using namespace lunanx::input;

namespace
{
// The card: the rounded Panel.
TouchShape Card(const TouchGamepad& pad)
{
    for (const auto& shape : pad.Shapes())
        if (shape.kind == TouchShape::Kind::Panel && shape.corner > 0 && shape.h > 50)
            return shape;
    assert(false);
    return {};
}

// The editor's first button of that kind and label, among the largest (the
// Size row's, not the card's own).
const TouchShape* Find(const std::vector<TouchShape>& shapes, TouchShape::Kind kind, const std::string& label)
{
    const TouchShape* found = nullptr;
    for (const auto& shape : shapes)
        if (shape.kind == kind && shape.label == label && shape.role != TouchShape::Role::Control &&
            (!found || shape.w > found->w + 0.01f))
            found = &shape;
    return found;
}
} // namespace

int main()
{
    TouchGamepad pad;
    pad.Layout(1704, 786, 118, 0, 118, 42, 8.4f);
    pad.StartEditing();
    const auto before = Card(pad);

    // + and the track change the size; the card stays where it is.
    auto shapes = pad.Shapes();
    const auto* more = Find(shapes, TouchShape::Kind::Circle, "+");
    assert(more);
    pad.Begin(1, more->x, more->y, 1.0);
    pad.End(1, 1.1);
    assert(pad.Size() == 120);
    for (int size : {20, 50, 140})
    {
        pad.SetSize(size);
        const auto card = Card(pad);
        assert(std::abs(card.x - before.x) < 0.01f && std::abs(card.y - before.y) < 0.01f);
        assert(std::abs(card.w - before.w) < 0.01f);
    }
    pad.SetSize(100);
    // A finger sliding along the size track: the smallest size at its left end.
    shapes = pad.Shapes();
    const TouchShape* track = nullptr;
    for (const auto& shape : shapes)
        if (shape.kind == TouchShape::Kind::Slider && !track)
            track = &shape;
    assert(track);
    const float track_left = track->x - track->w / 2, track_y = track->y;
    pad.Begin(2, track_left + 1, track_y, 2.0);
    assert(pad.Size() == 20);
    pad.Move(2, track_left + 10000, track_y);
    assert(pad.Size() == 140);
    pad.End(2, 2.5);
    assert(Card(pad).x == before.x);

    // Held on its background (here its top right corner) for 3 s, it follows the finger.
    const float bx = before.x + before.w / 2 - 6, by = before.y - before.h / 2 + 4;
    pad.Begin(3, bx, by, 10.0);
    pad.Hold(10.5);
    assert(pad.Shapes().size() == shapes.size());
    pad.Hold(11.8);
    assert(pad.Shapes().size() == shapes.size() + 1); // the bar filling up
    pad.Move(3, bx - 100, by - 100);                  // too early: nothing
    pad.End(3, 12.0);
    assert(Card(pad).x == before.x);
    pad.Begin(3, bx, by, 20.0);
    pad.Hold(23.0);
    assert(Card(pad).selected);
    pad.Move(3, bx - 150, by - 120);
    auto moved = Card(pad);
    assert(std::abs(moved.x - (before.x - 150)) < 1 && std::abs(moved.y - (before.y - 120)) < 1);
    pad.End(3, 24.0);
    assert(!Card(pad).selected);
    // Stays whole on the screen.
    pad.Begin(4, moved.x + moved.w / 2 - 6, moved.y - moved.h / 2 + 4, 30.0);
    pad.Hold(33.5);
    pad.Move(4, -5000, -5000);
    pad.End(4, 34.0);
    moved = Card(pad);
    assert(std::abs(moved.x - moved.w / 2 - 118) < 1 && std::abs(moved.y - moved.h / 2) < 1);

    // The card's own − and + (the small ones): its size and its opacity.
    const auto small = [&pad](const char* label, bool right) {
        float best = 1e9f;
        TouchShape found;
        for (const auto& shape : pad.Shapes())
            if (shape.kind == TouchShape::Kind::Circle && shape.role == TouchShape::Role::Tool &&
                shape.label == label && shape.w < best + 0.01f)
            {
                if (shape.w < best - 0.01f || (right ? shape.x > found.x : shape.x < found.x))
                    found = shape;
                best = std::min(best, shape.w);
            }
        return found;
    };
    const auto press = [&pad](const TouchShape& shape, double at) {
        pad.Begin(5, shape.x, shape.y, at);
        pad.End(5, at + 0.05);
    };
    const auto full = Card(pad);
    press(small("−", false), 40.0);
    press(small("−", false), 40.2);
    assert(std::abs(Card(pad).w - full.w * 0.8f) < 1);
    bool caption = false;
    for (const auto& shape : pad.Shapes())
        caption = caption || shape.label == "Taille 80 %" || shape.label == "Size 80 %";
    assert(caption);
    pad.Hold(42.0);
    caption = false;
    for (const auto& shape : pad.Shapes())
        caption = caption || shape.label == "Cette fenêtre" || shape.label == "This window";
    assert(caption);
    for (int i = 0; i < 5; ++i)
        press(small("−", true), 43.0 + i);
    // At 50 % opacity its parts fade, the veil behind it does not.
    float faded = 1;
    for (const auto& shape : pad.Shapes())
        if (shape.role != TouchShape::Role::Control && shape.kind != TouchShape::Kind::Panel)
            faded = std::min(faded, shape.fade);
    assert(std::abs(faded - 0.5f) < 0.01f);
    assert(pad.Shapes().front().fade == 1.0f);
    for (int i = 0; i < 9; ++i)
        press(small("−", false), 50.0 + i);
    assert(std::abs(Card(pad).w - full.w * 0.5f) < 1);
    press(small("+", false), 60.0);
    assert(std::abs(Card(pad).w - full.w * 0.6f) < 1);
    // The look of the controls is untouched.
    assert(pad.Size() == 140 && pad.Opacity() == 60);
    const auto look = Card(pad);

    // Saved with the layout, not a change of the controls.
    const auto saved = pad.SaveLayout();
    assert(saved.find("cardsize=60") != std::string::npos && saved.find("cardfade=50") != std::string::npos);
    assert(saved.find("w-card=") != std::string::npos);
    TouchGamepad again;
    again.Layout(1704, 786, 118, 0, 118, 42, 8.4f);
    again.LoadLayout(saved);
    assert(!again.Customized());
    again.StartEditing();
    assert(std::abs(Card(again).x - look.x) < 1 && std::abs(Card(again).y - look.y) < 1);
    assert(std::abs(Card(again).w - look.w) < 1 && std::abs(Card(again).fade - 0.5f) < 0.01f);
    // A broken value is left out.
    again.LoadLayout("cardsize=7;cardfade=abc");
    again.StartEditing();
    assert(std::abs(Card(again).w - full.w) < 1 && Card(again).fade == 1.0f);
    return 0;
}
