// SPDX-License-Identifier: GPL-3.0-only
#pragma once

#include "input/luna_input_encoder.hpp"

#include <windows.h>

#include <array>
#include <string>

namespace lunaone::windows
{
// A Windows key as Luna expects it: the browser's KeyboardEvent.key ("a", "A",
// "Enter", "ArrowUp"…) and its location. False for keys LunaONE keeps, such
// as the Windows keys, and for dead keys, which type nothing by themselves.
// The keys at the W, A, S and D places of the keyboard layout in use ("z",
// "q", "s", "d" on a French one): each arrow also holds its key in game.
inline std::array<std::string, 4> ArrowMovementKeys()
{
    std::array<std::string, 4> keys {"w", "a", "s", "d"};
    const UINT scancodes[] = {0x11, 0x1E, 0x1F, 0x20};
    const HKL layout = GetKeyboardLayout(0);
    BYTE state[256] {};
    for (std::size_t i = 0; i < keys.size(); ++i)
    {
        const UINT vk = MapVirtualKeyExW(scancodes[i], MAPVK_VSC_TO_VK, layout);
        wchar_t text[8] {};
        // Flag 4: leave the keyboard state alone, so dead keys keep working.
        if (!vk || ToUnicodeEx(vk, scancodes[i], state, text, 8, 4, layout) != 1 || text[0] < 0x20 || text[0] == 0x7f)
            continue;
        char utf8[16] {};
        const int bytes = WideCharToMultiByte(CP_UTF8, 0, text, 1, utf8, sizeof utf8, nullptr, nullptr);
        if (bytes > 0)
            keys[i] = std::string(utf8, static_cast<std::size_t>(bytes));
    }
    return keys;
}

inline bool LunaKey(WPARAM vk, LPARAM lparam, std::string& key, lunanx::input::KeyLocation& location)
{
    using lunanx::input::KeyLocation;
    const bool extended = (lparam >> 24) & 1;
    const UINT scancode = (lparam >> 16) & 0xff;
    location = KeyLocation::Standard;
    switch (vk)
    {
    case VK_SHIFT:
        key = "Shift";
        location = MapVirtualKeyW(scancode, MAPVK_VSC_TO_VK_EX) == VK_RSHIFT ? KeyLocation::Right : KeyLocation::Left;
        return true;
    case VK_CONTROL: key = "Control"; location = extended ? KeyLocation::Right : KeyLocation::Left; return true;
    case VK_MENU: key = "Alt"; location = extended ? KeyLocation::Right : KeyLocation::Left; return true;
    case VK_LWIN: case VK_RWIN: return false;
    case VK_RETURN: key = "Enter"; location = extended ? KeyLocation::Numpad : KeyLocation::Standard; return true;
    case VK_TAB: key = "Tab"; return true;
    case VK_SPACE: key = " "; return true;
    case VK_BACK: key = "Backspace"; return true;
    case VK_ESCAPE: key = "Escape"; return true;
    case VK_CAPITAL: key = "CapsLock"; return true;
    case VK_NUMLOCK: key = "NumLock"; return true;
    case VK_SCROLL: key = "ScrollLock"; return true;
    case VK_PAUSE: key = "Pause"; return true;
    case VK_SNAPSHOT: key = "PrintScreen"; return true;
    case VK_APPS: key = "ContextMenu"; return true;
    case VK_MULTIPLY: key = "*"; location = KeyLocation::Numpad; return true;
    case VK_ADD: key = "+"; location = KeyLocation::Numpad; return true;
    case VK_SUBTRACT: key = "-"; location = KeyLocation::Numpad; return true;
    case VK_DECIMAL: key = "."; location = KeyLocation::Numpad; return true;
    case VK_DIVIDE: key = "/"; location = KeyLocation::Numpad; return true;
    default: break;
    }
    if (vk >= VK_NUMPAD0 && vk <= VK_NUMPAD9)
    {
        key = std::string(1, static_cast<char>('0' + (vk - VK_NUMPAD0)));
        location = KeyLocation::Numpad;
        return true;
    }
    if (vk >= VK_F1 && vk <= VK_F24)
    {
        key = "F" + std::to_string(vk - VK_F1 + 1);
        return true;
    }
    // Navigation keys; without the extended bit they come from the keypad.
    const char* navigation = nullptr;
    switch (vk)
    {
    case VK_LEFT: navigation = "ArrowLeft"; break;
    case VK_RIGHT: navigation = "ArrowRight"; break;
    case VK_UP: navigation = "ArrowUp"; break;
    case VK_DOWN: navigation = "ArrowDown"; break;
    case VK_HOME: navigation = "Home"; break;
    case VK_END: navigation = "End"; break;
    case VK_PRIOR: navigation = "PageUp"; break;
    case VK_NEXT: navigation = "PageDown"; break;
    case VK_INSERT: navigation = "Insert"; break;
    case VK_DELETE: navigation = "Delete"; break;
    case VK_CLEAR: navigation = "Clear"; break;
    default: break;
    }
    if (navigation)
    {
        key = navigation;
        location = extended ? KeyLocation::Standard : KeyLocation::Numpad;
        return true;
    }
    // A printed key: the character the layout types with Shift, without Ctrl
    // or Alt, as Luna's web client sends letters typed with Alt. AltGr (right
    // Alt) keeps its characters, such as @ on a French keyboard.
    BYTE state[256] {};
    if (!GetKeyboardState(state))
        return false;
    if (!(state[VK_RMENU] & 0x80))
        state[VK_CONTROL] = state[VK_LCONTROL] = state[VK_RCONTROL] = state[VK_MENU] = state[VK_LMENU] = 0;
    wchar_t text[8] {};
    // Flag 4: leave the keyboard state alone, so dead keys keep working.
    const int length = ToUnicodeEx(static_cast<UINT>(vk), scancode, state, text, 8, 4, GetKeyboardLayout(0));
    if (length <= 0 || text[0] < 0x20 || text[0] == 0x7f)
        return false;
    char utf8[32] {};
    const int bytes = WideCharToMultiByte(CP_UTF8, 0, text, length, utf8, sizeof utf8, nullptr, nullptr);
    if (bytes <= 0)
        return false;
    key.assign(utf8, static_cast<std::size_t>(bytes));
    return true;
}

// Ctrl+Alt+Shift with a letter: LunaONE's own shortcuts while a game has the keyboard.
inline bool IsLunaShortcut(WPARAM vk, char letter)
{
    return vk == static_cast<WPARAM>(letter - 'a' + 'A') && (GetKeyState(VK_CONTROL) & 0x8000) &&
           (GetKeyState(VK_MENU) & 0x8000) && (GetKeyState(VK_SHIFT) & 0x8000);
}
} // namespace lunaone::windows
