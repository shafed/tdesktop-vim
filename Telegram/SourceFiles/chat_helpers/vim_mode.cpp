/*
This file is part of Telegram Desktop,
the official desktop application for the Telegram messaging service.

For license and copyright information please follow this link:
https://github.com/telegramdesktop/tdesktop/blob/master/LEGAL
*/
#include "chat_helpers/vim_mode.h"

#include "chat_helpers/vim_keyboard_layout.h"

#include "base/platform/base_platform_info.h"
#include "core/application.h"
#include "core/core_settings.h"
#include "core/shortcuts.h"
#include "ui/widgets/elastic_scroll.h"
#include "ui/widgets/fields/input_field.h"
#include "ui/painter.h"
#include "ui/rp_widget.h"
#include "styles/style_chat_helpers.h"

#include <fakevimhandler.h>

#include <QtCore/QFile>
#include <QtCore/QFileInfo>
#include <QtCore/QStandardPaths>
#include <QtCore/QTimer>
#include <QtGui/QGuiApplication>
#include <QtGui/QKeyEvent>
#include <QtGui/QStyleHints>
#include <QtWidgets/QApplication>
#include <QtWidgets/QTextEdit>

namespace ChatHelpers {
namespace {

constexpr auto kMaxCount = 999;

using FakeVim::Internal::ExCommand;
using FakeVim::Internal::FakeVimHandler;

const auto kCyrillic = u"ёйцукенгшщзхъфывапролджэячсмитьбю"
	"ЁЙЦУКЕНГШЩЗХЪФЫВАПРОЛДЖЭЯЧСМИТЬБЮ"_q;
const auto kQwerty = u"`qwertyuiop[]asdfghjkl;'zxcvbnm,."
	"~QWERTYUIOP{}ASDFGHJKL:\"ZXCVBNM<>"_q;
const auto kColemakDhOrtho = u"`qwfpbjluy;[]arstgmneio'zxcdvkh,."
	"~QWFPBJLUY:{}ARSTGMNEIO\"ZXCDVKH<>"_q;
const auto kGalliumS1 = u"`bldcvjfou,-]nrtsgphaei/xqmwzky';"
	"~BLDCVJFOU<_}NRTSGPHAEI?XQMWZKY\":"_q;

// Gallium keeps the motions on the QWERTY HJKL keys, as nvim does.
const auto kGalliumKeys = u"phaejklPHAEJKL"_q;
const auto kGalliumVim = u"hjkleapHJKLEAP"_q;

enum class EnglishLayout {
	Qwerty,
	ColemakDhOrtho,
	Gallium,
};

[[nodiscard]] QString VimConfigPath() {
	return QStandardPaths::writableLocation(
		QStandardPaths::GenericConfigLocation) + u"/telegram-vim/"_q;
}

// XKB keycode of the physical J key on Linux.
constexpr auto kXkbKeyJ = 44;

// The English layout of the keyboard that typed last: the compositor gives
// each keyboard its own keymap, so it is read from the keymap this client has
// now. Without one (X11, other systems) the keyboard-layout file decides.
[[nodiscard]] EnglishLayout CurrentLayout() {
	if (const auto j = VimGroupZeroChar(kXkbKeyJ, false)) {
		return (*j == u'n')
			? EnglishLayout::ColemakDhOrtho
			: (*j == u'h')
			? EnglishLayout::Gallium
			: EnglishLayout::Qwerty;
	}
	static const auto layout = [] {
		auto file = QFile(VimConfigPath() + u"keyboard-layout"_q);
		const auto name = file.open(QIODevice::ReadOnly)
			? file.readLine().trimmed()
			: QByteArray();
		return (name == "colemak_dh_ortho")
			? EnglishLayout::ColemakDhOrtho
			: (name == "gallium_s1")
			? EnglishLayout::Gallium
			: EnglishLayout::Qwerty;
	}();
	return layout;
}

[[nodiscard]] QChar LatinLetter(QChar text) {
	const auto index = kCyrillic.indexOf(text);
	if (index < 0) {
		return text;
	}
	switch (CurrentLayout()) {
	case EnglishLayout::ColemakDhOrtho: return kColemakDhOrtho[index];
	case EnglishLayout::Gallium: return kGalliumS1[index];
	case EnglishLayout::Qwerty: break;
	}
	return kQwerty[index];
}

struct PhysicalSymbol {
	QChar cyrillic;
	QChar latin;
	int linuxCode = 0;
	int windowsCode = 0;
	int macCode = 0;
};

// Symbols the Russian layout puts on other keys than the Latin one.
const auto kPhysicalSymbols = std::array<PhysicalSymbol, 8>{ {
	{ u'.', u'/', 61, 0x35, 0x2C },
	{ u',', u'?', 61, 0x35, 0x2C },
	{ u'"', u'@', 11, 0x03, 0x13 },
	{ u'\u2116', u'#', 12, 0x04, 0x14 },
	{ u';', u'$', 13, 0x05, 0x15 },
	{ u':', u'^', 15, 0x07, 0x16 },
	{ u'?', u'&', 16, 0x08, 0x1A },
	{ u'/', u'|', 51, 0x2B, 0x2A },
} };

[[nodiscard]] QChar LatinChar(not_null<QKeyEvent*> e) {
	const auto text = e->text();
	if (text.size() != 1) {
		return QChar();
	}
	if (kCyrillic.contains(text[0]) && Platform::IsLinux()) {
		// The English letter of this physical key on the keyboard that typed it.
		const auto zero = VimGroupZeroChar(
			e->nativeScanCode(),
			text[0].isUpper());
		if (zero && zero->isPrint()) {
			return *zero;
		}
	}
	const auto latin = LatinLetter(text[0]);
	if (latin != text[0]) {
		return latin;
	}
	const auto code = int(Platform::IsMac()
		? e->nativeVirtualKey()
		: e->nativeScanCode());
	for (const auto &symbol : kPhysicalSymbols) {
		const auto symbolCode = Platform::IsWindows()
			? symbol.windowsCode
			: Platform::IsMac()
			? symbol.macCode
			: symbol.linuxCode;
		if (symbol.cyrillic == text[0] && symbolCode == code) {
			return symbol.latin;
		}
	}
	return text[0];
}

[[nodiscard]] QChar CommandChar(not_null<QKeyEvent*> e) {
	const auto latin = LatinChar(e);
	if (CurrentLayout() != EnglishLayout::Gallium) {
		return latin;
	}
	const auto index = kGalliumKeys.indexOf(latin);
	return (index < 0) ? latin : kGalliumVim[index];
}

// Unmodified arrows stand in for h/j/k/l wherever vim mode reads them.
[[nodiscard]] QChar ArrowChar(not_null<QKeyEvent*> e) {
	if (e->modifiers() & ~(Qt::KeypadModifier | Qt::GroupSwitchModifier)) {
		return QChar();
	}
	switch (e->key()) {
	case Qt::Key_Left: return u'h';
	case Qt::Key_Down: return u'j';
	case Qt::Key_Up: return u'k';
	case Qt::Key_Right: return u'l';
	}
	return QChar();
}

[[nodiscard]] QString VimrcPath() {
	return VimConfigPath() + u"vimrc"_q;
}

[[nodiscard]] bool IsFocusShortcut(
		not_null<QKeyEvent*> e,
		Qt::Key qwerty,
		Qt::Key colemak,
		quint32 xkbKeycode) {
	const auto mods = e->modifiers() & ~Qt::KeypadModifier;
	if (mods != Qt::ControlModifier) {
		return false;
	}
	const auto key = VimCommandKey(e->key());
	const auto scan = e->nativeScanCode();
	return (key == qwerty)
		|| (Platform::IsLinux() && scan == xkbKeycode)
		|| ((!Platform::IsLinux() || !scan)
			&& key == colemak
			&& (CurrentLayout() == EnglishLayout::ColemakDhOrtho));
}

[[nodiscard]] bool IsFocusChatListShortcut(not_null<QKeyEvent*> e) {
	return IsFocusShortcut(e, Qt::Key_H, Qt::Key_M, 43);
}

[[nodiscard]] bool IsEnter(int key) {
	return (key == Qt::Key_Return) || (key == Qt::Key_Enter);
}

[[nodiscard]] float64 PageStep(not_null<QKeyEvent*> e) {
	const auto mods = e->modifiers() & ~Qt::KeypadModifier;
	if (mods != Qt::ControlModifier) {
		return 0.;
	}
	switch (VimCommandKey(e->key())) {
	case Qt::Key_U: return -0.5;
	case Qt::Key_D: return 0.5;
	case Qt::Key_B: return -1.;
	case Qt::Key_F: return 1.;
	}
	return 0.;
}

[[nodiscard]] Ui::ElasticScroll *FindHistoryScroll(not_null<QWidget*> field) {
	for (auto w = field->parentWidget(); w; w = w->parentWidget()) {
		auto result = (Ui::ElasticScroll*)nullptr;
		for (const auto child : w->children()) {
			const auto scroll = dynamic_cast<Ui::ElasticScroll*>(child);
			if (scroll
				&& scroll->isVisible()
				&& (!result || scroll->height() > result->height())) {
				result = scroll;
			}
		}
		if (result) {
			return result;
		}
	}
	return nullptr;
}

class Handler final : public FakeVimHandler {
public:
	explicit Handler(not_null<Ui::InputField*> field);

	bool eventFilter(QObject *o, QEvent *e) override;

	[[nodiscard]] rpl::producer<QString> statusValue() const;

	void setMessageSelection(VimMessageSelection selection);
	[[nodiscard]] bool enterSelection();
	void enterInsert();
	void finishSelection();
	void reset();

private:
	[[nodiscard]] bool firstLineUp(not_null<QKeyEvent*> e) const;
	[[nodiscard]] QWidget *listFor(QObject *o, QEvent::Type type) const;
	[[nodiscard]] bool listKey(not_null<QKeyEvent*> e);
	[[nodiscard]] bool gCommand(QChar latin);
	void startSelection();
	[[nodiscard]] bool selectionKey(not_null<QKeyEvent*> e);
	[[nodiscard]] std::optional<VimMessageCommand> selectionCommand(
		not_null<QKeyEvent*> e) const;
	void runSelection(VimMessageCommand command, int count = 1);
	void startHints();
	[[nodiscard]] bool hintKey(not_null<QKeyEvent*> e);
	[[nodiscard]] bool routeToVim(not_null<QKeyEvent*> e);
	[[nodiscard]] float64 pageStep(not_null<QKeyEvent*> e) const;
	void scrollHistory(float64 pages);
	[[nodiscard]] bool wantsEscape();
	[[nodiscard]] std::unique_ptr<QKeyEvent> latinized(
		not_null<QKeyEvent*> e);
	void enterInsertIfEmpty();
	void updateCursorWidth();
	void submit();

	const not_null<Ui::InputField*> _field;
	const not_null<QTextEdit*> _editor;
	const int _thinCursorWidth = 1;
	rpl::variable<QString> _status;
	VimMessageSelection _messages;
	QChar _selectionPrefix;
	int _selectionCount = 0;
	bool _selecting = false;
	bool _hinting = false;
	bool _normalG = false;
	bool _insert = false;
	bool _commandLine = false;
	bool _awaitingChar = false;
	bool _literalNext = false;

};

Handler::Handler(not_null<Ui::InputField*> field)
: FakeVimHandler(field->rawTextEdit(), field->rawTextEdit())
, _field(field)
, _editor(field->rawTextEdit())
, _thinCursorWidth(_editor->cursorWidth()) {
	connect(_editor, &QObject::destroyed, [=] {
		disconnectFromEditor();
	});
	connect(_editor, &QTextEdit::cursorPositionChanged, this, [=] {
		finishSelection();
		updateCursorWidth();
	});
	modeChanged.set([=](bool insert) {
		_insert = insert;
	});
	commandBufferChanged.set([=](
			const QString &text,
			int cursorPos,
			int,
			int) {
		_commandLine = (cursorPos != -1);
		_status = _commandLine ? text : QString();
	});
	handleExCommandRequested.set([=](bool *handled, const ExCommand &cmd) {
		if (cmd.cmd == u"w"_q || cmd.cmd == u"wq"_q || cmd.cmd == u"x"_q) {
			*handled = true;
			QTimer::singleShot(0, this, [=] { submit(); });
		}
	});

	handleCommand(u"set nopasskeys"_q);
	handleCommand(u"set nopasscontrolkey"_q);
	if (QFileInfo::exists(VimrcPath())) {
		handleCommand(u"source "_q + VimrcPath());
	}
	installEventFilter();
	setupWidget();
	QCoreApplication::instance()->installEventFilter(this);
}

rpl::producer<QString> Handler::statusValue() const {
	return _status.value();
}

bool Handler::eventFilter(QObject *o, QEvent *e) {
	const auto type = e->type();
	if (o != _editor.get()) {
		if (listFor(o, type)) {
			return listKey(static_cast<QKeyEvent*>(e));
		} else if (type == QEvent::ShortcutOverride
			&& _editor->hasFocus()
			&& pageStep(static_cast<QKeyEvent*>(e)) != 0.) {
			e->accept();
			return true;
		}
		return false;
	}
	if (type == QEvent::KeyPress || type == QEvent::ShortcutOverride) {
		const auto key = static_cast<QKeyEvent*>(e);
		if (_hinting) {
			return hintKey(key);
		} else if ((_selecting || !_commandLine)
			&& _messages.focusChats
			&& IsFocusChatListShortcut(key)) {
			if (type == QEvent::KeyPress && _messages.focusChats()) {
				finishSelection();
			}
			e->accept();
			return true;
		} else if (_selecting) {
			return selectionKey(key);
		}
		if (const auto pages = pageStep(key); pages != 0.) {
			if (type == QEvent::KeyPress) {
				scrollHistory(pages);
			}
			e->accept();
			return true;
		}
		if (type == QEvent::KeyPress
			&& !_insert
			&& !_commandLine
			&& LatinChar(key) == u'/') {
			Shortcuts::Launch(Shortcuts::Command::Search);
			return true;
		}
		if (type == QEvent::KeyPress && !_insert && !_commandLine) {
			const auto plain = !(key->modifiers()
				& ~(Qt::ShiftModifier | Qt::KeypadModifier));
			const auto latin = plain ? CommandChar(key) : QChar();
			const auto wasG = std::exchange(_normalG, false);
			if (wasG && latin == u'x' && _messages.showHints) {
				handleInput(u"<Esc>"_q);
				startHints();
				return true;
			} else if (wasG && gCommand(latin)) {
				handleInput(u"<Esc>"_q);
				return true;
			}
			_normalG = !wasG && !_awaitingChar && (latin == u'g');
		}
		if (!routeToVim(key)) {
			if (type == QEvent::KeyPress && IsEnter(key->key())) {
				QTimer::singleShot(0, this, [=] { enterInsertIfEmpty(); });
			}
			return false;
		}
		const auto up = (type == QEvent::KeyPress)
			&& !_awaitingChar
			&& firstLineUp(key);
		const auto position = _editor->textCursor().position();
		const auto revision = _editor->document()->revision();
		auto mapped = latinized(key);
		const auto handled = mapped
			? FakeVimHandler::eventFilter(o, mapped.get())
			: FakeVimHandler::eventFilter(o, e);
		if (mapped) {
			e->setAccepted(mapped->isAccepted());
		}
		if (type == QEvent::KeyPress) {
			if (up
				&& !_insert
				&& !_commandLine
				&& position == _editor->textCursor().position()
				&& revision == _editor->document()->revision()) {
				startSelection();
			}
			updateCursorWidth();
		}
		if (handled || type != QEvent::KeyPress) {
			return handled;
		}
		return !_insert && !key->text().isEmpty();
	}
	const auto result = FakeVimHandler::eventFilter(o, e);
	if (type == QEvent::FocusIn || type == QEvent::FocusOut) {
		updateCursorWidth();
	}
	return result;
}

void Handler::setMessageSelection(VimMessageSelection selection) {
	finishSelection();
	_hinting = false;
	_messages = std::move(selection);
}

bool Handler::firstLineUp(not_null<QKeyEvent*> e) const {
	if (!_messages.start
		|| _insert
		|| _commandLine
		|| (e->modifiers() & ~(Qt::KeypadModifier | Qt::ShiftModifier))
		|| (ArrowChar(e) != u'k'
			&& CommandChar(e) != u'k')) {
		return false;
	}
	auto cursor = _editor->textCursor();
	cursor.clearSelection();
	return !cursor.movePosition(QTextCursor::Up);
}

QWidget *Handler::listFor(QObject *o, QEvent::Type type) const {
	if ((type != QEvent::KeyPress && type != QEvent::ShortcutOverride)
		|| !_messages.list
		|| _field->isVisible()) {
		return nullptr;
	}
	const auto list = _messages.list();
	return (list && o == list && list->hasFocus()) ? list : nullptr;
}

bool Handler::listKey(not_null<QKeyEvent*> e) {
	const auto press = (e->type() == QEvent::KeyPress);
	if (_hinting) {
		return hintKey(e);
	} else if (_messages.focusChats && IsFocusChatListShortcut(e)) {
		if (press && _messages.focusChats()) {
			finishSelection();
		}
		e->accept();
		return true;
	}
	if (_messages.textSelected && _messages.textSelected()) {
		finishSelection();
		return false;
	}
	const auto key = e->key();
	const auto plain = !(e->modifiers()
		& ~(Qt::ShiftModifier | Qt::KeypadModifier));
	const auto arrow = ArrowChar(e);
	const auto latin = !arrow.isNull()
		? arrow
		: (plain && key != Qt::Key_Escape && !IsEnter(key))
		? CommandChar(e)
		: QChar();
	if (latin == u'/') {
		if (press) {
			finishSelection();
			Shortcuts::Launch(Shortcuts::Command::Search);
		}
		e->accept();
		return true;
	} else if (_selecting) {
		return selectionKey(e);
	} else if (const auto pages = PageStep(e); pages != 0.) {
		if (press) {
			scrollHistory(pages);
		}
		e->accept();
		return true;
	} else if (!latin.isPrint()) {
		return false;
	}
	e->accept();
	if (!press) {
		return true;
	}
	const auto wasG = std::exchange(_normalG, false);
	if (wasG && latin == u'x') {
		startHints();
	} else if (wasG && latin == u'g') {
		startSelection();
		if (_selecting) {
			runSelection(VimMessageCommand::Top);
		}
	} else if (wasG && gCommand(latin)) {
		return true;
	} else if (latin == u'g') {
		_normalG = true;
	} else {
		startSelection();
		if (_selecting && latin != u'j' && latin != u'k') {
			return selectionKey(e);
		}
	}
	return true;
}

bool Handler::gCommand(QChar latin) {
	if (latin == u'i' && _messages.showProfile) {
		finishSelection();
		_messages.showProfile();
		return true;
	} else if ((latin == u'm' || latin == u'r') && _messages.jumpUnread) {
		_messages.jumpUnread(latin == u'm');
		return true;
	}
	return false;
}

void Handler::startSelection() {
	if (!_selecting && _messages.start()) {
		_selecting = true;
		updateCursorWidth();
	}
}

bool Handler::enterSelection() {
	const auto list = (_messages.list && !_field->isVisible())
		? _messages.list()
		: nullptr;
	if (!_messages.command
		|| !(list ? list->isVisible() : _field->isVisible())) {
		return false;
	} else if (_selecting) {
		return true;
	}
	if (list) {
		list->setFocus();
	} else {
		_field->setFocus();
		if (_commandLine || _insert) {
			handleInput(u"<Esc>"_q);
		}
	}
	_selectionPrefix = QChar();
	_selectionCount = 0;
	_selecting = true;
	updateCursorWidth();
	return true;
}

void Handler::enterInsert() {
	finishSelection();
	if (!_insert && !_commandLine && _field->isVisible()) {
		handleInput(u"<Esc>A"_q);
		updateCursorWidth();
	}
}

void Handler::reset() {
	finishSelection();
	_hinting = false;
	if (_insert || _commandLine) {
		handleInput(u"<Esc>"_q);
	}
	updateCursorWidth();
}

void Handler::finishSelection() {
	_selectionPrefix = QChar();
	_selectionCount = 0;
	if (!base::take(_selecting)) {
		return;
	} else if (_messages.finish) {
		_messages.finish();
	}
	updateCursorWidth();
}

bool Handler::selectionKey(not_null<QKeyEvent*> e) {
	using Command = VimMessageCommand;
	const auto press = (e->type() == QEvent::KeyPress);
	const auto mods = e->modifiers() & ~Qt::KeypadModifier;
	auto command = selectionCommand(e);
	const auto text = e->text();
	const auto latinChar = CommandChar(e);
	const auto latin = latinChar.isNull() ? text : QString(latinChar);
	auto count = 1;
	if (press) {
		const auto prefix = base::take(_selectionPrefix);
		const auto counted = base::take(_selectionCount);
		const auto plain = !(mods & ~Qt::ShiftModifier)
			&& (latin.size() == 1);
		const auto digit = plain && prefix.isNull() && latin[0].isDigit()
			? (latin[0].unicode() - '0')
			: -1;
		if (digit > 0 || (digit == 0 && counted > 0)) {
			_selectionCount = std::min(counted * 10 + digit, kMaxCount);
			e->accept();
			return true;
		}
		count = std::max(counted, 1);
		if (plain && !prefix.isNull() && latin[0] == prefix) {
			command = (prefix == 'g')
				? Command::Top
				: (prefix == 'd')
				? Command::Delete
				: Command::Copy;
		} else if (plain && prefix == 'g' && latin[0] == 'x') {
			startHints();
			e->accept();
			return true;
		} else if (plain && prefix == 'g' && gCommand(latin[0])) {
			e->accept();
			return true;
		} else if (plain
			&& counted > 0
			&& latin[0] == 's'
			&& _messages.toggleReaction) {
			_messages.toggleReaction(counted - 1);
			e->accept();
			return true;
		} else if (plain && prefix == 'y' && latin[0] == 'i') {
			command = Command::CopyImage;
		} else if (plain && u"gdy"_q.contains(latin[0])) {
			_selectionPrefix = latin[0];
			_selectionCount = counted;
			e->accept();
			return true;
		}
	}
	const auto leave = (e->key() == Qt::Key_Escape)
		|| (latin == u"i"_q && !(mods & ~Qt::ShiftModifier));
	if (!command
		&& !leave
		&& ((mods & ~Qt::ShiftModifier)
			|| (text.isEmpty() && ArrowChar(e).isNull()))) {
		return false;
	}
	e->accept();
	if (!press) {
		return true;
	} else if (command) {
		runSelection(*command, count);
	} else if (leave) {
		finishSelection();
		if (latin == u"i"_q && _field->isVisible()) {
			handleInput(u"i"_q);
		}
	}
	return true;
}

std::optional<VimMessageCommand> Handler::selectionCommand(
		not_null<QKeyEvent*> e) const {
	using Command = VimMessageCommand;
	const auto mods = e->modifiers() & ~Qt::KeypadModifier;
	if (const auto pages = pageStep(e); pages != 0.) {
		return (pages == -0.5)
			? Command::HalfPageUp
			: (pages == 0.5)
			? Command::HalfPageDown
			: (pages < 0.)
			? Command::PageUp
			: Command::PageDown;
	} else if (mods == Qt::AltModifier
		&& (VimCommandKey(e->key()) == Qt::Key_R)) {
		return Command::ReplyElsewhere;
	} else if (mods & ~Qt::ShiftModifier) {
		return std::nullopt;
	}
	switch (e->key()) {
	case Qt::Key_Escape: return Command::Cancel;
	case Qt::Key_Up: return Command::Up;
	case Qt::Key_Down: return Command::Down;
	case Qt::Key_Return:
	case Qt::Key_Enter: return Command::Open;
	}
	if (e->text().size() != 1) {
		return std::nullopt;
	}
	switch (CommandChar(e).unicode()) {
	case 'j': return Command::Down;
	case 'k': return Command::Up;
	case 'G': return Command::Bottom;
	case 'r': return Command::Reply;
	case 'o': return Command::Open;
	case 'O': return Command::OpenNearest;
	case 's': return Command::React;
	case 'S': return Command::Reactions;
	case 'R': return Command::Menu;
	case 'e': return Command::Edit;
	case 'f': return Command::Forward;
	case 'p': return Command::Pin;
	case 'v': return Command::Select;
	case 'V': return Command::SelectText;
	case 'c': return Command::Caret;
	case '>': return Command::SpeedUp;
	case '<': return Command::SpeedDown;
	case '=': return Command::SpeedReset;
	case 't': return Command::Transcribe;
	}
	return std::nullopt;
}

void Handler::runSelection(VimMessageCommand command, int count) {
	using Command = VimMessageCommand;
	const auto repeats = (command == Command::Up
		|| command == Command::Down
		|| command == Command::HalfPageUp
		|| command == Command::HalfPageDown
		|| command == Command::PageUp
		|| command == Command::PageDown);
	const auto result = _messages.command(command);
	for (auto i = 1; repeats && i < count; ++i) {
		if (result != VimMessageResult::Stay
			|| _messages.command(command) != VimMessageResult::Stay) {
			break;
		}
	}
	switch (result) {
	case VimMessageResult::Stay: break;
	case VimMessageResult::Leave: finishSelection(); break;
	case VimMessageResult::Hints: _hinting = true; break;
	case VimMessageResult::Insert:
		finishSelection();
		if (_field->isVisible()) {
			handleInput(u"<Esc>A"_q);
			updateCursorWidth();
		}
		break;
	}
}

void Handler::startHints() {
	_hinting = _messages.showHints && _messages.showHints();
}

bool Handler::hintKey(not_null<QKeyEvent*> e) {
	e->accept();
	if (e->type() != QEvent::KeyPress) {
		return true;
	}
	const auto mods = e->modifiers() & ~Qt::KeypadModifier;
	const auto latin = LatinChar(e);
	if (e->key() == Qt::Key_Escape || (mods & ~Qt::ShiftModifier)) {
		_messages.hintKey(QChar());
		_hinting = false;
	} else if (!latin.isNull()) {
		_hinting = _messages.hintKey(latin.toLower());
	}
	return true;
}

bool Handler::routeToVim(not_null<QKeyEvent*> e) {
	if (_commandLine) {
		return true;
	}
	const auto key = e->key();
	const auto mods = e->modifiers() & ~Qt::KeypadModifier;
	if (IsEnter(key)) {
		return false;
	} else if (key == Qt::Key_Escape) {
		return _insert || wantsEscape();
	} else if (_insert) {
		return (mods == Qt::ControlModifier)
			&& (key == Qt::Key_BracketLeft
				|| key == Qt::Key_W
				|| key == Qt::Key_U
				|| key == Qt::Key_O
				|| key == Qt::Key_R);
	} else if (mods & (Qt::AltModifier | Qt::MetaModifier)) {
		return false;
	} else if (mods & Qt::ControlModifier) {
		return !(mods & Qt::ShiftModifier)
			&& (VimCommandKey(key) != Qt::Key_V)
			&& (key != Qt::Key_Tab)
			&& (key != Qt::Key_Backtab)
			&& (key < Qt::Key_0 || key > Qt::Key_9);
	}
	return true;
}

float64 Handler::pageStep(not_null<QKeyEvent*> e) const {
	return (!_selecting && (_insert || _commandLine)) ? 0. : PageStep(e);
}

void Handler::scrollHistory(float64 pages) {
	if (const auto scroll = FindHistoryScroll(_field)) {
		const auto top = scroll->scrollTop()
			+ int(base::SafeRound(pages * scroll->height()));
		scroll->scrollToY(std::clamp(top, 0, scroll->scrollTopMax()));
	}
}

bool Handler::wantsEscape() {
	auto probe = QKeyEvent(
		QEvent::ShortcutOverride,
		Qt::Key_Escape,
		Qt::NoModifier);
	probe.ignore();
	FakeVimHandler::eventFilter(_editor, &probe);
	return probe.isAccepted();
}

std::unique_ptr<QKeyEvent> Handler::latinized(
		not_null<QKeyEvent*> e) {
	const auto text = e->text();
	const auto controlKey = (e->modifiers() & Qt::ControlModifier)
		? VimCommandKey(e->key())
		: e->key();
	const auto mappedControl = (controlKey != e->key());
	if (_insert || _commandLine || (!mappedControl && text.size() != 1)) {
		return nullptr;
	}
	const auto literal = _literalNext;
	const auto latin = mappedControl
		? QChar(ushort(controlKey))
		: literal
		? LatinChar(e)
		: CommandChar(e);
	if (e->type() == QEvent::KeyPress) {
		const auto argument = base::take(_awaitingChar);
		_literalNext = false;
		if (argument) {
			return nullptr;
		}
		_awaitingChar = u"fFtTr"_q.contains(latin);
		_literalNext = !literal && u"\"m'` "_q.contains(latin);
	} else if (_awaitingChar) {
		return nullptr;
	}
	if (mappedControl) {
		return std::make_unique<QKeyEvent>(
			e->type(),
			controlKey,
			e->modifiers());
	} else if (latin == text[0]) {
		return nullptr;
	}
	const auto key = latin.isLetter()
		? (Qt::Key_A + (latin.toUpper().unicode() - 'A'))
		: int(latin.unicode());
	return std::make_unique<QKeyEvent>(
		e->type(),
		key,
		e->modifiers(),
		QString(latin));
}

void Handler::enterInsertIfEmpty() {
	if (!_selecting && !_insert && !_commandLine && _field->empty()) {
		handleInput(u"<Esc>i"_q);
		updateCursorWidth();
	}
}

void Handler::updateCursorWidth() {
	if (_selecting) {
		_editor->setExtraSelections({});
		_editor->setCursorWidth(0);
		return;
	}
	auto cursor = _editor->textCursor();
	cursor.clearSelection();
	if (!_editor->overwriteMode() || cursor.atBlockEnd()) {
		_editor->setExtraSelections({});
		_editor->setCursorWidth(_editor->overwriteMode()
			? _editor->fontMetrics().horizontalAdvance(QChar(' '))
			: _thinCursorWidth);
		return;
	}
	cursor.movePosition(QTextCursor::NextCharacter, QTextCursor::KeepAnchor);
	auto block = QTextEdit::ExtraSelection{ .cursor = cursor };
	block.format.setBackground(st::windowFg);
	block.format.setForeground(st::historyComposeAreaBg);
	_editor->setCursorWidth(0);
	_editor->setExtraSelections({ block });
}

void Handler::submit() {
	const auto modifiers = [&]() -> std::optional<Qt::KeyboardModifiers> {
		switch (Core::App().settings().sendSubmitWay()) {
		case Ui::InputSubmitSettings::Enter:
		case Ui::InputSubmitSettings::Both: return Qt::NoModifier;
		case Ui::InputSubmitSettings::CtrlEnter: return Qt::ControlModifier;
		case Ui::InputSubmitSettings::None: return std::nullopt;
		}
		return std::nullopt;
	}();
	if (!modifiers) {
		return;
	}
	auto enter = QKeyEvent(QEvent::KeyPress, Qt::Key_Return, *modifiers);
	QCoreApplication::sendEvent(_editor, &enter);
}

void SetupIndicator(
		not_null<Ui::InputField*> field,
		rpl::producer<QString> status) {
	const auto indicator = Ui::CreateChild<Ui::RpWidget>(field.get());
	indicator->setAttribute(Qt::WA_TransparentForMouseEvents);
	const auto text = indicator->lifetime().make_state<QString>();

	const auto &font = st::vimModeFont;
	const auto &padding = st::vimModePadding;
	rpl::combine(
		std::move(status),
		field->sizeValue()
	) | rpl::on_next([=](const QString &value, QSize size) {
		*text = value;
		indicator->setVisible(!value.isEmpty());
		const auto width = padding.left()
			+ font->width(value)
			+ padding.right();
		const auto height = padding.top() + font->height + padding.bottom();
		indicator->setGeometry(
			size.width() - width,
			size.height() - height,
			width,
			height);
		indicator->raise();
		indicator->update();
	}, indicator->lifetime());

	indicator->paintRequest() | rpl::on_next([=] {
		auto p = QPainter(indicator);
		p.fillRect(indicator->rect(), st::historyComposeAreaBg);
		p.setFont(font);
		p.setPen(st::windowSubTextFg);
		p.drawText(
			padding.left(),
			padding.top() + font->ascent,
			*text);
	}, indicator->lifetime());
}

} // namespace

VimListAction VimListKeys::process(not_null<QKeyEvent*> e) {
	using Action = VimListAction;
	const auto pendingG = std::exchange(_pendingG, false);
	const auto counted = std::exchange(_pendingCount, 0);
	_count = std::max(counted, 1);
	const auto mods = e->modifiers() & ~Qt::KeypadModifier;
	if (mods == Qt::ControlModifier) {
		switch (VimCommandKey(e->key())) {
		case Qt::Key_D: return Action::HalfPageDown;
		case Qt::Key_F: return Action::PageDown;
		case Qt::Key_U: return Action::HalfPageUp;
		case Qt::Key_B: return Action::PageUp;
		case Qt::Key_L: return Action::FocusChat;
		}
		return Action::None;
	} else if (mods & ~Qt::ShiftModifier) {
		return Action::None;
	}
	const auto arrow = ArrowChar(e);
	const auto text = e->text();
	if (arrow.isNull() && (text.size() != 1 || !text[0].isPrint())) {
		return Action::None;
	}
	const auto latin = arrow.isNull() ? CommandChar(e) : arrow;
	if (!pendingG
		&& latin.isDigit()
		&& (latin != u'0' || counted > 0)) {
		_pendingCount = std::min(
			counted * 10 + (latin.unicode() - '0'),
			kMaxCount);
		return Action::Swallow;
	}
	switch (latin.unicode()) {
	case 'j': return Action::Down;
	case 'k': return Action::Up;
	case 'G': return Action::Bottom;
	case 'g':
		_pendingG = !pendingG;
		return pendingG ? Action::Top : Action::Swallow;
	case 'l':
	case 'o': return Action::Choose;
	case 'x':
	case ' ': return Action::Mark;
	case 'h': return Action::Back;
	case 'i':
	case '/': return Action::Search;
	}
	return Action::Swallow;
}

int VimListKeys::count() const {
	return _count;
}

bool VimListActionRepeats(VimListAction action) {
	return (action == VimListAction::Down)
		|| (action == VimListAction::Up)
		|| (action == VimListAction::HalfPageDown)
		|| (action == VimListAction::HalfPageUp)
		|| (action == VimListAction::PageDown)
		|| (action == VimListAction::PageUp);
}

void InitVimSearchList(not_null<QWidget*> owner, VimSearchList list) {
	class Filter final : public QObject {
	public:
		Filter(not_null<QWidget*> owner, VimSearchList list)
		: QObject(owner.get())
		, _list(std::move(list)) {
			QCoreApplication::instance()->installEventFilter(this);
		}

		bool eventFilter(QObject *o, QEvent *e) override {
			const auto type = e->type();
			const auto widget = qobject_cast<QWidget*>(o);
			if ((type != QEvent::KeyPress
					&& type != QEvent::ShortcutOverride
					&& type != QEvent::FocusIn
					&& type != QEvent::MouseButtonPress)
				|| !widget
				|| !_list.isSearchField(widget)) {
				return false;
			} else if (type == QEvent::MouseButtonPress) {
				if (static_cast<QMouseEvent*>(e)->button() == Qt::LeftButton) {
					_insert = true;
					updateCaret(widget);
				}
				return false;
			} else if (type == QEvent::FocusIn) {
				updateCaret(widget);
				return false;
			} else if (widget != QApplication::focusWidget()) {
				return false;
			}
			const auto key = static_cast<QKeyEvent*>(e);
			if (_insert) {
				if (key->key() != Qt::Key_Escape) {
					return false;
				} else if (type == QEvent::KeyPress) {
					_insert = false;
					updateCaret(widget);
				}
				e->accept();
				return true;
			}
			const auto code = key->key();
			if (code == Qt::Key_Escape || IsEnter(code)) {
				return false;
			} else if (type == QEvent::ShortcutOverride) {
				const auto plain = !(key->modifiers()
					& ~(Qt::ShiftModifier | Qt::KeypadModifier));
				if (plain && !key->text().isEmpty()) {
					e->accept();
					return true;
				}
				return false;
			}
			const auto action = _keys.process(key);
			if (action == VimListAction::None) {
				return false;
			} else if (action == VimListAction::Search) {
				_insert = true;
				updateCaret(widget);
			} else if (action != VimListAction::Swallow) {
				const auto count = VimListActionRepeats(action)
					? _keys.count()
					: 1;
				for (auto i = 0; i != count; ++i) {
					_list.act(action);
				}
			}
			return true;
		}

	private:
		void updateCaret(not_null<QWidget*> widget) {
			for (auto w = widget.get(); w; w = w->parentWidget()) {
				if (const auto edit = qobject_cast<QTextEdit*>(w)) {
					edit->setCursorWidth(_insert ? 1 : 0);
					return;
				}
			}
		}

		const VimSearchList _list;
		VimListKeys _keys;
		bool _insert = false;

	};
	new Filter(owner, std::move(list));
}

QChar VimCommandChar(not_null<QKeyEvent*> e) {
	return CommandChar(e);
}

int VimCommandKey(int key) {
	return (key == u'Ё' || (key >= u'А' && key <= u'Я'))
		? LatinLetter(QChar(ushort(key)).toLower()).toUpper().unicode()
		: key;
}

bool IsVimFocusChatShortcut(not_null<QKeyEvent*> e) {
	return IsFocusShortcut(e, Qt::Key_L, Qt::Key_I, 46);
}

QChar VimArrowChar(not_null<QKeyEvent*> e) {
	return ArrowChar(e);
}

void InitVimMode(not_null<Ui::InputField*> field) {
	QGuiApplication::styleHints()->setCursorFlashTime(0);
	StartVimKeyboardLayout();
	const auto handler = new Handler(field);
	SetupIndicator(field, handler->statusValue());
}

void SetVimMessageSelection(
		not_null<Ui::InputField*> field,
		VimMessageSelection selection) {
	const auto editor = field->rawTextEdit();
	if (const auto handler = editor->findChild<FakeVimHandler*>(
			QString(),
			Qt::FindDirectChildrenOnly)) {
		static_cast<Handler*>(handler)->setMessageSelection(
			std::move(selection));
	}
}

void ResetVimMode(not_null<Ui::InputField*> field) {
	const auto editor = field->rawTextEdit();
	if (const auto handler = editor->findChild<FakeVimHandler*>(
			QString(),
			Qt::FindDirectChildrenOnly)) {
		static_cast<Handler*>(handler)->reset();
	}
}

void FinishVimMessageSelection(not_null<Ui::InputField*> field) {
	const auto editor = field->rawTextEdit();
	if (const auto handler = editor->findChild<FakeVimHandler*>(
			QString(),
			Qt::FindDirectChildrenOnly)) {
		static_cast<Handler*>(handler)->finishSelection();
	}
}

bool EnterVimMessageSelection(not_null<Ui::InputField*> field) {
	const auto editor = field->rawTextEdit();
	if (const auto handler = editor->findChild<FakeVimHandler*>(
			QString(),
			Qt::FindDirectChildrenOnly)) {
		return static_cast<Handler*>(handler)->enterSelection();
	}
	return false;
}

void EnterVimInsert(not_null<Ui::InputField*> field) {
	const auto editor = field->rawTextEdit();
	if (const auto handler = editor->findChild<FakeVimHandler*>(
			QString(),
			Qt::FindDirectChildrenOnly)) {
		static_cast<Handler*>(handler)->enterInsert();
	}
}

} // namespace ChatHelpers
