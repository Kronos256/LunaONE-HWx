// SPDX-License-Identifier: GPL-3.0-only
// The on-screen keyboard over a game on the Mac, iPhone and iPad: a
// transparent view drawing ui::PaintGameKeyboard with Core Graphics. On a
// touch screen, a finger on a key types it.
#pragma once

#include "ui/game_keyboard.hpp"

#include <TargetConditionals.h>
#include <functional>
#include <optional>

#if TARGET_OS_OSX
#import <AppKit/AppKit.h>
@interface LunaGameKeyboardView : NSView
#else
#import <UIKit/UIKit.h>
@interface LunaGameKeyboardView : UIView
#endif
// Shows the keyboard, or hides the view when there is none.
- (void)showKeyboard:(const std::optional<lunanx::ui::GameKeyboardView>&)keyboard;
// A finger on the keyboard: its place in the view and the view's size. Not
// set, the view lets every touch through.
@property(nonatomic) std::function<void(float x, float y, float width, float height)> tap;
@end
