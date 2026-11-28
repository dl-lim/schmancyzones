"""End-to-end tests: real KWin, real input events, real client windows."""

from __future__ import annotations

import copy

import dbus
import subprocess
import sys
import time
import unittest
from pathlib import Path

from harness import (
    BTN_LEFT,
    BTN_MIDDLE,
    BTN_RIGHT,
    HEIGHT,
    KEY_DIGITS,
    KEY_E,
    KEY_ESC,
    KEY_LEFTALT,
    KEY_LEFTCTRL,
    KEY_LEFTMETA,
    KEY_LEFTSHIFT,
    KEY_PAGEDOWN,
    KEY_RIGHT,
    SOCKET,
    WIDTH,
    FakeInput,
    KWinSession,
    wait_for,
)

ARTIFACTS = Path(__file__).resolve().parent / "artifacts"

# Default layout "Priority Grid (3)": columns 1:2:1, 16 px spacing, on a 1600x1000 work area.
# Usable width 1600 - 4 * 16 = 1536 -> 384 / 768 / 384; height 1000 - 2 * 16 = 968.
ZONE = [
    (16, 16, 384, 968),
    (416, 16, 768, 968),
    (1200, 16, 384, 968),
]
BOUNDARY_0_1 = 408  # middle of the gap between zones 0 and 1
MID_Y = 500


def rect(geometry: dict) -> tuple:
    return tuple(round(geometry[k]) for k in ("x", "y", "width", "height"))


def union(*rects):
    left = min(r[0] for r in rects)
    top = min(r[1] for r in rects)
    right = max(r[0] + r[2] for r in rects)
    bottom = max(r[1] + r[3] for r in rects)
    return (left, top, right - left, bottom - top)


class KWinTestCase(unittest.TestCase):
    """One headless KWin per test class, with a single test window."""

    session: KWinSession
    input: FakeInput
    outputs = 1
    width = WIDTH
    height = HEIGHT
    pin_layout = "priority-grid-3"
    artifacts = ARTIFACTS

    @classmethod
    def setUpClass(cls):
        if cls is KWinTestCase:
            raise unittest.SkipTest("base class")
        cls.session = KWinSession(cls.artifacts, outputs=cls.outputs, width=cls.width, height=cls.height)
        cls.session.start()
        cls.input = FakeInput()
        cls.starter_config = cls.session.read_config()  # as the plugin writes it on first start
        cls.default_config = copy.deepcopy(cls.starter_config)
        if cls.pin_layout:
            # Most tests use Priority Grid (3) everywhere, whatever the monitor's shape, and keep
            # KWin's own edge snapping on so they can check SchmancyZones keeps it out of the way.
            cls.default_config["defaultLayout"] = cls.pin_layout
            cls.default_config["defaultPortraitLayout"] = cls.pin_layout
            cls.default_config["settings"]["disableKwinEdgeSnapping"] = False
            cls.session.write_config(cls.default_config)
            wait_for(lambda: all(o["layout"] == cls.pin_layout for o in cls.session.outputs()), message="pinned layout")
        cls.window_caption = "zone-test"
        cls.session.open_window(cls.window_caption)

    @classmethod
    def tearDownClass(cls):
        cls.input.close()
        cls.session.stop()

    def setUp(self):
        # Every test starts from the default configuration with the test window free and active.
        if self.session.read_config() != self.default_config:
            self.session.write_config(self.default_config)
            if self.pin_layout:
                wait_for(lambda: all(o["layout"] == self.pin_layout for o in self.session.outputs()), message="default layout")
            else:
                time.sleep(0.6)
        window = self.window()
        if "zone" in window:
            self.free_window()

    # -- helpers ---------------------------------------------------------------

    def window(self, caption=None) -> dict:
        return self.session.window(caption or self.window_caption)

    def geometry(self, caption=None) -> tuple:
        return rect(self.window(caption)["geometry"])

    def wait_geometry(self, expected: tuple, caption=None, timeout=5.0):
        def matches():
            current = self.geometry(caption)
            return all(abs(a - b) <= 1 for a, b in zip(current, expected))

        try:
            wait_for(matches, timeout=timeout, message=f"geometry {expected}")
        except TimeoutError:
            self.fail(f"window geometry {self.geometry(caption)} != expected {expected}")

    def begin_drag(self, caption=None):
        """Meta + left button on the window starts KWin's interactive move."""
        g = self.geometry(caption)
        start = (g[0] + g[2] / 2, g[1] + g[3] / 2)
        self.input.move(*start)
        self.input.key(KEY_LEFTMETA, True)
        self.input.button(BTN_LEFT, True)
        self.input.key(KEY_LEFTMETA, False)
        self.input.move(start[0] + 15, start[1] + 15, steps=3)
        wait_for(lambda: self.session.drag_state()["dragging"], message="drag to start")

    def end_drag(self):
        self.input.button(BTN_LEFT, False)
        wait_for(lambda: not self.session.drag_state()["dragging"], message="drag to end")
        time.sleep(0.2)

    def free_window(self):
        """Drag the window out of any zone and into the middle of the screen without Shift."""
        self.begin_drag()
        self.input.move(WIDTH / 2, HEIGHT / 2, steps=6)
        self.end_drag()
        wait_for(lambda: "zone" not in self.window(), message="window to be free")

    def shift_drag_to(self, x, y, screenshot=None, caption=None):
        self.begin_drag(caption)
        self.input.key(KEY_LEFTSHIFT, True)
        self.input.move(x, y, steps=10)
        state = self.session.drag_state()
        if screenshot:
            self.session.screenshot(screenshot)
        self.end_drag()
        self.input.key(KEY_LEFTSHIFT, False)
        return state


class ZoneTests(KWinTestCase):
    """Single 1600x1000 monitor."""

    def test_00_plugin_loaded(self):
        self.assertEqual(str(self.session.zones().version()), "0.2.0")
        outputs = self.session.outputs()
        self.assertEqual(len(outputs), 1)
        self.assertEqual(outputs[0]["layout"], "priority-grid-3")
        self.assertEqual(rect(outputs[0]["workArea"]), (0, 0, WIDTH, HEIGHT))
        self.assertTrue(self.session.config_path.exists(), "plugin writes a starter config")

    def test_00b_landscape_default_is_horizontal_grid(self):
        self.assertEqual(self.starter_config["defaultLayout"], "grid-2x3")
        self.assertEqual(self.starter_config["defaultPortraitLayout"], "grid-3x2")
        self.session.write_config(self.starter_config)
        wait_for(lambda: self.session.outputs()[0]["layout"] == "grid-2x3", message="horizontal default")
        # 2 rows x 3 columns, even: (1600 - 4*16) / 3 = 512 wide, (1000 - 3*16) / 2 = 476 high.
        self.shift_drag_to(200, 200)
        self.wait_geometry((16, 16, 512, 476))
        self.shift_drag_to(1400, 800)
        self.wait_geometry((1072, 508, 512, 476))

    def test_01_plain_drag_does_not_snap(self):
        before = self.geometry()
        self.begin_drag()
        self.input.move(300, 300, steps=8)
        state = self.session.drag_state()
        self.assertFalse(state["active"])
        self.assertFalse(state["overlayVisible"])
        self.end_drag()
        after = self.geometry()
        self.assertEqual(after[2:], before[2:], "size unchanged")
        self.assertNotIn("zone", self.window())

    def test_02_shift_drag_into_zone(self):
        state = self.shift_drag_to(200, MID_Y, screenshot="02-shift-drag-zone-0")
        self.assertTrue(state["active"])
        self.assertTrue(state["overlayVisible"])
        self.assertEqual(state["highlighted"], [0])
        self.assertFalse(state["electricBorderMaximize"], "edge maximise is suspended while zones are shown")
        self.wait_geometry(ZONE[0])
        self.assertEqual(self.window()["zone"]["zones"], [0])
        self.assertTrue(self.session.drag_state()["electricBorderMaximize"], "edge maximise restored after the drop")
        self.assertAlmostEqual(self.window()["opacity"], 1.0, places=2)

    def test_03_dragged_window_is_transparent(self):
        self.begin_drag()
        self.input.key(KEY_LEFTSHIFT, True)
        self.input.move(800, MID_Y, steps=6)
        self.assertLess(self.window()["opacity"], 0.9)
        self.input.key(KEY_LEFTSHIFT, False)
        self.input.move(810, MID_Y)
        self.assertAlmostEqual(self.window()["opacity"], 1.0, places=2, msg="opacity back once Shift is released")
        self.end_drag()

    def test_04_boundary_spans_two_zones(self):
        state = self.shift_drag_to(BOUNDARY_0_1, MID_Y, screenshot="04-boundary-spans-zones-0-1")
        self.assertEqual(state["highlighted"], [0, 1])
        self.wait_geometry(union(ZONE[0], ZONE[1]))
        self.assertEqual(self.window()["zone"]["zones"], [0, 1])

    def test_05_just_inside_boundary_still_spans(self):
        # Zone 0 ends at 400 and zone 1 starts at 416. x = 418 is inside zone 1 but
        # 18 px from zone 0, within the 20 px sensitivity radius: still spans.
        state = self.shift_drag_to(418, MID_Y)
        self.assertEqual(state["highlighted"], [0, 1])
        self.wait_geometry(union(ZONE[0], ZONE[1]))
        # 26 px from zone 0 is outside the radius: zone 1 only.
        state = self.shift_drag_to(426, MID_Y)
        self.assertEqual(state["highlighted"], [1])
        self.wait_geometry(ZONE[1])

    def test_06_away_from_boundary_is_one_zone(self):
        state = self.shift_drag_to(BOUNDARY_0_1 + 60, MID_Y)
        self.assertEqual(state["highlighted"], [1])
        self.wait_geometry(ZONE[1])

    def test_07_ctrl_selects_a_range(self):
        self.begin_drag()
        self.input.key(KEY_LEFTSHIFT, True)
        self.input.move(200, MID_Y, steps=6)
        self.input.key(KEY_LEFTCTRL, True)
        self.input.move(1400, MID_Y, steps=10)
        state = self.session.drag_state()
        self.session.screenshot("07-ctrl-range-0-2")
        self.end_drag()
        self.input.key(KEY_LEFTCTRL, False)
        self.input.key(KEY_LEFTSHIFT, False)
        self.assertEqual(state["highlighted"], [0, 1, 2])
        self.wait_geometry(union(*ZONE))

    def test_08_middle_click_selects_a_range(self):
        self.begin_drag()
        self.input.key(KEY_LEFTSHIFT, True)
        self.input.move(1400, MID_Y, steps=6)
        self.input.button(BTN_MIDDLE, True)
        self.input.button(BTN_MIDDLE, False)
        self.input.move(800, MID_Y, steps=6)
        state = self.session.drag_state()
        self.assertTrue(state["dragging"], "middle click must not end the drag")
        self.end_drag()
        self.input.key(KEY_LEFTSHIFT, False)
        self.assertEqual(state["highlighted"], [1, 2])
        self.wait_geometry(union(ZONE[1], ZONE[2]))

    def test_09_dragging_out_restores_size(self):
        original = self.geometry()
        self.shift_drag_to(800, MID_Y)
        self.wait_geometry(ZONE[1])
        self.begin_drag()
        self.input.move(700, 400, steps=6)
        self.end_drag()
        self.assertEqual(self.geometry()[2:], original[2:])
        self.assertNotIn("zone", self.window())

    def test_10_escape_cancels(self):
        self.shift_drag_to(200, MID_Y)
        self.wait_geometry(ZONE[0])
        self.begin_drag()
        self.input.key(KEY_LEFTSHIFT, True)
        self.input.move(1400, MID_Y, steps=6)
        self.input.key(KEY_ESC, True)
        self.input.key(KEY_ESC, False)
        self.input.key(KEY_LEFTSHIFT, False)
        self.input.button(BTN_LEFT, False)
        time.sleep(0.3)
        self.wait_geometry(ZONE[0])
        self.assertEqual(self.window()["zone"]["zones"], [0], "zone kept after cancelling")

    def test_11_right_click_toggles_zones(self):
        config = copy.deepcopy(self.default_config)
        config["settings"]["mouseSwitch"] = True
        self.session.write_config(config)
        wait_for(lambda: self.session.read_config()["settings"]["mouseSwitch"], message="config written")
        time.sleep(0.5)
        self.begin_drag()
        self.input.move(200, MID_Y, steps=4)
        self.assertFalse(self.session.drag_state()["active"])
        self.input.button(BTN_RIGHT, True)
        self.input.button(BTN_RIGHT, False)
        self.input.move(210, MID_Y)
        state = self.session.drag_state()
        self.assertTrue(state["dragging"], "right click must not end the drag")
        self.assertTrue(state["active"], "right click shows zones without Shift")
        self.end_drag()
        self.wait_geometry(ZONE[0])

    def test_12_shift_at_top_edge_does_not_maximise(self):
        # Baseline: without Shift, KWin's own edge maximise works in this session...
        self.begin_drag()
        self.input.move(800, 0, steps=10)
        time.sleep(0.6)
        self.end_drag()
        self.wait_geometry((0, 0, WIDTH, HEIGHT))
        self.free_window()
        # ...but with zones shown it must stay out of the way.
        self.begin_drag()
        self.input.key(KEY_LEFTSHIFT, True)
        self.input.move(800, 0, steps=10)
        time.sleep(0.6)  # longer than KWin's edge-maximise delay
        self.end_drag()
        self.input.key(KEY_LEFTSHIFT, False)
        self.assertNotEqual(self.geometry(), (0, 0, WIDTH, HEIGHT), "KWin edge maximise must not fire while zones are shown")

    def test_13_keyboard_move_and_extend(self):
        self.shift_drag_to(200, MID_Y)
        self.wait_geometry(ZONE[0])
        self.input.tap(KEY_LEFTMETA, KEY_LEFTCTRL, KEY_LEFTALT, KEY_RIGHT)
        self.wait_geometry(ZONE[1])
        self.input.tap(KEY_LEFTMETA, KEY_LEFTCTRL, KEY_LEFTALT, KEY_LEFTSHIFT, KEY_RIGHT)
        self.wait_geometry(union(ZONE[1], ZONE[2]))
        self.assertEqual(self.window()["zone"]["zones"], [1, 2])

    def test_14_quick_layout_switch(self):
        # Default quick keys: 1 Horizontal, 2 Vertical, 3 Priority Grid (3), 4 Columns (3), ...
        self.input.tap(KEY_LEFTMETA, KEY_LEFTCTRL, KEY_LEFTALT, KEY_DIGITS[4])
        wait_for(lambda: self.session.outputs()[0]["layout"] == "columns-3", message="columns layout active")
        self.assertTrue(self.session.drag_state()["overlayVisible"], "zones flash after switching")
        assignments = self.session.read_config()["assignments"]
        self.assertTrue(any(a["layout"] == "columns-3" for a in assignments), assignments)
        # Columns (3): (1600 - 64) / 3 = 512 wide each.
        self.shift_drag_to(1400, MID_Y)
        self.wait_geometry((1072, 16, 512, 968))
        self.input.tap(KEY_LEFTMETA, KEY_LEFTCTRL, KEY_LEFTALT, KEY_DIGITS[3])
        wait_for(lambda: self.session.outputs()[0]["layout"] == "priority-grid-3", message="default layout back")

    def test_15_custom_grid_from_config(self):
        config = copy.deepcopy(self.default_config)
        config["layouts"].append(
            {
                "id": "custom-2x2",
                "name": "Custom 2x2",
                "type": "grid",
                "rows": [1, 1],
                "columns": [3, 1],
                "cells": [[0, 1], [2, 1]],
                "spacing": 0,
                "showSpacing": False,
                "sensitivityRadius": 0,
            }
        )
        output = self.session.outputs()[0]["name"]
        config["assignments"] = [{"output": output, "desktop": "", "layout": "custom-2x2"}]
        self.session.write_config(config)
        wait_for(lambda: self.session.outputs()[0]["layout"] == "custom-2x2", message="custom layout loaded")

        self.shift_drag_to(300, 800)  # bottom-left cell
        self.wait_geometry((0, 500, 1200, 500))
        # Zero radius: the shared edge does not span.
        state = self.shift_drag_to(1199, 200)
        self.assertEqual(state["highlighted"], [0])
        self.wait_geometry((0, 0, 1200, 500))
        # The merged right column is one zone.
        self.shift_drag_to(1400, 900)
        self.wait_geometry((1200, 0, 400, 1000))

    def test_16_excluded_apps_are_ignored(self):
        window_class = self.window()["class"]
        config = copy.deepcopy(self.default_config)
        config["settings"]["excludedApps"] = [window_class]
        self.session.write_config(config)
        time.sleep(0.6)
        g = self.geometry()
        self.input.move(g[0] + g[2] / 2, g[1] + g[3] / 2)
        self.input.key(KEY_LEFTMETA, True)
        self.input.button(BTN_LEFT, True)
        self.input.key(KEY_LEFTMETA, False)
        self.input.key(KEY_LEFTSHIFT, True)
        self.input.move(200, MID_Y, steps=4)
        self.assertFalse(self.session.drag_state()["dragging"], "excluded window is not managed")
        self.input.button(BTN_LEFT, False)
        self.input.key(KEY_LEFTSHIFT, False)
        time.sleep(0.2)
        self.assertNotIn("zone", self.window())

    def test_17_cycle_windows_in_zone(self):
        other = "zone-test-2"
        self.session.open_window(other, 420, 300)
        first = self.window()["id"]
        second = self.window(other)["id"]
        self.assertTrue(self.session.zones().moveWindowToZones(first, "0"))
        self.assertTrue(self.session.zones().moveWindowToZones(second, "0"))
        self.wait_geometry(ZONE[0])
        self.wait_geometry(ZONE[0], caption=other)
        self.assertTrue(self.window(other)["active"])
        self.input.tap(KEY_LEFTMETA, KEY_LEFTCTRL, KEY_LEFTALT, KEY_PAGEDOWN)
        wait_for(lambda: self.window()["active"], message="first window activated")


    def test_18_editor_opens_from_shortcut_and_sees_kwin(self):
        self.input.tap(KEY_LEFTMETA, KEY_LEFTSHIFT, KEY_E)

        def editor_window():
            return next((w for w in self.session.windows() if w["caption"].startswith("SchmancyZones")), None)

        editor = wait_for(editor_window, timeout=20, message="editor window")
        self.assertEqual(editor["class"], "schmancyzones-editor")
        time.sleep(1.5)
        # Hover the middle of the preview so the split-in-half buttons show.
        g = rect(editor["geometry"])
        self.input.move(g[0] + g[2] * 0.6, g[1] + g[3] * 0.5, steps=4)
        time.sleep(0.5)
        self.session.screenshot("18-editor-in-kwin")

    def test_19_editor_reports_connection(self):
        # The editor's own render of itself, started inside the KWin session so it talks to the plugin.
        path = ARTIFACTS / "19-editor-connected.png"
        env = self.session.environment()
        env.update({"WAYLAND_DISPLAY": SOCKET, "QT_QPA_PLATFORM": "wayland"})
        env.pop("QT_PLUGIN_PATH")
        result = subprocess.run(
            ["schmancyzones-editor", "--config", str(self.session.config_path), "--screenshot", str(path)],
            env=env,
            capture_output=True,
            text=True,
            timeout=60,
        )
        self.assertEqual(result.returncode, 0, result.stderr)
        self.assertTrue(path.exists())
        self.assertNotIn("qrc:/editor", result.stderr, result.stderr)


    def test_20_update_without_restarting_kwin(self):
        """Install a different build; the running plugin switches to it on its own."""
        import os
        import shutil

        update_dir = Path(os.environ["SZ_UPDATE_DIR"])
        new_name = (update_dir / "current").read_text().strip()
        new_id = new_name.removeprefix("schmancyzones-impl-").removesuffix(".so")
        old_id = str(self.session.zones().buildId())
        self.assertNotEqual(old_id, new_id, "the update build must differ")

        # What the package upgrade does: replace the implementation file and the pointer to it.
        impl_dir = Path(os.environ["SZ_PREFIX"]) / "lib" / "schmancyzones"
        for old in impl_dir.glob("schmancyzones-impl-*.so"):
            old.unlink()
        shutil.copy(update_dir / new_name, impl_dir / new_name)
        shutil.copy(update_dir / "current", impl_dir / "current")

        # No reload commands: the running plugin notices the new build and swaps itself.
        def running_build():
            try:
                return str(self.session.zones().buildId())
            except dbus.DBusException:
                return None  # between unload and load

        wait_for(lambda: running_build() == new_id, timeout=20, message="plugin to switch to the new build")

        # The editor opened by test 18 sits on top of the test window; close it, then check the
        # reloaded plugin still snaps windows.
        subprocess.run(["pkill", "-f", "schmancyzones-editor"], check=False)
        wait_for(lambda: not any(w["caption"].startswith("SchmancyZones") for w in self.session.windows()), message="editor closed")
        self.shift_drag_to(200, MID_Y)
        self.wait_geometry(ZONE[0])


    def maximised_by_plain_drag_to_top(self) -> bool:
        self.begin_drag()
        self.input.move(800, 0, steps=10)
        time.sleep(0.6)  # longer than KWin's edge-maximise delay
        self.end_drag()
        time.sleep(0.4)
        maximised = self.geometry() == (0, 0, WIDTH, HEIGHT)
        self.free_window()
        return maximised

    def test_21_kde_edge_snapping_off_while_running(self):
        self.assertTrue(self.starter_config["settings"]["disableKwinEdgeSnapping"], "on by default")
        config = copy.deepcopy(self.default_config)
        config["settings"]["disableKwinEdgeSnapping"] = True
        self.session.write_config(config)
        wait_for(lambda: not self.session.drag_state()["electricBorderMaximize"], message="edge snapping off")
        self.assertFalse(self.maximised_by_plain_drag_to_top(), "KDE edge maximise must be off")

        # Switching the setting off gives it back.
        config["settings"]["disableKwinEdgeSnapping"] = False
        self.session.write_config(config)
        wait_for(lambda: self.session.drag_state()["electricBorderMaximize"], message="edge snapping back")
        self.assertTrue(self.maximised_by_plain_drag_to_top())

        # Unloading the plugin gives it back too.
        config["settings"]["disableKwinEdgeSnapping"] = True
        self.session.write_config(config)
        wait_for(lambda: not self.session.drag_state()["electricBorderMaximize"], message="edge snapping off again")
        start = self.geometry()  # the plugin reports window positions; ask before unloading it
        plugins = self.session.kwin_plugins()
        plugins.UnloadPlugin("schmancyzones")
        wait_for(lambda: not self.session.bus.name_has_owner("org.kde.schmancyzones"), message="plugin unloaded")
        self.begin_plain_drag_to_top_without_plugin(start)
        self.assertTrue(plugins.LoadPlugin("schmancyzones"))
        wait_for(lambda: self.session.bus.name_has_owner("org.kde.schmancyzones"), message="plugin reloaded")
        # Checked after reloading, since the plugin is what reports window positions.
        self.assertEqual(self.geometry(), (0, 0, WIDTH, HEIGHT), "KDE edge maximise restored after unloading")

    def begin_plain_drag_to_top_without_plugin(self, g):
        """Meta-drag to the top edge while the plugin is not loaded (no drag state to wait on)."""
        self.input.move(g[0] + g[2] / 2, g[1] + g[3] / 2)
        self.input.key(KEY_LEFTMETA, True)
        self.input.button(BTN_LEFT, True)
        self.input.key(KEY_LEFTMETA, False)
        self.input.move(800, 0, steps=10)
        time.sleep(0.6)
        self.input.button(BTN_LEFT, False)
        time.sleep(0.6)


class MultiMonitorTests(KWinTestCase):
    """Two 1600x1000 monitors side by side."""

    outputs = 2
    artifacts = ARTIFACTS / "multi-monitor"

    def second_output(self) -> dict:
        outputs = sorted(self.session.outputs(), key=lambda o: o["geometry"]["x"])
        self.assertEqual(len(outputs), 2)
        return outputs[1]

    def test_00_two_outputs_side_by_side(self):
        second = self.second_output()
        self.assertEqual(rect(second["geometry"]), (WIDTH, 0, WIDTH, HEIGHT))
        self.assertEqual(second["layout"], "priority-grid-3")

    def test_01_zones_on_second_monitor(self):
        state = self.shift_drag_to(WIDTH + 200, MID_Y, screenshot="01-second-monitor")
        self.assertEqual(state["output"], self.second_output()["name"])
        self.assertEqual(state["highlighted"], [0])
        self.wait_geometry((WIDTH + 16, 16, 384, 968))
        self.assertEqual(self.window()["zone"]["output"], self.second_output()["name"])

    def test_02_per_monitor_layouts(self):
        second = self.second_output()["name"]
        self.assertTrue(self.session.zones().setLayout(second, "", "columns-3"))
        wait_for(lambda: self.second_output()["layout"] == "columns-3", message="second monitor layout")
        self.assertEqual(sorted(self.session.outputs(), key=lambda o: o["geometry"]["x"])[0]["layout"], "priority-grid-3")
        self.shift_drag_to(WIDTH + 1400, MID_Y)
        self.wait_geometry((WIDTH + 1072, 16, 512, 968))

    def test_03_keyboard_continues_onto_next_monitor(self):
        config = copy.deepcopy(self.default_config)
        config["settings"]["moveWindowAcrossMonitors"] = True
        self.session.write_config(config)
        time.sleep(0.6)
        self.shift_drag_to(1400, MID_Y)  # zone 2 (right) of the first monitor
        self.wait_geometry(ZONE[2])
        self.input.tap(KEY_LEFTMETA, KEY_LEFTCTRL, KEY_LEFTALT, KEY_RIGHT)
        self.wait_geometry((WIDTH + 16, 16, 384, 968))  # zone 0 of the second monitor

    def test_03b_monitors_are_independent(self):
        """Windows on one monitor are unaffected by zones and layout changes on the other."""
        other = "zone-test-right"
        self.session.open_window(other, 420, 300)
        second = self.second_output()["name"]

        # One window snapped on each monitor.
        self.shift_drag_to(WIDTH + 200, MID_Y, caption=other)
        self.wait_geometry((WIDTH + 16, 16, 384, 968), caption=other)
        self.shift_drag_to(1400, MID_Y)
        self.wait_geometry(ZONE[2])
        first_zone = self.window()["zone"]
        self.assertNotEqual(first_zone["output"], second)

        # Change the second monitor's layout: its window leaves the old layout's zone...
        self.assertTrue(self.session.zones().setLayout(second, "", "columns-3"))
        wait_for(lambda: "zone" not in self.window(other), message="second monitor window released")
        # ...while the first monitor's window keeps its place and zone.
        time.sleep(0.3)
        self.assertEqual(self.window()["zone"], first_zone)
        self.wait_geometry(ZONE[2])

        # Snapping on the first monitor still uses its own layout.
        self.shift_drag_to(200, MID_Y)
        self.wait_geometry(ZONE[0])
        self.shift_drag_to(WIDTH + 1400, MID_Y, caption=other)
        self.wait_geometry((WIDTH + 1072, 16, 512, 968), caption=other)

    def test_04_zones_span_all_monitors(self):
        config = copy.deepcopy(self.default_config)
        config["settings"]["spanZonesAcrossMonitors"] = True
        self.session.write_config(config)
        wait_for(lambda: self.session.outputs()[0]["key"] == "*", message="span mode")
        # One priority grid over 3200 px: usable 3200 - 64 = 3136 -> 784 / 1568 / 784.
        state = self.shift_drag_to(WIDTH, MID_Y, screenshot="04-span-monitors")
        self.assertEqual(state["highlighted"], [1])
        self.wait_geometry((816, 16, 1568, 968))


class PortraitTests(KWinTestCase):
    """A single portrait monitor (1000 x 1600) with the shipped defaults."""

    width = 1000
    height = 1600
    pin_layout = None
    artifacts = ARTIFACTS / "portrait"

    def test_00_portrait_default_is_vertical_grid(self):
        self.assertEqual(self.session.outputs()[0]["layout"], "grid-3x2")
        # 3 rows x 2 columns, even: (1000 - 3*16) / 2 = 476 wide, (1600 - 4*16) / 3 = 512 high.
        self.shift_drag_to(200, 200, screenshot="00-portrait-default")
        self.wait_geometry((16, 16, 476, 512))
        self.shift_drag_to(800, 1400)
        self.wait_geometry((508, 1072, 476, 512))


if __name__ == "__main__":
    result = unittest.main(exit=False, verbosity=2).result
    sys.exit(0 if result.wasSuccessful() else 1)
