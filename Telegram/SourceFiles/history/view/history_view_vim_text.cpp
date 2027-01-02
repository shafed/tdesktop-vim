/*
This file is part of Telegram Desktop,
the official desktop application for the Telegram messaging service.

For license and copyright information please follow this link:
https://github.com/telegramdesktop/tdesktop/blob/master/LEGAL
*/
#include "history/view/history_view_vim_text.h"

#include "chat_helpers/vim_mode.h"
#include "history/view/history_view_cursor_state.h"
#include "history/view/history_view_element.h"
#include "history/history_item.h"
#include "styles/style_chat.h"

#include <QtGui/QKeyEvent>

namespace HistoryView {
namespace {

constexpr auto kMaxCount = 9999;

[[nodiscard]] int MaxOffset(not_null<Element*> view) {
	return int(view->adjustSelection(
		TextSelection(0, 0xFFFF),
		TextSelectType::Letters).to);
}

[[nodiscard]] QString CollectText(not_null<Element*> view, int size) {
	const auto full = view->selectedText(
		TextSelection(0, uint16(size))).rich.text;
	if (full.size() == size) {
		return full;
	}
	auto result = QString();
	result.reserve(size);
	for (auto i = 0; i != size; ++i) {
		const auto one = view->selectedText(
			TextSelection(uint16(i), uint16(i + 1))).rich.text;
		result.append(one.isEmpty()
			? QChar(QChar::ObjectReplacementCharacter)
			: one[0]);
	}
	return result;
}

[[nodiscard]] bool IsSentenceEnd(QChar ch) {
	return (ch == '.') || (ch == '!') || (ch == '?') || (ch == u'…');
}

[[nodiscard]] bool IsSentenceTail(QChar ch) {
	return IsSentenceEnd(ch)
		|| (ch == ')')
		|| (ch == ']')
		|| (ch == '"')
		|| (ch == '\'')
		|| (ch == u'»');
}

[[nodiscard]] QChar Reversed(QChar how) {
	switch (how.unicode()) {
	case 'f': return 'F';
	case 'F': return 'f';
	case 't': return 'T';
	case 'T': return 't';
	}
	return how;
}

} // namespace

std::optional<MessageSelection> VimTextMode::startCaret(
		not_null<Element*> view) {
	if (!prepare(view)) {
		return std::nullopt;
	}
	_mode = Mode::Caret;
	_anchor = _cursor = 0;
	return produce();
}

std::optional<MessageSelection> VimTextMode::startVisualAll(
		not_null<Element*> view) {
	if (!prepare(view)) {
		return std::nullopt;
	}
	_mode = Mode::Visual;
	_anchor = 0;
	_cursor = size() - 1;
	return produce();
}

void VimTextMode::reset() {
	_view = nullptr;
	_item = nullptr;
	_text = QString();
	_mode = Mode::None;
	_anchor = _cursor = _count = 0;
	_column = -1;
	_pending = QChar();
	_produced = TextSelection();
}

bool VimTextMode::prepare(not_null<Element*> view) {
	const auto max = MaxOffset(view);
	if (max <= 0 || max >= 0xFFFF) {
		reset();
		return false;
	}
	_view = view;
	_item = view->data();
	_text = CollectText(view, max);
	_count = 0;
	_column = -1;
	_pending = QChar();
	return true;
}

bool VimTextMode::adopt(
		not_null<Element*> view,
		const MessageSelection &current) {
	if (!current.isFlat() || current.flat.empty() || !prepare(view)) {
		reset();
		return false;
	}
	const auto flat = current.flat;
	const auto anchor = current.anchor.isFlat()
		? current.anchor.flat.offset()
		: flat.from;
	const auto focus = current.focus.isFlat()
		? current.focus.flat.offset()
		: flat.to;
	const auto last = size() - 1;
	const auto from = std::clamp(int(flat.from), 0, last);
	const auto till = std::clamp(int(flat.to) - 1, 0, last);
	const auto focusAtEnd = (focus >= anchor);
	_mode = Mode::Visual;
	_anchor = focusAtEnd ? from : till;
	_cursor = focusAtEnd ? till : from;
	return true;
}

MessageSelection VimTextMode::produce() {
	const auto from = (_mode == Mode::Visual)
		? std::min(_anchor, _cursor)
		: _cursor;
	const auto till = ((_mode == Mode::Visual)
		? std::max(_anchor, _cursor)
		: _cursor) + 1;
	const auto forward = (_cursor >= _anchor);
	const auto start = MessageSelectionFlatEndpoint{ uint16(from) };
	const auto end = MessageSelectionFlatEndpoint{ uint16(till) };
	auto result = MessageSelection::Flat(
		TextSelection(uint16(from), uint16(till)),
		forward ? start : end,
		forward ? end : start);
	_produced = result.flatSelection();
	return result;
}

VimTextResult VimTextMode::update() {
	return { VimTextAction::Update, produce() };
}

int VimTextMode::size() const {
	return int(_text.size());
}

int VimTextMode::kind(int index, bool big) const {
	const auto ch = _text[index];
	if (ch.isSpace()) {
		return 0;
	} else if (big || ch.isLetterOrNumber() || ch == '_') {
		return 2;
	}
	return 1;
}

int VimTextMode::wordForward(int from, bool big) const {
	const auto n = size();
	auto i = from;
	if (const auto k = kind(i, big)) {
		while (i < n && kind(i, big) == k) {
			++i;
		}
	}
	while (i < n && !kind(i, big)) {
		++i;
	}
	return std::min(i, n - 1);
}

int VimTextMode::wordEnd(int from, bool big) const {
	const auto n = size();
	auto i = from + 1;
	while (i < n && !kind(i, big)) {
		++i;
	}
	if (i >= n) {
		return n - 1;
	}
	const auto k = kind(i, big);
	while (i + 1 < n && kind(i + 1, big) == k) {
		++i;
	}
	return i;
}

int VimTextMode::wordBackward(int from, bool big) const {
	auto i = from - 1;
	while (i > 0 && !kind(i, big)) {
		--i;
	}
	if (i <= 0) {
		return 0;
	}
	const auto k = kind(i, big);
	while (i > 0 && kind(i - 1, big) == k) {
		--i;
	}
	return i;
}

std::vector<int> VimTextMode::sentenceStarts() const {
	const auto n = size();
	auto result = std::vector<int>{ 0 };
	const auto skipSpaces = [&](int i) {
		while (i < n && _text[i].isSpace()) {
			++i;
		}
		return i;
	};
	for (auto i = 0; i != n; ++i) {
		auto next = -1;
		if (_text[i] == '\n') {
			next = skipSpaces(i + 1);
		} else if (IsSentenceEnd(_text[i])) {
			auto j = i + 1;
			while (j < n && IsSentenceTail(_text[j])) {
				++j;
			}
			if (j < n && _text[j].isSpace()) {
				next = skipSpaces(j);
			}
		}
		if (next > 0 && next < n) {
			result.push_back(next);
		}
	}
	ranges::sort(result);
	result.erase(ranges::unique(result), end(result));
	return result;
}

int VimTextMode::paragraphStart(int from) const {
	auto i = from;
	while (i > 0 && _text[i - 1] != '\n') {
		--i;
	}
	return i;
}

int VimTextMode::paragraphEnd(int from) const {
	const auto n = size();
	auto i = from;
	while (i + 1 < n && _text[i + 1] != '\n') {
		++i;
	}
	return i;
}

std::vector<int> VimTextMode::lineStarts() const {
	const auto n = size();
	auto result = std::vector<int>{ 0 };
	for (auto i = 0; i + 1 < n; ++i) {
		if (_text[i] == '\n') {
			result.push_back(i + 1);
		}
	}
	if (_view) {
		// WHY: Ui::Text gives no symbol geometry, so wrapped lines are
		// found by asking for the symbol at the left edge of each row.
		const auto inner = _view->innerGeometry();
		const auto step = std::max(st::messageTextStyle.font->height / 2, 1);
		auto request = StateRequest();
		request.flags = Ui::Text::StateRequest::Flag::LookupSymbol;
		for (auto y = inner.y(); y < inner.y() + inner.height(); y += step) {
			const auto state = _view->textState(
				QPoint(inner.x() + 1, y),
				request);
			const auto offset = int(state.symbol)
				+ (state.afterSymbol ? 1 : 0);
			if (offset > 0 && offset < n) {
				result.push_back(offset);
			}
		}
	}
	ranges::sort(result);
	result.erase(ranges::unique(result), end(result));
	return result;
}

int VimTextMode::lineFor(const std::vector<int> &starts, int at) const {
	const auto i = ranges::upper_bound(starts, at);
	return int(i - begin(starts)) - 1;
}

int VimTextMode::lineEnd(const std::vector<int> &starts, int line) const {
	auto result = (line + 1 < int(starts.size()))
		? (starts[line + 1] - 1)
		: (size() - 1);
	if (result > starts[line] && _text[result] == '\n') {
		--result;
	}
	return result;
}

int VimTextMode::moveLines(int lines) {
	const auto starts = lineStarts();
	const auto line = lineFor(starts, _cursor);
	if (_column < 0) {
		_column = _cursor - starts[line];
	}
	const auto target = std::clamp(line + lines, 0, int(starts.size()) - 1);
	if (target == line) {
		return _cursor;
	}
	return std::min(starts[target] + _column, lineEnd(starts, target));
}

std::optional<int> VimTextMode::find(QChar what, QChar how) const {
	const auto n = size();
	const auto till = (how == 't' || how == 'T');
	if (how == 'f' || how == 't') {
		for (auto i = _cursor + (till ? 2 : 1); i < n; ++i) {
			if (_text[i] == what) {
				return till ? (i - 1) : i;
			}
		}
	} else {
		for (auto i = _cursor - (till ? 2 : 1); i >= 0; --i) {
			if (_text[i] == what) {
				return till ? (i + 1) : i;
			}
		}
	}
	return std::nullopt;
}

std::optional<int> VimTextMode::motion(QChar latin) {
	const auto n = size();
	const auto c = _cursor;
	if (latin == 'j' || latin == 'k') {
		return moveLines((latin == 'j') ? 1 : -1);
	}
	_column = -1;
	switch (latin.unicode()) {
	case 'h': return std::max(c - 1, 0);
	case 'l': return std::min(c + 1, n - 1);
	case 'w': return wordForward(c, false);
	case 'W': return wordForward(c, true);
	case 'e': return wordEnd(c, false);
	case 'E': return wordEnd(c, true);
	case 'b': return wordBackward(c, false);
	case 'B': return wordBackward(c, true);
	case 'G': return n - 1;
	case '0':
	case '^':
	case '$': {
		const auto starts = lineStarts();
		const auto line = lineFor(starts, c);
		if (latin == '$') {
			return lineEnd(starts, line);
		}
		auto result = starts[line];
		if (latin == '^') {
			const auto last = lineEnd(starts, line);
			while (result < last && _text[result].isSpace()) {
				++result;
			}
		}
		return result;
	}
	case '(':
	case ')': {
		const auto starts = sentenceStarts();
		if (latin == ')') {
			const auto i = ranges::upper_bound(starts, c);
			return (i != end(starts)) ? *i : (n - 1);
		}
		const auto i = ranges::lower_bound(starts, c);
		return (i != begin(starts)) ? *(i - 1) : 0;
	}
	case '{': {
		const auto start = paragraphStart(c);
		return (start == c && c > 0) ? paragraphStart(c - 1) : start;
	}
	case '}': {
		const auto till = paragraphEnd(c);
		return (till != c)
			? till
			: (c + 2 < n)
			? paragraphEnd(c + 2)
			: (n - 1);
	}
	}
	return std::nullopt;
}

bool VimTextMode::selectObject(QChar type, bool around) {
	const auto n = size();
	const auto c = _cursor;
	auto from = c;
	auto till = c;
	switch (type.unicode()) {
	case 'w':
	case 'W': {
		const auto big = (type == 'W');
		const auto k = kind(c, big);
		while (from > 0 && kind(from - 1, big) == k) {
			--from;
		}
		while (till + 1 < n && kind(till + 1, big) == k) {
			++till;
		}
		if (around && k) {
			if (till + 1 < n && !kind(till + 1, big)) {
				while (till + 1 < n && !kind(till + 1, big)) {
					++till;
				}
			} else {
				while (from > 0 && !kind(from - 1, big)) {
					--from;
				}
			}
		}
	} break;
	case 's': {
		const auto starts = sentenceStarts();
		const auto next = ranges::upper_bound(starts, c);
		from = *(next - 1);
		till = (next != end(starts)) ? (*next - 1) : (n - 1);
		if (!around) {
			while (till > from && _text[till].isSpace()) {
				--till;
			}
		}
	} break;
	case 'p': {
		from = paragraphStart(c);
		till = paragraphEnd(c);
		if (around && till + 1 < n) {
			++till;
		}
	} break;
	default: return false;
	}
	_anchor = from;
	_cursor = till;
	return true;
}

VimTextResult VimTextMode::key(
		not_null<Element*> view,
		const MessageSelection &current,
		not_null<QKeyEvent*> e) {
	const auto swallow = VimTextResult{ VimTextAction::Swallow };
	if (_mode == Mode::None
		|| _item != view->data()
		|| current.flatSelection() != _produced) {
		if (!adopt(view, current)) {
			return {};
		}
	}
	_view = view;
	if (e->key() == Qt::Key_Escape) {
		reset();
		return { VimTextAction::Leave };
	}
	const auto mods = e->modifiers()
		& ~(Qt::KeypadModifier | Qt::GroupSwitchModifier);
	const auto text = e->text();
	const auto arrow = ChatHelpers::VimArrowChar(e);
	if (arrow.isNull()
		&& ((mods & ~Qt::ShiftModifier)
			|| text.isEmpty()
			|| !text[0].isPrint())) {
		return {};
	}
	const auto latin = arrow.isNull() ? ChatHelpers::VimCommandChar(e) : arrow;
	const auto visual = (_mode == Mode::Visual);
	const auto count = base::take(_count);
	const auto times = std::max(count, 1);
	const auto finding = [&](QChar how, QChar what) {
		for (auto i = 0; i != times; ++i) {
			if (const auto found = find(what, how)) {
				_cursor = *found;
			}
		}
		_column = -1;
		return update();
	};
	if (const auto pending = base::take(_pending); !pending.isNull()) {
		if (u"fFtT"_q.contains(pending)) {
			if (!arrow.isNull()) {
				return swallow;
			}
			_lastFind = pending;
			_lastFindChar = text[0];
			return finding(pending, text[0]);
		} else if (pending == 'i' || pending == 'a') {
			return selectObject(latin, pending == 'a') ? update() : swallow;
		} else if (pending == 'g' && latin == 'g') {
			_cursor = 0;
			_column = -1;
			return update();
		}
		return swallow;
	}
	if (latin.isDigit() && (latin != '0' || count > 0)) {
		_count = std::min(count * 10 + (latin.unicode() - '0'), kMaxCount);
		return swallow;
	}
	switch (latin.unicode()) {
	case 'f':
	case 'F':
	case 't':
	case 'T':
	case 'g':
		_pending = latin;
		_count = count;
		return swallow;
	case 'i':
	case 'a':
		if (visual) {
			_pending = latin;
		}
		return swallow;
	case ';':
	case ',':
		return _lastFind.isNull()
			? swallow
			: finding(
				(latin == ',') ? Reversed(_lastFind) : _lastFind,
				_lastFindChar);
	case 'v':
		_mode = visual ? Mode::Caret : Mode::Visual;
		_anchor = _cursor;
		return update();
	case 'c':
		_mode = Mode::Caret;
		return update();
	case 'V':
		_mode = Mode::Visual;
		_anchor = 0;
		_cursor = size() - 1;
		return update();
	case 'o':
	case 'O':
		if (!visual) {
			return swallow;
		}
		std::swap(_anchor, _cursor);
		return update();
	case 'y':
		return visual ? VimTextResult{ VimTextAction::Copy } : swallow;
	case 'r':
		return visual ? VimTextResult{ VimTextAction::Quote } : swallow;
	}
	auto moved = false;
	for (auto i = 0; i != times; ++i) {
		const auto next = motion(latin);
		if (!next) {
			break;
		}
		_cursor = *next;
		moved = true;
	}
	return moved ? update() : swallow;
}

} // namespace HistoryView
