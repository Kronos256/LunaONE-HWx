// SPDX-License-Identifier: GPL-3.0-only
// The on-screen controller of Android phones and tablets: TouchGamepadView
// forwards its fingers here, draws the shapes it gets back, and the buttons
// and sticks held join those of the controller in hand.
#include "player.hpp"
#include "touch_bridge.hpp"

#include "core/playback_preferences.hpp"
#include "core/runtime_journal.hpp"
#include "input/touch_gamepad.hpp"

#include <jni.h>

#include <algorithm>
#include <array>
#include <cmath>
#include <mutex>
#include <string>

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

int Percent(std::int16_t x, std::int16_t y)
{
    return static_cast<int>(std::lround(std::min(1.0, std::hypot(x, y) / 32767.0) * 100));
}

// The labels by number, in the order of TouchGamepadView.LABELS.
constexpr std::array<const char*, 14> kLabels = {"", "LT", "LB", "RT", "RB", "LS", "RS", "K", "<", ">", "A", "B", "X", "Y"};

float LabelNumber(const std::string& label)
{
    for (std::size_t i = 0; i < kLabels.size(); ++i)
        if (label == kLabels[i])
            return static_cast<float>(i);
    return 0;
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

// action: 0 a finger touches, 1 it moves, 2 it lifts, 3 the system took it.
// Returns 1 when the finger landed on a control, 2 when show/hide was
// pressed, 4 when a button became held (for the tap under the thumb).
extern "C" JNIEXPORT jint JNICALL Java_app_lunacore_android_TouchGamepadView_nativeTouch(
    JNIEnv*, jclass, jint action, jint finger, jfloat x, jfloat y)
{
    std::lock_guard lock(pad_mutex);
    const auto before = touch_pad.State();
    const auto id = static_cast<std::uint64_t>(static_cast<std::uint32_t>(finger));
    jint result = 0;
    switch (action)
    {
    case 0:
        result |= touch_pad.Begin(id, x, y) ? 1 : 0;
        break;
    case 1:
        touch_pad.Move(id, x, y);
        break;
    case 2:
        touch_pad.Move(id, x, y);
        result |= touch_pad.End(id) ? 2 : 0;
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
    return result;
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

extern "C" JNIEXPORT jfloat JNICALL Java_app_lunacore_android_TouchGamepadView_nativeUnit(JNIEnv*, jclass)
{
    std::lock_guard lock(pad_mutex);
    return touch_pad.Unit();
}

// Per shape: kind, x, y, w, h, pressed, knob x, knob y, D-pad bits, label number.
extern "C" JNIEXPORT jfloatArray JNICALL Java_app_lunacore_android_TouchGamepadView_nativeShapes(JNIEnv* env, jclass)
{
    std::vector<float> values;
    {
        std::lock_guard lock(pad_mutex);
        for (const auto& shape : touch_pad.Shapes())
            values.insert(values.end(), {static_cast<float>(shape.kind), shape.x, shape.y, shape.w, shape.h,
                                         shape.pressed ? 1.0f : 0.0f, shape.knob_x, shape.knob_y,
                                         static_cast<float>(shape.dpad), LabelNumber(shape.label)});
    }
    auto array = env->NewFloatArray(static_cast<jsize>(values.size()));
    if (array && !values.empty())
        env->SetFloatArrayRegion(array, 0, static_cast<jsize>(values.size()), values.data());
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
