#!/usr/bin/env bash
# Builds the checkout this is run from: tools/vim/build.sh [ninja targets]
# Only one build runs on the machine at a time: 16 GB do not fit two.
source "$(dirname "$0")/common.sh"

take_lock
in_layout cmake --build "$MAIN_BUILD" -j "${JOBS:-6}" "$@"
