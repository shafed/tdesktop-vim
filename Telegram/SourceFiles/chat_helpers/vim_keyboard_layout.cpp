/*
This file is part of Telegram Desktop,
the official desktop application for the Telegram messaging service.

For license and copyright information please follow this link:
https://github.com/telegramdesktop/tdesktop/blob/master/LEGAL
*/
// Group-0 (English) character of a key in the keymap the compositor currently
// sends to this client. Keeps a wl_keyboard of its own on Qt's wl_seat: every
// wl_keyboard of the focused client receives the same keymap events, sent before
// the key that caused a keyboard switch, so the keymap is current when Qt hands
// out the QKeyEvent for that key.
#include "chat_helpers/vim_keyboard_layout.h"

#include <QtGui/QGuiApplication>

#if defined Q_OS_LINUX && QT_CONFIG(wayland)
#define VIM_KEYBOARD_WAYLAND
#include <wayland-client.h>
#include <xkbcommon/xkbcommon.h>

#include <sys/mman.h>
#include <unistd.h>
#endif // Q_OS_LINUX && wayland

namespace ChatHelpers {
#ifdef VIM_KEYBOARD_WAYLAND
namespace {

struct Tracker {
	xkb_context *context = nullptr;
	xkb_keymap *keymap = nullptr;
	wl_keyboard *keyboard = nullptr;
	int keymaps = 0;
};

void Keymap(
		void *data,
		wl_keyboard *keyboard,
		uint32_t format,
		int32_t fd,
		uint32_t size) {
	const auto tracker = static_cast<Tracker*>(data);
	if (format != WL_KEYBOARD_KEYMAP_FORMAT_XKB_V1) {
		close(fd);
		return;
	}
	const auto map = mmap(nullptr, size, PROT_READ, MAP_PRIVATE, fd, 0);
	close(fd);
	if (map == MAP_FAILED) {
		return;
	}
	const auto keymap = xkb_keymap_new_from_string(
		tracker->context,
		static_cast<const char*>(map),
		XKB_KEYMAP_FORMAT_TEXT_V1,
		XKB_KEYMAP_COMPILE_NO_FLAGS);
	munmap(map, size);
	if (keymap) {
		if (tracker->keymap) {
			xkb_keymap_unref(tracker->keymap);
		}
		tracker->keymap = keymap;
		++tracker->keymaps;
	}
}

void Enter(void*, wl_keyboard*, uint32_t, wl_surface*, wl_array*) {
}

void Leave(void*, wl_keyboard*, uint32_t, wl_surface*) {
}

void Key(void*, wl_keyboard*, uint32_t, uint32_t, uint32_t, uint32_t) {
}

void Modifiers(
		void*,
		wl_keyboard*,
		uint32_t,
		uint32_t,
		uint32_t,
		uint32_t,
		uint32_t) {
}

void RepeatInfo(void*, wl_keyboard*, int32_t, int32_t) {
}

const wl_keyboard_listener kListener = {
	.keymap = Keymap,
	.enter = Enter,
	.leave = Leave,
	.key = Key,
	.modifiers = Modifiers,
	.repeat_info = RepeatInfo,
};

Tracker &Instance() {
	static auto &result = *[] {
		const auto tracker = new Tracker();
		using QNativeInterface::QWaylandApplication;
		const auto native = qApp
			? qApp->nativeInterface<QWaylandApplication>()
			: nullptr;
		if (!native || !native->seat()) {
			return tracker;
		}
		tracker->context = xkb_context_new(XKB_CONTEXT_NO_FLAGS);
		tracker->keyboard = wl_seat_get_keyboard(native->seat());
		wl_keyboard_add_listener(tracker->keyboard, &kListener, tracker);
		return tracker;
	}();
	return result;
}

} // namespace

void StartVimKeyboardLayout() {
	Instance();
}

int VimKeymapCount() {
	return Instance().keymaps;
}

std::optional<QChar> VimGroupZeroChar(quint32 scanCode, bool shift) {
	const auto &tracker = Instance();
	if (!tracker.keymap || !scanCode) {
		return std::nullopt;
	}
	const xkb_keysym_t *syms = nullptr;
	const auto count = xkb_keymap_key_get_syms_by_level(
		tracker.keymap,
		scanCode,
		0,
		shift ? 1 : 0,
		&syms);
	if (count < 1) {
		return std::nullopt;
	}
	const auto code = xkb_keysym_to_utf32(syms[0]);
	if (!code || code > 0xFFFF) {
		return std::nullopt;
	}
	return QChar(char16_t(code));
}

#else // VIM_KEYBOARD_WAYLAND

void StartVimKeyboardLayout() {
}

int VimKeymapCount() {
	return 0;
}

std::optional<QChar> VimGroupZeroChar(quint32 scanCode, bool shift) {
	return std::nullopt;
}

#endif // VIM_KEYBOARD_WAYLAND
} // namespace ChatHelpers
