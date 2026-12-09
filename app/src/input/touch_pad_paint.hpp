// SPDX-License-Identifier: GPL-3.0-only
// Draws the on-screen controller of input/touch_gamepad.hpp through a small
// canvas each player provides (Core Graphics on the iPhone and iPad, Android's
// Canvas, Direct2D on Windows, Cairo and Pango on Linux and FreeBSD), so that
// it and its editor look the same everywhere.
#pragma once

#include "input/touch_gamepad.hpp"

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <string>
#include <vector>

namespace lunanx::input
{
// What a player draws with. Colours are 0xAARRGGBB; a part whose alpha is 0
// is left out.
class TouchCanvas
{
  public:
    virtual ~TouchCanvas() = default;
    virtual void Circle(float x, float y, float radius, std::uint32_t fill, std::uint32_t stroke, float line) = 0;
    virtual void RoundRect(float left, float top, float width, float height, float radius, std::uint32_t fill,
                           std::uint32_t stroke, float line) = 0;
    // Corners as x, y pairs.
    virtual void Polygon(const std::vector<float>& points, std::uint32_t fill, std::uint32_t stroke, float line) = 0;
    virtual void Line(float x1, float y1, float x2, float y2, std::uint32_t color, float line) = 0;
    // Bold text, `size` pixels high.
    virtual float TextWidth(const std::string& text, float size) = 0;
    // Centred on (x, y).
    virtual void Text(const std::string& text, float x, float y, float size, std::uint32_t color) = 0;
};

namespace touch_detail
{
inline std::uint32_t Alpha(float alpha)
{
    return static_cast<std::uint32_t>(std::lround(std::clamp(alpha, 0.0f, 1.0f) * 255)) << 24;
}
inline std::uint32_t White(float alpha) { return Alpha(alpha) | 0xffffffu; }
// A colour `f` times as solid.
inline std::uint32_t Fade(std::uint32_t color, float f)
{
    const float alpha = static_cast<float>(color >> 24) / 255 * std::clamp(f, 0.0f, 1.0f);
    return Alpha(alpha) | (color & 0xffffffu);
}
inline std::uint32_t Black(float alpha) { return Alpha(alpha); }
// The editor, in the purple keyboard's colours: the accent (the part being
// moved, Done, the tracks), its halo, the − and + keys, a track's empty part.
constexpr std::uint32_t kAccent = 0xff7c4dffu, kAccentPressed = 0xff9d7bffu, kHalo = 0x597c4dffu,
                        kKey = 0xff2a2340u, kKeyEdge = 0x33ffffffu, kTrack = 0x2effffffu;

// A label in a font proportional to its button, smaller if it would not fit.
inline float FitSize(TouchCanvas& canvas, const std::string& text, float size, float width)
{
    const float needed = canvas.TextWidth(text, size);
    return needed > width && needed > 0 ? std::max(6.0f, size * width / needed) : size;
}

inline void Label(TouchCanvas& canvas, const std::string& text, float x, float y, float size, float width,
                  std::uint32_t color)
{
    if (!text.empty())
        canvas.Text(text, x, y, FitSize(canvas, text, size, width), color);
}

// A small controller, `w` wide, centred on (x, y): body, cross on the left,
// two buttons on the right.
inline void ControllerGlyph(TouchCanvas& canvas, float x, float y, float w, std::uint32_t ink, float line)
{
    const float h = w * 0.58f;
    canvas.RoundRect(x - w / 2, y - h / 2, w, h, h / 2, 0, ink, line);
    canvas.Line(x - w * 0.32f, y, x - w * 0.1f, y, ink, line);
    canvas.Line(x - w * 0.21f, y - h * 0.2f, x - w * 0.21f, y + h * 0.2f, ink, line);
    canvas.Circle(x + w * 0.14f, y + h * 0.08f, line * 0.7f, ink, 0, 0);
    canvas.Circle(x + w * 0.27f, y - h * 0.08f, line * 0.7f, ink, 0, 0);
}

// The editor's icons, radius r, centred on (x, y); `ink` and `accent` say
// how solid their white and purple are.
inline void Icon(TouchCanvas& canvas, TouchShape::Icon icon, float x, float y, float r, float ink_alpha = 1,
                 float accent = 1)
{
    const float line = std::max(1.0f, r * 0.16f);
    const std::uint32_t ink = White(0.85f * ink_alpha);
    switch (icon)
    {
    case TouchShape::Icon::Controller:
        canvas.Circle(x, y, r, Fade(kAccent, accent), 0, 0);
        ControllerGlyph(canvas, x, y, r * 1.2f, White(ink_alpha), std::max(1.0f, r * 0.1f));
        break;
    case TouchShape::Icon::Size:
        // A frame with a small square in its corner.
        canvas.RoundRect(x - r, y - r, 2 * r, 2 * r, r * 0.25f, 0, ink, line);
        canvas.RoundRect(x - r, y + r * 0.1f, r * 0.9f, r * 0.9f, r * 0.2f, ink, 0, 0);
        break;
    case TouchShape::Icon::Opacity:
    {
        // A circle, its left half filled.
        canvas.Circle(x, y, r, 0, ink, line);
        std::vector<float> half;
        for (int step = 0; step <= 12; ++step)
        {
            const float angle = 1.5707964f + 3.1415927f * static_cast<float>(step) / 12.0f;
            half.push_back(x + r * std::cos(angle));
            half.push_back(y - r * std::sin(angle));
        }
        canvas.Polygon(half, ink, 0, 0);
        break;
    }
    case TouchShape::Icon::None:
        break;
    }
}
} // namespace touch_detail

// Draws the controller as the iPhone and Android do: dark translucent
// controls with white edges, the D-pad's held arms lit, the stick knobs where
// the thumbs push them. In the editor: the game veiled, the part being moved
// outlined in purple with a halo, and the editor's card.
inline void PaintTouchPad(TouchCanvas& canvas, const std::vector<TouchShape>& shapes, float unit,
                          float opacity, [[maybe_unused]] bool visible, bool editing)
{
    using namespace touch_detail;
    using Kind = TouchShape::Kind;
    using Role = TouchShape::Role;
    const float line = std::max(1.0f, unit * 0.45f);
    // The editor shows the opacity being chosen, but never so faint that the
    // controls cannot be found to move them.
    const float controls = editing ? std::max(opacity, 0.2f) : opacity;
    for (const auto& s : shapes)
    {
        // A part hidden in game shows faintly in the editor.
        const float masked = s.masked ? (s.selected ? 0.55f : 0.3f) : 1.0f;
        // Show/hide and « ABC » have their own opacity, down to 0 %; the
        // editor's own buttons are always fully visible.
        const float alpha = s.role != Role::Control ? 1.0f
                            : s.opacity >= 0        ? static_cast<float>(s.opacity) / 100 * masked
                                                    : controls * masked;
        const bool lit = s.pressed && s.kind != Kind::DPad && s.kind != Kind::Stick;
        const std::uint32_t fill = lit ? White(0.55f * alpha) : Black(0.55f * alpha);
        const std::uint32_t edge = s.selected ? kAccent : White(0.85f * alpha);
        const float edge_width = s.selected ? line * 2 : line;
        const std::uint32_t ink = White(alpha);
        // The editor's card at its opacity: its panels and keys fade fully,
        // its text and purple less, so that they stay readable.
        const float card = std::clamp(s.fade, 0.0f, 1.0f);
        const float card_ink = 0.6f + 0.4f * card, card_accent = 0.45f + 0.55f * card;
        // The part being moved glows.
        const float halo = edge_width * 1.6f;
        if (s.selected && (s.kind == Kind::Circle || s.kind == Kind::Stick || s.kind == Kind::Toggle))
            canvas.Circle(s.x, s.y, s.w + halo, 0, kHalo, halo * 1.4f);
        else if (s.selected && s.kind == Kind::Pill)
            canvas.RoundRect(s.x - s.w / 2 - halo, s.y - s.h / 2 - halo, s.w + 2 * halo, s.h + 2 * halo,
                             s.h / 2 + halo, 0, kHalo, halo * 1.4f);
        switch (s.kind)
        {
        case Kind::Panel:
            canvas.RoundRect(s.x - s.w / 2, s.y - s.h / 2, s.w, s.h, s.corner, Fade(s.color, card),
                             s.selected ? kAccent : Fade(s.edge_color, card),
                             s.selected ? std::max(2.0f, line * 1.6f) : std::max(1.0f, line * 0.6f));
            break;
        case Kind::Text:
            Label(canvas, s.label, s.x, s.y, s.h, s.w, Fade(s.color, card_ink));
            break;
        case Kind::Icon:
            Icon(canvas, s.icon, s.x, s.y, s.w, card_ink, card_accent);
            break;
        case Kind::Slider:
        {
            // The track, purple up to the value, and its knob.
            const float thick = std::max(2.0f, s.h * 0.16f), from = s.x - s.w / 2;
            const float knob = from + s.w * std::clamp(s.value, 0.0f, 1.0f);
            canvas.RoundRect(from, s.y - thick / 2, s.w, thick, thick / 2, Fade(kTrack, card), 0, 0);
            if (knob > from)
                canvas.RoundRect(from, s.y - thick / 2, knob - from, thick, thick / 2, Fade(kAccent, card_accent), 0, 0);
            canvas.Circle(knob, s.y, s.h * (s.pressed ? 0.36f : 0.3f), White(card_ink), Fade(kAccent, card_accent),
                          std::max(1.5f, line * 1.2f));
            break;
        }
        case Kind::Pill:
            if (s.role == Role::Primary)
                canvas.RoundRect(s.x - s.w / 2, s.y - s.h / 2, s.w, s.h, s.h / 2,
                                 Fade(s.pressed ? kAccentPressed : kAccent, card_accent), 0, 0);
            else if (s.role == Role::Tool)
                canvas.RoundRect(s.x - s.w / 2, s.y - s.h / 2, s.w, s.h, s.h / 2, White((s.pressed ? 0.25f : 0.08f) * card),
                                 White(0.4f * card_accent), std::max(1.0f, line * 0.8f));
            else
                canvas.RoundRect(s.x - s.w / 2, s.y - s.h / 2, s.w, s.h, s.h / 2, fill, edge, edge_width);
            Label(canvas, s.label, s.x, s.y, s.h * 0.46f, s.w * 0.86f, s.role == Role::Control ? ink : White(card_ink));
            break;
        case Kind::DPad:
        {
            const float a = s.w, b = s.h / 2, x = s.x, y = s.y;
            const std::vector<float> cross {x - b, y - a, x + b, y - a, x + b, y - b, x + a, y - b, x + a, y + b,
                                            x + b, y + b, x + b, y + a, x - b, y + a, x - b, y + b, x - a, y + b,
                                            x - a, y - b, x - b, y - b};
            if (s.selected)
                canvas.Polygon(cross, 0, kHalo, halo * 1.4f);
            canvas.Polygon(cross, fill, 0, 0);
            // Arms held light up.
            const std::uint32_t held = White(0.55f * alpha);
            if (s.dpad & kDpadUp) canvas.RoundRect(x - b + line, y - a + line, 2 * (b - line), a - b - line, 0, held, 0, 0);
            if (s.dpad & kDpadDown) canvas.RoundRect(x - b + line, y + b, 2 * (b - line), a - b - line, 0, held, 0, 0);
            if (s.dpad & kDpadLeft) canvas.RoundRect(x - a + line, y - b + line, a - b - line, 2 * (b - line), 0, held, 0, 0);
            if (s.dpad & kDpadRight) canvas.RoundRect(x + b, y - b + line, a - b - line, 2 * (b - line), 0, held, 0, 0);
            canvas.Polygon(cross, 0, edge, edge_width);
            // An arrow on each arm.
            const float reach = (a + b) / 2, size = b * 0.42f;
            const float directions[4][2] = {{0, -1}, {0, 1}, {-1, 0}, {1, 0}};
            for (const auto& direction : directions)
            {
                const float dx = direction[0], dy = direction[1], px = -dy, py = dx;
                const float tip_x = x + dx * reach, tip_y = y + dy * reach;
                canvas.Polygon({tip_x + dx * size, tip_y + dy * size,
                                tip_x - dx * size * 0.7f + px * size * 0.85f, tip_y - dy * size * 0.7f + py * size * 0.85f,
                                tip_x - dx * size * 0.7f - px * size * 0.85f, tip_y - dy * size * 0.7f - py * size * 0.85f},
                               ink, 0, 0);
            }
            break;
        }
        case Kind::Stick:
            canvas.Circle(s.x, s.y, s.w, fill, edge, edge_width);
            canvas.Circle(s.knob_x, s.knob_y, s.h, White((s.pressed ? 0.95f : 0.8f) * alpha), 0, 0);
            break;
        default:
        {
            if (s.role == Role::Tool)
            {
                // The editor's − and +: round keys, purple while pressed.
                canvas.Circle(s.x, s.y, s.w, s.pressed ? Fade(kAccent, card_accent) : Fade(kKey, card),
                              Fade(kKeyEdge, card), std::max(1.0f, line * 0.8f));
                const float d = s.w * 0.42f, stroke = std::max(1.5f, s.w * 0.14f);
                canvas.Line(s.x - d, s.y, s.x + d, s.y, White(card_ink), stroke);
                if (s.label == "+")
                    canvas.Line(s.x, s.y - d, s.x, s.y + d, White(card_ink), stroke);
                break;
            }
            canvas.Circle(s.x, s.y, s.w, fill, edge, edge_width);
            if (s.kind == Kind::Toggle)
            {
                // A small controller: body, cross on the left, two buttons on the right.
                ControllerGlyph(canvas, s.x, s.y, s.w * 1.15f, ink, line);
            }
            else if (s.role == Role::Control && s.label == "<")
            {
                // Xbox's View button: two overlapping squares.
                const float side = s.w * 0.5f, shift = s.w * 0.2f, corner = side * 0.2f;
                canvas.RoundRect(s.x - side / 2 - shift / 2, s.y - side / 2 - shift / 2, side, side, corner, 0, ink, line);
                canvas.RoundRect(s.x - side / 2 + shift / 2, s.y - side / 2 + shift / 2, side, side, corner, 0, ink, line);
            }
            else if (s.role == Role::Control && s.label == ">")
            {
                // Xbox's Menu button: three lines.
                const float width = s.w * 0.62f, gap = s.w * 0.22f;
                for (int i = -1; i <= 1; ++i)
                    canvas.Line(s.x - width / 2, s.y + i * gap, s.x + width / 2, s.y + i * gap, ink, line);
            }
            else
            {
                Label(canvas, s.label, s.x, s.y, s.w * 0.64f, s.w * 1.8f, ink);
            }
            break;
        }
        }
    }
}
} // namespace lunanx::input
