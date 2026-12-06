/*
This file is part of Telegram Desktop,
the official desktop application for the Telegram messaging service.

For license and copyright information please follow this link:
https://github.com/telegramdesktop/tdesktop/blob/master/LEGAL
*/
#include "info/info_content_widget.h"

#include "api/api_who_reacted.h"
#include "boxes/peer_list_box.h"
#include "data/data_channel.h"
#include "data/data_chat.h"
#include "data/data_forum.h"
#include "data/data_forum_topic.h"
#include "data/data_saved_messages.h"
#include "data/data_session.h"
#include "data/data_user.h"
#include "info/common_groups/info_common_groups_widget.h"
#include "info/media/info_media_widget.h"
#include "info/peer_gifts/info_peer_gifts_common.h"
#include "info/profile/info_profile_widget.h"
#include "info/saved/info_saved_music_common.h"
#include "info/stories/info_stories_common.h"
#include "info/info_controller.h"
#include "info/info_layer_widget.h"
#include "info/info_section_widget.h"
#include "lang/lang_keys.h"
#include "main/main_session.h"
#include "mainwidget.h"
#include "menu/menu_send.h"
#include "ui/controls/swipe_handler.h"
#include "ui/abstract_button.h"
#include "ui/widgets/elastic_scroll.h"
#include "ui/widgets/fields/input_field.h"
#include "ui/widgets/scroll_area.h"
#include "ui/wrap/padding_wrap.h"
#include "ui/search_field_controller.h"
#include "ui/ui_utility.h"
#include "window/window_peer_menu.h"
#include "window/window_session_controller.h"

#include "styles/style_info.h"
#include "styles/style_profile.h"

namespace Info {
namespace {

constexpr auto kVimMarkOpacity = 0.15;

[[nodiscard]] int VimPageStep(ChatHelpers::VimListAction action, int page) {
	using Action = ChatHelpers::VimListAction;
	const auto half = (action == Action::HalfPageDown)
		|| (action == Action::HalfPageUp);
	const auto down = (action == Action::HalfPageDown)
		|| (action == Action::PageDown);
	const auto step = half ? (page / 2) : page;
	return down ? step : -step;
}

class FlexibleFiller final : public Ui::RpWidget {
public:
	using RpWidget::RpWidget;

	void setTargetWidget(base::unique_qptr<RpWidget> widget);

private:
	void visibleTopBottomUpdated(int visibleTop, int visibleBottom) override;

	base::unique_qptr<RpWidget> _target;

};

void FlexibleFiller::setTargetWidget(base::unique_qptr<RpWidget> widget) {
	Expects(!_target);

	_target = std::move(widget);
}

void FlexibleFiller::visibleTopBottomUpdated(
		int visibleTop,
		int visibleBottom) {
	if (const auto raw = _target.get()) {
		raw->setVisibleTopBottom(visibleTop, visibleBottom);
	}
}

} // namespace

ContentWidget::ContentWidget(
	QWidget *parent,
	not_null<Controller*> controller)
: RpWidget(parent)
, _controller(controller)
, _scroll(
	this,
	(_controller->wrap() == Wrap::Search
		? st::infoSharedMediaScroll
		: st::defaultScrollArea)) {
	using namespace rpl::mappers;

	setAttribute(Qt::WA_OpaquePaintEvent);
	_controller->wrapValue(
	) | rpl::on_next([this](Wrap value) {
		if (value != Wrap::Layer) {
			applyAdditionalScroll(0);
		}
		_bg = (value == Wrap::Layer)
			? st::boxBg
			: st::profileBg;
		update();
	}, lifetime());
	if (_controller->section().type() != Section::Type::Profile) {
		rpl::combine(
			_controller->wrapValue(),
			_controller->searchEnabledByContent(),
			(_1 == Wrap::Layer) && _2
		) | rpl::distinct_until_changed(
		) | rpl::on_next([this](bool shown) {
			refreshSearchField(shown);
		}, lifetime());
	}
	rpl::merge(
		_scrollTopSkip.changes(),
		_scrollBottomSkip.changes()
	) | rpl::on_next([this] {
		updateControlsGeometry();
	}, lifetime());
	ChatHelpers::InitVimSearchList(this, {
		.isSearchField = [=](not_null<QWidget*> widget) {
			return _searchField && _searchField->isAncestorOf(widget);
		},
		.act = [=](ChatHelpers::VimListAction action) { vimAct(action); },
	});

	_scroll->scrollTopChanges(
	) | rpl::on_next([this] {
		if (!_applyingScrollTopRestore) {
			_scrollTopRestore = std::nullopt;
		}
	}, lifetime());
}

void ContentWidget::resizeEvent(QResizeEvent *e) {
	updateControlsGeometry();
}

void ContentWidget::updateControlsGeometry() {
	if (!_innerWrap) {
		return;
	}
	_innerWrap->resizeToWidth(width());

	auto scrollGeometry = rect().marginsRemoved(
		{ 0, _scrollTopSkip.current(), 0, _scrollBottomSkip.current() });
	if (_scroll->geometry() != scrollGeometry) {
		_scroll->setGeometry(scrollGeometry);
	}

	if (!_scroll->isHidden()) {
		auto scrollTop = _scroll->scrollTop();
		_innerWrap->setVisibleTopBottom(
			scrollTop,
			scrollTop + _scroll->height());
	}
}

std::shared_ptr<ContentMemento> ContentWidget::createMemento() {
	auto result = doCreateMemento();
	_controller->saveSearchState(result.get());
	return result;
}

void ContentWidget::setIsStackBottom(bool isStackBottom) {
	_isStackBottom = isStackBottom;
}

bool ContentWidget::isStackBottom() const {
	return _isStackBottom;
}

void ContentWidget::paintEvent(QPaintEvent *e) {
	auto p = QPainter(this);
	if (_paintPadding.isNull()) {
		p.fillRect(e->rect(), _bg);
	} else {
		const auto &r = e->rect();
		const auto padding = QMargins(
			0,
			std::min(0, (r.top() - _paintPadding.top())),
			0,
			std::min(0, (r.bottom() - _paintPadding.bottom())));
		p.fillRect(r + padding, _bg);
	}
}

Ui::RpWidget *ContentWidget::doSetInnerWidget(
		object_ptr<RpWidget> inner) {
	using namespace rpl::mappers;

	_innerWrap = _scroll->setOwnedWidget(
		object_ptr<Ui::PaddingWrap<Ui::RpWidget>>(
			this,
			std::move(inner),
			_innerWrap ? _innerWrap->padding() : style::margins()));
	_innerWrap->move(0, 0);

	setupSwipeHandler(_innerWrap);

	rpl::combine(
		_scroll->scrollTopValue(),
		_scroll->heightValue(),
		_innerWrap->entity()->desiredHeightValue(),
		_innerTopReserve.value(),
		tuple(_1, _1 + _2, _3, _4)
	) | rpl::on_next([this](
			int top,
			int bottom,
			int desired,
			int reserve) {
		_innerDesiredHeight = desired;
		_innerWrap->setVisibleTopBottom(top, bottom);
		_scrollTillBottomChanges.fire_copy(
			std::max(desired + reserve - bottom, 0));
	}, _innerWrap->lifetime());

	rpl::merge(
		_scroll->heightValue() | rpl::to_empty,
		_innerWrap->heightValue() | rpl::to_empty
	) | rpl::on_next([=] {
		applyScrollTopRestore();
	}, _innerWrap->lifetime());

	rpl::combine(
		_scroll->heightValue(),
		_innerWrap->entity()->heightValue(),
		_controller->wrapValue(),
		_innerTopReserve.value()
	) | rpl::on_next([=](
			int scrollHeight,
			int innerHeight,
			Wrap wrap,
			int reserve) {
		const auto added = (wrap == Wrap::Layer)
			? 0
			: std::max(scrollHeight - innerHeight - reserve, 0);
		if (_addedHeight != added) {
			_addedHeight = added;
			updateInnerPadding();
		}
	}, _innerWrap->lifetime());
	updateInnerPadding();

	return _innerWrap->entity();
}

Ui::RpWidget *ContentWidget::doSetupFlexibleInnerWidget(
		object_ptr<Ui::RpWidget> inner,
		FlexibleScrollData &flexibleScroll,
		Fn<void(Ui::RpWidget*)> customSetup) {
	const auto filler = setInnerWidget(object_ptr<FlexibleFiller>(this));
	filler->resize(1, 1);

	flexibleScroll.contentHeightValue.events(
	) | rpl::on_next([=](int h) {
		filler->resize(filler->width(), h);
	}, filler->lifetime());

	filler->widthValue(
	) | rpl::start_to_stream(
		flexibleScroll.fillerWidthValue,
		filler->lifetime());

	if (customSetup) {
		customSetup(filler);
	}

	// ScrollArea -> PaddingWrap -> RpWidget.
	const auto result = inner.release();
	result->setParent(filler->parentWidget()->parentWidget());
	result->raise();
	filler->setTargetWidget(base::unique_qptr<Ui::RpWidget>(result));

	return result;
}

int ContentWidget::scrollTillBottom(int forHeight) const {
	const auto scrollHeight = forHeight
		- _scrollTopSkip.current()
		- _scrollBottomSkip.current();
	const auto scrollBottom = _scroll->scrollTop() + scrollHeight;
	const auto desired = _innerDesiredHeight + _innerTopReserve.current();
	return std::max(desired - scrollBottom, 0);
}

rpl::producer<int> ContentWidget::scrollTillBottomChanges() const {
	return _scrollTillBottomChanges.events();
}

void ContentWidget::setScrollTopSkip(int scrollTopSkip) {
	_scrollTopSkip = scrollTopSkip;
}

void ContentWidget::setScrollBottomSkip(int scrollBottomSkip) {
	_scrollBottomSkip = scrollBottomSkip;
}

rpl::producer<int> ContentWidget::scrollHeightValue() const {
	return _scroll->heightValue();
}

void ContentWidget::applyAdditionalScroll(int additionalScroll) {
	if (_additionalScroll != additionalScroll) {
		_additionalScroll = additionalScroll;
		if (_innerWrap) {
			updateInnerPadding();
		}
	}
}

void ContentWidget::updateInnerPadding() {
	const auto addedToBottom = std::max(_additionalScroll, _addedHeight);
	const auto reserve = _innerTopReserve.current();
	_innerWrap->setPadding({ 0, reserve, 0, addedToBottom });
}

void ContentWidget::setInnerTopReserve(int reserve) {
	if (_innerTopReserve.current() != reserve) {
		_innerTopReserve = reserve;
		if (_innerWrap) {
			updateInnerPadding();
		}
	}
}

void ContentWidget::setupFlexibleRegularScroll(
		not_null<Ui::RpWidget*> inner,
		not_null<Ui::RpWidget*> pinnedToTop,
		bool abortSnapOnExternalScroll) {
	SetupFlexibleRegularScroll(
		_scroll.data(),
		inner,
		pinnedToTop,
		[=](int skip) { setScrollTopSkip(skip); },
		[=](int reserve) { setInnerTopReserve(reserve); },
		[=](QMargins padding) { setPaintPadding(padding); },
		[=](rpl::producer<not_null<QEvent*>> events) {
			setViewport(std::move(events));
		},
		abortSnapOnExternalScroll);
}

void ContentWidget::applyMaxVisibleHeight(int maxVisibleHeight) {
	if (_maxVisibleHeight.current() != maxVisibleHeight) {
		_maxVisibleHeight = maxVisibleHeight;
		update();
	}
}

rpl::producer<int> ContentWidget::desiredHeightValue() const {
	using namespace rpl::mappers;
	return rpl::combine(
		_innerWrap->entity()->desiredHeightValue(),
		_scrollTopSkip.value(),
		_scrollBottomSkip.value(),
		_innerTopReserve.value()
	//) | rpl::map(_1 + _2 + _3);
	) | rpl::map([=](int desired, int, int, int) {
		return desired
			+ _innerTopReserve.current()
			+ _scrollTopSkip.current()
			+ _scrollBottomSkip.current();
	});
}

rpl::producer<bool> ContentWidget::desiredShadowVisibility() const {
	using namespace rpl::mappers;
	return rpl::combine(
		_scroll->scrollTopValue(),
		_scrollTopSkip.value()
	) | rpl::map((_1 > 0) || (_2 > 0));
}

bool ContentWidget::hasTopBarShadow() const {
	return (_scroll->scrollTop() > 0);
}

void ContentWidget::setInnerFocus() {
	if (_searchField) {
		_searchField->setFocus();
	} else {
		_innerWrap->entity()->setFocus();
	}
}

int ContentWidget::scrollTopSave() const {
	return _scroll->scrollTop();
}

rpl::producer<int> ContentWidget::scrollTopValue() const {
	return _scroll->scrollTopValue();
}

void ContentWidget::scrollTopRestore(int scrollTop) {
	_scrollTopRestore = scrollTop;
	applyScrollTopRestore();
}

void ContentWidget::applyScrollTopRestore() {
	if (!_scrollTopRestore || _applyingScrollTopRestore) {
		return;
	}
	const auto top = *_scrollTopRestore;
	if (_scroll->scrollTopMax() >= top) {
		_scrollTopRestore = std::nullopt;
	}
	_applyingScrollTopRestore = true;
	_scroll->scrollToY(top);
	_applyingScrollTopRestore = false;
}

void ContentWidget::scrollTo(const Ui::ScrollToRequest &request) {
	_scroll->scrollTo(request);
}

bool ContentWidget::floatPlayerHandleWheelEvent(QEvent *e) {
	return _scroll->viewportEvent(e);
}

QRect ContentWidget::floatPlayerAvailableRect() const {
	return mapToGlobal(_scroll->geometry());
}

void ContentWidget::fillTopBarMenu(const Ui::Menu::MenuCallback &addAction) {
	fillPeerTopBarMenu(addAction, nullptr);
}

void ContentWidget::fillPeerTopBarMenu(
		const Ui::Menu::MenuCallback &addAction,
		Fn<void()> restartBot) {
	const auto peer = _controller->key().peer();
	const auto topic = _controller->key().topic();
	const auto sublist = _controller->key().sublist();
	if (!peer && !topic) {
		return;
	}

	Window::FillDialogsEntryMenu(
		_controller->parentController(),
		Dialogs::EntryState{
			.key = (topic
				? Dialogs::Key{ topic }
				: sublist
				? Dialogs::Key{ sublist }
				: Dialogs::Key{ peer->owner().history(peer) }),
			.section = Dialogs::EntryState::Section::Profile,
		},
		addAction,
		std::move(restartBot));
}

void ContentWidget::checkBeforeCloseByEscape(Fn<void()> close) {
	if (_searchField) {
		if (!_searchField->empty()) {
			_searchField->setText({});
		} else {
			close();
		}
	} else {
		close();
	}
}

rpl::producer<SelectedItems> ContentWidget::selectedListValue() const {
	return rpl::single(SelectedItems(Storage::SharedMediaType::Photo));
}

void ContentWidget::setPaintPadding(const style::margins &padding) {
	_paintPadding = padding;
}

void ContentWidget::setViewport(
		rpl::producer<not_null<QEvent*>> &&events) const {
	std::move(
		events
	) | rpl::on_next([=](not_null<QEvent*> e) {
		_scroll->viewportEvent(e);
	}, _scroll->lifetime());
}

auto ContentWidget::titleStories()
-> rpl::producer<Dialogs::Stories::Content> {
	return nullptr;
}

void ContentWidget::saveChanges(FnMut<void()> done) {
	done();
}

SendMenu::Details ContentWidget::sendMenuDetails() const {
	return {};
}

bool ContentWidget::processChosenSticker(ChatHelpers::FileChosen &&) {
	return false;
}

bool ContentWidget::processScrollKey(not_null<QKeyEvent*> e) {
	const auto key = e->key();
	const auto modifiers = e->modifiers()
		& ~(Qt::KeypadModifier | Qt::GroupSwitchModifier);
	const auto scrollKey = (key == Qt::Key_Up)
		|| (key == Qt::Key_Down)
		|| (key == Qt::Key_PageUp)
		|| (key == Qt::Key_PageDown);
	if ((modifiers != Qt::NoModifier)
		|| !scrollKey
		|| _scroll->isHidden()) {
		return false;
	}
	_scroll->keyPressEvent(e);
	return true;
}

bool ContentWidget::processVimKey(not_null<QKeyEvent*> e) {
	using Action = ChatHelpers::VimListAction;
	if (_searchField && Ui::InFocusChain(_searchField)) {
		return false;
	}
	const auto key = e->key();
	const auto mods = e->modifiers() & ~Qt::KeypadModifier;
	const auto processed = _vimKeys.process(e);
	const auto action = (!mods
		&& (key == Qt::Key_Return || key == Qt::Key_Enter))
		? Action::Choose
		: (mods == Qt::ControlModifier
			&& (key == Qt::Key_H || key == 0x0420))
		? Action::FocusChat
		: processed;
	if (action == Action::None) {
		return false;
	}
	const auto count = ChatHelpers::VimListActionRepeats(action)
		? _vimKeys.count()
		: 1;
	for (auto i = 0; i != count; ++i) {
		vimAct(action);
	}
	return true;
}

void ContentWidget::vimAct(ChatHelpers::VimListAction action) {
	using Action = ChatHelpers::VimListAction;
	if (action == Action::FocusChat && _controller->wrap() == Wrap::Layer) {
		action = Action::Back;
	}
	if (action == Action::Back) {
		const auto wrap = _controller->wrapWidget().get();
		if (const auto widget = dynamic_cast<WrapWidget*>(wrap)) {
			widget->vimBack();
		}
		return;
	} else if (action == Action::FocusChat) {
		_controller->parentController()->content()->vimFocusChat();
		return;
	} else if (action == Action::Swallow || action == Action::Search) {
		return;
	}
	const auto inner = vimInnerScroll();
	const auto list = inner
		? std::vector<not_null<Ui::AbstractButton*>>()
		: vimButtons();
	const auto area = _scroll->geometry();
	const auto firstShown = [&]() -> Ui::AbstractButton* {
		for (const auto &button : list) {
			if (button->mapTo(this, QPoint()).y() >= area.y()) {
				return button;
			}
		}
		return nullptr;
	};
	const auto current = ranges::find_if(list, [&](auto button) {
		return button.get() == _vimButton.data();
	});
	if (inner) {
		const auto top = inner->scrollTop();
		switch (action) {
		case Action::Down:
		case Action::Up: {
			auto arrow = QKeyEvent(
				QEvent::KeyPress,
				(action == Action::Down) ? Qt::Key_Down : Qt::Key_Up,
				Qt::NoModifier);
			inner->keyPressEvent(&arrow);
		} break;
		case Action::HalfPageDown:
		case Action::HalfPageUp:
		case Action::PageDown:
		case Action::PageUp:
			inner->scrollToY(std::clamp(
				top + VimPageStep(action, inner->height()),
				0,
				inner->scrollTopMax()));
			break;
		case Action::Top: inner->scrollToY(0); break;
		case Action::Bottom: inner->scrollToY(inner->scrollTopMax()); break;
		default: break;
		}
		return;
	}
	switch (action) {
	case Action::Down:
	case Action::Up:
		if (list.empty()) {
			auto arrow = QKeyEvent(
				QEvent::KeyPress,
				(action == Action::Down) ? Qt::Key_Down : Qt::Key_Up,
				Qt::NoModifier);
			_scroll->keyPressEvent(&arrow);
		} else if (current == end(list)) {
			const auto shown = firstShown();
			vimSelect(shown ? shown : list.front().get());
		} else if (action == Action::Down) {
			if (current + 1 != end(list)) {
				vimSelect(*(current + 1));
			}
		} else if (current != begin(list)) {
			vimSelect(*(current - 1));
		} else {
			_scroll->scrollToY(0);
		}
		break;
	case Action::HalfPageDown:
	case Action::HalfPageUp:
	case Action::PageDown:
	case Action::PageUp:
		vimScrollBy(VimPageStep(action, _scroll->height()));
		vimSelect(firstShown());
		break;
	case Action::Top:
	case Action::Bottom: {
		const auto top = (action == Action::Top);
		_scroll->scrollToY(top ? 0 : _scroll->scrollTopMax());
		if (!list.empty()) {
			vimSelect(top ? list.front() : list.back());
		}
	} break;
	case Action::Choose:
		if (const auto button = _vimButton.data()) {
			button->clicked({}, Qt::LeftButton);
		}
		break;
	default: break;
	}
}

auto ContentWidget::vimButtons() const
-> std::vector<not_null<Ui::AbstractButton*>> {
	auto result = std::vector<not_null<Ui::AbstractButton*>>();
	const auto collect = [&](const auto &self, const QObject *parent) -> void {
		for (const auto child : parent->children()) {
			const auto widget = qobject_cast<const QWidget*>(child);
			if (!widget
				|| widget == _searchWrap.get()
				|| !widget->isVisibleTo(this)) {
				continue;
			} else if (const auto button = dynamic_cast<Ui::AbstractButton*>(
					child)) {
				if (!button->isDisabled() && !button->rect().isEmpty()) {
					result.push_back(button);
				}
			} else {
				self(self, child);
			}
		}
	};
	collect(collect, this);
	ranges::sort(result, std::less<>(), [&](not_null<Ui::AbstractButton*> b) {
		const auto position = b->mapTo(this, QPoint());
		return std::pair(position.y(), position.x());
	});
	return result;
}

void ContentWidget::vimSelect(Ui::AbstractButton *button) {
	_vimButton = button;
	_vimMark = nullptr;
	if (!button) {
		return;
	}
	_vimMark = base::make_unique_q<Ui::RpWidget>(button);
	const auto mark = _vimMark.get();
	mark->setAttribute(Qt::WA_TransparentForMouseEvents);
	button->sizeValue() | rpl::on_next([=](QSize size) {
		mark->setGeometry(QRect(QPoint(), size));
	}, mark->lifetime());
	mark->paintRequest() | rpl::on_next([=] {
		auto p = QPainter(mark);
		p.setOpacity(kVimMarkOpacity);
		p.fillRect(mark->rect(), st::windowBgActive);
	}, mark->lifetime());
	mark->show();
	const auto top = button->mapTo(this, QPoint()).y();
	const auto bottom = top + button->height();
	const auto area = _scroll->geometry();
	if (top < area.y()) {
		vimScrollBy(top - area.y());
	} else if (bottom > area.y() + area.height()) {
		vimScrollBy(std::min(
			bottom - area.y() - area.height(),
			top - area.y()));
	}
}

Ui::ElasticScroll *ContentWidget::vimInnerScroll() const {
	const auto find = [&](
			const auto &self,
			const QObject *parent) -> Ui::ElasticScroll* {
		for (const auto child : parent->children()) {
			const auto widget = qobject_cast<const QWidget*>(child);
			if (!widget || !widget->isVisibleTo(this)) {
				continue;
			}
			const auto scroll = dynamic_cast<Ui::ElasticScroll*>(child);
			if (scroll && scroll->scrollTopMax() > 0) {
				return scroll;
			} else if (const auto result = self(self, child)) {
				return result;
			}
		}
		return nullptr;
	};
	return find(find, this);
}

void ContentWidget::vimScrollBy(int delta) {
	_scroll->scrollToY(std::clamp(
		_scroll->scrollTop() + delta,
		0,
		_scroll->scrollTopMax()));
}

void ContentWidget::refreshSearchField(bool shown) {
	auto search = _controller->searchFieldController();
	if (search && shown) {
		auto rowView = search->createRowView(
			this,
			st::infoLayerMediaSearch);
		_searchWrap = std::move(rowView.wrap);
		_searchField = rowView.field;
		_searchField->customUpDown(true);

		const auto view = _searchWrap.get();
		widthValue(
		) | rpl::on_next([=](int newWidth) {
			view->resizeToWidth(newWidth);
			view->moveToLeft(0, 0);
		}, view->lifetime());
		view->show();
		_searchField->setFocus();
		setScrollTopSkip(view->heightNoMargins() - st::lineWidth);
	} else if (_searchWrap) {
		if (Ui::InFocusChain(this)) {
			setFocus();
		}
		_searchWrap = nullptr;
		setScrollTopSkip(0);
	}
}

int ContentWidget::scrollBottomSkip() const {
	return _scrollBottomSkip.current();
}

rpl::producer<int> ContentWidget::scrollBottomSkipValue() const {
	return _scrollBottomSkip.value();
}

rpl::producer<bool> ContentWidget::desiredBottomShadowVisibility() {
	using namespace rpl::mappers;
	return rpl::combine(
		_scroll->scrollTopValue(),
		_scrollBottomSkip.value(),
		_scroll->heightValue()
	) | rpl::map([=](int scroll, int skip, int) {
		return ((skip > 0) && (scroll < _scroll->scrollTopMax()));
	});
}

not_null<Ui::ScrollArea*> ContentWidget::scroll() const {
	return _scroll.data();
}

void ContentWidget::replaceSwipeHandler(
		Ui::Controls::SwipeHandlerArgs *incompleteArgs) {
	_swipeHandlerLifetime.destroy();
	auto args = std::move(*incompleteArgs);
	args.widget = _innerWrap;
	args.scroll = _scroll.data();
	args.onLifetime = &_swipeHandlerLifetime;
	Ui::Controls::SetupSwipeHandler(std::move(args));
}

void ContentWidget::setSwipeInterceptor(SwipeInterceptor interceptor) {
	_swipeInterceptor = std::move(interceptor);
}

void ContentWidget::setupSwipeHandler(not_null<Ui::RpWidget*> widget) {
	_swipeHandlerLifetime.destroy();

	auto update = [=](Ui::Controls::SwipeContextData data) {
		if (data.translation != 0) {
			if (!_swipeBackData.callback) {
				_swipeBackData = Ui::Controls::SetupSwipeBack(
					this,
					[]() -> std::pair<QColor, QColor> {
						return {
							st::historyForwardChooseBg->c,
							st::historyForwardChooseFg->c,
						};
					},
					data.translation < 0);
			}
			_swipeBackData.callback(data);
			return;
		} else if (_swipeBackData.lifetime) {
			_swipeBackData = {};
		}
	};

	auto init = [=](Ui::Controls::SwipeHandlerInitData data) {
		if (_swipeInterceptor) {
			auto mapped = data;
			mapped.cursorPosition = _innerWrap->entity()->mapFrom(
				_innerWrap,
				data.cursorPosition);
			auto result = _swipeInterceptor(mapped);
			if (result.callback) {
				result.callback = crl::guard(
					this,
					[this, onstack = std::move(result.callback)] {
						_swipeBackData = {};
						onstack();
					});
				return result;
			}
		}
		if (data.direction != Qt::RightToLeft) {
			return Ui::Controls::SwipeHandlerFinishData();
		}
		const auto parent = _controller->parentController();
		auto action = Fn<void()>();
		if (_controller->hasBackButton()) {
			action = [=] {
				parent->hideLayer();
				_controller->showBackFromStack();
			};
		} else if (_controller->wrap() == Wrap::Side) {
			action = [=] {
				parent->closeThirdSection();
			};
		} else if (_controller->wrap() == Wrap::Layer) {
			action = [=] {
				parent->hideLayer();
				parent->hideSpecialLayer();
			};
		}
		return action
			? Ui::Controls::DefaultSwipeBackHandlerFinishData([=] {
				checkBeforeClose(crl::guard(this, action));
			})
			: Ui::Controls::SwipeHandlerFinishData();
	};

	Ui::Controls::SetupSwipeHandler({
		.widget = widget,
		.scroll = _scroll.data(),
		.update = std::move(update),
		.init = std::move(init),
		.onLifetime = &_swipeHandlerLifetime,
	});
}

Key ContentMemento::key() const {
	if (const auto topic = this->topic()) {
		return Key(topic);
	} else if (const auto sublist = this->sublist()) {
		return Key(sublist);
	} else if (const auto savedMessages = this->savedMessages()) {
		return Key(savedMessages);
	} else if (const auto peer = this->peer()) {
		return Key(peer);
	} else if (const auto poll = this->poll()) {
		return Key(poll, pollContextId());
	} else if (const auto self = settingsSelf()) {
		return Settings::Tag{ self };
	} else if (const auto gifts = giftsPeer()) {
		return PeerGifts::Tag{
			gifts,
			giftsCollectionId(),
		};
	} else if (const auto stories = storiesPeer()) {
		return Stories::Tag{
			stories,
			storiesAlbumId(),
			storiesAddToAlbumId(),
		};
	} else if (const auto music = musicPeer()) {
		return Saved::MusicTag{ music };
	} else if (statisticsTag().peer) {
		return statisticsTag();
	} else if (const auto starref = starrefPeer()) {
		return BotStarRef::Tag(starref, starrefType());
	} else if (const auto who = reactionsWhoReadIds()) {
		return Key(who, _reactionsSelected, _pollReactionsContextId);
	} else if (const auto another = globalMediaSelf()) {
		return GlobalMedia::Tag{ another };
	} else {
		return Downloads::Tag();
	}
}

ContentMemento::ContentMemento(
	not_null<PeerData*> peer,
	Data::ForumTopic *topic,
	Data::SavedSublist *sublist,
	PeerId migratedPeerId)
: _peer(peer)
, _migratedPeerId((!topic && !sublist && peer->migrateFrom())
	? peer->migrateFrom()->id
	: 0)
, _topic(topic)
, _sublist(sublist) {
	if (_topic) {
		_peer->owner().itemIdChanged(
		) | rpl::on_next([=](const Data::Session::IdChange &change) {
			if (_topic->rootId() == change.oldId) {
				_topic = _topic->forum()->topicFor(change.newId.msg);
			}
		}, _lifetime);
	}
}

ContentMemento::ContentMemento(not_null<Data::SavedMessages*> savedMessages)
: _peer(savedMessages->session().user().get())
, _savedMessages(savedMessages) {
	Expects(!savedMessages->parentChat());
}

ContentMemento::ContentMemento(Settings::Tag settings)
: _settingsSelf(settings.self.get()) {
}

ContentMemento::ContentMemento(Downloads::Tag downloads) {
}

ContentMemento::ContentMemento(Stories::Tag stories)
: _storiesPeer(stories.peer)
, _storiesAlbumId(stories.albumId)
, _storiesAddToAlbumId(stories.addingToAlbumId) {
}

ContentMemento::ContentMemento(Saved::MusicTag music)
: _musicPeer(music.peer) {
}

ContentMemento::ContentMemento(PeerGifts::Tag gifts)
: _giftsPeer(gifts.peer)
, _giftsCollectionId(gifts.collectionId) {
}

ContentMemento::ContentMemento(Statistics::Tag statistics)
: _statisticsTag(statistics) {
}

ContentMemento::ContentMemento(BotStarRef::Tag starref)
: _starrefPeer(starref.peer)
, _starrefType(starref.type) {
}

ContentMemento::ContentMemento(GlobalMedia::Tag global)
: _globalMediaSelf(global.self) {
}

ContentMemento::ContentMemento(
	std::shared_ptr<Api::WhoReadList> whoReadIds,
	FullMsgId contextId,
	Data::ReactionId selected)
: _reactionsWhoReadIds(whoReadIds
	? whoReadIds
	: std::make_shared<Api::WhoReadList>())
, _reactionsSelected(selected)
, _pollReactionsContextId(contextId) {
}

} // namespace Info
