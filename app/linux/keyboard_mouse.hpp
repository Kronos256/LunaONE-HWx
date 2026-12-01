// SPDX-License-Identifier: GPL-3.0-only
#pragma once

#include "input/luna_input_encoder.hpp"

#include <gdk/gdk.h>
#include <gdk/gdkkeysyms.h>

#include <array>
#include <string>

namespace lunaone::linux_desktop
{
// A GTK key as Luna expects it: the browser's KeyboardEvent.key ("a", "A",
// "Enter", "ArrowUp"…) and its location. False for keys LunaONE keeps, such
// as Super, and for dead keys, which type nothing by themselves.
inline bool LunaKey(const GdkEventKey* event, std::string& key, lunanx::input::KeyLocation& location)
{
    using lunanx::input::KeyLocation;
    location = KeyLocation::Standard;
    const guint keyval = event->keyval;
    struct Named { guint keyval; const char* key; KeyLocation location; };
    static constexpr Named named[] = {
        {GDK_KEY_Return, "Enter", KeyLocation::Standard}, {GDK_KEY_KP_Enter, "Enter", KeyLocation::Numpad},
        {GDK_KEY_Tab, "Tab", KeyLocation::Standard}, {GDK_KEY_ISO_Left_Tab, "Tab", KeyLocation::Standard},
        {GDK_KEY_space, " ", KeyLocation::Standard}, {GDK_KEY_BackSpace, "Backspace", KeyLocation::Standard},
        {GDK_KEY_Escape, "Escape", KeyLocation::Standard}, {GDK_KEY_Delete, "Delete", KeyLocation::Standard},
        {GDK_KEY_Insert, "Insert", KeyLocation::Standard}, {GDK_KEY_Home, "Home", KeyLocation::Standard},
        {GDK_KEY_End, "End", KeyLocation::Standard}, {GDK_KEY_Page_Up, "PageUp", KeyLocation::Standard},
        {GDK_KEY_Page_Down, "PageDown", KeyLocation::Standard}, {GDK_KEY_Left, "ArrowLeft", KeyLocation::Standard},
        {GDK_KEY_Right, "ArrowRight", KeyLocation::Standard}, {GDK_KEY_Up, "ArrowUp", KeyLocation::Standard},
        {GDK_KEY_Down, "ArrowDown", KeyLocation::Standard},
        {GDK_KEY_Shift_L, "Shift", KeyLocation::Left}, {GDK_KEY_Shift_R, "Shift", KeyLocation::Right},
        {GDK_KEY_Control_L, "Control", KeyLocation::Left}, {GDK_KEY_Control_R, "Control", KeyLocation::Right},
        {GDK_KEY_Alt_L, "Alt", KeyLocation::Left}, {GDK_KEY_Alt_R, "Alt", KeyLocation::Right},
        // AltGr is the right Alt key on Luna's Windows cloud PC.
        {GDK_KEY_ISO_Level3_Shift, "Alt", KeyLocation::Right},
        {GDK_KEY_Caps_Lock, "CapsLock", KeyLocation::Standard}, {GDK_KEY_Num_Lock, "NumLock", KeyLocation::Standard},
        {GDK_KEY_Scroll_Lock, "ScrollLock", KeyLocation::Standard}, {GDK_KEY_Pause, "Pause", KeyLocation::Standard},
        {GDK_KEY_Print, "PrintScreen", KeyLocation::Standard}, {GDK_KEY_Menu, "ContextMenu", KeyLocation::Standard},
        {GDK_KEY_KP_Home, "Home", KeyLocation::Numpad}, {GDK_KEY_KP_End, "End", KeyLocation::Numpad},
        {GDK_KEY_KP_Page_Up, "PageUp", KeyLocation::Numpad}, {GDK_KEY_KP_Page_Down, "PageDown", KeyLocation::Numpad},
        {GDK_KEY_KP_Left, "ArrowLeft", KeyLocation::Numpad}, {GDK_KEY_KP_Right, "ArrowRight", KeyLocation::Numpad},
        {GDK_KEY_KP_Up, "ArrowUp", KeyLocation::Numpad}, {GDK_KEY_KP_Down, "ArrowDown", KeyLocation::Numpad},
        {GDK_KEY_KP_Insert, "Insert", KeyLocation::Numpad}, {GDK_KEY_KP_Delete, "Delete", KeyLocation::Numpad},
        {GDK_KEY_KP_Begin, "Clear", KeyLocation::Numpad},
        {GDK_KEY_KP_Multiply, "*", KeyLocation::Numpad}, {GDK_KEY_KP_Add, "+", KeyLocation::Numpad},
        {GDK_KEY_KP_Subtract, "-", KeyLocation::Numpad}, {GDK_KEY_KP_Divide, "/", KeyLocation::Numpad},
        {GDK_KEY_KP_Decimal, ".", KeyLocation::Numpad}, {GDK_KEY_KP_Separator, ",", KeyLocation::Numpad},
    };
    for (const auto& entry : named)
        if (entry.keyval == keyval)
        {
            key = entry.key;
            location = entry.location;
            return true;
        }
    if (keyval >= GDK_KEY_KP_0 && keyval <= GDK_KEY_KP_9)
    {
        key = std::string(1, static_cast<char>('0' + (keyval - GDK_KEY_KP_0)));
        location = KeyLocation::Numpad;
        return true;
    }
    if (keyval >= GDK_KEY_F1 && keyval <= GDK_KEY_F24)
    {
        key = "F" + std::to_string(keyval - GDK_KEY_F1 + 1);
        return true;
    }
    // A printed key: the character GTK typed, Shift and AltGr included.
    const gunichar character = gdk_keyval_to_unicode(keyval);
    if (character < 0x20 || character == 0x7f)
        return false;
    char utf8[8] {};
    const int length = g_unichar_to_utf8(character, utf8);
    key.assign(utf8, static_cast<std::size_t>(length));
    return true;
}

// Ctrl+Alt+Shift with a letter: LunaONE's own shortcuts while a game has the keyboard.
// The keys at the W, A, S and D places of the keyboard layout in use ("z",
// "q", "s", "d" on a French one): each arrow also holds its key in game.
inline std::array<std::string, 4> ArrowMovementKeys()
{
    std::array<std::string, 4> keys {"w", "a", "s", "d"};
    GdkDisplay* display = gdk_display_get_default();
    GdkKeymap* keymap = display ? gdk_keymap_get_for_display(display) : nullptr;
    // Hardware key codes of W, A, S and D (evdev + 8).
    const guint places[] = {25, 38, 39, 40};
    for (std::size_t i = 0; i < keys.size() && keymap; ++i)
    {
        guint keyval = 0;
        if (!gdk_keymap_translate_keyboard_state(keymap, places[i], static_cast<GdkModifierType>(0), 0, &keyval, nullptr,
                                                 nullptr, nullptr))
            continue;
        const gunichar character = gdk_keyval_to_unicode(gdk_keyval_to_lower(keyval));
        if (character < 0x20 || character == 0x7f)
            continue;
        char text[8] {};
        const int length = g_unichar_to_utf8(character, text);
        if (length > 0)
            keys[i] = std::string(text, static_cast<std::size_t>(length));
    }
    return keys;
}

inline bool IsLunaShortcut(const GdkEventKey* event, char letter)
{
    constexpr guint chord = GDK_CONTROL_MASK | GDK_MOD1_MASK | GDK_SHIFT_MASK;
    return (event->state & chord) == chord && gdk_keyval_to_lower(event->keyval) == static_cast<guint>(letter);
}

// Luna's number for a GTK mouse button: 1 left, 2 middle, 3 right, 4 back, 5 forward.
inline int LunaMouseButton(guint button)
{
    switch (button)
    {
    case 1: return lunanx::input::kMouseLeft;
    case 2: return lunanx::input::kMouseMiddle;
    case 3: return lunanx::input::kMouseRight;
    case 8: return lunanx::input::kMouseBack;
    case 9: return lunanx::input::kMouseForward;
    default: return 0;
    }
}
} // namespace lunaone::linux_desktop
