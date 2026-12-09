// SPDX-License-Identifier: GPL-3.0-only

#import "touch_gamepad_view.hpp"

#include "../apple/core_graphics_canvas.hpp"
#include "core/playback_preferences.hpp"
#include "input/touch_gamepad.hpp"
#include "input/touch_pad_paint.hpp"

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
// The editor: the part being moved, and its Done button.
UIColor* Selection() { return [UIColor colorWithRed:.3 green:.76 blue:1 alpha:1]; }
UIColor* Primary() { return [UIColor colorWithRed:.42 green:.3 blue:.95 alpha:.95]; }
UIColor* ToolFill() { return [UIColor colorWithWhite:0 alpha:.72]; }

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
                     ',' + std::to_string(s.w) + ',' + std::to_string(s.selected) + std::to_string(s.masked) + ',' +
                     std::to_string(s.opacity) + ';';
    return signature;
}

// A label's font: proportional to its button, smaller if the text would not fit.
UIFont* LabelFont(const TouchShape& s, NSString* text, CGFloat& width)
{
    CGFloat size = 0;
    switch (s.kind)
    {
    case TouchShape::Kind::Pill:
        size = s.h * .46;
        width = s.w * .86;
        break;
    case TouchShape::Kind::Text:
        size = s.h;
        width = s.w;
        break;
    default:
        size = s.w * .64;
        width = s.w * 1.8;
        break;
    }
    auto font = [UIFont systemFontOfSize:size weight:UIFontWeightSemibold];
    const CGFloat needed = [text sizeWithAttributes:@{NSFontAttributeName: font}].width;
    if (needed > width && needed > 0)
        font = [UIFont systemFontOfSize:std::max<CGFloat>(6, size * width / needed) weight:UIFontWeightSemibold];
    return font;
}
} // namespace

// The editor, drawn whole by the painter the desktops share: its card,
// sliders and icons, and the controls under it.
@interface LunaTouchEditorLayer : CALayer
@property(nonatomic) std::vector<lunanx::input::TouchShape> shapes;
@property(nonatomic) float unit;
@property(nonatomic) float controlsOpacity;
@end

@implementation LunaTouchEditorLayer
- (void)drawInContext:(CGContextRef)context
{
    lunaone::apple::CoreGraphicsCanvas canvas(context);
    lunanx::input::PaintTouchPad(canvas, self.shapes, self.unit, self.controlsOpacity, true, true);
}
@end

@implementation LunaTouchGamepadView
{
    lunanx::input::TouchGamepad _pad;
    std::function<void(const lunanx::input::GamepadState&)> _stateHandler;
    std::function<void(bool)> _toggleHandler;
    std::function<void()> _keyboardHandler;
    std::function<void(int, int, int, int, const std::string&)> _layoutHandler;
    lunanx::input::GamepadState _sent;
    std::vector<ShapeLayers> _layers;
    std::string _signature;
    CALayer* _controls;
    CALayer* _toggle;
    // The editor's text and buttons, always fully opaque.
    CALayer* _tools;
    // The editor, drawn whole while it is open; the layers above wait.
    LunaTouchEditorLayer* _editor;
    // Each frame while the editor is open: the card held to move it, the
    // value shown a moment after − or +.
    CADisplayLink* _ticker;
    bool _animating;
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
        _tools = [CALayer layer];
        _editor = [LunaTouchEditorLayer layer];
        _editor.hidden = YES;
        _editor.needsDisplayOnBoundsChange = YES;
        [self.layer addSublayer:_controls];
        [self.layer addSublayer:_toggle];
        [self.layer addSublayer:_tools];
        [self.layer addSublayer:_editor];
        [self applyOpacity];
        _haptic = [[UIImpactFeedbackGenerator alloc] initWithStyle:UIImpactFeedbackStyleLight];
    }
    return self;
}

- (void)setStateHandler:(std::function<void(const lunanx::input::GamepadState&)>)handler { _stateHandler = std::move(handler); }
- (void)setToggleHandler:(std::function<void(bool)>)handler { _toggleHandler = std::move(handler); }
- (void)setKeyboardHandler:(std::function<void()>)handler { _keyboardHandler = std::move(handler); }
- (void)setLayoutHandler:(std::function<void(int, int, int, int, const std::string&)>)handler
{
    _layoutHandler = std::move(handler);
}
- (BOOL)controlsVisible { return _pad.Visible(); }

- (void)setControlsVisible:(BOOL)visible
{
    _pad.SetVisible(visible);
    [self refresh];
}

- (void)setControlsSize:(int)percent layout:(const std::string&)layout
{
    _pad.SetSize(percent);
    _pad.LoadLayout(layout);
    const auto settings = lunanx::LoadPlaybackPreferences();
    _pad.SetKeyboardButton(settings.virtual_keyboard && settings.keyboard_button);
    _pad.SetButtonOpacities(settings.touch_toggle_opacity, settings.keyboard_button_opacity);
    [self refresh];
}

- (void)setControlsOpacity:(CGFloat)opacity
{
    _pad.SetOpacity(static_cast<int>(std::lround(std::clamp<CGFloat>(opacity, .05, 1) * 100)));
    [self refresh];
}

- (void)applyOpacity
{
    [CATransaction begin];
    [CATransaction setDisableActions:YES];
    // The editor shows the opacity being chosen over the game as it is, but
    // never so faint that the controls cannot be found to move them.
    const CGFloat opacity = _pad.Opacity() / 100.0;
    _controls.opacity = static_cast<float>(_pad.Editing() ? std::max<CGFloat>(opacity, .2) : opacity);
    // Show/hide and « ABC » carry their own opacity, shape by shape.
    _toggle.opacity = 1;
    [CATransaction commit];
}

- (void)layoutSubviews
{
    [super layoutSubviews];
    const auto size = self.bounds.size;
    const auto safe = self.safeAreaInsets;
    // An iPad's points are larger than an iPhone's: a smaller limit keeps the
    // controls thumb-sized instead of covering the game.
    const bool tablet = self.traitCollection.userInterfaceIdiom == UIUserInterfaceIdiomPad;
    _pad.Layout(size.width, size.height, safe.left, safe.top, safe.right, safe.bottom, tablet ? 3.3 : 4.2);
    _controls.frame = _toggle.frame = _tools.frame = _editor.frame = self.bounds;
    _editor.contentsScale = self.window.screen.scale ?: UIScreen.mainScreen.scale;
    [self refresh];
}

- (void)safeAreaInsetsDidChange
{
    [super safeAreaInsetsDidChange];
    [self setNeedsLayout];
}

- (BOOL)pointInside:(CGPoint)point withEvent:(UIEvent*)event
{
    // Touches outside the controls reach the views below; in the editor, none do.
    return _pad.Hits(point.x, point.y);
}

- (void)addLabel:(const TouchShape&)s to:(CALayer*)parent scale:(CGFloat)scale
{
    auto string = [NSString stringWithUTF8String:s.label.c_str()];
    CGFloat width = 0;
    auto font = LabelFont(s, string, width);
    auto text = [CATextLayer layer];
    text.string = string;
    text.font = (__bridge CFTypeRef)font;
    text.fontSize = font.pointSize;
    text.alignmentMode = kCAAlignmentCenter;
    text.foregroundColor = Ink().CGColor;
    text.contentsScale = scale;
    if (s.kind == TouchShape::Kind::Text)
    {
        // The editor's help and size, on a dark band that keeps them legible.
        const CGFloat measured = std::min(width, [string sizeWithAttributes:@{NSFontAttributeName: font}].width);
        const CGFloat pad = font.pointSize * .7, height = font.pointSize * 1.6;
        auto band = [CALayer layer];
        band.frame = CGRectMake(s.x - measured / 2 - pad, s.y - height / 2, measured + 2 * pad, height);
        band.backgroundColor = ToolFill().CGColor;
        band.cornerRadius = height / 2;
        [parent addSublayer:band];
        width = measured + 2;
    }
    text.frame = CGRectMake(s.x - width / 2, s.y - font.lineHeight / 2, width, font.lineHeight * 1.1);
    [parent addSublayer:text];
}

- (void)rebuild:(const std::vector<TouchShape>&)shapes
{
    for (CALayer* root : @[_controls, _toggle, _tools])
        for (CALayer* layer in [root.sublayers copy])
            [layer removeFromSuperlayer];
    _layers.clear();
    const CGFloat unit = _pad.Unit(), line = std::max<CGFloat>(1, unit * .45);
    const CGFloat scale = self.window.screen.scale ?: UIScreen.mainScreen.scale;
    for (const auto& s : shapes)
    {
        const bool tool = s.role != TouchShape::Role::Control;
        // Show/hide and « ABC » have their own opacity, outside the controls'.
        const bool own = s.opacity >= 0;
        CALayer* root = tool ? _tools : own ? _toggle : _controls;
        // One layer per control, so that a part hidden in game shows faintly
        // in the editor.
        CALayer* parent = [CALayer layer];
        parent.frame = root.bounds;
        parent.opacity = (s.masked ? (s.selected ? .55f : .3f) : 1) * (own ? s.opacity / 100.0f : 1);
        [root addSublayer:parent];
        ShapeLayers layers;
        auto base = [CAShapeLayer layer];
        base.lineWidth = s.selected ? line * 2 : line;
        base.strokeColor = (s.selected ? Selection() : Stroke()).CGColor;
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
        case TouchShape::Kind::Text:
            base.path = nil;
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
        else if (!tool && (s.label == "<" || s.label == ">"))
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
            [self addLabel:s to:parent scale:scale];
        }
        _layers.push_back(std::move(layers));
    }
}

- (void)refresh
{
    const auto shapes = _pad.Shapes();
    [CATransaction begin];
    [CATransaction setDisableActions:YES];
    const bool editing = _pad.Editing();
    _controls.hidden = _toggle.hidden = _tools.hidden = editing;
    _editor.hidden = !editing;
    [self tickWhileEditing:editing];
    if (editing)
    {
        _editor.shapes = shapes;
        _editor.unit = _pad.Unit();
        _editor.controlsOpacity = _pad.Opacity() / 100.0f;
        [_editor setNeedsDisplay];
        [CATransaction commit];
        [self sendState];
        return;
    }
    if (_editor.contents)
    {
        _editor.contents = nil;
        _editor.shapes = {};
    }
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
        UIColor* fill = s.role == TouchShape::Role::Primary ? Primary() : s.role == TouchShape::Role::Tool ? ToolFill() : Fill();
        if (s.kind != TouchShape::Kind::Text)
            layers.base.fillColor = (lit ? PressedFill() : fill).CGColor;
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

// A display link while the editor is open, none in game.
- (void)tickWhileEditing:(bool)editing
{
    if (editing && !_ticker)
    {
        _ticker = [CADisplayLink displayLinkWithTarget:self selector:@selector(tick)];
        [_ticker addToRunLoop:NSRunLoop.mainRunLoop forMode:NSRunLoopCommonModes];
    }
    else if (!editing && _ticker)
    {
        [_ticker invalidate];
        _ticker = nil;
        _animating = false;
    }
}

- (void)tick
{
    const bool opened = _pad.Hold(CACurrentMediaTime());
    const bool animating = _pad.Animating();
    // Once more after it stops: the bar gone, the caption back.
    if (opened || animating || _animating)
        [self refresh];
    _animating = animating;
}

- (void)willMoveToWindow:(UIWindow*)window
{
    [super willMoveToWindow:window];
    if (!window) [self tickWhileEditing:false];
}

static std::uint64_t FingerOf(UITouch* touch)
{
    return static_cast<std::uint64_t>(reinterpret_cast<std::uintptr_t>((__bridge void*)touch));
}

// Show/hide held down opens the editor without waiting for the finger to lift.
- (void)checkHold
{
    if (!_pad.Hold(CACurrentMediaTime()))
        return;
    [_haptic impactOccurred];
    [self refresh];
}

- (void)touchesBegan:(NSSet<UITouch*>*)touches withEvent:(UIEvent*)event
{
    const double now = CACurrentMediaTime();
    for (UITouch* touch in touches)
    {
        const auto point = [touch locationInView:self];
        _pad.Begin(FingerOf(touch), point.x, point.y, now);
    }
    [_haptic prepare];
    [self refresh];
    if (!_pad.Editing())
        [self performSelector:@selector(checkHold) withObject:nil
                   afterDelay:lunanx::input::TouchGamepad::kHoldSeconds + .05];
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
    const double now = CACurrentMediaTime();
    bool toggled = false, started = false, finished = false, keyboard = false;
    for (UITouch* touch in touches)
    {
        const auto point = [touch locationInView:self];
        _pad.Move(FingerOf(touch), point.x, point.y);
        switch (_pad.End(FingerOf(touch), now))
        {
        case lunanx::input::TouchEvent::Toggled: toggled = true; break;
        case lunanx::input::TouchEvent::EditStarted: started = true; break;
        case lunanx::input::TouchEvent::EditFinished: finished = true; break;
        case lunanx::input::TouchEvent::Keyboard: keyboard = true; break;
        case lunanx::input::TouchEvent::None: break;
        }
    }
    if (started || keyboard)
        [_haptic impactOccurred];
    [self refresh];
    if (toggled && _toggleHandler)
        _toggleHandler(_pad.Visible());
    if (keyboard && _keyboardHandler)
        _keyboardHandler();
    if (finished && _layoutHandler)
        _layoutHandler(_pad.Size(), _pad.Opacity(), _pad.ToggleOpacity(), _pad.KeyboardOpacity(), _pad.SaveLayout());
}

- (void)touchesCancelled:(NSSet<UITouch*>*)touches withEvent:(UIEvent*)event
{
    for (UITouch* touch in touches)
        _pad.Drop(FingerOf(touch));
    [self refresh];
}
@end
