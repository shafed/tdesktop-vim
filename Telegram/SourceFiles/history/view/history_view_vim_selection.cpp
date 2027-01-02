/*
This file is part of Telegram Desktop,
the official desktop application for the Telegram messaging service.

For license and copyright information please follow this link:
https://github.com/telegramdesktop/tdesktop/blob/master/LEGAL
*/
#include "history/view/history_view_vim_selection.h"

#include "core/application.h"
#include "core/core_settings.h"
#include "data/data_document.h"
#include "data/data_groups.h"
#include "data/data_media_types.h"
#include "data/data_message_reactions.h"
#include "data/data_session.h"
#include "data/data_web_page.h"
#include "history/view/history_view_element.h"
#include "history/view/history_view_reply.h"
#include "history/view/history_view_vim_hints.h"
#include "history/view/media/history_view_media.h"
#include "lang/lang_keys.h"
#include "main/main_session.h"
#include "history/view/reactions/history_view_reactions_selector.h"
#include "history/history.h"
#include "history/history_item.h"
#include "media/audio/media_audio.h"
#include "media/player/media_player_instance.h"
#include "media/media_common.h"
#include "ui/effects/reaction_fly_animation.h"

namespace HistoryView {
namespace {

using Command = ChatHelpers::VimMessageCommand;
using Result = ChatHelpers::VimMessageResult;

constexpr auto kSpeedStep = 0.25;

[[nodiscard]] HistoryItemsList GroupItems(not_null<HistoryItem*> item) {
	if (const auto group = item->history()->owner().groups().find(item)) {
		return group->items;
	}
	return { item };
}

[[nodiscard]] bool TogglePlayback() {
	const auto player = ::Media::Player::instance();
	const auto type = player->getActiveType();
	const auto state = player->getState(type);
	if (!state.id || IsStopped(state.state)) {
		return false;
	}
	player->playPause(type);
	return true;
}

[[nodiscard]] float64 ChangePlaybackSpeed(int steps) {
	const auto player = ::Media::Player::instance();
	const auto song = (player->getActiveType() == AudioMsgId::Type::Song);
	auto &settings = Core::App().settings();
	const auto current = song
		? settings.audioPlaybackSpeed()
		: settings.voicePlaybackSpeed();
	const auto speed = steps
		? std::clamp(
			(base::SafeRound(current / kSpeedStep) + steps) * kSpeedStep,
			::Media::kSpeedMin,
			::Media::kSpeedMax)
		: 1.;
	if (song) {
		settings.setAudioPlaybackSpeed(speed);
	} else {
		settings.setVoicePlaybackSpeed(speed);
	}
	Core::App().saveSettingsDelayed();
	player->updatePlaybackSpeed();
	return speed;
}

[[nodiscard]] std::vector<Data::ReactionId> ShownReactions(
		not_null<HistoryItem*> item) {
	auto list = item->reactionsWithLocal();
	list.erase(ranges::remove_if(list, [](const Data::MessageReaction &r) {
		return r.id.paid();
	}), end(list));
	const auto &all = item->history()->owner().reactions().list(
		Data::Reactions::Type::All);
	const auto order = [&](const Data::ReactionId &id) {
		return ranges::find(all, id, &Data::Reaction::id) - begin(all);
	};
	if (!item->reactionsAreTags()) {
		ranges::stable_sort(list, [&](
				const Data::MessageReaction &a,
				const Data::MessageReaction &b) {
			const auto acount = a.count - (a.my ? 1 : 0);
			const auto bcount = b.count - (b.my ? 1 : 0);
			return (acount != bcount)
				? (acount > bcount)
				: (order(a.id) < order(b.id));
		});
	}
	return list
		| ranges::views::transform(&Data::MessageReaction::id)
		| ranges::to_vector;
}

} // namespace

VimSelection::VimSelection(not_null<VimSelectionDelegate*> delegate)
: _delegate(delegate) {
}

VimSelection::~VimSelection() = default;

HistoryItem *VimSelection::item() const {
	return _item;
}

bool VimSelection::pendingEdge() const {
	return (_pendingEdge != Edge::None) || _pendingItem;
}

std::vector<Element*> VimSelection::elements() const {
	auto result = _delegate->vimAccessible();
	result.erase(ranges::remove_if(result, [](Element *view) {
		return view->data()->isService();
	}), end(result));
	return result;
}

bool VimSelection::selectLast() {
	const auto list = elements();
	if (list.empty()) {
		return false;
	}
	const auto visibleBottom = _delegate->vimVisibleBottom();
	const auto visible = visibleBottom - _delegate->vimVisibleTop();
	auto target = list.back();
	for (const auto element : list) {
		const auto top = _delegate->vimTop(element);
		const auto shown = std::min(element->height(), visible);
		if (top >= 0 && top + shown / 2 < visibleBottom) {
			target = element;
		} else if (top >= visibleBottom) {
			break;
		}
	}
	select(target);
	return true;
}

void VimSelection::selectJumped(not_null<HistoryItem*> item) {
	if (_item) {
		_pendingEdge = Edge::None;
		_pendingItem = item;
		applyPendingEdge();
	}
}

bool VimSelection::toggleReaction(int index) {
	const auto view = _delegate->vimViewFor(_item);
	if (!view) {
		return false;
	}
	const auto item = view->data();
	const auto list = ShownReactions(item);
	if (index < 0 || index >= int(list.size())) {
		return false;
	}
	const auto &id = list[index];
	const auto chosen = ranges::contains(item->chosenReactions(), id);
	if (!chosen && _delegate->vimShowReactPremiumError(item, id)) {
		return false;
	}
	item->toggleReaction(id, HistoryReactionSource::Existing);
	if (!chosen) {
		if (const auto now = _delegate->vimViewFor(item)) {
			now->animateReaction({ .id = id });
		}
	}
	return true;
}

Result VimSelection::command(Command command) {
	const auto view = _delegate->vimViewFor(_item);
	if (!view) {
		return reselect() ? Result::Stay : Result::Leave;
	}
	switch (command) {
	case Command::Up:
	case Command::Down: {
		const auto list = elements();
		const auto i = ranges::find(list, view);
		if (i == end(list)) {
			return Result::Leave;
		} else if (command == Command::Down) {
			if (i + 1 == end(list)) {
				return Result::Leave;
			}
			select(*(i + 1));
		} else if (i != begin(list)) {
			select(*(i - 1));
		} else {
			_delegate->vimScrollTo(0);
		}
	} break;
	case Command::Top:
	case Command::Bottom: selectEdge(command == Command::Top); break;
	case Command::HalfPageUp: scrollPage(view, -0.5); break;
	case Command::HalfPageDown: scrollPage(view, 0.5); break;
	case Command::PageUp: scrollPage(view, -1.); break;
	case Command::PageDown: scrollPage(view, 1.); break;
	case Command::Open: return open(view, false);
	case Command::OpenNearest: return open(view, true);
	case Command::Reactions: showMenu(view, true); break;
	case Command::Menu: showMenu(view, false); break;
	case Command::SpeedUp: changeSpeed(1); break;
	case Command::SpeedDown: changeSpeed(-1); break;
	case Command::SpeedReset: changeSpeed(0); break;
	case Command::Transcribe: transcribe(view); break;
	case Command::Select:
		if (_visualAnchor) {
			stopVisual(true);
		} else {
			startVisual(view);
		}
		break;
	case Command::Cancel:
		if (!_visualAnchor) {
			return Result::Leave;
		}
		stopVisual(true);
		break;
	default:
		stopVisual(false);
		return _delegate->vimAct(command, view);
	}
	return Result::Stay;
}

void VimSelection::finish() {
	stopVisual(false);
	_top = -1;
	_pendingEdge = Edge::None;
	_pendingItem = nullptr;
	if (const auto view = _delegate->vimViewFor(base::take(_item))) {
		_delegate->vimRepaint(view);
	}
}

void VimSelection::selectByClick(not_null<Element*> view) {
	if (!view->data()->isService() && _delegate->vimEnterSelection()) {
		mark(view);
	}
}

void VimSelection::applyPendingEdge() {
	if (_pendingItem) {
		const auto view = _delegate->vimViewFor(_pendingItem);
		if (view && _delegate->vimTop(view) >= 0) {
			_pendingItem = nullptr;
			mark(view);
		}
		return;
	} else if (_pendingEdge == Edge::None) {
		return;
	}
	const auto top = (_pendingEdge == Edge::Top);
	const auto list = elements();
	if (!_delegate->vimEdgeLoaded(top) || list.empty()) {
		return;
	}
	_pendingEdge = Edge::None;
	select(top ? list.front() : list.back());
}

void VimSelection::itemRemoved(not_null<const HistoryItem*> item) {
	if (_item == item) {
		_item = nullptr;
	}
	if (_pendingItem == item) {
		_pendingItem = nullptr;
	}
	if (_visualAnchor == item) {
		stopVisual(false);
	}
	_visualItems.erase(
		ranges::remove(_visualItems, item.get()),
		end(_visualItems));
}

bool VimSelection::showHints() {
	const auto visibleTop = _delegate->vimVisibleTop();
	const auto visibleBottom = _delegate->vimVisibleBottom();
	auto hints = std::vector<VimHint>();
	for (const auto view : elements()) {
		const auto top = _delegate->vimTop(view);
		if (top >= 0
			&& top < visibleBottom
			&& top + view->height() > visibleTop) {
			VimCollectHints(
				hints,
				view,
				QPoint(_delegate->vimLeft(view), top),
				visibleTop,
				visibleBottom);
		}
	}
	return startHints(std::move(hints));
}

bool VimSelection::startHints(std::vector<VimHint> hints) {
	const auto visibleTop = _delegate->vimVisibleTop();
	const auto visibleBottom = _delegate->vimVisibleBottom();
	const auto widget = _delegate->vimWidget();
	_hints = hints.empty()
		? nullptr
		: std::make_unique<VimLinkHints>(
			widget,
			QRect(0, visibleTop, widget->width(), visibleBottom - visibleTop),
			std::move(hints));
	return (_hints != nullptr);
}

bool VimSelection::hintKey(QChar key) {
	if (!_hints) {
		return false;
	}
	const auto chosen = key.isNull() ? std::nullopt : _hints->key(key);
	if (key.isNull() || _hints->finished()) {
		_hints = nullptr;
	}
	const auto active = (_hints != nullptr);
	if (chosen) {
		_delegate->vimActivate(chosen->link, chosen->itemId);
	}
	return active;
}

void VimSelection::select(not_null<Element*> view) {
	mark(view);
	scrollTo(view);
}

void VimSelection::mark(not_null<Element*> view) {
	if (const auto was = _delegate->vimViewFor(_item)) {
		_delegate->vimRepaint(was);
	}
	_item = view->data();
	_top = _delegate->vimTop(view);
	_delegate->vimRepaint(view);
	if (_visualAnchor) {
		updateVisual();
	}
}

void VimSelection::scrollTo(not_null<Element*> view) {
	const auto top = _delegate->vimTop(view);
	if (top < 0) {
		return;
	}
	const auto bottom = top + view->height();
	const auto visibleTop = _delegate->vimVisibleTop();
	const auto visibleBottom = _delegate->vimVisibleBottom();
	const auto visible = visibleBottom - visibleTop;
	if (top < visibleTop || bottom - top > visible) {
		_delegate->vimScrollTo(top);
	} else if (bottom > visibleBottom) {
		_delegate->vimScrollTo(bottom - visible);
	}
}

void VimSelection::scrollToCenter(not_null<Element*> view) {
	const auto top = _delegate->vimTop(view);
	if (top < 0) {
		return;
	}
	const auto visible = _delegate->vimVisibleBottom()
		- _delegate->vimVisibleTop();
	_delegate->vimScrollTo(top - std::max(visible - view->height(), 0) / 2);
}

void VimSelection::scrollPage(not_null<Element*> view, float64 pages) {
	const auto top = _delegate->vimTop(view);
	if (top < 0) {
		return;
	}
	const auto visibleTop = _delegate->vimVisibleTop();
	const auto visibleBottom = _delegate->vimVisibleBottom();
	const auto delta = int(base::SafeRound(
		pages * (visibleBottom - visibleTop)));
	_delegate->vimScrollTo(visibleTop + delta);
	// WHY: the probe follows the viewport, not the item, so media taller
	// than a half page cannot pin the selection in place.
	const auto probe = std::clamp(
		top + view->height() / 2,
		visibleTop,
		visibleBottom);
	const auto y = probe + delta;
	auto target = view.get();
	for (const auto element : elements()) {
		const auto elementTop = _delegate->vimTop(element);
		if (elementTop < 0) {
			continue;
		}
		target = element;
		if (elementTop + element->height() > y) {
			break;
		}
	}
	mark(target);
}

void VimSelection::selectEdge(bool top) {
	const auto list = elements();
	if (_delegate->vimEdgeLoaded(top) && !list.empty()) {
		select(top ? list.front() : list.back());
		return;
	}
	_pendingEdge = top ? Edge::Top : Edge::Bottom;
	_delegate->vimJumpToEdge(top);
}

bool VimSelection::reselect() {
	_item = nullptr;
	const auto y = std::exchange(_top, -1);
	if (y < 0) {
		return false;
	}
	auto target = (Element*)nullptr;
	for (const auto element : elements()) {
		const auto top = _delegate->vimTop(element);
		if (top < 0) {
			continue;
		}
		target = element;
		if (top + element->height() > y) {
			break;
		}
	}
	if (!target) {
		return false;
	}
	select(target);
	return true;
}

Result VimSelection::open(not_null<Element*> view, bool nearest) {
	const auto item = view->data();
	const auto media = item->media();
	const auto preview = media && media->webpage();
	if (!nearest && preview && openLinks(view)) {
		return _hints ? Result::Hints : Result::Stay;
	}
	if (const auto photo = media ? media->photo() : nullptr) {
		_delegate->vimOpenPhoto(photo, item->fullId());
		return Result::Stay;
	} else if (const auto document = media ? media->document() : nullptr) {
		openDocument(document, item);
		return Result::Stay;
	}
	if (!nearest) {
		if (openLinks(view)) {
			return _hints ? Result::Hints : Result::Stay;
		}
	}
	if (TogglePlayback()) {
		return Result::Stay;
	}
	const auto list = elements();
	const auto i = ranges::find(list, view.get());
	if (i == end(list)) {
		return Result::Stay;
	}
	const auto playable = [](Element *element) {
		return VimPlayableDocument(element->data()) != nullptr;
	};
	const auto unlistened = std::find_if(
		begin(list),
		end(list),
		[&](Element *element) {
			return element->data()->isIncomingUnreadMedia()
				&& playable(element);
		});
	const auto below = std::find_if(i + 1, end(list), playable);
	const auto above = std::find_if(
		std::make_reverse_iterator(i),
		rend(list),
		playable);
	const auto hasBelow = (below != end(list));
	const auto hasAbove = (above != rend(list));
	const auto target = (!nearest && unlistened != end(list))
		? *unlistened
		: (hasBelow
			&& (!hasAbove
				|| (below - i) <= (above - std::make_reverse_iterator(i) + 1)))
		? *below
		: hasAbove
		? *above
		: nullptr;
	if (target) {
		const auto targetItem = target->data();
		_delegate->vimOpenDocument(
			VimPlayableDocument(targetItem),
			targetItem->fullId());
		select(target);
		scrollToCenter(target);
	}
	return Result::Stay;
}

bool VimSelection::openLinks(not_null<Element*> view) {
	const auto top = _delegate->vimTop(view);
	if (top < 0) {
		return false;
	}
	auto hints = std::vector<VimHint>();
	VimCollectHints(
		hints,
		view,
		QPoint(_delegate->vimLeft(view), top),
		_delegate->vimVisibleTop(),
		_delegate->vimVisibleBottom());
	if (const auto reply = view->Get<Reply>()) {
		if (const auto link = reply->link()) {
			const auto inner = view->innerGeometry();
			hints.insert(hints.begin(), {
				.position = QPoint(
					_delegate->vimLeft(view) + inner.x(),
					std::max(top + inner.y(), _delegate->vimVisibleTop())),
				.link = link,
				.itemId = view->data()->fullId(),
			});
		}
	}
	if (hints.empty()) {
		return false;
	} else if (hints.size() == 1) {
		_delegate->vimActivate(hints.front().link, hints.front().itemId);
		return true;
	}
	return startHints(std::move(hints));
}

void VimSelection::openDocument(
		not_null<DocumentData*> document,
		not_null<HistoryItem*> item) {
	const auto id = item->fullId();
	_downloading.destroy();
	_delegate->vimOpenDocument(document, id);
	const auto generic = !VimPlayableDocument(item)
		&& !document->isAnimation()
		&& !document->isTheme()
		&& !document->sticker();
	if (!generic
		|| !document->loading()
		|| !document->filepath(true).isEmpty()) {
		return;
	}
	_delegate->vimToast(tr::lng_contacts_loading(tr::now));
	document->session().downloaderTaskFinished(
	) | rpl::on_next([=] {
		if (!document->filepath(true).isEmpty()) {
			_downloading.destroy();
			_delegate->vimOpenDocument(document, id);
		} else if (!document->loading()) {
			_downloading.destroy();
		}
	}, _downloading);
}

void VimSelection::showMenu(not_null<Element*> view, bool reactions) {
	const auto geometry = view->innerGeometry().translated(
		0,
		_delegate->vimTop(view));
	const auto position = QPoint(
		geometry.x() + geometry.width() / 2,
		std::clamp(
			geometry.y() + geometry.height() / 2,
			_delegate->vimVisibleTop(),
			_delegate->vimVisibleBottom()));
	if (const auto menu = _delegate->vimShowMenu(position)) {
		Reactions::SetupMenuKeyboard(menu, reactions);
	}
}

void VimSelection::startVisual(not_null<Element*> view) {
	_visualAnchor = view->data();
	_visualItems.clear();
	updateVisual();
}

void VimSelection::updateVisual() {
	const auto list = elements();
	const auto anchor = ranges::find(list, _delegate->vimViewFor(_visualAnchor));
	const auto current = ranges::find(list, _delegate->vimViewFor(_item));
	if (anchor == end(list) || current == end(list)) {
		stopVisual(false);
		return;
	}
	const auto [from, till] = std::minmax(anchor, current);
	auto wanted = std::vector<HistoryItem*>();
	for (auto i = from; i != till + 1; ++i) {
		wanted.push_back((*i)->data());
	}
	for (const auto item : _visualItems) {
		if (!ranges::contains(wanted, item)) {
			if (const auto view = _delegate->vimViewFor(item)) {
				_delegate->vimSetSelected(view, false);
			}
		}
	}
	for (const auto item : wanted) {
		if (!ranges::contains(_visualItems, item)) {
			if (const auto view = _delegate->vimViewFor(item)) {
				_delegate->vimSetSelected(view, true);
			}
		}
	}
	_visualItems = std::move(wanted);
}

void VimSelection::stopVisual(bool clear) {
	if (clear) {
		for (const auto item : _visualItems) {
			if (const auto view = _delegate->vimViewFor(item)) {
				_delegate->vimSetSelected(view, false);
			}
		}
	}
	_visualAnchor = nullptr;
	_visualItems.clear();
}

void VimSelection::changeSpeed(int steps) {
	_delegate->vimToast(u"%1x"_q.arg(ChangePlaybackSpeed(steps)));
}

void VimSelection::transcribe(not_null<Element*> view) {
	// The media's own transcribe button: same premium, trial and length checks.
	const auto media = view->media();
	if (const auto link = media ? media->transcribeLink() : nullptr) {
		_delegate->vimActivate(link, view->data()->fullId());
	} else {
		_delegate->vimToast(u"Nothing to transcribe"_q);
	}
}

DocumentData *VimPlayableDocument(not_null<HistoryItem*> item) {
	const auto media = item->media();
	const auto document = media ? media->document() : nullptr;
	return (document
		&& (document->isVoiceMessage()
			|| document->isSong()
			|| document->isAudioFile()
			|| document->isVideoMessage()
			|| document->isVideoFile()))
		? document
		: nullptr;
}

std::pair<PhotoData*, HistoryItem*> VimMessagePhoto(
		not_null<HistoryItem*> item) {
	for (const auto &part : GroupItems(item)) {
		const auto media = part->media();
		const auto page = media ? media->webpage() : nullptr;
		const auto photo = (media && media->photo())
			? media->photo()
			: page
			? page->photo
			: nullptr;
		if (photo) {
			return { photo, part };
		}
	}
	return {};
}

} // namespace HistoryView
