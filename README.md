# Telegram Desktop with Vim keys

A personal fork of Telegram Desktop 7.6.0 that adds Vim-style keyboard control.
The message field runs [FakeVim](https://github.com/hluk/FakeVim), and the
messages, the chat list and the forward box are driven by Vim keys. Everything
also works in the Russian (ЙЦУКЕН) layout: keys are mapped by their physical
position on the keyboard.

Base: [telegramdesktop/tdesktop](https://github.com/telegramdesktop/tdesktop).

## Highlights

- Vim modes in the message field; `Enter` or `:w` sends, `Esc` in idle Normal
  cancels a reply / edit / forward or closes the chat.
- Message selection with `j` / `k`, `gg` / `G`, paging, and a visual mode for
  several messages; reply, edit, forward, pin, delete, copy and reactions from
  the keyboard.
- Playback of voice, audio and video messages from the keyboard, with speed
  control.
- `gx` shows letters at visible links, mentions and hashtags to open them.
- Vim navigation in the chat list and the forward box, with `/` to search.
- User mappings in `~/.config/telegram-vim/vimrc`.

The full key reference is in [VIM.md](VIM.md).

## Build

`tools/vim/build.sh` builds the checkout it is run from. It runs
`cmake --build` on the configured build tree (`-j 6` by default, `JOBS`
overrides it), and takes a machine-wide lock first so only one build runs at a
time. Extra arguments are passed on as ninja targets.

`tools/vim/new-worktree.sh <name>` creates a worktree with its own copy of the
build for parallel work.

## Arch Linux package

`tools/vim/package.sh` packages the existing build of the checkout it is run
from with `packaging/arch/PKGBUILD` (package `telegram-desktop-vim`, version
`<base>.r<commits since the base tag>.g<short hash>`). The result lands in
`packages/` beside the source checkout. Install it with
`pacman -U`.

You can also run `makepkg` in `packaging/arch` by hand. With
`TELEGRAM_VIM_BUILD_DIR` set to an already built tree (configured with
`CMAKE_INSTALL_PREFIX=/usr`) it packages that tree. Without it, the PKGBUILD
builds everything from the release tarball plus this branch's diff; that path
has not been run end to end yet.

## License

GNU GPLv3 with the OpenSSL exception. See [LICENSE](LICENSE).
