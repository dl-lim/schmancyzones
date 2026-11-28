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

if [ -n "${SZ_TEST_PACKAGE:-}" ]; then
    # Test the built Arch package instead of the build tree (run as root).
    pacman -U --noconfirm "$SZ_TEST_PACKAGE" > /dev/null
    prefix=/usr
else
    if [ ! -f "$build/build.ninja" ]; then
        cmake -S "$src" -B "$build" -G Ninja -DCMAKE_BUILD_TYPE=RelWithDebInfo -DCMAKE_INSTALL_PREFIX=/usr
    fi
    cmake --build "$build"
    rm -rf "$prefix"
    cmake --install "$build" --prefix "$prefix" > /dev/null
fi

# A second, distinct build of the implementation library, used to test updating a running KWin.
update_build=$src/build-docker-update
update_dir=/tmp/sz-update
cmake -S "$src" -B "$update_build" -G Ninja -DCMAKE_BUILD_TYPE=RelWithDebInfo -DCMAKE_INSTALL_PREFIX=/usr \
    -DBUILD_EDITOR=OFF -DBUILD_TESTING=OFF -DSCHMANCYZONES_BUILD_TAG=update-test > /dev/null
cmake --build "$update_build" --target schmancyzones_impl > /dev/null
rm -rf "$update_dir" && mkdir -p "$update_dir"
cp "$update_build/src/plugin/current" "$update_dir/"
find "$update_build" -name 'schmancyzones-impl-*.so' -exec cp {} "$update_dir/" \;
export SZ_UPDATE_DIR=$update_dir

generated=$src/tests/integration/generated
rm -rf "$generated"
python3 -m pywayland.scanner -i /usr/share/wayland/wayland.xml \
    /usr/share/plasma-wayland-protocols/fake-input.xml -o "$generated" 2> /dev/null

export SZ_PREFIX=$prefix
status=0
dbus-run-session -- python3 "$src/tests/integration/test_zones.py" -v "$@" || status=$?
if [ "$(id -u)" = 0 ] && [ -n "${HOST_UID:-}" ]; then
    chown -R "$HOST_UID:${HOST_GID:-$HOST_UID}" "$src/tests/integration/artifacts" "$generated"
fi
exit $status
