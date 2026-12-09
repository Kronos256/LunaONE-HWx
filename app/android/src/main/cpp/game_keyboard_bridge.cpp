// SPDX-License-Identifier: GPL-3.0-only
// The on-screen keyboard over an Android game: ui::PaintGameKeyboard draws
// into a RecordingCanvas that GameKeyboardView replays on its canvas. A finger
// (or a click) on a key types it, − and + change its size and opacity, held
// 3 s beside the keys it moves the keyboard.
#include "player.hpp"
#include "recording_canvas.hpp"

#include "input/controller_labels.hpp"

#include <jni.h>

namespace
{
lunaone::android::RecordingCanvas recorded;
} // namespace

extern "C" JNIEXPORT jlong JNICALL Java_app_lunacore_android_GameKeyboardView_nativeRevision(JNIEnv*, jclass)
{
    return static_cast<jlong>(lunaone::android::GameKeyboardRevision());
}

// Draws the keyboard for a view of width × height pixels; false when it is closed.
extern "C" JNIEXPORT jboolean JNICALL Java_app_lunacore_android_GameKeyboardView_nativePaint(
    JNIEnv* env, jclass, jfloat width, jfloat height, jfloat max_unit, jint vendor)
{
    recorded = lunaone::android::RecordingCanvas(env);
    const auto keyboard =
        lunaone::android::GameKeyboard(lunanx::input::ControllerFamilyFromVendor(static_cast<unsigned>(vendor)));
    if (!keyboard)
    {
        recorded.Detach();
        return JNI_FALSE;
    }
    lunanx::ui::PaintGameKeyboard(recorded, *keyboard, width, height, max_unit);
    recorded.Detach();
    return JNI_TRUE;
}

extern "C" JNIEXPORT jintArray JNICALL Java_app_lunacore_android_GameKeyboardView_nativeItems(JNIEnv* env, jclass)
{
    return recorded.ItemArray(env);
}

extern "C" JNIEXPORT jobjectArray JNICALL Java_app_lunacore_android_GameKeyboardView_nativeTexts(JNIEnv* env, jclass)
{
    return recorded.TextArray(env);
}

// phase: 0 a finger lands (true when on the keyboard), 1 it moves, 2 it
// lifts, 3 the system took it.
extern "C" JNIEXPORT jboolean JNICALL Java_app_lunacore_android_GameKeyboardView_nativeTouch(
    JNIEnv*, jclass, jint phase, jlong finger, jfloat x, jfloat y, jfloat width, jfloat height, jfloat max_unit)
{
    return lunaone::android::TouchGameKeyboard(phase, static_cast<std::uint64_t>(finger), x, y, width, height, max_unit)
               ? JNI_TRUE
               : JNI_FALSE;
}
