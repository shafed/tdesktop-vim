/*
This file is part of Telegram Desktop,
the official desktop application for the Telegram messaging service.

For license and copyright information please follow this link:
https://github.com/telegramdesktop/tdesktop/blob/master/LEGAL
*/
#include "history/view/history_view_vim_hints.h"

#include "core/click_handler_types.h"
#include "history/view/history_view_cursor_state.h"
#include "history/view/history_view_element.h"
#include "history/history_item.h"
#include "ui/painter.h"
#include "ui/rp_widget.h"
#include "styles/style_basic.h"

namespace HistoryView {
namespace {

constexpr auto kProbeStep = 6;
const auto kLabelChars = u"asdfghjkl"_q;

[[nodiscard]] bool IsHintLink(const ClickHandlerPtr &link) {
	const auto raw = link.get();
	return dynamic_cast<UrlClickHandler*>(raw)
		|| dynamic_cast<MentionClickHandler*>(raw)
		|| dynamic_cast<MentionNameClickHandler*>(raw)
		|| dynamic_cast<HashtagClickHandler*>(raw)
		|| dynamic_cast<CashtagClickHandler*>(raw);
}

} // namespace

void VimCollectHints(
		std::vector<VimHint> &hints,
		not_null<Element*> view,
		QPoint origin,
		int visibleTop,
		int visibleBottom) {
	const auto inner = view->innerGeometry();
	const auto top = std::max(inner.y(), visibleTop - origin.y());
	const auto bottom = std::min(
		inner.y() + inner.height(),
		visibleBottom - origin.y());
	const auto from = int(hints.size());
	const auto known = [&](const ClickHandlerPtr &link) {
		const auto url = link->url();
		for (auto i = from; i != hints.size(); ++i) {
			if (hints[i].link == link
				|| (!url.isEmpty() && hints[i].link->url() == url)) {
				return true;
			}
		}
		return false;
	};
	const auto right = inner.x() + inner.width();
	for (auto y = top; y < bottom; y += kProbeStep) {
		for (auto x = inner.x(); x < right; x += kProbeStep) {
			const auto point = QPoint(x, y);
			const auto state = view->textState(point, StateRequest());
			const auto &link = state.link;
			if (link && IsHintLink(link) && !known(link)) {
				hints.push_back({
					.position = origin + point,
					.link = link,
					.itemId = (state.itemId
						? state.itemId
						: view->data()->fullId()),
				});
			}
		}
	}
}

VimLinkHints::VimLinkHints(
	not_null<QWidget*> parent,
	QRect area,
	std::vector<VimHint> hints)
: _overlay(std::make_unique<Ui::RpWidget>(parent))
, _area(area)
, _hints(std::move(hints)) {
	const auto base = int(kLabelChars.size());
	auto length = 1;
	for (auto capacity = base; capacity < _hints.size(); capacity *= base) {
		++length;
	}
	for (auto i = 0; i != _hints.size(); ++i) {
		auto label = QString(length, kLabelChars[0]);
		for (auto j = length, rest = i; j != 0; --j, rest /= base) {
			label[j - 1] = kLabelChars[rest % base];
		}
		_hints[i].label = label;
	}
	_overlay->setAttribute(Qt::WA_TransparentForMouseEvents);
	_overlay->setGeometry(_area);
	_overlay->paintRequest() | rpl::on_next([=] {
		auto p = QPainter(_overlay.get());
		paint(p);
	}, _overlay->lifetime());
	_overlay->show();
	_overlay->raise();
}

VimLinkHints::~VimLinkHints() = default;

std::optional<VimHint> VimLinkHints::key(QChar key) {
	_typed += key;
	auto matched = std::optional<VimHint>();
	auto any = false;
	for (const auto &hint : _hints) {
		if (hint.label == _typed) {
			matched = hint;
		} else if (hint.label.startsWith(_typed)) {
			any = true;
		}
	}
	_finished = matched || !any;
	_overlay->update();
	return matched;
}

bool VimLinkHints::finished() const {
	return _finished;
}

void VimLinkHints::paint(QPainter &p) {
	auto hq = PainterHighQualityEnabler(p);
	const auto &font = st::semiboldFont;
	const auto padding = font->height / 4;
	p.setFont(font);
	for (const auto &hint : _hints) {
		if (!hint.label.startsWith(_typed)) {
			continue;
		}
		const auto text = hint.label.mid(_typed.size());
		const auto rect = QRect(
			hint.position - _area.topLeft() - QPoint(padding, padding),
			QSize(font->width(text) + 2 * padding, font->height));
		p.setPen(Qt::NoPen);
		p.setBrush(st::windowBgActive);
		p.drawRoundedRect(rect, padding, padding);
		p.setPen(st::windowFgActive);
		p.drawText(rect, Qt::AlignCenter, text);
	}
}

} // namespace HistoryView
