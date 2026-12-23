#pragma once

#include <string>

namespace core {

// Platform-neutral hotkey description (parsed from strings like "Ctrl+Shift+A").
struct HotkeySpec {
    unsigned int modifiers = 0; // bit 0 Ctrl, bit 1 Alt, bit 2 Shift, bit 3 Win
    unsigned int virtualKey = 0;
    bool valid = false;
};

constexpr unsigned int kHotkeyCtrl = 1U << 0;
constexpr unsigned int kHotkeyAlt = 1U << 1;
constexpr unsigned int kHotkeyShift = 1U << 2;
constexpr unsigned int kHotkeyWin = 1U << 3;

HotkeySpec parseHotkey(const std::wstring& text);

} // namespace core