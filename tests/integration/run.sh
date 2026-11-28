#!/usr/bin/env bash
# Builds schmancyzones, installs it into a scratch prefix and runs the
# integration tests against a headless KWin (kwin_wayland --virtual).
# Intended to run inside the dev container: docker compose run --rm integration
set -euo pipefail

src=/src
build=$src/build-docker
prefix=/tmp/sz-prefix

mkdir -p "$HOME"
export XDG_RUNTIME_DIR
XDG_RUNTIME_DIR=$(mktemp -d /tmp/xdg-runtime.XXXXXX)
chmod 700 "$XDG_RUNTIME_DIR"

if [ ! -f "$build/build.ninja" ]; then
    cmake -S "$src" -B "$build" -G Ninja -DCMAKE_BUILD_TYPE=RelWithDebInfo -DCMAKE_INSTALL_PREFIX=/usr
fi
cmake --build "$build"
rm -rf "$prefix"
cmake --install "$build" --prefix "$prefix" > /dev/null

generated=$src/tests/integration/generated
rm -rf "$generated"
python3 -m pywayland.scanner -i /usr/share/wayland/wayland.xml \
    /usr/share/plasma-wayland-protocols/fake-input.xml -o "$generated" 2> /dev/null

export SZ_PREFIX=$prefix
exec dbus-run-session -- python3 "$src/tests/integration/test_zones.py" -v "$@"
