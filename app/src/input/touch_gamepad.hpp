// SPDX-License-Identifier: GPL-3.0-only
// The on-screen controller of the iPhone, iPad and Android phone and tablet
// players, laid out as an Xbox controller: two sticks, a D-pad, A B X Y, the
// shoulders and triggers, the stick buttons, View and Menu, plus a small
// button that shows or hides it.
// The layout and the fingers are handled here once; each player draws the
// shapes it returns and forwards its touches.
#pragma once

#include "input/luna_input_encoder.hpp"

#include <cstdint>
#include <map>
#include <string>
#include <vector>

namespace lunanx::input
{
// Buttons, triggers and sticks of two sources together: the controller in
// hand and the on-screen one. Each stick follows the source pushing it further.
GamepadState MergeGamepads(const GamepadState& a, const GamepadState& b);

struct TouchShape
{
    // Circle: a round button, radius `w`. Pill: a shoulder or trigger, `w` by
    // `h`. DPad: a cross whose arms reach `w` from the centre and are `h`
    // wide. Stick: a base of radius `w` and a knob of radius `h` at `knob_x`,
    // `knob_y`. Toggle: the show/hide button, radius `w`, drawn as a small
    // controller.
    enum class Kind { Circle, Pill, DPad, Stick, Toggle } kind = Kind::Circle;
    float x = 0, y = 0, w = 0, h = 0;
    // The text on the button. "<" and ">" are View and Menu, drawn as the
    // Xbox symbols: two overlapping squares and three lines.
    std::string label;
    bool pressed = false;
    float knob_x = 0, knob_y = 0;
    // D-pad directions held: kDpadUp, kDpadDown, kDpadLeft, kDpadRight.
    std::uint16_t dpad = 0;
};

class TouchGamepad
{
  public:
    // The view size and its safe area, in the units of the touches. `max_unit`
    // caps the size of the controls (a hundredth of their band's height), so
    // they stay thumb-sized on a tablet: about 4.2 points on iOS.
    void Layout(float width, float height, float safe_left, float safe_top, float safe_right, float safe_bottom,
                float max_unit);

    // A finger touches the screen. True when it landed on a control, which
    // then follows it until it lifts: other touches go to the views below.
    bool Begin(std::uint64_t finger, float x, float y);
    void Move(std::uint64_t finger, float x, float y);
    // The finger lifts. True when it was a tap on the show/hide button, which
    // has then changed Visible().
    bool End(std::uint64_t finger);
    // The system took this finger: it lets go without pressing show/hide.
    void Drop(std::uint64_t finger);
    // Every finger lifts at once.
    void Cancel();

    // Whether a point lies on a control, without touching it.
    bool Hits(float x, float y) const;

    bool Visible() const { return visible_; }
    // Hiding the controller lets go of everything it held.
    void SetVisible(bool visible);

    GamepadState State() const;
    // The shapes to draw, the show/hide button last. Only that button while
    // the controller is hidden.
    std::vector<TouchShape> Shapes() const;
    float Unit() const { return unit_; }

  private:
    enum class Control { None, Button, Trigger, DPad, Face, Stick, Toggle };
    struct Item
    {
        Control control = Control::None;
        TouchShape shape;
        std::uint16_t button = 0;
        // Trigger: 1 left, 2 right. Stick: 1 left, 2 right.
        int side = 0;
    };
    struct Finger
    {
        std::size_t item = 0;
        // The face button under the finger, which can slide from one to the next.
        std::size_t face = 0;
        bool on_face = false;
        float x = 0, y = 0;
        // Where the finger landed: the left stick's centre follows it.
        float origin_x = 0, origin_y = 0;
    };

    // The control a touch at (x, y) lands on, or items_.size().
    std::size_t Find(float x, float y) const;
    void Track(Finger& finger, float x, float y);
    // The stick under a finger: how far it is pushed, at most 1 long, with y
    // growing downwards; then the value sent to the game.
    void StickVector(const Item& item, const Finger& finger, float& dx, float& dy) const;
    static void StickOutput(const Item& item, float& dx, float& dy);
    std::size_t NearestFace(float x, float y, std::size_t fallback) const;

    std::vector<Item> items_;
    std::map<std::uint64_t, Finger> fingers_;
    float unit_ = 4;
    bool visible_ = true;
};
} // namespace lunanx::input
