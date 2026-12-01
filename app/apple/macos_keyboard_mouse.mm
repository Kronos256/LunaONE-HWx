// SPDX-License-Identifier: GPL-3.0-only
#include "macos_keyboard_mouse.hpp"

#import <Carbon/Carbon.h>
#import <IOKit/hidsystem/IOLLEvent.h>

#include <cctype>

namespace lunaone::apple
{
namespace
{
using lunanx::input::KeyLocation;

struct NamedKey
{
    unsigned short code;
    const char* key;
};

// Keys that do not type a character, by their position on the keyboard.
constexpr NamedKey kNamedKeys[] = {
    {kVK_Return, "Enter"}, {kVK_Tab, "Tab"}, {kVK_Space, " "}, {kVK_Delete, "Backspace"},
    {kVK_Escape, "Escape"}, {kVK_ForwardDelete, "Delete"}, {kVK_Help, "Insert"},
    {kVK_Home, "Home"}, {kVK_End, "End"}, {kVK_PageUp, "PageUp"}, {kVK_PageDown, "PageDown"},
    {kVK_LeftArrow, "ArrowLeft"}, {kVK_RightArrow, "ArrowRight"}, {kVK_UpArrow, "ArrowUp"},
    {kVK_DownArrow, "ArrowDown"},
    {kVK_F1, "F1"}, {kVK_F2, "F2"}, {kVK_F3, "F3"}, {kVK_F4, "F4"}, {kVK_F5, "F5"}, {kVK_F6, "F6"},
    {kVK_F7, "F7"}, {kVK_F8, "F8"}, {kVK_F9, "F9"}, {kVK_F10, "F10"}, {kVK_F11, "F11"}, {kVK_F12, "F12"},
    {kVK_F13, "F13"}, {kVK_F14, "F14"}, {kVK_F15, "F15"}, {kVK_F16, "F16"}, {kVK_F17, "F17"},
    {kVK_F18, "F18"}, {kVK_F19, "F19"}, {kVK_F20, "F20"},
};

bool IsKeypad(unsigned short code)
{
    switch (code)
    {
    case kVK_ANSI_KeypadDecimal: case kVK_ANSI_KeypadMultiply: case kVK_ANSI_KeypadPlus:
    case kVK_ANSI_KeypadClear: case kVK_ANSI_KeypadDivide: case kVK_ANSI_KeypadEnter:
    case kVK_ANSI_KeypadMinus: case kVK_ANSI_KeypadEquals:
    case kVK_ANSI_Keypad0: case kVK_ANSI_Keypad1: case kVK_ANSI_Keypad2: case kVK_ANSI_Keypad3:
    case kVK_ANSI_Keypad4: case kVK_ANSI_Keypad5: case kVK_ANSI_Keypad6: case kVK_ANSI_Keypad7:
    case kVK_ANSI_Keypad8: case kVK_ANSI_Keypad9:
        return true;
    default:
        return false;
    }
}
} // namespace

bool LunaKey(NSEvent* event, std::string& key, KeyLocation& location)
{
    const unsigned short code = event.keyCode;
    location = IsKeypad(code) ? KeyLocation::Numpad : KeyLocation::Standard;
    if (code == kVK_ANSI_KeypadEnter)
    {
        key = "Enter";
        return true;
    }
    if (code == kVK_ANSI_KeypadClear)
    {
        key = "NumLock";
        return true;
    }
    for (const auto& named : kNamedKeys)
        if (named.code == code)
        {
            key = named.key;
            return true;
        }
    // Printed keys: the character with Shift applied, without Option or
    // Control, as Luna's web client sends letters typed with Alt.
    NSString* characters = event.charactersIgnoringModifiers;
    if (characters.length == 0)
        return false;
    const unichar first = [characters characterAtIndex:0];
    if (first < 0x20 || first == 0x7f || (first >= 0xf700 && first <= 0xf8ff))
        return false;
    key = characters.UTF8String ?: "";
    return !key.empty();
}

bool LunaModifier(NSEvent* event, std::string& key, KeyLocation& location, bool& down)
{
    const NSUInteger flags = event.modifierFlags;
    switch (event.keyCode)
    {
    case kVK_Shift: key = "Shift"; location = KeyLocation::Left; down = flags & NX_DEVICELSHIFTKEYMASK; return true;
    case kVK_RightShift: key = "Shift"; location = KeyLocation::Right; down = flags & NX_DEVICERSHIFTKEYMASK; return true;
    case kVK_Control: key = "Control"; location = KeyLocation::Left; down = flags & NX_DEVICELCTLKEYMASK; return true;
    case kVK_RightControl: key = "Control"; location = KeyLocation::Right; down = flags & NX_DEVICERCTLKEYMASK; return true;
    case kVK_Option: key = "Alt"; location = KeyLocation::Left; down = flags & NX_DEVICELALTKEYMASK; return true;
    case kVK_RightOption: key = "Alt"; location = KeyLocation::Right; down = flags & NX_DEVICERALTKEYMASK; return true;
    case kVK_CapsLock: key = "CapsLock"; location = KeyLocation::Standard; down = flags & NSEventModifierFlagCapsLock; return true;
    default: return false;
    }
}

int LunaMouseButton(NSEvent* event)
{
    switch (event.type)
    {
    case NSEventTypeLeftMouseDown: case NSEventTypeLeftMouseUp: return lunanx::input::kMouseLeft;
    case NSEventTypeRightMouseDown: case NSEventTypeRightMouseUp: return lunanx::input::kMouseRight;
    case NSEventTypeOtherMouseDown: case NSEventTypeOtherMouseUp:
        switch (event.buttonNumber)
        {
        case 2: return lunanx::input::kMouseMiddle;
        case 3: return lunanx::input::kMouseBack;
        case 4: return lunanx::input::kMouseForward;
        default: return 0;
        }
    default: return 0;
    }
}

std::array<std::string, 4> ArrowMovementKeys()
{
    std::array<std::string, 4> keys {"w", "a", "s", "d"};
    TISInputSourceRef source = TISCopyCurrentKeyboardLayoutInputSource();
    if (!source)
        return keys;
    const auto data = static_cast<CFDataRef>(TISGetInputSourceProperty(source, kTISPropertyUnicodeKeyLayoutData));
    const auto* layout = data ? reinterpret_cast<const UCKeyboardLayout*>(CFDataGetBytePtr(data)) : nullptr;
    const UInt16 places[] = {kVK_ANSI_W, kVK_ANSI_A, kVK_ANSI_S, kVK_ANSI_D};
    for (std::size_t i = 0; i < keys.size() && layout; ++i)
    {
        UInt32 dead = 0;
        UniChar text[4] {};
        UniCharCount length = 0;
        if (UCKeyTranslate(layout, places[i], kUCKeyActionDown, 0, LMGetKbdType(), kUCKeyTranslateNoDeadKeysBit, &dead,
                           4, &length, text) != noErr || length != 1 || text[0] < 0x20 || text[0] == 0x7f)
            continue;
        NSString* typed = [[NSString stringWithCharacters:text length:length] lowercaseString];
        if (typed.UTF8String && *typed.UTF8String)
            keys[i] = typed.UTF8String;
    }
    CFRelease(source);
    return keys;
}

bool IsLunaShortcut(NSEvent* event, char letter)
{
    constexpr NSEventModifierFlags chord = NSEventModifierFlagControl | NSEventModifierFlagOption | NSEventModifierFlagShift;
    const auto modifiers = event.modifierFlags & NSEventModifierFlagDeviceIndependentFlagsMask &
                           ~(NSEventModifierFlagFunction | NSEventModifierFlagNumericPad | NSEventModifierFlagCapsLock);
    NSString* characters = event.charactersIgnoringModifiers;
    return modifiers == chord && characters.length == 1 &&
           std::tolower(static_cast<unsigned char>([characters characterAtIndex:0])) == letter;
}
} // namespace lunaone::apple
