# Agent Guide for Telegram Desktop with Vim keys

A personal fork of Telegram Desktop 7.3.3 for one user (GitHub `shafed`),
branch `main`, remote `fork`. Claude Code and Codex both read this file;
`CLAUDE.md` is a symlink to it. Talk to the owner in Russian; code, commits
and `VIM.md` stay in English.

## The fork

- `VIM.md` lists every key. Any change to keys updates it in the same commit.
- Every key also works in the Russian (ЙЦУКЕН) layout: map key events through
  `LatinChar()` in `chat_helpers/vim_mode.cpp`, or check the Cyrillic letter
  next to the Latin one as the existing code does.
- `chat_helpers/vim_mode.{h,cpp}`: the message field handler on FakeVim
  (submodule `Telegram/ThirdParty/fakevim`) and the key routing of message
  selection, the chat list and the forward box.
- Message selection is implemented by both `HistoryInner` (a chat) and
  `HistoryView::ListWidget` (replies, topics); their common logic lives in
  `history/view/history_view_vim_selection.{h,cpp}`. A feature goes there or
  into both widgets, never into one of them only.
- `history/view/history_view_vim_hints.{h,cpp}`: `gx` link hints.
- Reactions panel keys: `history/view/reactions/history_view_reactions_selector.cpp`
  (`SetupMenuKeyboard`) and `chat_helpers/emoji_list_widget.cpp`.

## Build and package

The directory layout is fixed; do not rename folders:

```text
~/github/tdesktop-vim/tdesktop    main checkout (you work here or in a worktree)
~/github/tdesktop-vim/build       its Release build
~/github/tdesktop-vim/worktrees   worktrees made by new-worktree.sh, with builds
~/github/tdesktop-vim/packages    packages made by package.sh
~/github/tdesktop-vim/testdata    the owner's real account, see Testing
```

- `tools/vim/build.sh [targets]` builds the checkout it is run from with
  `-j6`. It takes a machine-wide lock: the machine has 16 GB and two compiles
  do not fit, so a second build waits for the first. Never call
  `cmake --build` directly and never raise `-j`.
- `tools/vim/new-worktree.sh <name>` makes `worktrees/<name>` on a new branch
  from `fork/main` together with a copy of the main build, so parallel work
  never shares a checkout and only changed files recompile. Use it whenever
  another session may be working in the main checkout.
- `tools/vim/package.sh` packages the build of the checkout it is run from
  into `packages/`, versioned `7.3.3.r<commits>.g<hash>` from git. The owner
  installs it with `sudo pacman -U`; never run that yourself.
- A first build from scratch is `../build.sh`; it takes hours.

## Testing

- Manual GUI checks only on Xvfb `:77`, launching the build with
  `-workdir ~/github/tdesktop-vim/testdata`. It is the owner's real account:
  never send anything, never write to Saved Messages, never open chats with
  unread messages, never commit or upload `testdata`.
- A visible change you could not check on screen is reported as unchecked.

## Workflow

- Commit straight to `main` once the build links without errors, then
  `git push fork main`; a worktree branch is merged into `main` the same way.
  No pull requests.
- Never kill a Telegram, build or other process you did not start.
- Upstream releases arrive as tags (`v7.3.3`); the fork's diff is
  `git diff v7.3.3 main`.

## Text File Format and Commits

- LF line endings, UTF-8 without BOM.
- Commit subject: one concise, plain-language line of about 50-60
  characters, matching recent `git log` subjects; usually the whole message.
  Add a line or two of body only when the subject cannot carry it.
- Never add a `Co-Authored-By:` line or any tool or assistant trailer.
- Never create backup branches or tags before a history rewrite; the reflog
  keeps the old tip.

# Development Guidelines

Before adding code, read the entry of the area you touch in the source atlas
`Telegram/SourceFiles/AGENTS.md`. For API requests and their callback
lifetime, local storage serialization, `.style` syntax, localization, rpl and
platform code, read the matching section of `docs/upstream-guide.md` first.

## Coding Style

**Comments are rationed:**

A comment is one line; two or three only when the block opens with `// WHY:`. A commit may add two comment lines plus one such exception, and a trailing comment is a line too; only `} // namespace X` closers and `#endif // X` labels are free. Say why, never what. Hooks enforce it, and `Telegram/SourceFiles/test/` is exempt.

Do not remove existing comments just to satisfy this rule. Preserve comments unless your change makes them incorrect or truly obsolete; when moving or refactoring code, move the useful comment with it. Inline comments that label positional arguments for generated or schema-driven APIs (for example TL/MTP constructors) are useful because the field names are not visible in the call itself.

**Never cite line numbers** in comments, `README.md` files or other checked-in text. Name the function, member, constant or type, and its file when that helps: write `Runner::finish()` in `test_runner.cpp`, not `test_runner.cpp:NNN` or `:NNN-MMM`. Line numbers drift with every edit and nothing updates them. This covers submodule, Qt and other third-party sources too. Quoted log or crash text stays verbatim.

```cpp
// BAD - don't do this:
// Get the user's name
auto name = user->name();
// Check if premium
if (user->isPremium()) {

// GOOD - no comments needed, code is self-explanatory:
auto name = user->name();
if (user->isPremium()) {

// ACCEPTABLE - one line, and it carries a reason:
_limit = kDefaultLimit; // the server rejects anything larger

// ACCEPTABLE - the exception: opens with WHY, three lines at most,
// once per commit.
// WHY: the server sends the id before the peer exists, so the row is
// created empty and filled on the next update, or the list flickers
// on every reconnect.
```

**Style and formatting rules** are in `REVIEW.md` — see that file for empty-line-before-closing-brace, operator placement in multi-line expressions, if-with-initializer, and other mechanical style rules.

**Never discard a result with a cast:** `static_cast<void>(...)` and `(void)expr` are banned; instead of silencing `[[nodiscard]]`, fix the design.

**Use `auto` for type deduction:**

Prefer `auto` (or `const auto`, `const auto &`) instead of explicit types:

```cpp
// Prefer this:
auto currentTitle = tr::lng_settings_title(tr::now);
auto nameProducer = GetNameProducer();

// Instead of this:
QString currentTitle = tr::lng_settings_title(tr::now);
rpl::producer<QString> nameProducer = GetNameProducer();
```

**Use trailing return types only when the normal form is too long:**

Prefer the normal return type form when the opening line fits comfortably, roughly around 77 characters or less:

```cpp
// GOOD:
[[nodiscard]] TextWithEntities FlattenSummaryBlocks(
	const std::vector<Block> &blocks);
```

Do not use one-line trailing return types, or put the trailing return type after `)` on the same line. If it fits on one line with trailing syntax, the normal form would be shorter and easier to read:

```cpp
// BAD:
auto ComputeTitle() -> QString;

// BAD:
[[nodiscard]] auto FlattenSummaryBlocks(
	const std::vector<Block> &blocks) -> TextWithEntities;
```

Use `auto` with a trailing return type only when the normal opening line
`{attributes} {return-type} {class-name::}{function-name(}` would be too long, or would force the return type onto its own line. Put the arrow and return type on the next line so the return type remains easy to find:

```cpp
// BAD:
not_null<HistoryView::Controls::ComposeAiButton*>
HistoryView::Controls::SetupCaptionAiButton(SetupCaptionAiButtonArgs &&args);
```

```cpp
// GOOD:
auto HistoryView::Controls::SetupCaptionAiButton(
		SetupCaptionAiButtonArgs &&args)
-> not_null<HistoryView::Controls::ComposeAiButton*>;
```

This applies to both declarations and definitions.

**Use `_q` for QString literals:**

Prefer the project literal `u"..."_q` instead of the verbose `QStringLiteral("...")` macro when creating `QString` values:

```cpp
// Prefer this:
auto text = u"Settings"_q;

// Instead of this:
auto text = QStringLiteral("Settings");
```

## Sizes and durations

**Never hardcode sizes in code:**

The app supports different interface scale options. Style `px` values are automatically scaled at runtime, but raw integer constants in code are not. Never use hardcoded numbers for margins, paddings, spacing, sizes, coordinates, or any other dimensional values. Always define them in `.style` files and reference via `st::`.

```cpp
// BAD - breaks at non-100% interface scale:
p.drawText(10, 20, text);
widget->setFixedHeight(48);
auto margin = 8;
auto iconSize = QSize(24, 24);

// GOOD - define in .style file and reference:
p.drawText(st::myWidgetTextLeft, st::myWidgetTextTop, text);
widget->setFixedHeight(st::myWidgetHeight);
auto margin = st::myWidgetMargin;
auto iconSize = st::myWidgetIconSize;
```

**Duration constants**: Animation durations should NOT go in `.style` files, this is a legacy approach. Prefer `constexpr auto kName = crl::time(N)` in an anonymous namespace in the relevant `.cpp` file.

## rpl handlers

`rpl::on_next` calls a copy of the stored handler on every emission, so a
`mutable` lambda's writes to its captures are lost. Keep per-subscription
state in `lifetime.make_state<T>()` or on the owning object.
