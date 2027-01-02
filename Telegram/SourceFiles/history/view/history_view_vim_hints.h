/*
This file is part of Telegram Desktop,
the official desktop application for the Telegram messaging service.

For license and copyright information please follow this link:
https://github.com/telegramdesktop/tdesktop/blob/master/LEGAL
*/
#pragma once

namespace Ui {
class RpWidget;
} // namespace Ui

namespace HistoryView {

class Element;

struct VimHint {
	QPoint position;
	ClickHandlerPtr link;
	FullMsgId itemId;
	QString label;
};

// Probes the visible part of the element for links, origin is its top left.
void VimCollectHints(
	std::vector<VimHint> &hints,
	not_null<Element*> view,
	QPoint origin,
	int visibleTop,
	int visibleBottom);

class VimLinkHints final {
public:
	VimLinkHints(
		not_null<QWidget*> parent,
		QRect area,
		std::vector<VimHint> hints);
	~VimLinkHints();

	[[nodiscard]] std::optional<VimHint> key(QChar key);
	[[nodiscard]] bool finished() const;

private:
	void paint(QPainter &p);

	const std::unique_ptr<Ui::RpWidget> _overlay;
	const QRect _area;
	std::vector<VimHint> _hints;
	QString _typed;
	bool _finished = false;

};

} // namespace HistoryView
