# SchmancyZones

Windows PowerToys FancyZones-style window zones for KDE Plasma 6 (Wayland), built as a native KWin plugin with a layout editor.

I made it because I couldn't find anything that fully replicates FancyZones natively on Linux.

- **Hold Shift while dragging a window** to show the zones of the monitor under the cursor; drop to snap the window into the highlighted zone.
- **Drop on the boundary between zones** to span the window across them. "On the boundary" means within the layout's *span distance* (sensitivity radius, 20 px by default) of a neighbouring zone.
- **Hold Ctrl** (or middle-click) while dragging to select a rectangular range of zones.
- **Design your own layouts**: grids you split and merge, or free-form canvas zones that can overlap.
- Per-monitor and per-virtual-desktop layouts, quick layout switching, keyboard moves, window cycling within a zone, size restore, excluded apps, colours: see [Features](#features).

## Install (Arch Linux)

Needs Arch Linux with KDE Plasma 6 on Wayland, `git` and `gh` (logged in: the repository is private), and Docker if the package has to be built.

1. Clone the repository:

   ```sh
   gh repo clone dl-lim/schmancyzones
   ```

2. Run the installer:

   ```sh
   schmancyzones/scripts/install.sh
   ```

The installer checks this machine's KWin and Qt versions, downloads the latest release package if it was built for them (KWin only loads plugins built for its exact version), and otherwise builds one in Docker. It then installs the package and starts the plugin in the running session; there is no need to log out. If the machine is behind Arch's current KDE, it says so: update with `yay -Syu` and run it again.

Hold Shift while dragging a window to show the zones. Open **SchmancyZones** from the application menu (or press Meta+Shift+E) to edit layouts and settings.

### KDE's own snapping

While SchmancyZones runs, it turns off KDE's drag-to-screen-edge snapping (drag to the top edge to maximise, to a side edge to half-tile) and keeps KDE's Shift-drag tiling out of the way. This happens at runtime only: KDE's settings files are not changed, and stopping or uninstalling SchmancyZones brings KDE's snapping straight back. To keep KDE's edge snapping while using SchmancyZones, turn off *Turn off KDE's own snapping to screen edges* in the editor's settings.

## Updating

Run the installer again, or install a newer package with `yay -U`. The running plugin notices the new build within a couple of seconds and has KWin reload it, so there is no need to log out or run anything else. Reopen the editor if it was open.

To see which build is running:

```sh
qdbus6 org.kde.schmancyzones /SchmancyZones buildId
```

How this works: KWin keeps a plugin's library in memory for its whole session and never re-reads it. So the plugin KWin loads is a small loader that never changes, and the real code is installed as `/usr/lib/schmancyzones/schmancyzones-impl-<build id>.so`, under a new name for every build, with `/usr/lib/schmancyzones/current` naming the build to run. The running plugin watches that folder; when `current` names a different build it asks KWin to unload and load it, and the loader brings in the new code. It never swaps in the middle of a drag.

Builds from before automatic reloading have to be replaced once by logging out and back in (or restarting KWin with `kwin_wayland --replace`).

### After KWin upgrades

KWin only loads plugins built for its exact version; after a KWin upgrade the old package is simply not loaded, and a pacman hook says so. Run the installer again to get a matching package.

## Uninstall

```sh
schmancyzones-uninstall
```

This puts KDE back the way it was: it stops the plugin (KDE's own snapping returns immediately), removes the package, removes the SchmancyZones keyboard shortcuts, and removes the KWin settings that earlier versions' manual instructions added. It asks before deleting your layouts and settings; `--purge` deletes them without asking and `--keep` keeps them.

To stop SchmancyZones for the current session only, without uninstalling:

```sh
qdbus6 org.kde.KWin /Plugins org.kde.KWin.Plugins.UnloadPlugin schmancyzones
```

`LoadPlugin` instead of `UnloadPlugin` starts it again.

## Using it

| Action | How |
| --- | --- |
| Snap into a zone | Drag a window, hold Shift, release over a zone |
| Span two zones | As above, release on the gap between them |
| Span a range | Hold Shift and Ctrl (or middle-click once) while dragging across zones |
| Zones without Shift | Settings › "Hold Shift to show zones" off: zones always show, Shift bypasses |
| Toggle zones mid-drag | Right-click while dragging (enable in Settings) |
| Cancel | Esc while dragging |
| Move to next zone | Ctrl+Meta+Alt+Arrow |
| Extend across zones | Ctrl+Meta+Alt+Shift+Arrow |
| Switch layout | Ctrl+Meta+Alt+0…9 (keys are assigned per layout in the editor) |
| Cycle windows in a zone | Ctrl+Meta+Alt+PgUp / PgDn |
| Open the editor | Meta+Shift+E |

Shortcuts can be changed in System Settings › Keyboard › Shortcuts › KWin (search "SchmancyZones"). The FancyZones defaults (Meta+Arrow, Meta+PgUp/PgDn) are taken by Plasma by default, hence the Ctrl+Meta+Alt defaults.

KWin's own Shift-drag tiling is kept out of the way while SchmancyZones manages a drag, and KWin's screen-edge maximise/tile is suspended only while zones are shown.

### Editing layouts

- **Grid layouts**: hover a zone and use its buttons to split it in half side by side or top and bottom, or to delete it (a neighbouring zone takes its space). Clicking anywhere in a zone splits it at that point (Shift+click for a horizontal line). Drag from one zone to another to select a range, then **Merge**. Drag the handles between zones to resize. Each zone shows its size in pixels on the selected monitor.
- **Canvas layouts**: add zones, drag them to move, drag the corner handle to resize. Zones may overlap; *When zones overlap* in Settings decides which one a drop picks.
- Per layout: name, spacing (gaps), span distance, quick-switch key.
- **Apply to monitor** assigns the layout to the selected monitor, either for all virtual desktops or only the current one.

### Default layouts

Monitors without an assigned layout use a default that matches their shape:

- **Landscape** (wider than tall): *Horizontal (2 × 3)*, two rows of three equal zones.
- **Portrait** (taller than wide): *Vertical (3 × 2)*, three rows of two equal zones.

Zones are proportions of the monitor, so the defaults fit any resolution. Each monitor works independently: its own layout, its own zones, and layout changes on one monitor never move windows on another. Choose different defaults with **Landscape default** / **Portrait default** in the editor.

Changes are written to `~/.config/schmancyzones/config.json` on **Save**; the plugin reloads it immediately. The file can also be edited by hand.

## Features

Compared with PowerToys FancyZones:

| FancyZones | SchmancyZones |
| --- | --- |
| Shift-drag to show zones, or always show with Shift to bypass | Yes |
| Span zones by dropping between them (sensitivity radius per layout) | Yes |
| Multi-zone selection with Ctrl / middle click | Yes |
| Right click toggles zones while dragging | Yes (optional) |
| Overlapping zone choice: smallest, largest, positional, closest centre | Yes |
| Grid, columns, rows, priority grid, focus templates | Yes |
| Custom grid (split, merge, resize) and canvas layouts | Yes |
| Layout per monitor and per virtual desktop | Yes |
| Quick layout switch with number keys, flash zones, layout name | Yes |
| Move / extend windows between zones by keyboard, by index or position, across monitors | Yes |
| Cycle windows sharing a zone | Yes |
| Restore original size when unsnapping | Yes (on by default) |
| Keep windows in zones when displays/work area change | Yes |
| Move windows to the same zones on layout change | Yes |
| Reopen apps in their last zone | Yes |
| Show zones on all monitors / span zones across monitors | Yes |
| Excluded apps, child-window snapping | Yes |
| Transparent window while dragging, zone colours, opacity, numbers | Yes |
| Open new windows on the active monitor | Not included: KWin's own window placement settings cover this |

## Development

Everything builds and runs in the dev container (`compose.yaml`):

```sh
docker compose run --rm unit          # build + unit tests + editor render tests
docker compose run --rm integration   # headless KWin end-to-end tests
docker compose run --rm package       # build the Arch package into dist/
docker compose run --rm package-test  # install that package in a clean container and run the end-to-end tests
docker compose run --rm scripts-test  # run the install and uninstall scripts against that package
```

The end-to-end tests start `kwin_wayland --virtual` (one and two monitors) with the plugin, open real Wayland client windows and drive them with KWin's fake-input protocol: Shift-drag into zones, boundary spanning, Ctrl/middle-click ranges, size restore, Esc, right-click toggle, edge-maximise suppression, keyboard shortcuts, layout switching, configuration reloads, excluded apps, window cycling, the editor, and multi-monitor behaviour. Screenshots of the overlay are saved to `tests/integration/artifacts/`.

KWin 6.8 needs a render device; without a GPU in the container it uses Mesa's software renderer through `/dev/udmabuf`, which `compose.yaml` passes in (group `kvm`, GID 992 by default; override with `UDMABUF_GID`).

### Layout

- `src/core`: zone geometry, hit testing, grid editing and configuration (Qt only, unit tested)
- `src/plugin`: the KWin plugin (input filter, overlay, placement, shortcuts, D-Bus)
- `src/editor`: the Qt Quick layout editor
- `tests/unit`, `tests/integration`: tests
- `packaging/arch`: PKGBUILD, install message and the KWin upgrade hook
- `scripts`: `install.sh` and `uninstall.sh` (installed as `schmancyzones-uninstall`)

### D-Bus

The plugin exposes `org.kde.schmancyzones` at `/SchmancyZones` for scripting, for example:

```sh
qdbus6 org.kde.schmancyzones /SchmancyZones outputs
qdbus6 org.kde.schmancyzones /SchmancyZones windows
qdbus6 org.kde.schmancyzones /SchmancyZones moveActiveWindow left false
qdbus6 org.kde.schmancyzones /SchmancyZones switchLayout 2
```

## Licence

GPL-2.0-or-later.
