#!/usr/bin/env bash
# Remove SchmancyZones and put KDE back the way it was.
# Installed as `schmancyzones-uninstall`; also runnable from a clone as scripts/uninstall.sh.
#
#   schmancyzones-uninstall          ask before deleting your layouts and settings
#   schmancyzones-uninstall --purge  also delete layouts, settings and saved state without asking
#   schmancyzones-uninstall --keep   keep layouts and settings without asking
#
# What it does:
#   1. stops the plugin, so KDE's own edge snapping and Shift tiling come back straight away
#   2. removes the package
#   3. removes the SchmancyZones keyboard shortcuts from Plasma's shortcut settings
#   4. removes kwinrc keys from earlier manual instructions (edge snapping off, plugin disabled)
#   5. optionally deletes ~/.config/schmancyzones and ~/.local/state/schmancyzones
set -uo pipefail

purge=ask
case "${1:-}" in
    --purge) purge=yes ;;
    --keep) purge=no ;;
    -h|--help) sed -n '2,16p' "$0"; exit 0 ;;
    "") ;;
    *) echo "Unknown option: $1" >&2; exit 2 ;;
esac

say() { printf '\n==> %s\n' "$*"; }
config_home=${XDG_CONFIG_HOME:-$HOME/.config}
state_home=${XDG_STATE_HOME:-$HOME/.local/state}

# 1. Stop the plugin (also gives KDE's edge snapping back: it was only turned off at runtime).
if qdbus6 org.kde.KWin /KWin > /dev/null 2>&1; then
    say "Stopping SchmancyZones in KWin"
    qdbus6 org.kde.KWin /Plugins org.kde.KWin.Plugins.UnloadPlugin schmancyzones > /dev/null 2>&1 || true
fi
pkill -x schmancyzones-editor 2> /dev/null || true

# 2. Remove the package.
if pacman -Q schmancyzones > /dev/null 2>&1; then
    say "Removing the schmancyzones package"
    if command -v yay > /dev/null; then
        yay -R schmancyzones
    elif [ "$(id -u)" = 0 ]; then
        pacman -R --noconfirm schmancyzones
    else
        sudo pacman -R schmancyzones
    fi
fi

# 3. Keyboard shortcuts registered with Plasma under the KWin component.
shortcuts=(
    "SchmancyZones Editor" "SchmancyZones Flash Zones"
    "SchmancyZones Next Window In Zone" "SchmancyZones Previous Window In Zone"
)
for direction in Left Right Up Down; do
    shortcuts+=("SchmancyZones Move $direction" "SchmancyZones Extend $direction")
done
for digit in 0 1 2 3 4 5 6 7 8 9; do
    shortcuts+=("SchmancyZones Layout $digit")
done
say "Removing SchmancyZones keyboard shortcuts"
for shortcut in "${shortcuts[@]}"; do
    qdbus6 org.kde.kglobalaccel /kglobalaccel org.kde.KGlobalAccel.unregister kwin "$shortcut" > /dev/null 2>&1 || true
    kwriteconfig6 --file kglobalshortcutsrc --group kwin --key "$shortcut" --delete 2> /dev/null || true
done

# 4. kwinrc keys from earlier versions' manual steps; deleting them restores KDE's defaults.
say "Restoring KDE's window snapping settings"
kwriteconfig6 --file kwinrc --group Windows --key ElectricBorderMaximize --delete 2> /dev/null || true
kwriteconfig6 --file kwinrc --group Windows --key ElectricBorderTiling --delete 2> /dev/null || true
kwriteconfig6 --file kwinrc --group Plugins --key schmancyzonesEnabled --delete 2> /dev/null || true
qdbus6 org.kde.KWin /KWin reconfigure > /dev/null 2>&1 || true

# 5. Layouts, settings and saved state.
if [ -d "$config_home/schmancyzones" ] || [ -d "$state_home/schmancyzones" ]; then
    if [ "$purge" = ask ]; then
        printf '\nDelete your SchmancyZones layouts and settings (%s)? [y/N] ' "$config_home/schmancyzones"
        read -r answer || answer=""
        case "$answer" in [yY]*) purge=yes ;; *) purge=no ;; esac
    fi
    if [ "$purge" = yes ]; then
        rm -rf "$config_home/schmancyzones" "$state_home/schmancyzones"
        say "Deleted layouts, settings and saved state"
    else
        say "Kept your layouts and settings in $config_home/schmancyzones"
    fi
fi

say "SchmancyZones is uninstalled and KDE's own snapping is back."
