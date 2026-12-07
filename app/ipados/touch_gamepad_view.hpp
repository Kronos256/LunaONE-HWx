// SPDX-License-Identifier: GPL-3.0-only
// The on-screen controller over the game picture (input/touch_gamepad.hpp),
// drawn with one layer per control so that a finger moves only what it touches.
#pragma once

#include "input/luna_input_encoder.hpp"

#import <UIKit/UIKit.h>
#include <functional>
#include <string>

@interface LunaTouchGamepadView : UIView
// Called on the main thread whenever the buttons or sticks held change.
- (void)setStateHandler:(std::function<void(const lunanx::input::GamepadState&)>)handler;
// Called when the show/hide button changed the visibility.
- (void)setToggleHandler:(std::function<void(bool visible)>)handler;
// Called when « ABC » was tapped: open or close the on-screen keyboard.
- (void)setKeyboardHandler:(std::function<void()>)handler;
// Called when Done closes the editor (show/hide or « ABC » held down), with
// the size, the opacities and the layout to keep in the settings.
- (void)setLayoutHandler:(std::function<void(int size, int opacity, int toggle_opacity, int keyboard_opacity,
                                             const std::string& layout)>)handler;
// The size setting (percent) and the layout chosen in the editor; the
// « ABC » button and the opacities of the two buttons come from the settings.
- (void)setControlsSize:(int)percent layout:(const std::string&)layout;
@property(nonatomic, readonly) BOOL controlsVisible;
// Shows or hides the controls; the show/hide button stays. Hiding lets go of
// every button and stick.
- (void)setControlsVisible:(BOOL)visible;
// 0.05 to 1: how much of the game shows through the controls. Show/hide and
// « ABC » have their own opacities, from the settings.
- (void)setControlsOpacity:(CGFloat)opacity;
@end
