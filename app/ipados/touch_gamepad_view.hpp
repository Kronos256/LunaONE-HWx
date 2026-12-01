// SPDX-License-Identifier: GPL-3.0-only
// The on-screen controller over the game picture (input/touch_gamepad.hpp),
// drawn with one layer per control so that a finger moves only what it touches.
#pragma once

#include "input/luna_input_encoder.hpp"

#import <UIKit/UIKit.h>
#include <functional>

@interface LunaTouchGamepadView : UIView
// Called on the main thread whenever the buttons or sticks held change.
- (void)setStateHandler:(std::function<void(const lunanx::input::GamepadState&)>)handler;
// Called when the show/hide button changed the visibility.
- (void)setToggleHandler:(std::function<void(bool visible)>)handler;
@property(nonatomic, readonly) BOOL controlsVisible;
// Shows or hides the controls; the show/hide button stays. Hiding lets go of
// every button and stick.
- (void)setControlsVisible:(BOOL)visible;
// 0.05 to 1: how much of the game shows through the controls. The show/hide
// button stays faintly visible, so it can always be found.
- (void)setControlsOpacity:(CGFloat)opacity;
@end
