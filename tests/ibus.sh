#!/bin/bash
# Debug builds only. Use a disposable profile, display and session bus.
set -euo pipefail
cd "$(dirname "$0")/.."
bin=$(realpath "${1:-build/mozc/src/bazel-bin}")
if ! grep -aqF MIMIZC_TEST_BINDIR "$bin/unix/ibus/ibus_mozc"; then
  echo "Build the Mimizc debug package first" >&2
  exit 1
fi
work=$(mktemp -d)
cleanup() {
  if [[ -n ${server:-} ]]; then
    kill "$server" 2>/dev/null || true
    wait "$server" 2>/dev/null || true
  fi
  rm -rf -- "$work"
}
trap cleanup EXIT
flags=$(pkg-config --cflags --libs ibus-1.0 xtst x11)
g++ -std=c++20 tests/ibus_test.cc -o "$work/test" $flags
export MIMIZC_TEST_BINDIR=$work
for tool in server:server renderer/qt:renderer gui/tool:tool; do
  name=${tool#*:}
  cp "$bin/${tool%:*}/mozc_$name" "$work/mimizc_$name"
done
export HOME=$work XDG_RUNTIME_DIR=$work XDG_CACHE_HOME=$work/cache XDG_CONFIG_HOME=$work/config
mkdir -p "$XDG_CONFIG_HOME"
unset IBUS_ADDRESS WAYLAND_DISPLAY MOZC_IBUS_CANDIDATE_WINDOW
export ENGINE="$bin/unix/ibus/ibus_mozc"
"$ENGINE" --xml > "$work/engines.xml"
grep -q '<name>mimizc-on</name>' "$work/engines.xml"
shift || true
if [[ $# == 0 ]]; then set -- standard wayland click unavailable tools; fi
"$work/mimizc_server" &
server=$!
for i in {1..100}; do
  [[ -s "$XDG_CONFIG_HOME/mimizc/.session.ipc" ]] && break
  sleep .05
done
kill -0 "$server"
export IBUS_COMPONENT_PATH=$work/component
mkdir "$IBUS_COMPONENT_PATH"
sed "s|/usr/lib/ibus-mimizc/ibus-engine-mimizc|$ENGINE|g" "$bin/unix/ibus/mozc.xml" > "$IBUS_COMPONENT_PATH/mimizc.xml"
for mode in "$@"; do
  echo "IBus test ($mode)"
  if [[ $mode == tools ]]; then
    xvfb-run -a dbus-run-session -- timeout 40s bash -ec '
      for mode in config_dialog dictionary_tool word_register_dialog; do
        "$MIMIZC_TEST_BINDIR/mimizc_tool" --mode="$mode" &
        pid=$!
        for n in {1..60}; do
          sleep .15
          kill -0 "$pid"
          if xwininfo -root -tree | grep -i "mimizc.*[1-9][0-9][0-9]x[1-9][0-9]"; then break; fi
          if [[ $n == 60 ]]; then exit 1; fi
        done
        kill "$pid"
        wait "$pid" || true
      done
    '
    continue
  fi
  if [[ $mode == unavailable ]]; then
    # Failure injection applies only to the test copy.
    mv "$work/mimizc_renderer" "$work/real_renderer"
    ln -s /bin/false "$work/mimizc_renderer"
  fi
  display=(xvfb-run -a)
  if [[ $mode == wayland ]]; then display=(env -u DISPLAY); fi
  "${display[@]}" dbus-run-session -- timeout 40s bash -ec '
    cd "$MIMIZC_TEST_BINDIR"
    if [[ $1 == standard ]]; then export MOZC_IBUS_CANDIDATE_WINDOW=ibus; fi
    if [[ $1 == wayland ]]; then
      export XDG_SESSION_TYPE=wayland WAYLAND_DISPLAY=mimizc-test
      weston --backend=headless --shell=kiosk-shell.so --no-config --socket="$WAYLAND_DISPLAY" &
      compositor=$!
      trap "kill $compositor 2>/dev/null || true" EXIT
      for n in {1..50}; do
        [[ -S "$XDG_RUNTIME_DIR/$WAYLAND_DISPLAY" ]] && break
        sleep .1
      done
      [[ -S "$XDG_RUNTIME_DIR/$WAYLAND_DISPLAY" ]]
    fi
    ibus-daemon --single --emoji-extension=disable --cache=none &
    daemon=$!
    for n in {1..60}; do
      if ibus list-engine >/dev/null 2>&1; then break; fi
      sleep .1
    done
    trap "kill $daemon ${compositor:-} 2>/dev/null || true" EXIT
    ibus list-engine | grep mimizc
    if [[ $1 == click ]]; then ./test click; else ./test standard; fi
  ' bash "$mode"
  if [[ $mode == unavailable ]]; then mv -f "$work/real_renderer" "$work/mimizc_renderer"; fi
done
