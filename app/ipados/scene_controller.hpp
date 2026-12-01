// SPDX-License-Identifier: GPL-3.0-only
#pragma once

#import <UIKit/UIKit.h>

// The library of the iPhone and iPad: the same screen as on Google TV,
// Windows, Linux and the Mac (ui/library_scene.hpp), sign-in included.
@interface LunaSceneController : UIViewController
- (instancetype)initWithStorageError:(NSString*)error;
@end
