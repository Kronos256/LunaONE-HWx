// SPDX-License-Identifier: GPL-3.0-only
// What the shared painters draw (ui::PaintGameKeyboard, and the touch
// controller's editor through input::PaintTouchPad), recorded for an Android
// view to replay on its canvas (CanvasReplay.java). Java's own Paint measures
// the text, so that what is fitted here fits there.
#pragma once

#include "input/touch_pad_paint.hpp"

#include <jni.h>

#include <cmath>
#include <cstdint>
#include <initializer_list>
#include <string>
#include <vector>

namespace lunaone::android
{
// Nine ints per item, places and sizes in tenths of a pixel, colours ARGB:
// 0 rounded rectangle: left, top, width, height, radius, fill, stroke, line;
// 1 text: its index in Texts(), centre x, centre y, size, colour;
// 2 circle: centre x, centre y, radius, fill, stroke, line;
// 3 polygon: corners, fill, stroke, line, then two ints (x, y) per corner;
// 4 line: x1, y1, x2, y2, colour, width.
class RecordingCanvas final : public lunanx::input::TouchCanvas
{
  public:
    // With the JNI environment of the calling thread, text is measured in Java.
    explicit RecordingCanvas(JNIEnv* env = nullptr) : env_(env) {}

    void Circle(float x, float y, float radius, std::uint32_t fill, std::uint32_t stroke, float line) override
    {
        Add({2, Tenths(x), Tenths(y), Tenths(radius), Color(fill), Color(stroke), Tenths(line), 0, 0});
    }

    void RoundRect(float left, float top, float width, float height, float radius, std::uint32_t fill,
                   std::uint32_t stroke, float line) override
    {
        Add({0, Tenths(left), Tenths(top), Tenths(width), Tenths(height), Tenths(radius), Color(fill), Color(stroke),
             Tenths(line)});
    }

    void Polygon(const std::vector<float>& points, std::uint32_t fill, std::uint32_t stroke, float line) override
    {
        const auto corners = static_cast<std::int32_t>(points.size() / 2);
        if (corners < 2) return;
        Add({3, corners, Color(fill), Color(stroke), Tenths(line), 0, 0, 0, 0});
        for (std::int32_t i = 0; i < corners * 2; ++i) items_.push_back(Tenths(points[static_cast<std::size_t>(i)]));
    }

    void Line(float x1, float y1, float x2, float y2, std::uint32_t color, float line) override
    {
        Add({4, Tenths(x1), Tenths(y1), Tenths(x2), Tenths(y2), Color(color), Tenths(line), 0, 0});
    }

    float TextWidth(const std::string& text, float size) override
    {
        if (const float measured = Measure(text, size); measured >= 0) return measured;
        // Bold Roboto is about 0.58 of its size wide per character.
        int characters = 0;
        for (const char byte : text)
            if ((static_cast<unsigned char>(byte) & 0xc0) != 0x80) ++characters;
        return characters * size * 0.58f;
    }

    void Text(const std::string& text, float x, float y, float size, std::uint32_t color) override
    {
        Add({1, static_cast<std::int32_t>(texts_.size()), Tenths(x), Tenths(y), Tenths(size), Color(color), 0, 0, 0});
        texts_.push_back(text);
    }

    // Once the native call that paints returns: its environment is gone.
    void Detach()
    {
        env_ = nullptr;
        replay_ = nullptr;
        measure_ = nullptr;
    }

    const std::vector<std::int32_t>& Items() const { return items_; }
    const std::vector<std::string>& Texts() const { return texts_; }

    jintArray ItemArray(JNIEnv* env) const
    {
        auto array = env->NewIntArray(static_cast<jsize>(items_.size()));
        if (array && !items_.empty())
            env->SetIntArrayRegion(array, 0, static_cast<jsize>(items_.size()), items_.data());
        return array;
    }

    jobjectArray TextArray(JNIEnv* env) const
    {
        auto array = env->NewObjectArray(static_cast<jsize>(texts_.size()), env->FindClass("java/lang/String"), nullptr);
        for (std::size_t i = 0; array && i < texts_.size(); ++i)
        {
            auto value = env->NewStringUTF(texts_[i].c_str());
            env->SetObjectArrayElement(array, static_cast<jsize>(i), value);
            env->DeleteLocalRef(value);
        }
        return array;
    }

  private:
    static std::int32_t Tenths(float value) { return static_cast<std::int32_t>(std::lround(value * 10)); }
    static std::int32_t Color(std::uint32_t color) { return static_cast<std::int32_t>(color); }
    void Add(std::initializer_list<std::int32_t> item) { items_.insert(items_.end(), item); }

    // CanvasReplay.measure(text, size), or -1 without Java.
    float Measure(const std::string& text, float size)
    {
        if (!env_) return -1;
        if (!measure_)
        {
            auto local = env_->FindClass("app/lunacore/android/CanvasReplay");
            if (!local || env_->ExceptionCheck())
            {
                env_->ExceptionClear();
                env_ = nullptr;
                return -1;
            }
            replay_ = local;
            measure_ = env_->GetStaticMethodID(replay_, "measure", "(Ljava/lang/String;F)F");
            if (!measure_ || env_->ExceptionCheck())
            {
                env_->ExceptionClear();
                env_ = nullptr;
                return -1;
            }
        }
        auto string = env_->NewStringUTF(text.c_str());
        if (!string)
        {
            env_->ExceptionClear();
            return -1;
        }
        const float width = env_->CallStaticFloatMethod(replay_, measure_, string, static_cast<jfloat>(size));
        env_->DeleteLocalRef(string);
        if (env_->ExceptionCheck())
        {
            env_->ExceptionClear();
            return -1;
        }
        return width;
    }

    JNIEnv* env_ = nullptr;
    // A local reference, valid for the native call that paints.
    jclass replay_ = nullptr;
    jmethodID measure_ = nullptr;
    std::vector<std::int32_t> items_;
    std::vector<std::string> texts_;
};
} // namespace lunaone::android
