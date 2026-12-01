// SPDX-License-Identifier: GPL-3.0-only

#import "touch_gamepad_view.hpp"

#include "input/touch_gamepad.hpp"

#import <QuartzCore/QuartzCore.h>

#include <algorithm>
#include <cmath>
#include <string>
#include <vector>

namespace
{
using lunanx::input::TouchShape;

// The colours at full opacity; the opacity setting fades them together.
UIColor* Fill() { return [UIColor colorWithWhite:0 alpha:.55]; }
UIColor* PressedFill() { return [UIColor colorWithWhite:1 alpha:.55]; }
UIColor* Stroke() { return [UIColor colorWithWhite:1 alpha:.85]; }
UIColor* Ink() { return UIColor.whiteColor; }
// Xbox's View button: two overlapping squares.
UIBezierPath* ViewGlyph(const TouchShape& s)
{
    const CGFloat side = s.w * .5, shift = s.w * .2, radius = side * .2;
    auto path = [UIBezierPath bezierPathWithRoundedRect:CGRectMake(s.x - side / 2 - shift / 2, s.y - side / 2 - shift / 2,
                                                                   side, side) cornerRadius:radius];
    [path appendPath:[UIBezierPath bezierPathWithRoundedRect:CGRectMake(s.x - side / 2 + shift / 2,
                                                                        s.y - side / 2 + shift / 2, side, side)
                                               cornerRadius:radius]];
    return path;
}

// Xbox's Menu button: three lines.
UIBezierPath* MenuGlyph(const TouchShape& s)
{
    const CGFloat width = s.w * .62, gap = s.w * .22;
    auto path = [UIBezierPath bezierPath];
    for (int i = -1; i <= 1; ++i)
    {
        [path moveToPoint:CGPointMake(s.x - width / 2, s.y + i * gap)];
        [path addLineToPoint:CGPointMake(s.x + width / 2, s.y + i * gap)];
    }
    return path;
}

struct ShapeLayers
{
    CAShapeLayer* base = nil;
    CAShapeLayer* knob = nil;
    // D-pad arms lit while held: up, down, left, right.
    std::vector<CAShapeLayer*> arms;
};

UIBezierPath* Triangle(CGPoint tip, CGFloat size, CGFloat dx, CGFloat dy)
{
    // A triangle pointing along (dx, dy).
    auto path = [UIBezierPath bezierPath];
    const CGFloat px = -dy, py = dx;
    [path moveToPoint:CGPointMake(tip.x + dx * size, tip.y + dy * size)];
    [path addLineToPoint:CGPointMake(tip.x - dx * size * .7 + px * size * .85, tip.y - dy * size * .7 + py * size * .85)];
    [path addLineToPoint:CGPointMake(tip.x - dx * size * .7 - px * size * .85, tip.y - dy * size * .7 - py * size * .85)];
    [path closePath];
    return path;
}

UIBezierPath* Cross(const TouchShape& s)
{
    const CGFloat a = s.w, b = s.h / 2, x = s.x, y = s.y;
    auto path = [UIBezierPath bezierPath];
    const CGPoint points[] = {{x - b, y - a}, {x + b, y - a}, {x + b, y - b}, {x + a, y - b}, {x + a, y + b}, {x + b, y + b},
                              {x + b, y + a}, {x - b, y + a}, {x - b, y + b}, {x - a, y + b}, {x - a, y - b}, {x - b, y - b}};
    [path moveToPoint:points[0]];
    for (const auto& point : points)
        [path addLineToPoint:point];
    [path closePath];
    return path;
}

// A small controller: body, cross on the left, two buttons on the right.
UIBezierPath* ControllerGlyph(const TouchShape& s, CGFloat line)
{
    const CGFloat w = s.w * 1.15, h = s.w * .66, x = s.x, y = s.y;
    auto path = [UIBezierPath bezierPathWithRoundedRect:CGRectMake(x - w / 2, y - h / 2, w, h) cornerRadius:h / 2];
    [path moveToPoint:CGPointMake(x - w * .32, y)];
    [path addLineToPoint:CGPointMake(x - w * .1, y)];
    [path moveToPoint:CGPointMake(x - w * .21, y - h * .2)];
    [path addLineToPoint:CGPointMake(x - w * .21, y + h * .2)];
    for (const CGFloat dx : {.14, .27})
        [path appendPath:[UIBezierPath bezierPathWithArcCenter:CGPointMake(x + w * dx, y + (dx < .2 ? h * .08 : -h * .08))
                                                        radius:line * .7 startAngle:0 endAngle:2 * M_PI clockwise:YES]];
    return path;
}

std::string Signature(const std::vector<TouchShape>& shapes)
{
    std::string signature;
    for (const auto& s : shapes)
        signature += std::to_string(static_cast<int>(s.kind)) + s.label + std::to_string(s.x) + ',' + std::to_string(s.y) +
                     ',' + std::to_string(s.w) + ';';
    return signature;
}
} // namespace

@implementation LunaTouchGamepadView
{
    lunanx::input::TouchGamepad _pad;
    std::function<void(const lunanx::input::GamepadState&)> _stateHandler;
    std::function<void(bool)> _toggleHandler;
    lunanx::input::GamepadState _sent;
    std::vector<ShapeLayers> _layers;
    std::string _signature;
    CALayer* _controls;
    CALayer* _toggle;
    CGFloat _opacity;
    UIImpactFeedbackGenerator* _haptic;
}

- (instancetype)initWithFrame:(CGRect)frame
{
    if ((self = [super initWithFrame:frame]))
    {
        self.multipleTouchEnabled = YES;
        self.opaque = NO;
        self.backgroundColor = UIColor.clearColor;
        self.isAccessibilityElement = NO;
        _controls = [CALayer layer];
        _toggle = [CALayer layer];
        [self.layer addSublayer:_controls];
        [self.layer addSublayer:_toggle];
        _opacity = .6;
        [self applyOpacity];
        _haptic = [[UIImpactFeedbackGenerator alloc] initWithStyle:UIImpactFeedbackStyleLight];
    }
    return self;
}

- (void)setStateHandler:(std::function<void(const lunanx::input::GamepadState&)>)handler { _stateHandler = std::move(handler); }
- (void)setToggleHandler:(std::function<void(bool)>)handler { _toggleHandler = std::move(handler); }
- (BOOL)controlsVisible { return _pad.Visible(); }

- (void)setControlsVisible:(BOOL)visible
{
    _pad.SetVisible(visible);
    [self refresh];
}

- (void)setControlsOpacity:(CGFloat)opacity
{
    _opacity = std::clamp<CGFloat>(opacity, .05, 1);
    [self applyOpacity];
}

- (void)applyOpacity
{
    [CATransaction begin];
    [CATransaction setDisableActions:YES];
    _controls.opacity = static_cast<float>(_opacity);
    // The show/hide button stays discreet, and never fades out of sight.
    _toggle.opacity = static_cast<float>(_pad.Visible() ? std::max<CGFloat>(_opacity, .35) : .4);
    [CATransaction commit];
}

- (void)layoutSubviews
{
    [super layoutSubviews];
    const auto size = self.bounds.size;
    const auto safe = self.safeAreaInsets;
    _pad.Layout(size.width, size.height, safe.left, safe.top, safe.right, safe.bottom, 4.2);
    _controls.frame = _toggle.frame = self.bounds;
    [self refresh];
}

- (void)safeAreaInsetsDidChange
{
    [super safeAreaInsetsDidChange];
    [self setNeedsLayout];
}

- (BOOL)pointInside:(CGPoint)point withEvent:(UIEvent*)event
{
    // Touches outside the controls reach the views below.
    return _pad.Hits(point.x, point.y);
}

- (void)rebuild:(const std::vector<TouchShape>&)shapes
{
    for (CALayer* layer in [_controls.sublayers copy])
        [layer removeFromSuperlayer];
    for (CALayer* layer in [_toggle.sublayers copy])
        [layer removeFromSuperlayer];
    _layers.clear();
    const CGFloat unit = _pad.Unit(), line = std::max<CGFloat>(1, unit * .45);
    const CGFloat scale = self.window.screen.scale ?: UIScreen.mainScreen.scale;
    for (const auto& s : shapes)
    {
        CALayer* parent = s.kind == TouchShape::Kind::Toggle ? _toggle : _controls;
        ShapeLayers layers;
        auto base = [CAShapeLayer layer];
        base.lineWidth = line;
        base.strokeColor = Stroke().CGColor;
        base.fillColor = Fill().CGColor;
        switch (s.kind)
        {
        case TouchShape::Kind::Pill:
            base.path = [UIBezierPath bezierPathWithRoundedRect:CGRectMake(s.x - s.w / 2, s.y - s.h / 2, s.w, s.h)
                                                   cornerRadius:s.h / 2].CGPath;
            break;
        case TouchShape::Kind::DPad:
            base.path = Cross(s).CGPath;
            base.lineJoin = kCALineJoinRound;
            break;
        default:
            base.path = [UIBezierPath bezierPathWithOvalInRect:CGRectMake(s.x - s.w, s.y - s.w, 2 * s.w, 2 * s.w)].CGPath;
            break;
        }
        [parent addSublayer:base];
        layers.base = base;

        if (s.kind == TouchShape::Kind::DPad)
        {
            // Lit arms, then an arrow on each.
            const CGFloat a = s.w, b = s.h / 2, inset = line;
            const CGRect arms[] = {{{s.x - b + inset, s.y - a + inset}, {2 * (b - inset), a - b}},
                                   {{s.x - b + inset, s.y + b - inset}, {2 * (b - inset), a - b}},
                                   {{s.x - a + inset, s.y - b + inset}, {a - b, 2 * (b - inset)}},
                                   {{s.x + b - inset, s.y - b + inset}, {a - b, 2 * (b - inset)}}};
            const CGPoint directions[] = {{0, -1}, {0, 1}, {-1, 0}, {1, 0}};
            for (int i = 0; i < 4; ++i)
            {
                auto arm = [CAShapeLayer layer];
                arm.path = [UIBezierPath bezierPathWithRect:arms[i]].CGPath;
                arm.fillColor = PressedFill().CGColor;
                arm.hidden = YES;
                [parent addSublayer:arm];
                layers.arms.push_back(arm);
                auto arrow = [CAShapeLayer layer];
                const CGFloat reach = (a + b) / 2;
                arrow.path = Triangle(CGPointMake(s.x + directions[i].x * reach, s.y + directions[i].y * reach), b * .42,
                                      directions[i].x, directions[i].y).CGPath;
                arrow.fillColor = Ink().CGColor;
                [parent addSublayer:arrow];
            }
        }
        else if (s.kind == TouchShape::Kind::Stick)
        {
            auto knob = [CAShapeLayer layer];
            knob.bounds = CGRectMake(0, 0, 2 * s.h, 2 * s.h);
            knob.path = [UIBezierPath bezierPathWithOvalInRect:knob.bounds].CGPath;
            knob.fillColor = [UIColor colorWithWhite:1 alpha:.8].CGColor;
            knob.position = CGPointMake(s.knob_x, s.knob_y);
            [parent addSublayer:knob];
            layers.knob = knob;
        }
        else if (s.kind == TouchShape::Kind::Toggle)
        {
            auto glyph = [CAShapeLayer layer];
            glyph.path = ControllerGlyph(s, line).CGPath;
            glyph.strokeColor = Ink().CGColor;
            glyph.fillColor = UIColor.clearColor.CGColor;
            glyph.lineWidth = line;
            glyph.lineCap = kCALineCapRound;
            [parent addSublayer:glyph];
        }
        else if (s.label == "<" || s.label == ">")
        {
            auto glyph = [CAShapeLayer layer];
            glyph.path = (s.label == "<" ? ViewGlyph(s) : MenuGlyph(s)).CGPath;
            glyph.strokeColor = Ink().CGColor;
            glyph.fillColor = UIColor.clearColor.CGColor;
            glyph.lineWidth = line;
            glyph.lineCap = kCALineCapRound;
            [parent addSublayer:glyph];
        }
        else if (!s.label.empty())
        {
            auto text = [CATextLayer layer];
            const CGFloat size = unit * 4.4;
            text.string = [NSString stringWithUTF8String:s.label.c_str()];
            text.font = (__bridge CFTypeRef)[UIFont systemFontOfSize:size weight:UIFontWeightSemibold];
            text.fontSize = size;
            text.alignmentMode = kCAAlignmentCenter;
            text.foregroundColor = Ink().CGColor;
            text.contentsScale = scale;
            const CGFloat width = s.kind == TouchShape::Kind::Pill ? s.w : 2 * s.w;
            text.frame = CGRectMake(s.x - width / 2, s.y - size * .62, width, size * 1.3);
            [parent addSublayer:text];
        }
        _layers.push_back(std::move(layers));
    }
}

- (void)refresh
{
    const auto shapes = _pad.Shapes();
    [CATransaction begin];
    [CATransaction setDisableActions:YES];
    auto signature = Signature(shapes);
    if (signature != _signature || _layers.size() != shapes.size())
    {
        _signature = std::move(signature);
        [self rebuild:shapes];
    }
    for (std::size_t i = 0; i < shapes.size(); ++i)
    {
        const auto& s = shapes[i];
        auto& layers = _layers[i];
        const bool lit = s.pressed && s.kind != TouchShape::Kind::DPad && s.kind != TouchShape::Kind::Stick;
        layers.base.fillColor = (lit ? PressedFill() : Fill()).CGColor;
        if (layers.knob)
        {
            layers.knob.position = CGPointMake(s.knob_x, s.knob_y);
            layers.knob.fillColor = [UIColor colorWithWhite:1 alpha:s.pressed ? .95 : .8].CGColor;
        }
        const std::uint16_t bits[] = {lunanx::input::kDpadUp, lunanx::input::kDpadDown, lunanx::input::kDpadLeft,
                                      lunanx::input::kDpadRight};
        for (std::size_t arm = 0; arm < layers.arms.size(); ++arm)
            layers.arms[arm].hidden = !(s.dpad & bits[arm]);
    }
    [CATransaction commit];
    [self applyOpacity];
    [self sendState];
}

- (void)sendState
{
    const auto state = _pad.State();
    if (state == _sent)
        return;
    // A light tap under the thumb for each new press.
    const bool pressed = (state.buttons & ~_sent.buttons) || (state.left_trigger && !_sent.left_trigger) ||
                         (state.right_trigger && !_sent.right_trigger);
    if (pressed)
        [_haptic impactOccurred];
    _sent = state;
    if (_stateHandler)
        _stateHandler(state);
}

static std::uint64_t FingerOf(UITouch* touch)
{
    return static_cast<std::uint64_t>(reinterpret_cast<std::uintptr_t>((__bridge void*)touch));
}

- (void)touchesBegan:(NSSet<UITouch*>*)touches withEvent:(UIEvent*)event
{
    for (UITouch* touch in touches)
    {
        const auto point = [touch locationInView:self];
        _pad.Begin(FingerOf(touch), point.x, point.y);
    }
    [_haptic prepare];
    [self refresh];
}

- (void)touchesMoved:(NSSet<UITouch*>*)touches withEvent:(UIEvent*)event
{
    for (UITouch* touch in touches)
    {
        const auto point = [touch locationInView:self];
        _pad.Move(FingerOf(touch), point.x, point.y);
    }
    [self refresh];
}

- (void)touchesEnded:(NSSet<UITouch*>*)touches withEvent:(UIEvent*)event
{
    bool toggled = false;
    for (UITouch* touch in touches)
    {
        const auto point = [touch locationInView:self];
        _pad.Move(FingerOf(touch), point.x, point.y);
        toggled = _pad.End(FingerOf(touch)) || toggled;
    }
    [self refresh];
    if (toggled && _toggleHandler)
        _toggleHandler(_pad.Visible());
}

- (void)touchesCancelled:(NSSet<UITouch*>*)touches withEvent:(UIEvent*)event
{
    for (UITouch* touch in touches)
        _pad.Drop(FingerOf(touch));
    [self refresh];
}
@end
