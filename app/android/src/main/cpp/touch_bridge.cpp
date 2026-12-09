// SPDX-License-Identifier: GPL-3.0-only
// The on-screen controller of Android phones and tablets: TouchGamepadView
// forwards its fingers here, draws the shapes it gets back, and the buttons
// and sticks held join those of the controller in hand.
#include "player.hpp"
#include "recording_canvas.hpp"
#include "touch_bridge.hpp"

#include "core/playback_preferences.hpp"
#include "core/runtime_journal.hpp"
#include "input/touch_gamepad.hpp"
#include "input/touch_pad_paint.hpp"

#include <jni.h>

#include <algorithm>
#include <cmath>
#include <mutex>
#include <string>
#include <vector>

namespace
{
using lunanx::input::GamepadState;
using lunanx::input::TouchGamepad;
using lunanx::input::TouchShape;

std::mutex pad_mutex;
GamepadState physical, touch;
TouchGamepad touch_pad;
bool touch_screen = false;
// How far each on-screen stick was pushed during the game, in percent.
int left_peak = 0, right_peak = 0;
// The editor as last drawn, for TouchGamepadView to replay.
lunaone::android::RecordingCanvas editor;

int Percent(std::int16_t x, std::int16_t y)
{
    return static_cast<int>(std::lround(std::min(1.0, std::hypot(x, y) / 32767.0) * 100));
}

// Sends both controllers together. Called with pad_mutex held.
void SendLocked()
{
    lunaone::android::UpdateGamepad(lunanx::input::MergeGamepads(physical, touch));
}
} // namespace

namespace lunaone::android
{
void SetPhysicalGamepad(GamepadState state)
{
    std::lock_guard lock(pad_mutex);
    physical = state;
    SendLocked();
}

bool TouchScreen()
{
    std::lock_guard lock(pad_mutex);
    return touch_screen;
}
} // namespace lunaone::android

extern "C" JNIEXPORT void JNICALL Java_app_lunacore_android_TouchGamepadView_nativeSetTouchScreen(JNIEnv*, jclass,
                                                                                                  jboolean present)
{
    std::lock_guard lock(pad_mutex);
    touch_screen = present;
}

extern "C" JNIEXPORT void JNICALL Java_app_lunacore_android_TouchGamepadView_nativeLayout(
    JNIEnv*, jclass, jfloat width, jfloat height, jfloat left, jfloat top, jfloat right, jfloat bottom, jfloat max_unit)
{
    std::lock_guard lock(pad_mutex);
    touch_pad.Layout(width, height, left, top, right, bottom, max_unit);
    touch = touch_pad.State();
    SendLocked();
}

// action: 0 a finger touches, 1 it moves, 2 it lifts, 3 the system took it;
// `time` in seconds. Returns 1 when the finger landed on a control (or the
// editor is open), 2 when show/hide was pressed, 4 when a button became held
// or « ABC » was tapped (for the tap under the thumb), 8 when the editor
// opened, 16 when Done closed it, after its size, opacities and layout were
// saved in the settings.
extern "C" JNIEXPORT jint JNICALL Java_app_lunacore_android_TouchGamepadView_nativeTouch(
    JNIEnv*, jclass, jint action, jint finger, jfloat x, jfloat y, jdouble time)
{
    std::unique_lock lock(pad_mutex);
    bool keyboard = false;
    const auto before = touch_pad.State();
    const auto id = static_cast<std::uint64_t>(static_cast<std::uint32_t>(finger));
    jint result = 0;
    switch (action)
    {
    case 0:
        result |= touch_pad.Begin(id, x, y, time) ? 1 : 0;
        break;
    case 1:
        touch_pad.Move(id, x, y);
        break;
    case 2:
        touch_pad.Move(id, x, y);
        switch (touch_pad.End(id, time))
        {
        case lunanx::input::TouchEvent::Toggled: result |= 2; break;
        case lunanx::input::TouchEvent::Keyboard:
            result |= 4;
            keyboard = true;
            break;
        case lunanx::input::TouchEvent::EditStarted: result |= 8; break;
        case lunanx::input::TouchEvent::EditFinished:
        {
            result |= 16;
            auto settings = lunanx::LoadPlaybackPreferences();
            settings.touch_size = touch_pad.Size();
            settings.touch_opacity = touch_pad.Opacity();
            settings.touch_toggle_opacity = touch_pad.ToggleOpacity();
            settings.keyboard_button_opacity = touch_pad.KeyboardOpacity();
            settings.touch_layout = touch_pad.SaveLayout();
            if (!lunanx::SavePlaybackPreferences(settings))
                lunanx::LogRuntimeEvent("android", "touch_layout_not_saved", "");
            break;
        }
        case lunanx::input::TouchEvent::None: break;
        }
        break;
    default:
        touch_pad.Drop(id);
        break;
    }
    touch = touch_pad.State();
    left_peak = std::max(left_peak, Percent(touch.left_x, touch.left_y));
    right_peak = std::max(right_peak, Percent(touch.right_x, touch.right_y));
    if ((touch.buttons & ~before.buttons) || (touch.left_trigger && !before.left_trigger) ||
        (touch.right_trigger && !before.right_trigger))
        result |= 4;
    if (touch != before)
        SendLocked();
    // « ABC »: the game's on-screen keyboard opens or closes, once the
    // controller is let go of.
    lock.unlock();
    if (keyboard)
        lunaone::android::ToggleGameKeyboard();
    return result;
}

// Show/hide held down opens the editor without waiting for the finger to lift.
extern "C" JNIEXPORT jboolean JNICALL Java_app_lunacore_android_TouchGamepadView_nativeHold(JNIEnv*, jclass, jdouble time)
{
    std::lock_guard lock(pad_mutex);
    if (!touch_pad.Hold(time))
        return JNI_FALSE;
    touch = touch_pad.State();
    SendLocked();
    return JNI_TRUE;
}

extern "C" JNIEXPORT jboolean JNICALL Java_app_lunacore_android_TouchGamepadView_nativeEditing(JNIEnv*, jclass)
{
    std::lock_guard lock(pad_mutex);
    return touch_pad.Editing() ? JNI_TRUE : JNI_FALSE;
}

// While the editor is open, each frame: a card held to move it, a value
// shown a moment after − or +.
extern "C" JNIEXPORT jboolean JNICALL Java_app_lunacore_android_TouchGamepadView_nativeAnimating(JNIEnv*, jclass)
{
    std::lock_guard lock(pad_mutex);
    return touch_pad.Animating() ? JNI_TRUE : JNI_FALSE;
}

// The editor, drawn whole by the painter the desktops share (its card,
// sliders and icons, the controls under it); nativeEditorTexts then gives
// its texts.
extern "C" JNIEXPORT jintArray JNICALL Java_app_lunacore_android_TouchGamepadView_nativeEditorItems(JNIEnv* env, jclass)
{
    std::lock_guard lock(pad_mutex);
    editor = lunaone::android::RecordingCanvas(env);
    lunanx::input::PaintTouchPad(editor, touch_pad.Shapes(), touch_pad.Unit(),
                                 static_cast<float>(touch_pad.Opacity()) / 100, touch_pad.Visible(), true);
    editor.Detach();
    return editor.ItemArray(env);
}

extern "C" JNIEXPORT jobjectArray JNICALL Java_app_lunacore_android_TouchGamepadView_nativeEditorTexts(JNIEnv* env, jclass)
{
    std::lock_guard lock(pad_mutex);
    return editor.TextArray(env);
}

// The size and layout kept in the settings, for the game about to start.
extern "C" JNIEXPORT void JNICALL Java_app_lunacore_android_TouchGamepadView_nativeConfigure(JNIEnv*, jclass)
{
    const auto settings = lunanx::LoadPlaybackPreferences();
    std::lock_guard lock(pad_mutex);
    // A fresh controller: an editor left open when the last game ended closes
    // without keeping its changes.
    touch_pad = TouchGamepad {};
    touch_pad.SetSize(settings.touch_size);
    touch_pad.SetOpacity(settings.touch_opacity);
    touch_pad.SetKeyboardButton(settings.virtual_keyboard && settings.keyboard_button);
    touch_pad.SetButtonOpacities(settings.touch_toggle_opacity, settings.keyboard_button_opacity);
    touch_pad.LoadLayout(settings.touch_layout);
}

extern "C" JNIEXPORT void JNICALL Java_app_lunacore_android_TouchGamepadView_nativeReset(JNIEnv*, jclass)
{
    std::lock_guard lock(pad_mutex);
    if (left_peak || right_peak)
        lunanx::LogRuntimeEvent("android", "touch_sticks", "left_peak=" + std::to_string(left_peak) +
                                " right_peak=" + std::to_string(right_peak));
    left_peak = right_peak = 0;
    touch_pad.Cancel();
    touch = {};
    physical = {};
}

extern "C" JNIEXPORT jboolean JNICALL Java_app_lunacore_android_TouchGamepadView_nativeVisible(JNIEnv*, jclass)
{
    std::lock_guard lock(pad_mutex);
    return touch_pad.Visible() ? JNI_TRUE : JNI_FALSE;
}

extern "C" JNIEXPORT void JNICALL Java_app_lunacore_android_TouchGamepadView_nativeSetVisible(JNIEnv*, jclass,
                                                                                              jboolean visible)
{
    std::lock_guard lock(pad_mutex);
    touch_pad.SetVisible(visible);
    touch = touch_pad.State();
    SendLocked();
}

// The opacity in percent, which the editor can change.
extern "C" JNIEXPORT void JNICALL Java_app_lunacore_android_TouchGamepadView_nativeSetOpacity(JNIEnv*, jclass, jint percent)
{
    std::lock_guard lock(pad_mutex);
    touch_pad.SetOpacity(percent);
}

extern "C" JNIEXPORT jint JNICALL Java_app_lunacore_android_TouchGamepadView_nativeOpacity(JNIEnv*, jclass)
{
    std::lock_guard lock(pad_mutex);
    return touch_pad.Opacity();
}

extern "C" JNIEXPORT jfloat JNICALL Java_app_lunacore_android_TouchGamepadView_nativeUnit(JNIEnv*, jclass)
{
    std::lock_guard lock(pad_mutex);
    return touch_pad.Unit();
}

// Per shape: kind, x, y, w, h, pressed, knob x, knob y, D-pad bits,
// selected, role (0 control, 1 editor button or text, 2 Done), hidden in
// game, own opacity in percent (show/hide and « ABC ») or -1.
extern "C" JNIEXPORT jfloatArray JNICALL Java_app_lunacore_android_TouchGamepadView_nativeShapes(JNIEnv* env, jclass)
{
    std::vector<float> values;
    {
        std::lock_guard lock(pad_mutex);
        for (const auto& shape : touch_pad.Shapes())
            values.insert(values.end(), {static_cast<float>(shape.kind), shape.x, shape.y, shape.w, shape.h,
                                         shape.pressed ? 1.0f : 0.0f, shape.knob_x, shape.knob_y,
                                         static_cast<float>(shape.dpad), shape.selected ? 1.0f : 0.0f,
                                         static_cast<float>(shape.role), shape.masked ? 1.0f : 0.0f,
                                         static_cast<float>(shape.opacity)});
    }
    auto array = env->NewFloatArray(static_cast<jsize>(values.size()));
    if (array && !values.empty())
        env->SetFloatArrayRegion(array, 0, static_cast<jsize>(values.size()), values.data());
    return array;
}

// The text of each shape, in the order of nativeShapes.
extern "C" JNIEXPORT jobjectArray JNICALL Java_app_lunacore_android_TouchGamepadView_nativeLabels(JNIEnv* env, jclass)
{
    std::vector<std::string> labels;
    {
        std::lock_guard lock(pad_mutex);
        for (const auto& shape : touch_pad.Shapes())
            labels.push_back(shape.label);
    }
    auto array = env->NewObjectArray(static_cast<jsize>(labels.size()), env->FindClass("java/lang/String"), nullptr);
    if (!array)
        return nullptr;
    for (std::size_t i = 0; i < labels.size(); ++i)
    {
        auto text = env->NewStringUTF(labels[i].c_str());
        env->SetObjectArrayElement(array, static_cast<jsize>(i), text);
        env->DeleteLocalRef(text);
    }
    return array;
}

// On or off, and the opacity in percent, as the settings keep them.
extern "C" JNIEXPORT jintArray JNICALL Java_app_lunacore_android_TouchGamepadView_nativePreferences(JNIEnv* env, jclass)
{
    const auto settings = lunanx::LoadPlaybackPreferences();
    const jint values[] = {settings.touch_controls ? 1 : 0, settings.touch_opacity};
    auto array = env->NewIntArray(2);
    if (array)
        env->SetIntArrayRegion(array, 0, 2, values);
    return array;
}
