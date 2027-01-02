/*
This file is part of Telegram Desktop,
the official desktop application for the Telegram messaging service.

For license and copyright information please follow this link:
https://github.com/telegramdesktop/tdesktop/blob/master/LEGAL
*/
#pragma once

class QKeyEvent;
class QWidget;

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
	ReplyElsewhere,
	Open,
	OpenNearest,
	React,
	Reactions,
	Menu,
	Copy,
	Delete,
	Edit,
	Forward,
	Pin,
	Select,
	SpeedUp,
	SpeedDown,
	SpeedReset,
	Transcribe,
	CopyImage,
	SelectText,
	Caret,
	Cancel,
};

enum class VimMessageResult {
	Stay,
	Leave,
	Insert,
	Hints,
};

struct VimMessageSelection {
	Fn<bool()> start;
	Fn<VimMessageResult(VimMessageCommand)> command;
	Fn<void()> finish;
	Fn<bool()> showHints;
	Fn<bool(QChar key)> hintKey;
	Fn<bool()> focusChats;
	Fn<QWidget*()> list;
	Fn<bool()> showProfile;
	Fn<bool(bool mentions)> jumpUnread;
	Fn<bool(int index)> toggleReaction;
	Fn<bool()> textSelected;
};

enum class VimListAction {
	None,
	Swallow,
	Down,
	Up,
	HalfPageDown,
	HalfPageUp,
	PageDown,
	PageUp,
	Top,
	Bottom,
	Choose,
	Mark,
	Back,
	Search,
	FocusChat,
};

[[nodiscard]] bool VimListActionRepeats(VimListAction action);

class VimListKeys final {
public:
	[[nodiscard]] VimListAction process(not_null<QKeyEvent*> e);
	[[nodiscard]] int count() const;

private:
	bool _pendingG = false;
	int _pendingCount = 0;
	int _count = 1;

};

struct VimSearchList {
	Fn<bool(not_null<QWidget*>)> isSearchField;
	Fn<void(VimListAction)> act;
};

[[nodiscard]] QChar VimCommandChar(not_null<QKeyEvent*> e);
[[nodiscard]] int VimCommandKey(int key);
[[nodiscard]] bool IsVimFocusChatShortcut(not_null<QKeyEvent*> e);
[[nodiscard]] QChar VimArrowChar(not_null<QKeyEvent*> e);
void InitVimMode(not_null<Ui::InputField*> field);
void InitVimSearchList(not_null<QWidget*> owner, VimSearchList list);
void SetVimMessageSelection(
	not_null<Ui::InputField*> field,
	VimMessageSelection selection);
void FinishVimMessageSelection(not_null<Ui::InputField*> field);
void ResetVimMode(not_null<Ui::InputField*> field);
[[nodiscard]] bool EnterVimMessageSelection(
	not_null<Ui::InputField*> field);
void EnterVimInsert(not_null<Ui::InputField*> field);

} // namespace ChatHelpers
