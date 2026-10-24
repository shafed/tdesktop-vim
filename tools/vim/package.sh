#!/usr/bin/env bash
# Packages the build of the checkout this is run from: tools/vim/package.sh
# The package lands in $BASE/packages; the owner installs it with pacman -U.
source "$(dirname "$0")/common.sh"

basever=$(sed -n 's/^_basever=//p' "$SRC/packaging/arch/PKGBUILD")
version=$basever.r$(git -C "$SRC" rev-list --count "v$basever..HEAD")
version+=.g$(git -C "$SRC" rev-parse --short HEAD)
if [[ -n $(git -C "$SRC" status --porcelain --ignore-submodules=all) ]]; then
  echo "Warning: uncommitted changes, $version does not describe them." >&2
fi

work=$BASE/pkgwork
rm -rf "$work"
mkdir -p "$work/src" "$BASE/packages"
cp "$SRC/packaging/arch/PKGBUILD" "$work/"

take_lock
cd "$work"
in_layout env TELEGRAM_VIM_BUILD_DIR="$MAIN_BUILD" \
  TELEGRAM_VIM_PKGVER="$version" PKGDEST="$BASE/packages" \
  unshare -U --map-user="$(id -u)" --map-group="$(id -g)" makepkg -f -e
rm -rf "$work"
ls -l "$BASE/packages/telegram-desktop-vim-$version-"*.pkg.tar.zst
