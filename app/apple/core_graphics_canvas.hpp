// SPDX-License-Identifier: GPL-3.0-only
// The small canvas the shared drawings use (ui::PaintGameKeyboard,
// input::PaintTouchPad) over a flipped Core Graphics context: y grows
// downwards, as NSView with isFlipped and UIView draw.
#pragma once

#include "input/touch_pad_paint.hpp"

#import <CoreGraphics/CoreGraphics.h>
#import <CoreText/CoreText.h>

#include <algorithm>
#include <cstdint>
#include <string>
#include <vector>

namespace lunaone::apple
{
class CoreGraphicsCanvas final : public lunanx::input::TouchCanvas
{
  public:
    explicit CoreGraphicsCanvas(CGContextRef context) : context_(context)
    {
        CGContextSetLineJoin(context_, kCGLineJoinRound);
        CGContextSetLineCap(context_, kCGLineCapRound);
    }

    void Circle(float x, float y, float radius, std::uint32_t fill, std::uint32_t stroke, float line) override
    {
        const CGRect box = CGRectMake(x - radius, y - radius, 2 * radius, 2 * radius);
        if (fill >> 24)
        {
            SetFill(fill);
            CGContextFillEllipseInRect(context_, box);
        }
        if ((stroke >> 24) && line > 0)
        {
            SetStroke(stroke);
            CGContextSetLineWidth(context_, line);
            CGContextStrokeEllipseInRect(context_, box);
        }
    }

    void RoundRect(float left, float top, float width, float height, float radius, std::uint32_t fill,
                   std::uint32_t stroke, float line) override
    {
        if (width <= 0 || height <= 0) return;
        const CGRect box = CGRectMake(left, top, width, height);
        const CGFloat corner = std::max<CGFloat>(0, std::min<CGFloat>(radius, std::min(width, height) / 2));
        CGPathRef path = CGPathCreateWithRoundedRect(box, corner, corner, nullptr);
        Draw(path, fill, stroke, line);
        CGPathRelease(path);
    }

    void Polygon(const std::vector<float>& points, std::uint32_t fill, std::uint32_t stroke, float line) override
    {
        if (points.size() < 4) return;
        CGMutablePathRef path = CGPathCreateMutable();
        CGPathMoveToPoint(path, nullptr, points[0], points[1]);
        for (std::size_t i = 2; i + 1 < points.size(); i += 2) CGPathAddLineToPoint(path, nullptr, points[i], points[i + 1]);
        CGPathCloseSubpath(path);
        Draw(path, fill, stroke, line);
        CGPathRelease(path);
    }

    void Line(float x1, float y1, float x2, float y2, std::uint32_t color, float line) override
    {
        if (!(color >> 24) || line <= 0) return;
        SetStroke(color);
        CGContextSetLineWidth(context_, line);
        CGContextMoveToPoint(context_, x1, y1);
        CGContextAddLineToPoint(context_, x2, y2);
        CGContextStrokePath(context_);
    }

    float TextWidth(const std::string& text, float size) override
    {
        CTLineRef line = TextLine(text, size, 0xffffffffu);
        if (!line) return 0;
        const double width = CTLineGetTypographicBounds(line, nullptr, nullptr, nullptr);
        CFRelease(line);
        return static_cast<float>(width);
    }

    void Text(const std::string& text, float x, float y, float size, std::uint32_t color) override
    {
        if (!(color >> 24)) return;
        CTLineRef line = TextLine(text, size, color);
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

    void Draw(CGPathRef path, std::uint32_t fill, std::uint32_t stroke, float line)
    {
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
    }

    // One line in the bold system font; Core Text finds other symbols in
    // other fonts by itself.
    static CTLineRef TextLine(const std::string& text, float size, std::uint32_t color)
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
} // namespace lunaone::apple
