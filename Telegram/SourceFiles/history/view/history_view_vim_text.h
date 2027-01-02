/*
This file is part of Telegram Desktop,
the official desktop application for the Telegram messaging service.

For license and copyright information please follow this link:
https://github.com/telegramdesktop/tdesktop/blob/master/LEGAL
*/
#pragma once

#include "history/history_message_selection.h"

class HistoryItem;
class QKeyEvent;

namespace HistoryView {

class Element;

enum class VimTextAction {
	None,
	Swallow,
	Update,
	Quote,
	Copy,
	Leave,
};

struct VimTextResult {
	VimTextAction action = VimTextAction::None;
	MessageSelection selection;
};

// Caret and visual modes inside the text of one message.
class VimTextMode final {
public:
	[[nodiscard]] std::optional<MessageSelection> startCaret(
		not_null<Element*> view);
	[[nodiscard]] std::optional<MessageSelection> startVisualAll(
		not_null<Element*> view);
	[[nodiscard]] VimTextResult key(
		not_null<Element*> view,
		const MessageSelection &current,
		not_null<QKeyEvent*> e);
	void reset();

private:
	enum class Mode {
		None,
		Caret,
		Visual,
	};

	[[nodiscard]] bool prepare(not_null<Element*> view);
	[[nodiscard]] bool adopt(
		not_null<Element*> view,
		const MessageSelection &current);
	[[nodiscard]] MessageSelection produce();
	[[nodiscard]] VimTextResult update();

	[[nodiscard]] int size() const;
	[[nodiscard]] int kind(int index, bool big) const;
	[[nodiscard]] int wordForward(int from, bool big) const;
	[[nodiscard]] int wordEnd(int from, bool big) const;
	[[nodiscard]] int wordBackward(int from, bool big) const;
	[[nodiscard]] std::vector<int> sentenceStarts() const;
	[[nodiscard]] int paragraphStart(int from) const;
	[[nodiscard]] int paragraphEnd(int from) const;
	[[nodiscard]] std::vector<int> lineStarts() const;
	[[nodiscard]] int lineFor(const std::vector<int> &starts, int at) const;
	[[nodiscard]] int lineEnd(const std::vector<int> &starts, int line) const;
	[[nodiscard]] int moveLines(int lines);
	[[nodiscard]] std::optional<int> find(QChar what, QChar how) const;
	[[nodiscard]] std::optional<int> motion(QChar latin);
	[[nodiscard]] bool selectObject(QChar type, bool around);

	Element *_view = nullptr;
	HistoryItem *_item = nullptr;
	QString _text;
	Mode _mode = Mode::None;
	int _anchor = 0;
	int _cursor = 0;
	int _column = -1;
	int _count = 0;
	QChar _pending;
	QChar _lastFind;
	QChar _lastFindChar;
	TextSelection _produced;

};

} // namespace HistoryView
