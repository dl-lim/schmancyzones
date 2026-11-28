# SchmancyZones

Windows PowerToys FancyZones-style window zones for KDE Plasma 6 (Wayland), built as a native KWin plugin with a layout editor.

I made it because I couldn't find anything that fully replicates FancyZones natively on Linux.

- **Hold Shift while dragging a window** to show the zones of the monitor under the cursor; drop to snap the window into the highlighted zone.
- **Drop on the boundary between zones** to span the window across them. "On the boundary" means within the layout's *span distance* (sensitivity radius, 20 px by default) of a neighbouring zone.
- **Hold Ctrl** (or middle-click) while dragging to select a rectangular range of zones.
- **Design your own layouts**: grids you split and merge, or free-form canvas zones that can overlap.
- Per-monitor and per-virtual-desktop layouts, quick layout switching, keyboard moves, window cycling within a zone, size restore, excluded apps, colours: see [Features](#features).

## Install (Arch Linux)

Run these in a terminal on your desktop, as your normal user, from the repository root.

### 1. Get the package

KWin only loads plugins built for its exact version, so the package has to match the machine's KWin. Check it with:

```sh
pacman -Q kwin
```

**If it matches the KWin listed on the [latest release](https://github.com/dl-lim/schmancyzones/releases)**, download the package from there (the repository is private, so use `gh`):

```sh
gh release download --repo dl-lim/schmancyzones --pattern 'schmancyzones-0*.pkg.tar.zst' --dir dist
```

**Otherwise build it** in a container that tracks Arch's current KWin (from a clone of this repository, with Docker installed):

```sh
docker compose run --rm package
```

Either way the package ends up as `dist/schmancyzones-<version>-x86_64.pkg.tar.zst`.

### 2. Turn off KWin's screen-edge snapping

By default, KWin maximises a window dragged to the top edge and half-tiles one dragged to a side edge. Turn that off so plain drags stay free and zones are the only snapping. This only changes settings, so step "Going back to KWin's own snapping" below restores it.

```sh
kwriteconfig6 --file kwinrc --group Windows --key ElectricBorderMaximize false
kwriteconfig6 --file kwinrc --group Windows --key ElectricBorderTiling false
qdbus6 org.kde.KWin /KWin reconfigure
```

You do not need to turn off KWin's own Shift-drag tiling (Meta+T layouts). KWin 6.8 has no setting for it, but SchmancyZones takes over Shift while it handles a drag, so KWin's version never fires. Your KWin tile layouts stay saved and work again whenever SchmancyZones is not running.

### 3. Install

This asks for your sudo password:

```sh
yay -U dist/schmancyzones-0.1.0-1-x86_64.pkg.tar.zst
```

### 4. Start it in the running session

No logout is needed:

```sh
qdbus6 org.kde.KWin /Plugins org.kde.KWin.Plugins.LoadPlugin schmancyzones
```

This prints `true` once the plugin has loaded. KWin also loads it automatically at every login.

### 5. Check it is running

```sh
qdbus6 org.kde.schmancyzones /SchmancyZones version
```

This prints the version, e.g. `0.1.0`. Drag a window and hold Shift: the zones appear.

Open **SchmancyZones** from the application menu (or press Meta+Shift+E) to edit layouts and settings.

## Going back to KWin's own snapping

All of these steps leave SchmancyZones installed.

Stop SchmancyZones in the running session. KWin's Shift-drag tiling works again straight away:

```sh
qdbus6 org.kde.KWin /Plugins org.kde.KWin.Plugins.UnloadPlugin schmancyzones
```

Keep it off across logins too. Without this, KWin loads it again at the next login:

```sh
kwriteconfig6 --file kwinrc --group Plugins --key schmancyzonesEnabled false
```

Turn KWin's screen-edge snapping back on. This restores the defaults:

```sh
kwriteconfig6 --file kwinrc --group Windows --key ElectricBorderMaximize --delete
kwriteconfig6 --file kwinrc --group Windows --key ElectricBorderTiling --delete
qdbus6 org.kde.KWin /KWin reconfigure
```

To use SchmancyZones again later, re-enable it and repeat step 2:

```sh
kwriteconfig6 --file kwinrc --group Plugins --key schmancyzonesEnabled --delete
qdbus6 org.kde.KWin /Plugins org.kde.KWin.Plugins.LoadPlugin schmancyzones
```

## Updating

Install the new package; that's all. Within a couple of seconds the running plugin notices the new build and has KWin reload it, so there is no need to log out or run anything else.

1. Build the package (or download it from the [latest release](https://github.com/dl-lim/schmancyzones/releases)):

   ```sh
   docker compose run --rm package
   ```

2. Install it:

   ```sh
   yay -U dist/schmancyzones-0.1.0-1-x86_64.pkg.tar.zst
   ```

Reopen the editor if it was open. To see which build is running:

```sh
qdbus6 org.kde.schmancyzones /SchmancyZones buildId
```

How this works: KWin keeps a plugin's library in memory for its whole session and never re-reads it. So the plugin KWin loads is a small loader that never changes, and the real code is installed as `/usr/lib/schmancyzones/schmancyzones-impl-<build id>.so`, under a new name for every build, with `/usr/lib/schmancyzones/current` naming the build to run. The running plugin watches that folder; when `current` names a different build it asks KWin to unload and load it, and the loader brings in the new code. It never swaps in the middle of a drag.

To reload by hand (e.g. after building to a custom location):

```sh
qdbus6 org.kde.KWin /Plugins org.kde.KWin.Plugins.UnloadPlugin schmancyzones
```

```sh
qdbus6 org.kde.KWin /Plugins org.kde.KWin.Plugins.LoadPlugin schmancyzones
```

Releases from before automatic reloading have to be replaced once by logging out and back in (or restarting KWin with `kwin_wayland --replace`).

### After KWin upgrades

KWin only loads binary plugins built for its exact release; a mismatched plugin is simply not loaded. A pacman hook warns when `kwin` is upgraded past the version the package was built for. Refresh the build image with `docker compose build --pull dev`, then update as above.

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
```

The end-to-end tests start `kwin_wayland --virtual` (one and two monitors) with the plugin, open real Wayland client windows and drive them with KWin's fake-input protocol: Shift-drag into zones, boundary spanning, Ctrl/middle-click ranges, size restore, Esc, right-click toggle, edge-maximise suppression, keyboard shortcuts, layout switching, configuration reloads, excluded apps, window cycling, the editor, and multi-monitor behaviour. Screenshots of the overlay are saved to `tests/integration/artifacts/`.

KWin 6.8 needs a render device; without a GPU in the container it uses Mesa's software renderer through `/dev/udmabuf`, which `compose.yaml` passes in (group `kvm`, GID 992 by default; override with `UDMABUF_GID`).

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
