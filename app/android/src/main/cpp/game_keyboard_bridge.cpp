// SPDX-License-Identifier: GPL-3.0-only
// The on-screen keyboard over an Android game: ui::PaintGameKeyboard draws
// into a list of rectangles and texts that GameKeyboardView replays on its
// canvas, and a finger on a key types it.
#include "player.hpp"

#include "input/controller_labels.hpp"

#include <jni.h>

#include <cmath>
#include <string>
#include <vector>

namespace
{
// Nine ints per item: 0 (rectangle), x, y, width, height, radius (tenths of a
// pixel), fill, stroke (ARGB), line (tenths); or 1 (text), its index, centre
// x, centre y, size (tenths), colour, 0, 0, 0.
class RecordingCanvas
{
  public:
    void RoundRect(float left, float top, float width, float height, float radius, std::uint32_t fill,
                   std::uint32_t stroke, float line)
    {
        items_.insert(items_.end(), {0, Tenths(left), Tenths(top), Tenths(width), Tenths(height), Tenths(radius),
                                     static_cast<std::int32_t>(fill), static_cast<std::int32_t>(stroke), Tenths(line)});
    }

    // Bold Roboto is about 0.58 of its size wide per character; the view
    // measures exactly when it draws.
    float TextWidth(const std::string& text, float size) const
    {
        int characters = 0;
        for (const char byte : text)
            if ((static_cast<unsigned char>(byte) & 0xc0) != 0x80) ++characters;
        return characters * size * 0.58f;
    }

    void Text(const std::string& text, float x, float y, float size, std::uint32_t color)
    {
        items_.insert(items_.end(), {1, static_cast<std::int32_t>(texts_.size()), Tenths(x), Tenths(y), Tenths(size),
                                     static_cast<std::int32_t>(color), 0, 0, 0});
        texts_.push_back(text);
    }

    const std::vector<std::int32_t>& Items() const { return items_; }
    const std::vector<std::string>& Texts() const { return texts_; }

  private:
    static std::int32_t Tenths(float value) { return static_cast<std::int32_t>(std::lround(value * 10)); }

    std::vector<std::int32_t> items_;
    std::vector<std::string> texts_;
};

RecordingCanvas recorded;
} // namespace

extern "C" JNIEXPORT jlong JNICALL Java_app_lunacore_android_GameKeyboardView_nativeRevision(JNIEnv*, jclass)
{
    return static_cast<jlong>(lunaone::android::GameKeyboardRevision());
}

// Draws the keyboard for a view of width × height pixels; false when it is closed.
extern "C" JNIEXPORT jboolean JNICALL Java_app_lunacore_android_GameKeyboardView_nativePaint(
    JNIEnv*, jclass, jfloat width, jfloat height, jfloat max_unit, jint vendor)
{
    recorded = {};
    const auto keyboard =
        lunaone::android::GameKeyboard(lunanx::input::ControllerFamilyFromVendor(static_cast<unsigned>(vendor)));
    if (!keyboard) return JNI_FALSE;
    lunanx::ui::PaintGameKeyboard(recorded, *keyboard, width, height, max_unit);
    return JNI_TRUE;
}

extern "C" JNIEXPORT jintArray JNICALL Java_app_lunacore_android_GameKeyboardView_nativeItems(JNIEnv* env, jclass)
{
    const auto& items = recorded.Items();
    auto array = env->NewIntArray(static_cast<jsize>(items.size()));
    if (array && !items.empty()) env->SetIntArrayRegion(array, 0, static_cast<jsize>(items.size()), items.data());
    return array;
}

extern "C" JNIEXPORT jobjectArray JNICALL Java_app_lunacore_android_GameKeyboardView_nativeTexts(JNIEnv* env, jclass)
{
    const auto& texts = recorded.Texts();
    auto array = env->NewObjectArray(static_cast<jsize>(texts.size()), env->FindClass("java/lang/String"), nullptr);
    for (std::size_t i = 0; array && i < texts.size(); ++i)
    {
        auto value = env->NewStringUTF(texts[i].c_str());
        env->SetObjectArrayElement(array, static_cast<jsize>(i), value);
        env->DeleteLocalRef(value);
    }
    return array;
}

extern "C" JNIEXPORT jboolean JNICALL Java_app_lunacore_android_GameKeyboardView_nativeTap(
    JNIEnv*, jclass, jfloat x, jfloat y, jfloat width, jfloat height, jfloat max_unit)
{
    return lunaone::android::TapGameKeyboard(x, y, width, height, max_unit) ? JNI_TRUE : JNI_FALSE;
}
