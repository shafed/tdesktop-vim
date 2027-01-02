/*
This file is part of Telegram Desktop,
the official desktop application for the Telegram messaging service.

For license and copyright information please follow this link:
https://github.com/telegramdesktop/tdesktop/blob/master/LEGAL
*/
#pragma once

#include <QtCore/QChar>

#include <optional>

namespace ChatHelpers {

// Starts following the compositor's keymap; call before the first key event.
void StartVimKeyboardLayout();

// Number of keymaps received so far (for tests and logging).
[[nodiscard]] int VimKeymapCount();

// The character the key with this XKB keycode (QKeyEvent::nativeScanCode on
// Wayland) produces in layout group 0 of the current keymap: the English
// letter of that physical key on the keyboard that sent it. nullopt when not
// on Wayland or the key has no such character.
[[nodiscard]] std::optional<QChar> VimGroupZeroChar(
	quint32 scanCode,
	bool shift);

} // namespace ChatHelpers
