# SchmancyZones

FancyZones-style window zones for KDE Plasma 6 (Wayland), built as a native KWin plugin with a
layout editor.

- **Hold Shift while dragging a window** to show the zones of the monitor under the cursor; drop to
  snap the window into the highlighted zone.
- **Drop on the boundary between zones** to span the window across them. "On the boundary" means
  within the layout's *span distance* (sensitivity radius, 20 px by default) of a neighbouring zone.
- **Hold Ctrl** (or middle-click) while dragging to select a rectangular range of zones.
- **Design your own layouts**: grids you split and merge, or free-form canvas zones that can overlap.
- Per-monitor and per-virtual-desktop layouts, quick layout switching, keyboard moves, window
  cycling within a zone, size restore, excluded apps, colours: see [Features](#features).

## Install (Arch Linux)

The package is built in a container that tracks Arch's current KWin, then installed on the host.

```sh
docker compose run --rm package                  # writes dist/schmancyzones-<version>-x86_64.pkg.tar.zst
yay -U dist/schmancyzones-0.1.0-1-x86_64.pkg.tar.zst
qdbus6 org.kde.KWin /Plugins org.kde.KWin.Plugins.LoadPlugin schmancyzones   # or log out and back in
```

Open **SchmancyZones** from the application menu (or press Meta+Shift+E) to edit layouts and settings.

### After KWin upgrades

KWin only loads binary plugins built for its exact release; a mismatched plugin is simply not
loaded. A pacman hook warns when `kwin` is upgraded past the version the package was built for.
Rebuild and reinstall with the same three commands (refresh the build image first with
`docker compose build --pull dev`).

### Uninstall

```sh
qdbus6 org.kde.KWin /Plugins org.kde.KWin.Plugins.UnloadPlugin schmancyzones
yay -R schmancyzones
```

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

Shortcuts can be changed in System Settings › Keyboard › Shortcuts › KWin (search "SchmancyZones").
The FancyZones defaults (Meta+Arrow, Meta+PgUp/PgDn) are taken by Plasma by default, hence the
Ctrl+Meta+Alt defaults.

KWin's own Shift-drag tiling is kept out of the way while SchmancyZones manages a drag, and KWin's
screen-edge maximise/tile is suspended only while zones are shown.

### Editing layouts

- **Grid layouts**: click a zone to split it with a vertical line, Shift+click for a horizontal line.
  Drag from one zone to another to select a range, then **Merge**. Drag the yellow handles to resize.
- **Canvas layouts**: add zones, drag them to move, drag the corner handle to resize. Zones may
  overlap; *When zones overlap* in Settings decides which one a drop picks.
- Per layout: name, spacing (gaps), span distance, quick-switch key, default layout.
- **Apply to monitor** assigns the layout to the selected monitor, either for all virtual desktops
  or only the current one.

Changes are written to `~/.config/schmancyzones/config.json` on **Save**; the plugin reloads it
immediately. The file can also be edited by hand.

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
```

The end-to-end tests start `kwin_wayland --virtual` (one and two monitors) with the plugin, open real
Wayland client windows and drive them with KWin's fake-input protocol: Shift-drag into zones,
boundary spanning, Ctrl/middle-click ranges, size restore, Esc, right-click toggle, edge-maximise
suppression, keyboard shortcuts, layout switching, configuration reloads, excluded apps, window
cycling, the editor, and multi-monitor behaviour. Screenshots of the overlay are saved to
`tests/integration/artifacts/`.

KWin 6.8 needs a render device; without a GPU in the container it uses Mesa's software renderer
through `/dev/udmabuf`, which `compose.yaml` passes in (group `kvm`, GID 992 by default; override
with `UDMABUF_GID`).

### Layout

- `src/core`: zone geometry, hit testing, grid editing and configuration (Qt only, unit tested)
- `src/plugin`: the KWin plugin (input filter, overlay, placement, shortcuts, D-Bus)
- `src/editor`: the Qt Quick layout editor
- `tests/unit`, `tests/integration`: tests
- `packaging/arch`: PKGBUILD, install message and the KWin upgrade hook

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
