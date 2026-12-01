// SPDX-License-Identifier: GPL-3.0-only
// The on-screen controller of the iOS and Android players: layout on a phone
// and a tablet, buttons, triggers, sticks, D-pad, sliding between face
// buttons, several fingers at once, and the show/hide button.
#include "input/touch_gamepad.hpp"

#include <algorithm>
#include <cassert>
#include <cmath>
#include <cstdio>
#include <string>

using namespace lunanx::input;

namespace
{
const TouchShape& Shape(const std::vector<TouchShape>& shapes, const std::string& label, TouchShape::Kind kind)
{
    for (const auto& shape : shapes)
        if (shape.label == label && shape.kind == kind)
            return shape;
    std::fprintf(stderr, "no shape %s\n", label.c_str());
    assert(false);
    return shapes.front();
}

const TouchShape& Labelled(const TouchGamepad& pad, const std::string& label)
{
    static std::vector<TouchShape> shapes;
    shapes = pad.Shapes();
    for (const auto& shape : shapes)
        if (shape.label == label)
            return shape;
    std::fprintf(stderr, "no shape %s\n", label.c_str());
    assert(false);
    return shapes.front();
}

const TouchShape& OfKind(const TouchGamepad& pad, TouchShape::Kind kind, int nth = 0)
{
    static std::vector<TouchShape> shapes;
    shapes = pad.Shapes();
    for (const auto& shape : shapes)
        if (shape.kind == kind && nth-- == 0)
            return shape;
    assert(false);
    return shapes.front();
}

// Whether two controls overlap: circles by their radius, pills by their box.
bool Overlap(const TouchShape& a, const TouchShape& b)
{
    const auto pill = [](const TouchShape& s) { return s.kind == TouchShape::Kind::Pill; };
    if (pill(a) && pill(b))
        return std::abs(a.x - b.x) * 2 < a.w + b.w && std::abs(a.y - b.y) * 2 < a.h + b.h;
    if (pill(a) || pill(b))
    {
        const auto& box = pill(a) ? a : b;
        const auto& round = pill(a) ? b : a;
        const float nx = std::clamp(round.x, box.x - box.w / 2, box.x + box.w / 2);
        const float ny = std::clamp(round.y, box.y - box.h / 2, box.y + box.h / 2);
        return std::hypot(round.x - nx, round.y - ny) < round.w;
    }
    return std::hypot(a.x - b.x, a.y - b.y) < a.w + b.w;
}

void NoOverlap(const TouchGamepad& pad)
{
    const auto shapes = pad.Shapes();
    for (std::size_t i = 0; i < shapes.size(); ++i)
        for (std::size_t j = i + 1; j < shapes.size(); ++j)
            if (Overlap(shapes[i], shapes[j]))
            {
                std::fprintf(stderr, "%s and %s overlap\n", shapes[i].label.c_str(), shapes[j].label.c_str());
                assert(false);
            }
}

bool Inside(const TouchShape& shape, float width, float height)
{
    const float reach = shape.kind == TouchShape::Kind::Pill ? shape.w / 2 : shape.w;
    const float reach_y = shape.kind == TouchShape::Kind::Pill ? shape.h / 2 : shape.w;
    return shape.x - reach >= 0 && shape.x + reach <= width && shape.y - reach_y >= 0 && shape.y + reach_y <= height;
}
} // namespace

int main()
{
    // An iPhone held sideways: 844 x 390 points, notch and home indicator.
    TouchGamepad pad;
    pad.Layout(844, 390, 47, 0, 47, 21, 4.2f);
    assert(pad.Visible());
    const auto shapes = pad.Shapes();
    assert(shapes.size() == 16);
    assert(shapes.back().kind == TouchShape::Kind::Toggle);
    for (const auto& shape : shapes)
        assert(Inside(shape, 844, 390));
    // Left controls on the left, right ones on the right.
    assert(Shape(shapes, "LT", TouchShape::Kind::Pill).x < 422 && Shape(shapes, "RT", TouchShape::Kind::Pill).x > 422);
    assert(OfKind(pad, TouchShape::Kind::DPad).x < 422);
    assert(OfKind(pad, TouchShape::Kind::Stick, 0).x < 422 && OfKind(pad, TouchShape::Kind::Stick, 1).x > 422);
    assert(Labelled(pad, "A").y > Labelled(pad, "Y").y && Labelled(pad, "B").x > Labelled(pad, "X").x);
    // No guide button: View and Menu only.
    assert(std::ranges::none_of(shapes, [](const auto& shape) { return shape.label == "K" || shape.label == "G"; }));
    // No two controls overlap.
    NoOverlap(pad);

    // A tap in an empty area goes to the views below.
    assert(!pad.Begin(1, 422, 200));
    assert(pad.State() == GamepadState {});

    // A, held by one finger, then the right trigger by another.
    const auto a = Labelled(pad, "A");
    assert(pad.Begin(1, a.x + 2, a.y - 1));
    assert(pad.State().buttons == kA);
    assert(Labelled(pad, "A").pressed);
    const auto rt = Labelled(pad, "RT");
    assert(pad.Begin(2, rt.x, rt.y));
    assert(pad.State().right_trigger == 255 && pad.State().buttons == kA);
    // The first finger slides onto B.
    const auto b = Labelled(pad, "B");
    pad.Move(1, b.x, b.y);
    assert(pad.State().buttons == kB);
    assert(!pad.End(1));
    assert(!pad.End(2));
    assert(pad.State() == GamepadState {});

    // The left stick pushed fully right and up; further than the base still counts as full.
    const auto left = OfKind(pad, TouchShape::Kind::Stick, 0);
    assert(pad.Begin(3, left.x, left.y));
    pad.Move(3, left.x + left.w * 2, left.y);
    assert(pad.State().left_x == 32767 && pad.State().left_y == 0);
    assert(OfKind(pad, TouchShape::Kind::Stick, 0).knob_x == left.x + left.w);
    // Full speed is reached before the edge of the base.
    pad.Move(3, left.x, left.y - left.w * 0.6f);
    assert(pad.State().left_x == 0 && pad.State().left_y == 32767);
    // A short push already walks: past the fifth of travel games ignore.
    pad.Move(3, left.x, left.y - left.w * 0.06f);
    assert(pad.State().left_y > 32767 / 5 && pad.State().left_y < 32767 / 3);
    // A thumb resting still sends nothing.
    pad.Move(3, left.x + 1, left.y);
    assert(pad.State().left_x == 0 && pad.State().left_y == 0);
    pad.End(3);
    // The left stick's centre is where the thumb lands: no jump when it lands off-centre.
    assert(pad.Begin(3, left.x + left.w * 0.5f, left.y + left.w * 0.3f));
    assert(pad.State().left_x == 0 && pad.State().left_y == 0);
    pad.Move(3, left.x + left.w * 0.5f, left.y + left.w * 0.3f - left.w * 0.3f);
    assert(pad.State().left_x == 0 && pad.State().left_y > 16384);
    pad.Move(3, left.x, left.y - left.w / 2);
    // The right stick at the same time, down and left.
    const auto right = OfKind(pad, TouchShape::Kind::Stick, 1);
    assert(pad.Begin(4, right.x - right.w, right.y));
    assert(pad.State().right_x == -32767 && pad.State().left_y > 16384);
    pad.End(3);
    pad.End(4);
    assert(pad.State() == GamepadState {});

    // D-pad: up, the up-right diagonal, then right.
    const auto dpad = OfKind(pad, TouchShape::Kind::DPad);
    assert(pad.Begin(5, dpad.x, dpad.y - dpad.w * 0.7f));
    assert(pad.State().buttons == kDpadUp);
    pad.Move(5, dpad.x + dpad.w * 0.5f, dpad.y - dpad.w * 0.5f);
    assert(pad.State().buttons == (kDpadUp | kDpadRight));
    assert(OfKind(pad, TouchShape::Kind::DPad).dpad == (kDpadUp | kDpadRight));
    pad.Move(5, dpad.x + dpad.w * 0.8f, dpad.y - dpad.w * 0.1f);
    assert(pad.State().buttons == kDpadRight);
    // Near the centre: nothing held.
    pad.Move(5, dpad.x + 1, dpad.y);
    assert(pad.State().buttons == 0);
    pad.End(5);

    // View, Menu, Guide and the stick buttons.
    for (const auto& [label, button] : {std::pair {"<", kBack}, {">", kStart}, {"LS", kLeftThumb},
                                        {"RS", kRightThumb}, {"LB", kLeftShoulder}, {"RB", kRightShoulder}})
    {
        const auto shape = Labelled(pad, label);
        assert(pad.Begin(6, shape.x, shape.y));
        assert(pad.State().buttons == button);
        pad.End(6);
    }
    const auto lt = Labelled(pad, "LT");
    assert(pad.Begin(6, lt.x, lt.y) && pad.State().left_trigger == 255);
    pad.Cancel();
    assert(pad.State() == GamepadState {});

    // The show/hide button: hiding lets go of what was held and leaves only itself.
    auto toggle = OfKind(pad, TouchShape::Kind::Toggle);
    assert(pad.Begin(7, a.x, a.y));
    assert(pad.Begin(8, toggle.x, toggle.y));
    assert(pad.End(8));
    assert(!pad.Visible());
    assert(pad.State() == GamepadState {});
    assert(pad.Shapes().size() == 1);
    assert(!pad.Begin(9, a.x, a.y));
    assert(!pad.Hits(a.x, a.y) && pad.Hits(toggle.x, toggle.y));
    // A finger that slides away from the button before lifting changes nothing.
    assert(pad.Begin(10, toggle.x, toggle.y));
    pad.Move(10, toggle.x + 200, toggle.y + 200);
    assert(!pad.End(10) && !pad.Visible());
    // A touch the system cancels does not press it either.
    assert(pad.Begin(13, toggle.x, toggle.y));
    pad.Drop(13);
    assert(!pad.Visible() && !pad.End(13));
    assert(pad.Begin(11, toggle.x, toggle.y) && pad.End(11));
    assert(pad.Visible());

    // The same layout again keeps the fingers; a new size releases them.
    assert(pad.Begin(12, a.x, a.y));
    pad.Layout(844, 390, 47, 0, 47, 21, 4.2f);
    assert(pad.State().buttons == kA);
    pad.Layout(390, 844, 0, 47, 0, 34, 4.2f);
    assert(pad.State() == GamepadState {});
    // Upright phone: everything still on screen, in the lower part, and no
    // two controls touching: View and Menu move up between the D-pad and A B X Y.
    for (const auto& shape : pad.Shapes())
        if (shape.kind != TouchShape::Kind::Toggle)
            assert(Inside(shape, 390, 844) && shape.y > 844 / 2);
    NoOverlap(pad);
    assert(Labelled(pad, "<").y < OfKind(pad, TouchShape::Kind::Stick).y - OfKind(pad, TouchShape::Kind::Stick).w);

    // An iPad held upright, then on its side.
    pad.Layout(834, 1194, 0, 24, 0, 20, 4.2f);
    NoOverlap(pad);
    // A tablet: the controls keep their thumb size at the bottom of the screen.
    pad.Layout(1194, 834, 0, 24, 0, 20, 4.2f);
    assert(pad.Unit() == 4.2f);
    NoOverlap(pad);
    for (const auto& shape : pad.Shapes())
    {
        assert(Inside(shape, 1194, 834));
        if (shape.kind != TouchShape::Kind::Toggle)
            assert(shape.y > 834 - 20 - 100 * 4.2f);
    }

    // A controller in hand and the screen together.
    GamepadState held;
    held.buttons = kA;
    held.left_trigger = 40;
    held.left_x = 1000;
    held.right_x = -30000;
    GamepadState touch;
    touch.buttons = kB;
    touch.left_trigger = 255;
    touch.left_x = 20000;
    touch.left_y = -100;
    touch.right_x = 10;
    const auto merged = MergeGamepads(held, touch);
    assert(merged.buttons == (kA | kB) && merged.left_trigger == 255);
    assert(merged.left_x == 20000 && merged.left_y == -100);
    assert(merged.right_x == -30000);

    std::puts("Touch controller layout, fingers, sticks, D-pad and show/hide: passed");
    return 0;
}
