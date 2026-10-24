#!/usr/bin/env bash
# Makes a worktree with its own build: tools/vim/new-worktree.sh <name> [base]
# The build is a copy of the main one, so only the changed files recompile.
source "$(dirname "$0")/common.sh"

name=${1:?usage: new-worktree.sh <name> [base]}
base=${2:-fork/main}
wt=$BASE/worktrees/$name

if [[ -e $wt || -e $wt.build ]]; then
  echo "$wt or $wt.build already exists." >&2
  exit 1
fi
free=$(df --output=avail -BG "$BASE" | tail -1 | tr -dc 0-9)
if (( free < 12 )); then
  echo "Only ${free} GB free, the build copy needs about 6." >&2
  exit 1
fi

git -C "$MAIN_SRC" fetch -q fork
mkdir -p "$BASE/worktrees"
git -C "$MAIN_SRC" worktree add -q --no-checkout -b "$name" "$wt" "$base"

# Copy the main tree with its mtimes so ninja sees the sources as built.
rsync -a --exclude=.git --exclude=/packaging/arch/ "$MAIN_SRC/" "$wt/"
mkdir -p "$wt/packaging/arch"
git -C "$wt" reset -q
git -C "$wt" checkout -q -- .
git -C "$wt" ls-files --others --exclude-standard | sed 's/^/untracked: /'

take_lock
cp -a "$MAIN_BUILD" "$wt.build"
echo "Worktree $wt on branch $name, build $wt.build."
