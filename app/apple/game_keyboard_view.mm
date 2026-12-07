// SPDX-License-Identifier: GPL-3.0-only
#include "game_keyboard_view.hpp"

#import <CoreText/CoreText.h>

#include <string>

namespace
{
// ui::PaintGameKeyboard's canvas over a flipped Core Graphics context (y down,
// as both NSView with isFlipped and UIView draw).
class CoreGraphicsCanvas
{
  public:
    explicit CoreGraphicsCanvas(CGContextRef context) : context_(context) {}

    void RoundRect(float left, float top, float width, float height, float radius, std::uint32_t fill,
                   std::uint32_t stroke, float line)
    {
        const CGRect box = CGRectMake(left, top, width, height);
        const CGFloat corner = std::min<CGFloat>(radius, std::min(width, height) / 2);
        CGPathRef path = CGPathCreateWithRoundedRect(box, corner, corner, nullptr);
        if (fill >> 24)
        {
            SetFill(fill);
            CGContextAddPath(context_, path);
            CGContextFillPath(context_);
        }
        if ((stroke >> 24) && line > 0)
        {
            SetStroke(stroke);
            CGContextSetLineWidth(context_, line);
            CGContextAddPath(context_, path);
            CGContextStrokePath(context_);
        }
        CGPathRelease(path);
    }

    float TextWidth(const std::string& text, float size)
    {
        CTLineRef line = Line(text, size, 0xffffffffu);
        if (!line) return 0;
        const double width = CTLineGetTypographicBounds(line, nullptr, nullptr, nullptr);
        CFRelease(line);
        return static_cast<float>(width);
    }

    void Text(const std::string& text, float x, float y, float size, std::uint32_t color)
    {
        CTLineRef line = Line(text, size, color);
        if (!line) return;
        CGFloat ascent = 0, descent = 0;
        const double width = CTLineGetTypographicBounds(line, &ascent, &descent, nullptr);
        CGContextSaveGState(context_);
        CGContextSetTextMatrix(context_, CGAffineTransformMakeScale(1, -1));
        CGContextSetTextPosition(context_, x - width / 2, y + (ascent - descent) / 2);
        CTLineDraw(line, context_);
        CGContextRestoreGState(context_);
        CFRelease(line);
    }

  private:
    static CGFloat Channel(std::uint32_t argb, int shift) { return ((argb >> shift) & 0xff) / 255.0; }
    void SetFill(std::uint32_t argb)
    {
        CGContextSetRGBFillColor(context_, Channel(argb, 16), Channel(argb, 8), Channel(argb, 0), Channel(argb, 24));
    }
    void SetStroke(std::uint32_t argb)
    {
        CGContextSetRGBStrokeColor(context_, Channel(argb, 16), Channel(argb, 8), Channel(argb, 0), Channel(argb, 24));
    }

    // One line in the bold system font; Core Text finds the symbols (⇧ ⌫) in
    // other fonts by itself.
    static CTLineRef Line(const std::string& text, float size, std::uint32_t color)
    {
        CFStringRef string = CFStringCreateWithBytes(nullptr, reinterpret_cast<const UInt8*>(text.data()),
                                                     static_cast<CFIndex>(text.size()), kCFStringEncodingUTF8, false);
        if (!string) return nullptr;
        CTFontRef font = CTFontCreateUIFontForLanguage(kCTFontUIFontEmphasizedSystem, size, nullptr);
        CGColorSpaceRef space = CGColorSpaceCreateDeviceRGB();
        const CGFloat components[] = {Channel(color, 16), Channel(color, 8), Channel(color, 0), Channel(color, 24)};
        CGColorRef colour = CGColorCreate(space, components);
        const void* keys[] = {kCTFontAttributeName, kCTForegroundColorAttributeName};
        const void* values[] = {font, colour};
        CFDictionaryRef attributes = CFDictionaryCreate(nullptr, keys, values, 2, &kCFTypeDictionaryKeyCallBacks,
                                                        &kCFTypeDictionaryValueCallBacks);
        CFAttributedStringRef attributed = CFAttributedStringCreate(nullptr, string, attributes);
        CTLineRef line = attributed ? CTLineCreateWithAttributedString(attributed) : nullptr;
        if (attributed) CFRelease(attributed);
        CFRelease(attributes);
        CGColorRelease(colour);
        CGColorSpaceRelease(space);
        if (font) CFRelease(font);
        CFRelease(string);
        return line;
    }

    CGContextRef context_;
};
} // namespace

@implementation LunaGameKeyboardView
{
    std::optional<lunanx::ui::GameKeyboardView> _keyboard;
}

#if TARGET_OS_OSX
- (BOOL)isFlipped
{
    return YES;
}

// Clicks go on to the game window, as before.
- (NSView*)hitTest:(NSPoint)point
{
    return nil;
}
#else
- (instancetype)initWithFrame:(CGRect)frame
{
    if ((self = [super initWithFrame:frame]))
    {
        self.opaque = NO;
        self.backgroundColor = UIColor.clearColor;
        self.contentMode = UIViewContentModeRedraw;
    }
    return self;
}

// Only the keyboard itself takes touches; the on-screen controller beside it
// keeps its own.
- (BOOL)pointInside:(CGPoint)point withEvent:(UIEvent*)event
{
    if (!_keyboard || !self.tap) return NO;
    const auto size = self.bounds.size;
    const auto layout = lunanx::ui::LayoutGameKeyboard(_keyboard->rows, size.width, size.height);
    return point.x >= layout.left && point.x <= layout.left + layout.width && point.y >= layout.top &&
           point.y <= layout.top + layout.height;
}

- (void)touchesBegan:(NSSet<UITouch*>*)touches withEvent:(UIEvent*)event
{
    if (!self.tap) return;
    for (UITouch* touch in touches)
    {
        const CGPoint point = [touch locationInView:self];
        self.tap(point.x, point.y, self.bounds.size.width, self.bounds.size.height);
    }
}
#endif

- (void)showKeyboard:(const std::optional<lunanx::ui::GameKeyboardView>&)keyboard
{
    _keyboard = keyboard;
    self.hidden = !_keyboard;
#if TARGET_OS_OSX
    self.needsDisplay = YES;
#else
    [self setNeedsDisplay];
#endif
}

- (void)drawRect:(CGRect)dirty
{
    if (!_keyboard) return;
#if TARGET_OS_OSX
    CGContextRef context = NSGraphicsContext.currentContext.CGContext;
#else
    CGContextRef context = UIGraphicsGetCurrentContext();
#endif
    if (!context) return;
    CoreGraphicsCanvas canvas(context);
    lunanx::ui::PaintGameKeyboard(canvas, *_keyboard, self.bounds.size.width, self.bounds.size.height);
}
@end
