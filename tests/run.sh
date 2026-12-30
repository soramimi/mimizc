#!/bin/bash
set -eu
cd "$(dirname "$0")/.."
out=$(mktemp -d)
trap 'rm -rf -- "$out"' EXIT
export XDG_CACHE_HOME=${XDG_CACHE_HOME:-"$out/cache"}
flags=$(pkg-config --cflags --libs Qt6Widgets Qt6Test glib-2.0)
g++ -std=c++20 -Wall -Wextra -fPIC -Isrc tests/ui_test.cc -o "$out/test" $flags
QT_QPA_PLATFORM=xcb xvfb-run -a timeout 20s "$out/test"
