# Telegram Desktop with Vim keys

A fork of Telegram Desktop 7.6.0 (branch `main`). The message field runs
[FakeVim](https://github.com/hluk/FakeVim); messages, the chat list and the
forward box are driven by Vim-style keys. Russian (ЙЦУКЕН) layout works:
keys are mapped by their physical place, so `ю` is `.`, `.` is `/` and
`Shift+4` (`;`) is `$`.

On Wayland the English letter of a key is read from layout group 0 of the
keymap the compositor sends for the keyboard that typed it, so each keyboard
keeps its own English layout, also when they alternate in one window. Elsewhere
the English layout is QWERTY by default; to use another one, put its name on
the first line of `~/.config/telegram-vim/keyboard-layout` and restart
Telegram: `colemak_dh_ortho` (Colemak-DH Ortholinear) or `gallium_s1`
(Gallium with `f` and `y` swapped).

### Gallium

On a Gallium keyboard (detected by `h` on the QWERTY `J` key) the commands
follow the same mnemonic scheme as nvim: the motions stay on the QWERTY
`H J K L` keys, which print `p h a e`, and the three commands they push out
move to the keys that print the leftover `j k l`. Everything else, `Ctrl`
shortcuts included, goes by the printed letter. The tables below name the
commands, so on Gallium read them through this one:

| Key you press | Acts as                                  |
| ------------- | ---------------------------------------- |
| `p` / `P`     | `h` / `H`                                |
| `h` / `H`     | `j` / `J`                                |
| `a` / `A`     | `k` / `K`                                |
| `e` / `E`     | `l` / `L`                                |
| `j` / `J`     | `e` / `E` (word end, edit a message)     |
| `k` / `K`     | `a` / `A` (append, "around" text object) |
| `l` / `L`     | `p` / `P` (put, pin a message)           |

So `dkw` deletes around a word, and `h` moves down a chat or a message.
The key after `f`, `t`, `r`, `"`, `m`, `` ` ``, `'` and after `Space` (the
vimrc leader maps) keeps its printed letter, as do the `gx` hint letters.

The chat focus shortcuts follow the physical `H` and `L` positions on Linux.
With Colemak-DH Ortholinear, those positions are `Ctrl+M` (chat list) and
`Ctrl+I` (open chat). `Ctrl+H` and `Ctrl+L` also work when sent by firmware.

## Message field

| Key                   | Action                                                  |
| --------------------- | ------------------------------------------------------- |
| `Esc`                 | Insert → Normal                                         |
| `Esc` in idle Normal  | cancel reply / edit / forward, otherwise close the chat |
| `Enter`, `:w`         | send (also from Normal)                                 |
| `Ctrl+U` / `Ctrl+D`   | scroll the chat half a page up / down                   |
| `Ctrl+B` / `Ctrl+F`   | scroll the chat a page up / down                        |
| `Ctrl+V`              | paste, also in Normal (not visual-block)                |
| `/`                   | search in the chat                                      |
| `Ctrl+H`              | go to the chat list, the chat stays open                |
| `gx`                  | letters at the visible links, mentions and hashtags;    |
|                       | type one to open it, `Esc` cancels                      |
| `gi`                  | open the chat's profile and move into it                |
| `gm` / `gr`           | jump to the next unread mention / reaction to you       |
| `k` on the first line | enter message selection on the last message on screen   |
| click on a message    | enter message selection on the clicked message          |

A chat opens with the field in Normal; after sending it stays in Insert.
Replying or editing with the mouse also puts the field in Insert.
The click is a plain left click on the message's text or empty space;
links, media, buttons and dragging keep their usual behaviour.
User mappings: `~/.config/telegram-vim/vimrc` (`<Leader>` is `\`).

## Message selection

A count before `j` / `k` and the page keys repeats them: `5j`, `3k`, `2 Ctrl+D`.
A count runs past neither end of the chat.

| Key                 | Action                                                                                           |
| ------------------- | ------------------------------------------------------------------------------------------------ |
| `j` / `k`           | next / previous message (`j` on the last one returns to the field)                               |
| `Ctrl+D` / `Ctrl+U` | half a page down / up                                                                            |
| `Ctrl+F` / `Ctrl+B` | a page down / up                                                                                 |
| `gg` / `G`          | first / last message of the chat (loads history if needed)                                       |
| `r`                 | reply, the field goes to Insert                                                                  |
| `Alt+R`             | reply in another chat: pick the chat, the reply goes to its field                                |
| `e`                 | edit, the field goes to Insert                                                                   |
| `o`, `Enter`        | open photo / video, play voice / audio, open a file (downloads it first if needed); a message |
|                     | with a link opens it; a reply without media jumps to the original; if there are several of these |
|                     | (reply, links) letters are shown as in `gx`, the reply first                                      |
|                     | without media: pause / resume the voice that is playing; if none is, play                        |
|                     | the first unlistened voice / round video, else the nearest voice / audio / video                 |
|                     | (below on a tie) and move the selection to it                                                    |
| `O`                 | like `o`, but plays the nearest one even if others are unlistened                                |
| `s`                 | toggle the favourite reaction                                                                    |
| `Ns` (`1s`-`9s`)    | toggle the N-th reaction already on the message, counted as shown (no Stars)                     |
| `S`                 | full reactions panel: `hjkl` move, `Enter` sets, `/` or `i` search,                              |
|                     | `Esc` in the search returns to the panel, else closes,                                           |
|                     | `Ctrl+U` / `Ctrl+D` half a page up / down, `Ctrl+H` / `Ctrl+L` previous / next set               |
| `R`                 | context menu: `j` / `k` move, `Enter` runs, `h` / `l` go to the reaction strip                   |
|                     | `Ctrl+D` / `Ctrl+U` half a page, `Ctrl+F` / `Ctrl+B` a page, `gg` / `G` first / last             |
| `gx`                | letters at the visible links, mentions and hashtags; type one to open it                         |
| `gi`                | open the chat's profile and move into it                                                         |
| `gm` / `gr`         | jump to the next unread mention / reaction to you, the selection follows                         |
| `yy`                | copy the text                                                                                    |
| `yi`                | copy the image (photo, album or link preview)                                                    |
|                     | `yy` does it too when the message has no text                                                    |
| `dd`                | delete (with confirmation)                                                                       |
| `f`                 | forward                                                                                          |
| `p`                 | pin / unpin (with confirmation)                                                                  |
| `v`                 | visual: `j` / `k`, pages, `gg` / `G` select every message up to the cursor;                      |
|                     | `f`, `dd`, `yy` act on the selection; `v` again or `Esc` drops it                                |
| `c`                 | caret on the message's text (Text selection below)                                               |
| `V`                 | select all of the message's text in visual mode (Text selection below)                           |
| `>` / `<`           | speed up / slow down voice, round video or audio playback by 0.25x                               |
| `=`                 | reset the playback speed to 1x                                                                   |
| `t`                 | transcribe a voice message or round video, or hide its text (the same as its transcribe button) |
| `Ctrl+H`            | go to the chat list, the chat stays open                                                         |
| `Esc`               | back to the field in Normal                                                                      |
| `i`                 | back to the field in Insert                                                                      |

## Text selection

Like Vimium C's caret and visual modes, inside one message. `c` puts a
block caret on the first letter, `v` starts selecting from it. A mouse
selection inside a message continues as visual mode. Counts work: `3w`,
`2j`, `5l`.

| Key                         | Action                                                    |
| --------------------------- | --------------------------------------------------------- |
| `h` / `l`                   | letter left / right                                       |
| `j` / `k`                   | line down / up, keeping the column; stops at the edges    |
| `w` / `b` / `e`             | next word / word start / word end                         |
| `W` / `B` / `E`             | the same for words split by spaces only                   |
| `0` / `^` / `$`             | line start / first non-blank / line end                   |
| `(` / `)`                   | previous / next sentence                                  |
| `{` / `}`                   | paragraph start / end                                     |
| `gg` / `G`                  | start / end of the text                                   |
| `f` / `F` / `t` / `T` + key | to / before the next or previous typed letter             |
| `;` / `,`                   | repeat the last `f` / `t` forward / backward              |
| `v`                         | caret → visual (selecting from the caret), visual → caret |
| `c`                         | visual → caret                                            |
| `V`                         | select the whole text                                     |
| `o`                         | visual: move the other end                                |
| `iw` `aw` `iW` `aW`         | visual: select the word under the cursor                  |
| `is` `as` / `ip` `ap`       | visual: the sentence / the paragraph                      |
| `r`                         | visual: reply quoting the selection, field in Insert      |
| `y`                         | visual: copy the selection, back to message selection     |
| `Esc`                       | back to message selection                                 |

## Chats you cannot write to

In a channel you only read (or any chat without a message field) the keys
work on the messages directly: `j`, `k` or any selection key selects the last
message on screen and goes on as in message selection; `Ctrl+D` / `Ctrl+U` /
`Ctrl+F` / `Ctrl+B` scroll, `/` searches, `gx`, `gi`, `gm`, `gr` and
`Ctrl+H` work as in the field. `Esc` drops the selection, `Esc` again closes
the chat.

## Profile

`gi` opens the profile of the open chat (a topic's profile in a topic) and
puts the keys there; if the profile column is already open, it only moves
there. The selected row is tinted.

| Key                 | Action                                                         |
| ------------------- | -------------------------------------------------------------- |
| `j` / `k`           | next / previous row or button (actions, media, links, ...)     |
|                     | where there are no rows (media lists) they scroll              |
| `Ctrl+D` / `Ctrl+U` | half a page down / up                                          |
| `Ctrl+F` / `Ctrl+B` | a page down / up                                               |
| `gg` / `G`          | first / last row                                               |
| `l`, `o`, `Enter`   | press the row                                                  |
| `h`, `Esc`          | back: out of a media list, else close the profile, to the chat |
| `Ctrl+H`            | to the chat, the profile column stays open (a popup closes)    |
| `/`, `i`, click     | in a list with a search field: type the query, `Esc` returns   |

Members of a group are not rows yet: they scroll with `Ctrl+D` / `Ctrl+U`.

## Chat list

Focus is in the list after a chat is closed (`Esc` in idle Normal) or after
`Ctrl+H` in the chat. Here, in the profile and in the forward box a count
before `j` / `k` and the page keys repeats them: `5j`, `3k`, `2 Ctrl+D`.

| Key                 | Action                                                                    |
| ------------------- | ------------------------------------------------------------------------- |
| `j` / `k`           | next / previous chat                                                      |
| `gg` / `G`          | first / last chat                                                         |
| `Ctrl+D` / `Ctrl+U` | half a page down / up                                                     |
| `Ctrl+F` / `Ctrl+B` | a page down / up                                                          |
| `Ctrl+L`            | back to the open chat's message field                                     |
| `l`, `o`, `Enter`   | open the chat                                                             |
| `h`                 | back: close the folder / forum                                            |
| `/`, `i`            | search; `Esc` returns to the list keeping the results, `Esc` again clears |

## Forward box

Opens in Normal; typing does not go into the search until you ask for it.

| Key                 | Action                                            |
| ------------------- | ------------------------------------------------- |
| `j` / `k`           | next / previous chat                              |
| `gg` / `G`          | first / last chat                                 |
| `Ctrl+D` / `Ctrl+U` | half a page down / up                             |
| `Ctrl+F` / `Ctrl+B` | a page down / up                                  |
| `x`, `Space`        | mark / unmark the chat and move down              |
| `l`, `o`, `Enter`   | choose the chat; with marked chats, send to them  |
| `/`, `i`, click     | search; `Esc` returns to Normal keeping the query |
| `Esc` in Normal     | clear the query, then close the box               |

## Building

Incremental build of a configured tree:

```sh
cmake --build ../build -j6
```

Arch package from that tree (`packaging/arch/PKGBUILD`, bump `pkgrel`):

```sh
cd packaging/arch
TELEGRAM_VIM_BUILD_DIR=$HOME/github/tdesktop-vim/build makepkg -f -C
```

Without `TELEGRAM_VIM_BUILD_DIR` the PKGBUILD builds everything from the
release tarball plus this branch's diff; that path has not been run end to end
yet.
