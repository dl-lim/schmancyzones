"""Headless KWin session, fake input and D-Bus helpers for the integration tests."""

from __future__ import annotations

import json
import os
import struct
import subprocess
import sys
import tempfile
import threading
import time
import zlib
from pathlib import Path

import dbus

HERE = Path(__file__).resolve().parent
sys.path.insert(0, str(HERE / "generated"))

from pywayland.client import Display  # noqa: E402
from fake_input import OrgKdeKwinFakeInput  # noqa: E402

# linux/input-event-codes.h
KEY_ESC = 1
KEY_E = 18
KEY_LEFTCTRL = 29
KEY_LEFTSHIFT = 42
KEY_LEFTALT = 56
KEY_LEFTMETA = 125
KEY_UP = 103
KEY_LEFT = 105
KEY_RIGHT = 106
KEY_DOWN = 108
KEY_PAGEUP = 104
KEY_PAGEDOWN = 109
KEY_DIGITS = {0: 11, 1: 2, 2: 3, 3: 4, 4: 5, 5: 6, 6: 7, 7: 8, 8: 9, 9: 10}
BTN_LEFT = 0x110
BTN_RIGHT = 0x111
BTN_MIDDLE = 0x112

SOCKET = "wayland-schmancyzones-test"
WIDTH = 1600
HEIGHT = 1000
STEP_DELAY = 0.03


def wait_for(predicate, timeout=5.0, interval=0.05, message="condition"):
    deadline = time.monotonic() + timeout
    last = None
    while time.monotonic() < deadline:
        last = predicate()
        if last:
            return last
        time.sleep(interval)
    raise TimeoutError(f"timed out waiting for {message} (last value: {last!r})")


class KWinSession:
    """kwin_wayland --virtual with the plugin from $SZ_PREFIX loaded."""

    def __init__(self, artifacts: Path, outputs: int = 1, width: int = WIDTH, height: int = HEIGHT):
        self.width = width
        self.height = height
        self.output_count = outputs
        self.artifacts = artifacts
        self.artifacts.mkdir(parents=True, exist_ok=True)
        self.config_home = Path(tempfile.mkdtemp(prefix="sz-config-"))
        self.state_home = Path(tempfile.mkdtemp(prefix="sz-state-"))
        self.process: subprocess.Popen | None = None
        self.clients: list[subprocess.Popen] = []
        self.bus = dbus.SessionBus()
        self._log = None

    @property
    def config_path(self) -> Path:
        return self.config_home / "schmancyzones" / "config.json"

    def environment(self) -> dict:
        prefix = os.environ["SZ_PREFIX"]
        env = dict(os.environ)
        env.pop("WAYLAND_DISPLAY", None)
        env.update(
            {
                "QT_PLUGIN_PATH": f"{prefix}/lib/qt6/plugins:/usr/lib/qt6/plugins",
                "XDG_CONFIG_HOME": str(self.config_home),
                "XDG_STATE_HOME": str(self.state_home),
                "QT_LOGGING_RULES": "schmancyzones*.debug=true",
                "QT_FORCE_STDERR_LOGGING": "1",
                "PATH": f"{prefix}/bin:{env.get('PATH', '')}",
            }
        )
        return env

    def start(self):
        self._log = open(self.artifacts / "kwin.log", "w")
        # SZ_KWIN_GDB=1 runs KWin under gdb and prints a backtrace into kwin.log if it crashes.
        debugger = ["gdb", "-q", "-batch", "-ex", "run", "-ex", "thread apply all bt 25", "--args"] if os.environ.get("SZ_KWIN_GDB") else []
        self.process = subprocess.Popen(
            debugger
            + [
                "kwin_wayland",
                "--virtual",
                "--width",
                str(self.width),
                "--height",
                str(self.height),
                "--output-count",
                str(self.output_count),
                "--socket",
                SOCKET,
                "--no-lockscreen",
            ],
            env=self.environment(),
            stdout=self._log,
            stderr=subprocess.STDOUT,
        )
        wait_for(self._plugin_ready, timeout=30, message="schmancyzones D-Bus service")

    def _plugin_ready(self):
        if self.process.poll() is not None:
            raise RuntimeError(f"kwin exited with {self.process.returncode}; see {self.artifacts / 'kwin.log'}")
        return self.bus.name_has_owner("org.kde.schmancyzones")

    def stop(self):
        for client in self.clients:
            client.terminate()
        for client in self.clients:
            try:
                client.wait(timeout=5)
            except subprocess.TimeoutExpired:
                client.kill()
        if self.process and self.process.poll() is None:
            self.process.terminate()
            try:
                self.process.wait(timeout=10)
            except subprocess.TimeoutExpired:
                self.process.kill()
        if self._log:
            self._log.close()

    # -- D-Bus -------------------------------------------------------------

    def zones(self):
        obj = self.bus.get_object("org.kde.schmancyzones", "/SchmancyZones")
        return dbus.Interface(obj, "org.kde.schmancyzones")

    def kwin_plugins(self):
        return dbus.Interface(self.session_object("org.kde.KWin", "/Plugins"), "org.kde.KWin.Plugins")

    def session_object(self, service: str, path: str):
        return self.bus.get_object(service, path)

    def kwin(self):
        return dbus.Interface(self.bus.get_object("org.kde.KWin", "/KWin"), "org.kde.KWin")

    def windows(self) -> list[dict]:
        return json.loads(str(self.zones().windows()))

    def outputs(self) -> list[dict]:
        return json.loads(str(self.zones().outputs()))

    def drag_state(self) -> dict:
        return json.loads(str(self.zones().dragState()))

    def window(self, caption: str) -> dict:
        for window in self.windows():
            if window["caption"] == caption:
                return window
        raise KeyError(caption)

    def write_config(self, config: dict):
        self.config_path.parent.mkdir(parents=True, exist_ok=True)
        tmp = self.config_path.with_suffix(".tmp")
        tmp.write_text(json.dumps(config, indent=2))
        tmp.replace(self.config_path)

    def read_config(self) -> dict:
        return json.loads(self.config_path.read_text())

    # -- Clients -----------------------------------------------------------

    def open_window(self, caption: str, width=500, height=400) -> dict:
        qml = self.artifacts / f"{caption}.qml"
        qml.write_text(
            "import QtQuick\n"
            "Window {\n"
            f"    width: {width}; height: {height}; visible: true\n"
            f"    title: \"{caption}\"\n"
            "    color: \"#3a6ea5\"\n"
            "    Text { anchors.centerIn: parent; text: title; color: \"white\"; font.pixelSize: 28 }\n"
            "}\n"
        )
        env = self.environment()
        env.update(
            {
                "WAYLAND_DISPLAY": SOCKET,
                "QT_QPA_PLATFORM": "wayland",
                "QT_WAYLAND_DISABLE_WINDOWDECORATION": "1",
            }
        )
        env.pop("QT_PLUGIN_PATH")
        with open(self.artifacts / f"{caption}.log", "w") as log:
            self.clients.append(subprocess.Popen(["/usr/lib/qt6/bin/qml", str(qml)], env=env, stdout=log, stderr=subprocess.STDOUT))

        def mapped():
            try:
                window = self.window(caption)
            except KeyError:
                return None
            return window if window["geometry"]["width"] > 0 else None

        return wait_for(mapped, timeout=15, message=f"window {caption}")

    # -- Screenshots ---------------------------------------------------------

    def screenshot(self, name: str) -> Path | None:
        """Capture the whole workspace via KWin's ScreenShot2 interface and save it as PNG."""
        try:
            obj = self.bus.get_object("org.kde.KWin", "/org/kde/KWin/ScreenShot2")
            iface = dbus.Interface(obj, "org.kde.KWin.ScreenShot2")
            read_fd, write_fd = os.pipe()
            chunks: list[bytes] = []

            def reader():
                with os.fdopen(read_fd, "rb") as stream:
                    while True:
                        data = stream.read(1 << 16)
                        if not data:
                            break
                        chunks.append(data)

            thread = threading.Thread(target=reader)
            thread.start()
            result = iface.CaptureWorkspace({"include-cursor": dbus.Boolean(False)}, dbus.types.UnixFd(write_fd))
            os.close(write_fd)
            thread.join(timeout=10)
            raw = b"".join(chunks)
            width, height, stride = int(result["width"]), int(result["height"]), int(result["stride"])
            image_format = int(result.get("format", 6))
            path = self.artifacts / f"{name}.png"
            write_png(path, raw, width, height, stride, image_format)
            return path
        except Exception as error:  # screenshots are a bonus, never a test failure
            print(f"screenshot {name} failed: {error}", file=sys.stderr)
            return None


def write_png(path: Path, raw: bytes, width: int, height: int, stride: int, image_format: int):
    """Minimal PNG writer for QImage 32-bit formats (ARGB32 variants or RGBA8888 variants)."""
    bgra = image_format in (4, 5, 6)  # QImage::Format_RGB32 / ARGB32 / ARGB32_Premultiplied, little endian
    rows = bytearray()
    for y in range(height):
        row = raw[y * stride : y * stride + width * 4]
        rows.append(0)
        if bgra:
            pixels = bytearray(row)
            pixels[0::4], pixels[2::4] = row[2::4], row[0::4]
            rows += pixels
        else:
            rows += row

    def chunk(kind: bytes, data: bytes) -> bytes:
        return struct.pack(">I", len(data)) + kind + data + struct.pack(">I", zlib.crc32(kind + data) & 0xFFFFFFFF)

    header = struct.pack(">IIBBBBB", width, height, 8, 6, 0, 0, 0)
    path.write_bytes(b"\x89PNG\r\n\x1a\n" + chunk(b"IHDR", header) + chunk(b"IDAT", zlib.compress(bytes(rows), 6)) + chunk(b"IEND", b""))


class FakeInput:
    """org_kde_kwin_fake_input client: absolute pointer, buttons and keys."""

    def __init__(self):
        self.display = Display(SOCKET)
        self.display.connect()
        self.device = None
        registry = self.display.get_registry()

        def on_global(registry, name, interface, version):
            if interface == "org_kde_kwin_fake_input":
                self.device = registry.bind(name, OrgKdeKwinFakeInput, min(version, 4))

        registry.dispatcher["global"] = on_global
        self.display.roundtrip()
        if self.device is None:
            raise RuntimeError("org_kde_kwin_fake_input is not advertised")
        self.device.authenticate("schmancyzones-tests", "integration tests")
        self.display.roundtrip()
        self.pointer = (0.0, 0.0)

    def _sync(self):
        self.display.flush()
        self.display.roundtrip()
        time.sleep(STEP_DELAY)

    def move(self, x: float, y: float, steps: int = 1):
        start_x, start_y = self.pointer
        for i in range(1, steps + 1):
            px = start_x + (x - start_x) * i / steps
            py = start_y + (y - start_y) * i / steps
            self.device.pointer_motion_absolute(px, py)
            self._sync()
        self.pointer = (x, y)

    def button(self, button: int, pressed: bool):
        self.device.button(button, 1 if pressed else 0)
        self._sync()

    def key(self, key: int, pressed: bool):
        self.device.keyboard_key(key, 1 if pressed else 0)
        self._sync()

    def tap(self, *keys: int):
        for key in keys:
            self.key(key, True)
        for key in reversed(keys):
            self.key(key, False)

    def close(self):
        self.display.disconnect()
