/*
This file is part of Telegram Desktop,
the official desktop application for the Telegram messaging service.

For license and copyright information please follow this link:
https://github.com/telegramdesktop/tdesktop/blob/master/LEGAL
*/
#pragma once

namespace Ui {
class InputField;
} // namespace Ui

namespace ChatHelpers {

enum class VimMessageCommand {
	Up,
	Down,
	HalfPageUp,
	HalfPageDown,
	PageUp,
	PageDown,
	Top,
	Bottom,
	Reply,
	Open,
	React,
	Reactions,
	Menu,
	Copy,
	Delete,
	Edit,
	Forward,
	Pin,
	Select,
};

enum class VimMessageResult {
	Stay,
	Leave,
	Insert,
};

struct VimMessageSelection {
	Fn<bool()> start;
	Fn<VimMessageResult(VimMessageCommand)> command;
	Fn<void()> finish;
};

void InitVimMode(not_null<Ui::InputField*> field);
void SetVimMessageSelection(
	not_null<Ui::InputField*> field,
	VimMessageSelection selection);
void FinishVimMessageSelection(not_null<Ui::InputField*> field);

} // namespace ChatHelpers
