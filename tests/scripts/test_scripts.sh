#!/usr/bin/env bash
# Exercises scripts/install.sh and the installed schmancyzones-uninstall in a clean container.
# Run as root inside the dev image: docker compose run --rm scripts-test
set -euo pipefail

src=/src
package=$(ls -t "$src"/dist/schmancyzones-[0-9]*.pkg.tar.zst | head -1)
export HOME=/tmp/script-test-home
export XDG_CONFIG_HOME=$HOME/.config
export XDG_STATE_HOME=$HOME/.local/state
rm -rf "$HOME" && mkdir -p "$XDG_CONFIG_HOME" "$XDG_STATE_HOME"

failures=0
check() {
    if eval "$2"; then
        echo "ok   - $1"
    else
        echo "FAIL - $1"
        failures=$((failures + 1))
    fi
}
read_key() { kreadconfig6 --file "$1" --group "$2" --key "$3"; }

echo "# install.sh --package"
"$src/scripts/install.sh" --package "$package" < <(yes) > /tmp/install.log 2>&1 || { cat /tmp/install.log; exit 1; }
check "package installed" "pacman -Q schmancyzones > /dev/null"
check "uninstaller installed" "[ -x /usr/bin/schmancyzones-uninstall ]"
check "build versions recorded" "[ -s /usr/share/schmancyzones/built-against-kwin ] && [ -s /usr/share/schmancyzones/built-against-qt ]"
check "install reports no session to load into" "grep -q 'next Plasma' /tmp/install.log"

echo "# install.sh refuses a package built for another KWin"
mismatch=$(mktemp -d)
mkdir -p "$mismatch/usr/share/schmancyzones"
echo "9.9.9-1" > "$mismatch/usr/share/schmancyzones/built-against-kwin"
pacman -Q qt6-base | awk '{print $2}' > "$mismatch/usr/share/schmancyzones/built-against-qt"
tar -C "$mismatch" -cf /tmp/schmancyzones-9.9.9-1-x86_64.pkg.tar.zst usr
check "mismatched package refused" "! \"$src/scripts/install.sh\" --package /tmp/schmancyzones-9.9.9-1-x86_64.pkg.tar.zst > /tmp/refuse.log 2>&1 && grep -q 'yay -Syu' /tmp/refuse.log"

echo "# leftovers an earlier setup would have"
kwriteconfig6 --file kwinrc --group Windows --key ElectricBorderMaximize false
kwriteconfig6 --file kwinrc --group Windows --key ElectricBorderTiling false
kwriteconfig6 --file kwinrc --group Windows --key FocusPolicy ClickToFocus   # unrelated, must survive
kwriteconfig6 --file kwinrc --group Plugins --key schmancyzonesEnabled false
kwriteconfig6 --file kglobalshortcutsrc --group kwin --key "SchmancyZones Move Left" "Meta+Ctrl+Alt+Left,Meta+Ctrl+Alt+Left,SchmancyZones: Move Window to Zone Left"
kwriteconfig6 --file kglobalshortcutsrc --group kwin --key "SchmancyZones Layout 3" "Meta+Ctrl+Alt+3,Meta+Ctrl+Alt+3,SchmancyZones: Switch to Layout 3"
kwriteconfig6 --file kglobalshortcutsrc --group kwin --key "Window Maximize" "Meta+PgUp,Meta+PgUp,Maximise Window"  # KWin's own, must survive
mkdir -p "$XDG_CONFIG_HOME/schmancyzones" "$XDG_STATE_HOME/schmancyzones"
echo '{}' > "$XDG_CONFIG_HOME/schmancyzones/config.json"
echo '{}' > "$XDG_STATE_HOME/schmancyzones/state.json"

echo "# schmancyzones-uninstall --keep"
schmancyzones-uninstall --keep > /tmp/uninstall-keep.log 2>&1 || { cat /tmp/uninstall-keep.log; exit 1; }
check "package removed" "! pacman -Q schmancyzones > /dev/null 2>&1"
check "plugin files removed" "[ ! -e /usr/lib/qt6/plugins/kwin/plugins/schmancyzones.so ] && [ ! -d /usr/lib/schmancyzones ]"
check "edge snapping keys removed (KDE default back)" "[ -z \"\$(read_key kwinrc Windows ElectricBorderMaximize)\" ] && [ -z \"\$(read_key kwinrc Windows ElectricBorderTiling)\" ]"
check "plugin-disabled key removed" "[ -z \"\$(read_key kwinrc Plugins schmancyzonesEnabled)\" ]"
check "unrelated kwinrc setting kept" "[ \"\$(read_key kwinrc Windows FocusPolicy)\" = ClickToFocus ]"
check "SchmancyZones shortcuts removed" "! grep -q 'SchmancyZones' \"$XDG_CONFIG_HOME/kglobalshortcutsrc\""
check "KWin's own shortcuts kept" "grep -q 'Window Maximize' \"$XDG_CONFIG_HOME/kglobalshortcutsrc\""
check "layouts kept with --keep" "[ -f \"$XDG_CONFIG_HOME/schmancyzones/config.json\" ]"

echo "# schmancyzones-uninstall --purge"
"$src/scripts/install.sh" --package "$package" < <(yes) > /dev/null 2>&1
schmancyzones-uninstall --purge > /tmp/uninstall-purge.log 2>&1 || { cat /tmp/uninstall-purge.log; exit 1; }
check "package removed again" "! pacman -Q schmancyzones > /dev/null 2>&1"
check "layouts and state deleted with --purge" "[ ! -e \"$XDG_CONFIG_HOME/schmancyzones\" ] && [ ! -e \"$XDG_STATE_HOME/schmancyzones\" ]"

echo
if [ "$failures" -gt 0 ]; then
    echo "$failures check(s) failed"
    exit 1
fi
echo "all script checks passed"
