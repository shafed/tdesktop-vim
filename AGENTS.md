# Telegram Desktop with Vim keys

Personal fork of Telegram Desktop 7.6.0 for one user (GitHub `shafed`), branch
`main`, remote `fork`. Talk to the owner in Russian; code, commits and `VIM.md`
stay in English. `CLAUDE.md` is a symlink to this file.

## Fork rules

- Every key change updates `VIM.md` in the same commit.
- Every key also works in the Russian (ЙЦУКЕН) layout: go through `LatinChar()`
  in `chat_helpers/vim_mode.cpp`, or check the Cyrillic key code next to the
  Latin one as the existing code does.
- Message selection logic lives in `history/view/history_view_vim_selection.*`
  and serves both `HistoryInner` (chats) and `HistoryView::ListWidget`
  (replies, topics). Never add a selection feature to only one of them.

## Build, package, test

- Build: `tools/vim/build.sh` from the checkout you work in. It holds a
  machine-wide lock (16 GB of RAM fit one compile); never call `cmake --build`
  directly or raise `-j`.
- Parallel work: `tools/vim/new-worktree.sh <name>` gives a worktree under
  `~/github/tdesktop-vim/worktrees/` with its own copy of the build.
- Package: `tools/vim/package.sh`, output in `~/github/tdesktop-vim/packages/`.
  The owner installs it with `sudo pacman -U`; never run that yourself.
- Done means the build links without errors. A visible change you could not
  check on screen is reported as unchecked.
- GUI checks only on Xvfb `:77` with `-workdir ~/github/tdesktop-vim/testdata`.
  IMPORTANT: that is the owner's real account. Never send anything, never write
  to Saved Messages, never open chats with unread messages, never commit or
  upload `testdata`.
- Never kill a process you did not start. Do not rename folders under
  `~/github/tdesktop-vim`.

## Git

- Commit straight to `main` and `git push fork main`; merge worktree branches
  with `--ff-only`. No pull requests.
- Subject: one plain line of about 50-60 characters, like recent `git log`.
- Never add `Co-Authored-By:` or any tool trailer.

## Code

House rules that differ from defaults. `python3 tools/rules/hook.py --staged`
checks comments and banned calls before a commit (Claude Code runs it after
every edit); `REVIEW.md` has the formatting rules.

- Comments are rare: one line saying why, never what; at most two new comment
  lines per commit plus one `// WHY:` block of up to three lines.
- Never cite line numbers in comments or docs.
- `auto` for locals; `u"..."_q` for `QString` literals.
- Trailing return types only when the normal form does not fit a line, with
  `-> Type` on its own line.
- No `(void)` or `static_cast<void>` to silence `[[nodiscard]]`.
- No raw sizes in code: margins, sizes and coordinates come from `.style`
  files via `st::`. Animation durations are `crl::time` constants in the
  `.cpp`.
- A `mutable` lambda given to `rpl::on_next` loses its writes; keep state in
  `lifetime.make_state<T>()`.

Before touching API requests, local storage, `.style` files, localization,
rpl or platform code, read the matching section of `docs/upstream-guide.md`.
The source map is `Telegram/SourceFiles/AGENTS.md`.
