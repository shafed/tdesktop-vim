# Sourced by the other tools/vim scripts.
#
# Layout: $BASE/tdesktop is the main checkout with its build in $BASE/build.
# A worktree made by new-worktree.sh lives in $BASE/worktrees/<name> with a
# copy of that build in $BASE/worktrees/<name>.build. The copy keeps the main
# checkout's absolute paths, so it is used inside a private mount namespace
# where the worktree and its build are bound over the main paths.

set -euo pipefail

top=$(git rev-parse --show-toplevel)
main=$(dirname "$(git rev-parse --path-format=absolute --git-common-dir)")
BASE=$(dirname "$main")
MAIN_SRC=$BASE/tdesktop
MAIN_BUILD=$BASE/build
LOCK=$BASE/.build.lock

if [[ $main != "$MAIN_SRC" ]]; then
  echo "Expected the main checkout at $MAIN_SRC, found $main." >&2
  exit 1
fi

if [[ $top == "$MAIN_SRC" ]]; then
  SRC=$MAIN_SRC
  BUILD=$MAIN_BUILD
else
  SRC=$top
  BUILD=$top.build
  if [[ ! -d $BUILD ]]; then
    echo "No build copy at $BUILD, make the worktree with new-worktree.sh." >&2
    exit 1
  fi
fi

# Runs a command where $SRC and $BUILD sit at the main checkout's paths.
in_layout() {
  if [[ $SRC == "$MAIN_SRC" ]]; then
    "$@"
    return
  fi
  unshare -rm sh -c '
    mount --bind "$1" "$2" && mount --bind "$3" "$4" && shift 4 && exec "$@"
  ' sh "$SRC" "$MAIN_SRC" "$BUILD" "$MAIN_BUILD" "$@"
}

# Holds the machine-wide build lock for the rest of the script.
take_lock() {
  exec 9>"$LOCK"
  if ! flock -n 9; then
    echo "Another build holds $LOCK, waiting..." >&2
    flock 9
  fi
}
