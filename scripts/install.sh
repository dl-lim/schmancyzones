#!/usr/bin/env bash
# Install or update SchmancyZones on this machine (Arch Linux, KDE Plasma 6 on Wayland).
#
#   scripts/install.sh                 download the release package if it matches this machine, else build it
#   scripts/install.sh --build         always build the package (needs Docker and a clone of the repository)
#   scripts/install.sh --package FILE  install a package file you already have
#
# KWin only loads plugins built for its own version, and Qt refuses plugins built against a newer
# Qt, so a package is only used when it was built for this machine's KWin and Qt versions.
set -euo pipefail

repo=dl-lim/schmancyzones
root=$(cd "$(dirname "${BASH_SOURCE[0]}")/.." && pwd)
work=$(mktemp -d)
trap 'rm -rf "$work"' EXIT

mode=auto
package=""
while [ $# -gt 0 ]; do
    case "$1" in
        --build) mode=build ;;
        --package) mode=file; package=$(realpath "$2"); shift ;;
        -h|--help) sed -n '2,10p' "$0"; exit 0 ;;
        *) echo "Unknown option: $1" >&2; exit 2 ;;
    esac
    shift
done

say() { printf '\n==> %s\n' "$*"; }
version_of() { pacman -Q "$1" | awk '{print $2}' | sed 's/^[0-9]*://; s/-[^-]*$//'; }   # 6.8.3-3 -> 6.8.3
minor_of() { echo "$1" | cut -d. -f1,2; }                                               # 6.12.1 -> 6.12

host_kwin=$(version_of kwin)
host_qt=$(version_of qt6-base)
say "This machine: KWin $host_kwin, Qt $host_qt"

# Prints "yes" if the package was built for this machine's KWin (exact) and Qt (same or older minor).
matches() {
    local built_kwin built_qt
    built_kwin=$(tar -xOf "$1" usr/share/schmancyzones/built-against-kwin 2>/dev/null | sed 's/-[^-]*$//')
    built_qt=$(tar -xOf "$1" usr/share/schmancyzones/built-against-qt 2>/dev/null | sed 's/-[^-]*$//')
    echo "    package built for KWin ${built_kwin:-unknown}, Qt ${built_qt:-unknown}" >&2
    if [ "$built_kwin" = "$host_kwin" ] && [ -n "$built_qt" ] \
        && [ "$(printf '%s\n%s\n' "$(minor_of "$built_qt")" "$(minor_of "$host_qt")" | sort -V | tail -1)" = "$(minor_of "$host_qt")" ]; then
        echo yes
    fi
}

build_package() {
    local source=$root
    if [ ! -f "$source/compose.yaml" ]; then
        say "Cloning the repository to build from"
        gh repo clone "$repo" "$work/src" -- --quiet
        source=$work/src
    fi
    command -v docker > /dev/null || { echo "Building needs Docker." >&2; exit 1; }
    say "Building the package (this takes a few minutes)"
    docker compose -f "$source/compose.yaml" build --pull dev
    docker compose -f "$source/compose.yaml" run --rm package
    package=$(ls -t "$source"/dist/schmancyzones-[0-9]*.pkg.tar.zst | head -1)
}

if [ "$mode" = auto ]; then
    # Newest release, pre-releases included (GitHub's "latest" skips those).
    tag=$(command -v gh > /dev/null && gh release list --repo "$repo" --limit 1 --json tagName --jq '.[0].tagName' 2>/dev/null || true)
    if [ -n "$tag" ] && gh release download "$tag" --repo "$repo" --pattern 'schmancyzones-[0-9]*.pkg.tar.zst' --dir "$work" 2>/dev/null; then
        package=$(ls "$work"/schmancyzones-[0-9]*.pkg.tar.zst | head -1)
        say "Checking the latest release package"
        if [ "$(matches "$package")" != yes ]; then
            echo "    it was built for different versions; building one for this machine instead"
            package=""
        fi
    fi
    [ -n "$package" ] || build_package
elif [ "$mode" = build ]; then
    build_package
fi

[ -f "$package" ] || { echo "No package to install." >&2; exit 1; }
if [ "$(matches "$package")" != yes ]; then
    cat >&2 << EOF

This package does not match this machine (KWin $host_kwin, Qt $host_qt).
Packages are built against Arch's current KDE, so update this machine first, then run this again:

    yay -Syu
EOF
    exit 1
fi

say "Installing $(basename "$package")"
if command -v yay > /dev/null; then
    yay -U "$package"
else
    sudo pacman -U "$package"
fi

# Plugins disabled earlier (e.g. by the uninstall instructions) would not load.
kwriteconfig6 --file kwinrc --group Plugins --key schmancyzonesEnabled --delete 2> /dev/null || true

installed=$(sed 's/^schmancyzones-impl-//; s/\.so$//' /usr/lib/schmancyzones/current)
if qdbus6 org.kde.KWin /KWin > /dev/null 2>&1; then
    # A running plugin switches to the new build by itself; older builds and first installs need a reload.
    for _ in 1 2 3 4 5 6; do
        [ "$(qdbus6 org.kde.schmancyzones /SchmancyZones buildId 2> /dev/null)" = "$installed" ] && break
        sleep 1
    done
    if [ "$(qdbus6 org.kde.schmancyzones /SchmancyZones buildId 2> /dev/null)" != "$installed" ]; then
        say "Loading the plugin into KWin"
        qdbus6 org.kde.KWin /Plugins org.kde.KWin.Plugins.UnloadPlugin schmancyzones > /dev/null 2>&1 || true
        qdbus6 org.kde.KWin /Plugins org.kde.KWin.Plugins.LoadPlugin schmancyzones > /dev/null
        sleep 1
    fi
    running=$(qdbus6 org.kde.schmancyzones /SchmancyZones buildId 2> /dev/null || true)
    if [ "$running" = "$installed" ]; then
        say "SchmancyZones is running (build $running). Hold Shift while dragging a window; Meta+Shift+E opens the editor."
    else
        say "Installed, but KWin did not load it. Log out and back in to start it."
    fi
else
    say "Installed. It starts with your next Plasma (Wayland) session."
fi
