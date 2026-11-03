/*
This file is part of Telegram Desktop,
the official desktop application for the Telegram messaging service.

For license and copyright information please follow this link:
https://github.com/telegramdesktop/tdesktop/blob/master/LEGAL
*/
#pragma once

#include "chat_helpers/vim_mode.h"
#include "history/history_message_selection.h"

class QKeyEvent;

namespace Data {
struct ReactionId;
} // namespace Data

namespace Ui {
class PopupMenu;
} // namespace Ui

namespace HistoryView {

class Element;
class KeyboardTextSelection;
class VimLinkHints;

// What HistoryInner and ListWidget provide to the Vim message selection.
class VimSelectionDelegate {
public:
	[[nodiscard]] virtual std::vector<Element*> vimAccessible() const = 0;
	[[nodiscard]] virtual Element *vimViewFor(const HistoryItem *item) const = 0;
	[[nodiscard]] virtual int vimTop(not_null<const Element*> view) const = 0;
	[[nodiscard]] virtual int vimLeft(not_null<const Element*> view) const = 0;
	[[nodiscard]] virtual int vimVisibleTop() const = 0;
	[[nodiscard]] virtual int vimVisibleBottom() const = 0;
	virtual void vimScrollTo(int top) = 0;
	virtual void vimRepaint(not_null<const Element*> view) = 0;
	[[nodiscard]] virtual bool vimEdgeLoaded(bool top) const = 0;
	virtual void vimJumpToEdge(bool top) = 0;
	[[nodiscard]] virtual bool vimEnterSelection() = 0;
	virtual void vimOpenPhoto(not_null<PhotoData*> photo, FullMsgId id) = 0;
	virtual void vimOpenDocument(
		not_null<DocumentData*> document,
		FullMsgId id) = 0;
	virtual void vimActivate(const ClickHandlerPtr &link, FullMsgId id) = 0;
	virtual Ui::PopupMenu *vimShowMenu(QPoint position) = 0;
	virtual void vimToast(const QString &text) = 0;
	virtual void vimSetSelected(not_null<Element*> view, bool selected) = 0;
	[[nodiscard]] virtual bool vimShowReactPremiumError(
		not_null<HistoryItem*> item,
		const Data::ReactionId &id) = 0;
	[[nodiscard]] virtual not_null<QWidget*> vimWidget() = 0;

	// Runs the commands that act on the message itself: reply, copy, etc.
	virtual ChatHelpers::VimMessageResult vimAct(
		ChatHelpers::VimMessageCommand command,
		not_null<Element*> view) = 0;

protected:
	~VimSelectionDelegate() = default;

};

class VimSelection final {
public:
	explicit VimSelection(not_null<VimSelectionDelegate*> delegate);
	~VimSelection();

	[[nodiscard]] HistoryItem *item() const;
	[[nodiscard]] bool pendingEdge() const;

	bool selectLast();
	void selectJumped(not_null<HistoryItem*> item);
	bool toggleReaction(int index);
	ChatHelpers::VimMessageResult command(
		ChatHelpers::VimMessageCommand command);
	void finish();
	void selectByClick(not_null<Element*> view);
	void applyPendingEdge();
	void itemRemoved(not_null<const HistoryItem*> item);
	bool showHints();
	bool hintKey(QChar key);

private:
	enum class Edge {
		None,
		Top,
		Bottom,
	};

	[[nodiscard]] std::vector<Element*> elements() const;
	void select(not_null<Element*> view);
	void mark(not_null<Element*> view);
	void scrollTo(not_null<Element*> view);
	void scrollToCenter(not_null<Element*> view);
	void scrollPage(not_null<Element*> view, float64 pages);
	void selectEdge(bool top);
	bool reselect();
	void open(not_null<Element*> view, bool nearest);
	void showMenu(not_null<Element*> view, bool reactions);
	void changeSpeed(int steps);
	void startVisual(not_null<Element*> view);
	void updateVisual();
	void stopVisual(bool clear);

	const not_null<VimSelectionDelegate*> _delegate;
	HistoryItem *_item = nullptr;
	int _top = -1;
	Edge _pendingEdge = Edge::None;
	HistoryItem *_pendingItem = nullptr;
	HistoryItem *_visualAnchor = nullptr;
	std::vector<HistoryItem*> _visualItems;
	std::unique_ptr<VimLinkHints> _hints;

};

enum class VimTextKey {
	None,
	Left,
	Right,
	WordLeft,
	WordRight,
	Home,
	End,
	Swap,
	Quote,
	Copy,
};

[[nodiscard]] VimTextKey VimTextSelectionKey(not_null<QKeyEvent*> e);
[[nodiscard]] std::optional<MessageSelection> VimMoveTextSelection(
	KeyboardTextSelection &keys,
	not_null<Element*> view,
	const MessageSelection &current,
	VimTextKey key);
[[nodiscard]] DocumentData *VimPlayableDocument(not_null<HistoryItem*> item);
[[nodiscard]] std::pair<PhotoData*, HistoryItem*> VimMessagePhoto(
	not_null<HistoryItem*> item);

} // namespace HistoryView
