/*
This file is part of Telegram Desktop,
the official desktop application for the Telegram messaging service.

For license and copyright information please follow this link:
https://github.com/telegramdesktop/tdesktop/blob/master/LEGAL
*/
#include "chat_helpers/vim_mode.h"

#include "core/application.h"
#include "core/core_settings.h"
#include "ui/widgets/elastic_scroll.h"
#include "ui/widgets/fields/input_field.h"
#include "ui/painter.h"
#include "ui/rp_widget.h"
#include "styles/style_chat_helpers.h"

#include <fakevimhandler.h>

#include <QtCore/QFileInfo>
#include <QtCore/QStandardPaths>
#include <QtCore/QTimer>
#include <QtGui/QGuiApplication>
#include <QtGui/QKeyEvent>
#include <QtGui/QShortcut>
#include <QtGui/QStyleHints>
#include <QtWidgets/QTextEdit>

namespace ChatHelpers {
namespace {

using FakeVim::Internal::ExCommand;
using FakeVim::Internal::FakeVimHandler;

const auto kCyrillic = u"ёйцукенгшщзхъфывапролджэячсмитьбю"
	"ЁЙЦУКЕНГШЩЗХЪФЫВАПРОЛДЖЭЯЧСМИТЬБЮ"_q;
const auto kLatin = u"`qwertyuiop[]asdfghjkl;'zxcvbnm,."
	"~QWERTYUIOP{}ASDFGHJKL:\"ZXCVBNM<>"_q;

[[nodiscard]] QString VimrcPath() {
	return QStandardPaths::writableLocation(
		QStandardPaths::GenericConfigLocation) + u"/telegram-vim/vimrc"_q;
}

[[nodiscard]] bool IsEnter(int key) {
	return (key == Qt::Key_Return) || (key == Qt::Key_Enter);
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

private:
	[[nodiscard]] bool routeToVim(not_null<QKeyEvent*> e);
	[[nodiscard]] int halfPageDirection(not_null<QKeyEvent*> e) const;
	void scrollHistory(int direction);
	void updateFieldShortcuts();
	[[nodiscard]] bool wantsEscape();
	[[nodiscard]] std::unique_ptr<QKeyEvent> latinized(
		not_null<QKeyEvent*> e) const;
	void enterInsertIfEmpty();
	void updateCursorWidth();
	void submit();

	const not_null<Ui::InputField*> _field;
	const not_null<QTextEdit*> _editor;
	const int _thinCursorWidth = 1;
	rpl::variable<QString> _status;
	bool _insert = false;
	bool _commandLine = false;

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
		updateCursorWidth();
	});
	modeChanged.set([=](bool insert) {
		_insert = insert;
		updateFieldShortcuts();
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
	updateFieldShortcuts();
}

rpl::producer<QString> Handler::statusValue() const {
	return _status.value();
}

bool Handler::eventFilter(QObject *o, QEvent *e) {
	if (o != _editor.get()) {
		return FakeVimHandler::eventFilter(o, e);
	}
	const auto type = e->type();
	if (type == QEvent::KeyPress || type == QEvent::ShortcutOverride) {
		const auto key = static_cast<QKeyEvent*>(e);
		if (const auto direction = halfPageDirection(key)) {
			if (type == QEvent::KeyPress) {
				scrollHistory(direction);
			}
			e->accept();
			return true;
		}
		if (!routeToVim(key)) {
			if (type == QEvent::KeyPress && IsEnter(key->key())) {
				QTimer::singleShot(0, this, [=] { enterInsertIfEmpty(); });
			}
			return false;
		}
		auto mapped = latinized(key);
		const auto handled = mapped
			? FakeVimHandler::eventFilter(o, mapped.get())
			: FakeVimHandler::eventFilter(o, e);
		if (mapped) {
			e->setAccepted(mapped->isAccepted());
		}
		if (type == QEvent::KeyPress) {
			updateCursorWidth();
		}
		if (handled || type != QEvent::KeyPress) {
			return handled;
		}
		return !_insert && !key->text().isEmpty();
	}
	const auto result = FakeVimHandler::eventFilter(o, e);
	if (type == QEvent::FocusIn) {
		enterInsertIfEmpty();
	}
	if (type == QEvent::FocusIn || type == QEvent::FocusOut) {
		updateCursorWidth();
	}
	return result;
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
			&& (key != Qt::Key_Tab)
			&& (key != Qt::Key_Backtab)
			&& (key < Qt::Key_0 || key > Qt::Key_9);
	}
	return true;
}

int Handler::halfPageDirection(not_null<QKeyEvent*> e) const {
	const auto mods = e->modifiers() & ~Qt::KeypadModifier;
	if (_insert || _commandLine || mods != Qt::ControlModifier) {
		return 0;
	}
	switch (e->key()) {
	case Qt::Key_U:
	case 0x0413: return -1; // Cyrillic Ghe, U on the Russian layout
	case Qt::Key_D:
	case 0x0412: return 1; // Cyrillic Ve, D on the Russian layout
	}
	return 0;
}

void Handler::scrollHistory(int direction) {
	if (const auto scroll = FindHistoryScroll(_field)) {
		const auto top = scroll->scrollTop() + direction * scroll->height() / 2;
		scroll->scrollToY(std::clamp(top, 0, scroll->scrollTopMax()));
	}
}

void Handler::updateFieldShortcuts() {
	const auto underline = QKeySequence(QKeySequence::Underline);
	for (const auto shortcut : _editor->findChildren<QShortcut*>()) {
		if (shortcut->key() == underline) {
			shortcut->setEnabled(_insert);
		}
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
		not_null<QKeyEvent*> e) const {
	const auto text = e->text();
	if (_insert || _commandLine || text.size() != 1) {
		return nullptr;
	}
	const auto index = kCyrillic.indexOf(text[0]);
	if (index < 0) {
		return nullptr;
	}
	const auto latin = kLatin[index];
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
	if (!_insert && !_commandLine && _field->empty()) {
		handleInput(u"<Esc>i"_q);
	}
}

void Handler::updateCursorWidth() {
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

void InitVimMode(not_null<Ui::InputField*> field) {
	QGuiApplication::styleHints()->setCursorFlashTime(0);
	const auto handler = new Handler(field);
	SetupIndicator(field, handler->statusValue());
}

} // namespace ChatHelpers
