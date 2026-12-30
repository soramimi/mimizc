#!/bin/bash
# Run only an unpacked debug build on a new session bus.
set -euo pipefail
cd "$(dirname "$0")/.."
multiarch=$(dpkg-architecture -qDEB_HOST_MULTIARCH)

temp=$(mktemp -d)
trap 'rm -rf -- "$temp"' EXIT
unset WAYLAND_DISPLAY DBUS_SESSION_BUS_ADDRESS FCITX_DATA_HOME FCITX_CONFIG_HOME
export HOME=$temp XDG_RUNTIME_DIR=$temp XDG_CONFIG_HOME=$temp/config XDG_CACHE_HOME=$temp/cache XDG_DATA_HOME=$temp/data
export MIMIZC_TEST_BINDIR=$temp/usr/lib/mimizc
dpkg-deb -x dist/mimizc.deb "$temp"
grep -aqF MIMIZC_TEST_BINDIR "$MIMIZC_TEST_BINDIR/mimizc_server"
export XDG_DATA_DIRS=$temp/usr/share:${XDG_DATA_DIRS:-/usr/local/share:/usr/share}
export FCITX_ADDON_DIRS=$temp/usr/lib/$multiarch/fcitx5:${FCITX_ADDON_DIRS:-/usr/lib/$multiarch/fcitx5}
mkdir -p "$XDG_CONFIG_HOME/fcitx5"
cat > "$XDG_CONFIG_HOME/fcitx5/profile" <<'PROFILE'
[Groups/0]
Name=Default
Default Layout=us
DefaultIM=mimizc

[Groups/0/Items/0]
Name=keyboard-us

[Groups/0/Items/1]
Name=mimizc

[GroupOrder]
0=Default
PROFILE
"$MIMIZC_TEST_BINDIR/mimizc_server" &
server=$!
trap 'kill "$server" || true; wait "$server" || true; rm -rf -- "$temp"' EXIT
xvfb-run -a dbus-run-session -- timeout 20s bash -ec '
fcitx5 --disable all --enable dbus,dbusfrontend,keyboard,mimizc &
pid=$!
trap "fcitx5-remote -e || kill $pid || true" EXIT
for n in {1..50}; do
  sleep .1
  if fcitx5-remote -n >/dev/null 2>&1 && [[ -s $XDG_CONFIG_HOME/mimizc/.session.ipc ]]; then break; fi
done
/usr/bin/python3 tests/fcitx5.py
'
