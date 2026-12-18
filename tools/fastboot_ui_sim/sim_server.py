#!/usr/bin/env python3
"""
Host Fastboot UI rendering simulator for PABL-FB.
Compiles the actual firmware UI C sources (DrawUI.c, FastbootMenu.c, UnlockMenu.c,
MenuKeysDetection.c, PablI18nLib.c, OemPlatformLib*.c, FrameBufferSerialPortLib.c)
into a native worker binary and serves an interactive Web UI (plus headless CLI).
"""

from __future__ import annotations

import argparse
import io
import json
import os
import shutil
import subprocess
import sys
import tempfile
import threading
import webbrowser
from http import HTTPStatus
from http.server import BaseHTTPRequestHandler, ThreadingHTTPServer
from pathlib import Path
from typing import Any, Dict, List, Optional, Tuple

from PIL import Image

SIM_DIR = Path(__file__).resolve().parent
REPO_ROOT = SIM_DIR.parent.parent
SCRIPTS_DIR = REPO_ROOT / "scripts"
SRC_OVERLAY = REPO_ROOT / "src_overlay"
SHIM_DIR = SIM_DIR / "shim"
BUILD_DIR = SIM_DIR / "build"
WEB_DIR = SIM_DIR / "web"

sys.path.insert(0, str(SCRIPTS_DIR))
import device_config  # noqa: E402

WORKER_BIN = BUILD_DIR / ("pabl_ui_sim_worker.exe" if os.name == "nt" else "pabl_ui_sim_worker")

C_SOURCES = [
    SHIM_DIR / "sim_core.c",
    SHIM_DIR / "sim_oem_lenovo.c",
    SHIM_DIR / "sim_oem_xiaomi.c",
    SHIM_DIR / "sim_oem_null.c",
    SHIM_DIR / "sim_oem_dispatch.c",
    SRC_OVERLAY / "Platforms" / "QcomModulePkg" / "Library" / "BootLib" / "DrawUI.c",
    SRC_OVERLAY / "Platforms" / "QcomModulePkg" / "Library" / "BootLib" / "FastbootMenu.c",
    SRC_OVERLAY / "Platforms" / "QcomModulePkg" / "Library" / "BootLib" / "UnlockMenu.c",
    SRC_OVERLAY / "Platforms" / "QcomModulePkg" / "Library" / "BootLib" / "MenuKeysDetection.c",
    SRC_OVERLAY / "Platforms" / "QcomModulePkg" / "Library" / "PablI18nLib" / "PablI18nLib.c",
    SRC_OVERLAY / "Platforms" / "AndromedaPkg" / "Library" / "FrameBufferSerialPortLib" / "FrameBufferSerialPortLib.c",
]

INCLUDE_DIRS = [
    SHIM_DIR / "include",
    SRC_OVERLAY / "Platforms" / "QcomModulePkg" / "Include",
    SRC_OVERLAY / "Platforms" / "QcomModulePkg" / "Library" / "BootLib",
    SRC_OVERLAY / "Platforms" / "QcomModulePkg" / "Library" / "PablI18nLib",
    SRC_OVERLAY / "Platforms" / "AndromedaPkg" / "Include",
    SRC_OVERLAY / "Platforms" / "QcomModulePkg" / "Library" / "OemPlatformLib",
]

WATCHED_HEADERS = [
    *(SHIM_DIR / "include").rglob("*.h"),
    *(SRC_OVERLAY / "Platforms" / "QcomModulePkg" / "Include").rglob("*.h"),
    SRC_OVERLAY / "Platforms" / "QcomModulePkg" / "Library" / "BootLib" / "FastbootVersionInfo.h",
    SRC_OVERLAY / "Platforms" / "QcomModulePkg" / "Library" / "PablI18nLib" / "PablI18nData.h",
    SRC_OVERLAY / "Platforms" / "QcomModulePkg" / "Library" / "OemPlatformLib" / "OemPlatformLibLenovo.c",
    SRC_OVERLAY / "Platforms" / "QcomModulePkg" / "Library" / "OemPlatformLib" / "OemPlatformLibXiaomi.c",
    SRC_OVERLAY / "Platforms" / "QcomModulePkg" / "Library" / "OemPlatformLib" / "OemPlatformLibNull.c",
]

SYNC_KEYS_BOOL = (
    "has_oemowninfo",
    "has_rpmb_region",
    "has_boardid_dxe",
    "has_bl_unlock_sn",
    "wifi_only_no_imei",
    "boot_hw_wdog_guard",
    "oemowninfo_present",
    "secure_boot",
    "is_unlocked",
    "is_unlock_critical",
    "allow_unlock",
    "screen_log_enabled",
    "update_available",
    "late_night_enabled",
)

CONFIG_KEY_ORDER = [
    "oem_library",
    "has_oemowninfo",
    "has_rpmb_region",
    "has_boardid_dxe",
    "has_bl_unlock_sn",
    "wifi_only_no_imei",
    "boot_hw_wdog_guard",
    "banner_model",
    "abl_product",
    "hw_platform",
    "root_device_type",
    "serial_no",
    "psn",
    "build_display_id",
    "oemowninfo_present",
    "secure_boot",
    "is_unlocked",
    "is_unlock_critical",
    "allow_unlock",
    "device_info_source",
    "current_slot",
    "primary_boot_target",
    "ui_language",
    "screen_log_enabled",
    "update_available",
    "update_ver_name",
    "update_ver_code",
    "rpmb_region_mode",
    "oemowninfo_country_mode",
    "trailing_boot_state",
    "trailing_boot_kb",
    "trailing_boot_hdr_ver",
    "trailing_boot_oem_key",
    "trailing_boot_oem_src",
    "super_state",
    "super_parts",
    "super_vab_status",
    "super_reason",
    "battery_mode",
    "battery_mv",
    "battery_req_mv",
    "late_night_enabled",
    "late_night_hour",
    "late_night_min",
]


def find_c_compiler() -> str:
    candidates = [
        shutil.which("gcc"),
        shutil.which("clang"),
        "D:/mingw64/bin/gcc.exe",
        "C:/mingw64/bin/gcc.exe",
        "C:/msys64/mingw64/bin/gcc.exe",
        "C:/msys64/ucrt64/bin/gcc.exe",
    ]
    for cand in candidates:
        if cand and Path(cand).is_file():
            return str(cand)
    raise FileNotFoundError(
        "No C compiler found (tried gcc/clang on PATH and common MinGW64 locations)."
    )


def ensure_worker_built(force: bool = False) -> Path:
    BUILD_DIR.mkdir(parents=True, exist_ok=True)
    need_build = force or not WORKER_BIN.is_file()
    if not need_build:
        bin_mtime = WORKER_BIN.stat().st_mtime
        for src in list(C_SOURCES) + list(WATCHED_HEADERS):
            if src.is_file() and src.stat().st_mtime > bin_mtime:
                need_build = True
                break

    if not need_build:
        return WORKER_BIN

    cc = find_c_compiler()
    cmd: List[str] = [
        cc,
        "-std=c11",
        "-O2",
        "-Wall",
        "-Wextra",
        "-Wno-unused-function",
        "-Wno-unused-variable",
        "-Wno-unused-parameter",
        "-DUSE_SCREEN_FOR_SERIAL_OUTPUT=1",
    ]
    if os.name != "nt":
        cmd.append("-fshort-wchar")
    for inc in INCLUDE_DIRS:
        cmd.extend(["-I", str(inc)])
    for src in C_SOURCES:
        cmd.append(str(src))
    cmd.extend(["-o", str(WORKER_BIN)])

    print(f"[sim] Compiling native worker with {cc} -> {WORKER_BIN}")
    proc = subprocess.run(cmd, capture_output=True, text=True)
    if proc.returncode != 0:
        raise RuntimeError(
            f"Native worker build failed (rc={proc.returncode}):\n{proc.stdout}\n{proc.stderr}"
        )
    if proc.stderr.strip():
        print(proc.stderr.strip())
    return WORKER_BIN


def load_presets() -> Dict[str, Dict[str, Any]]:
    presets: Dict[str, Dict[str, Any]] = {}
    for spec in device_config.list_device_specs():
        raw = device_config.load_device_spec(spec)
        verify = raw.get("verify") or {}
        oem = raw.get("oem_profile") or {}
        res = verify.get("expected_resolution") or [1440, 3200]
        presets[spec] = {
            "spec": spec,
            "label": f"{spec} ({raw.get('product_tag', '')} {res[0]}x{res[1]})",
            "width": int(res[0]),
            "height": int(res[1]),
            "oem_library": str(oem.get("library", "null")),
            "has_oemowninfo": bool(oem.get("has_oemowninfo", False)),
            "has_rpmb_region": bool(oem.get("has_rpmb_region", False)),
            "has_boardid_dxe": bool(oem.get("has_boardid_dxe", False)),
            "has_bl_unlock_sn": bool(oem.get("has_bl_unlock_sn", False)),
            "wifi_only_no_imei": bool(oem.get("wifi_only_no_imei", False)),
            "boot_hw_wdog_guard": bool(oem.get("boot_hw_wdog_guard", False)),
            "banner_model": str(verify.get("banner_model") or raw.get("device")),
            "abl_product": str(verify.get("abl_product") or raw.get("device")),
        }
    return presets


def default_config(presets: Dict[str, Dict[str, Any]], device_spec: Optional[str] = None) -> Dict[str, Any]:
    chosen = None
    if device_spec and device_spec in presets:
        chosen = presets[device_spec]
    elif "sm8750/lenovo-tb522" in presets:
        chosen = presets["sm8750/lenovo-tb522"]
    elif presets:
        chosen = next(iter(presets.values()))

    cfg: Dict[str, Any] = {
        "preset": chosen["spec"] if chosen else "custom",
        "width": chosen["width"] if chosen else 3840,
        "height": chosen["height"] if chosen else 2560,
        "oem_library": chosen["oem_library"] if chosen else "lenovo",
        "has_oemowninfo": chosen["has_oemowninfo"] if chosen else True,
        "has_rpmb_region": chosen["has_rpmb_region"] if chosen else True,
        "has_boardid_dxe": chosen["has_boardid_dxe"] if chosen else True,
        "has_bl_unlock_sn": chosen["has_bl_unlock_sn"] if chosen else True,
        "wifi_only_no_imei": chosen["wifi_only_no_imei"] if chosen else True,
        "boot_hw_wdog_guard": chosen["boot_hw_wdog_guard"] if chosen else False,
        "banner_model": chosen["banner_model"] if chosen else "TB522FU",
        "abl_product": chosen["abl_product"] if chosen else "mojito",
        "hw_platform": "QRD",
        "root_device_type": "UFS",
        "serial_no": "DEMO00001234",
        "psn": "DEMOPSN0001",
        "build_display_id": "DEMO_OS_2.0_USER",
        "oemowninfo_present": True,
        "secure_boot": False,
        "is_unlocked": True,
        "is_unlock_critical": False,
        "allow_unlock": True,
        "device_info_source": "rpmb",
        "current_slot": "_a",
        "primary_boot_target": 0,
        "ui_language": 0,
        "screen_log_enabled": True,
        "update_available": False,
        "update_ver_name": "v2.1.0",
        "update_ver_code": 999,
        "rpmb_region_mode": "PRC",
        "oemowninfo_country_mode": "CNXX",
        "trailing_boot_state": "present",
        "trailing_boot_kb": 34816,
        "trailing_boot_hdr_ver": 4,
        "trailing_boot_oem_key": "match",
        "trailing_boot_oem_src": "vendor_boot",
        "super_state": "healthy",
        "super_parts": 12,
        "super_vab_status": "snapshotted",
        "super_reason": "metadata corrupt",
        "battery_mode": "flash_ok",
        "battery_mv": 4180,
        "battery_req_mv": 3600,
        "late_night_enabled": False,
        "late_night_hour": 2,
        "late_night_min": 30,
    }
    return cfg


class SimulatorSession:
    def __init__(self, initial_cfg: Dict[str, Any], presets: Dict[str, Dict[str, Any]]) -> None:
        self.lock = threading.Lock()
        self.presets = presets
        self.config: Dict[str, Any] = dict(initial_cfg)
        self.runtime: Dict[str, Any] = {}
        self.png_bytes: bytes = b""
        self.worker: Optional[subprocess.Popen[str]] = None
        self.worker_width: int = 0
        self.worker_height: int = 0
        self._tmp_dir = tempfile.TemporaryDirectory(prefix="pabl_ui_sim_")
        self.fb_path = Path(self._tmp_dir.name) / "fb.bgra"

        with self.lock:
            self._restart_worker_locked()
            self._apply_config_locked()

    def close(self) -> None:
        with self.lock:
            self._stop_worker_locked()
            self._tmp_dir.cleanup()

    def _stop_worker_locked(self) -> None:
        if self.worker is not None:
            try:
                if self.worker.stdin and not self.worker.stdin.closed:
                    self.worker.stdin.write("QUIT\n")
                    self.worker.stdin.flush()
                self.worker.wait(timeout=2.0)
            except Exception:
                self.worker.kill()
            finally:
                self.worker = None

    def _read_json_line_locked(self) -> Dict[str, Any]:
        assert self.worker is not None and self.worker.stdout is not None
        line = self.worker.stdout.readline()
        if not line:
            stderr_text = self.worker.stderr.read() if self.worker.stderr else ""
            raise RuntimeError(f"Worker exited unexpectedly: {stderr_text}")
        data = json.loads(line)
        if not data.get("ok"):
            raise RuntimeError(data.get("error", "Worker command failed"))
        return data

    def _refresh_png_locked(self, w: int, h: int) -> None:
        raw = self.fb_path.read_bytes()
        expected = w * h * 4
        if len(raw) != expected:
            raise RuntimeError(f"Framebuffer size mismatch: got {len(raw)}, expected {expected}")
        img = Image.frombytes("RGB", (w, h), raw, "raw", "BGRX")
        buf = io.BytesIO()
        img.save(buf, format="PNG", compress_level=1)
        self.png_bytes = buf.getvalue()

    def _restart_worker_locked(self) -> None:
        self._stop_worker_locked()
        w = max(320, min(4096, int(self.config["width"])))
        h = max(240, min(4096, int(self.config["height"])))
        self.config["width"] = w
        self.config["height"] = h

        worker_path = ensure_worker_built()
        self.worker = subprocess.Popen(
            [str(worker_path), "--width", str(w), "--height", str(h), "--fb", str(self.fb_path)],
            stdin=subprocess.PIPE,
            stdout=subprocess.PIPE,
            stderr=subprocess.PIPE,
            text=True,
            encoding="utf-8",
            bufsize=1,
        )
        self.worker_width = w
        self.worker_height = h
        self.runtime = self._read_json_line_locked()
        self._refresh_png_locked(w, h)

    def _send_cmd_locked(self, cmd: str) -> Dict[str, Any]:
        if self.worker is None or self.worker.poll() is not None:
            self._restart_worker_locked()
        assert self.worker is not None and self.worker.stdin is not None
        self.worker.stdin.write(cmd + "\n")
        self.worker.stdin.flush()
        self.runtime = self._read_json_line_locked()
        self._sync_config_from_runtime_locked()
        self._refresh_png_locked(self.worker_width, self.worker_height)
        return self.runtime

    def _sync_config_from_runtime_locked(self) -> None:
        rt = self.runtime
        if not rt:
            return
        self.config["ui_language"] = int(rt.get("ui_language", self.config["ui_language"]))
        self.config["primary_boot_target"] = int(rt.get("primary_boot_target", self.config["primary_boot_target"]))
        self.config["is_unlocked"] = bool(rt.get("is_unlocked", self.config["is_unlocked"]))
        self.config["is_unlock_critical"] = bool(rt.get("is_unlock_critical", self.config["is_unlock_critical"]))
        self.config["allow_unlock"] = bool(rt.get("allow_unlock", self.config["allow_unlock"]))
        self.config["screen_log_enabled"] = bool(rt.get("screen_log_enabled", self.config["screen_log_enabled"]))
        if rt.get("rpmb_region"):
            self.config["rpmb_region_mode"] = str(rt["rpmb_region"])

    def _apply_config_locked(self) -> None:
        assert self.worker is not None and self.worker.stdin is not None
        for key in CONFIG_KEY_ORDER:
            val = self.config[key]
            if key in SYNC_KEYS_BOOL:
                sval = "1" if bool(val) else "0"
            else:
                sval = str(val).replace("\r", " ").replace("\n", " ")
            self.worker.stdin.write(f"SET {key} {sval}\n")
        self.worker.stdin.flush()
        self._send_cmd_locked("APPLY")

    def get_snapshot(self) -> Dict[str, Any]:
        with self.lock:
            return {"config": dict(self.config), "runtime": dict(self.runtime)}

    def apply_config(self, patch: Dict[str, Any]) -> Dict[str, Any]:
        with self.lock:
            preset_spec = patch.get("preset")
            if preset_spec and preset_spec != self.config.get("preset") and preset_spec in self.presets:
                p = self.presets[preset_spec]
                for k in (
                    "width",
                    "height",
                    "oem_library",
                    "has_oemowninfo",
                    "has_rpmb_region",
                    "has_boardid_dxe",
                    "has_bl_unlock_sn",
                    "wifi_only_no_imei",
                    "boot_hw_wdog_guard",
                    "banner_model",
                    "abl_product",
                ):
                    if k not in patch:
                        self.config[k] = p[k]
                self.config["preset"] = preset_spec

            for key, val in patch.items():
                if key in self.config or key == "preset":
                    if key in SYNC_KEYS_BOOL:
                        self.config[key] = bool(val)
                    elif key in (
                        "width",
                        "height",
                        "primary_boot_target",
                        "ui_language",
                        "update_ver_code",
                        "trailing_boot_kb",
                        "trailing_boot_hdr_ver",
                        "super_parts",
                        "battery_mv",
                        "battery_req_mv",
                        "late_night_hour",
                        "late_night_min",
                    ):
                        self.config[key] = int(val)
                    else:
                        self.config[key] = str(val)

            need_restart = (
                int(self.config["width"]) != self.worker_width
                or int(self.config["height"]) != self.worker_height
            )
            if need_restart:
                self._restart_worker_locked()
            self._apply_config_locked()
            return {"config": dict(self.config), "runtime": dict(self.runtime)}

    def send_key(self, key: str) -> Dict[str, Any]:
        norm = key.strip().upper()
        with self.lock:
            if norm == "RESET":
                self._send_cmd_locked("RESET")
            elif norm in ("UP", "DOWN", "ENTER"):
                self._send_cmd_locked(f"KEY {norm}")
            else:
                raise ValueError(f"Unsupported key: {key!r}")
            return {"config": dict(self.config), "runtime": dict(self.runtime)}

    def inject_log(self, text: str) -> Dict[str, Any]:
        clean = text.replace("\r", " ").replace("\n", " ").strip()
        if not clean:
            raise ValueError("Log text must not be empty")
        with self.lock:
            self._send_cmd_locked(f"LOG {clean}")
            return {"config": dict(self.config), "runtime": dict(self.runtime)}

    def get_png(self) -> bytes:
        with self.lock:
            return self.png_bytes


def make_handler(session: SimulatorSession):
    class SimHandler(BaseHTTPRequestHandler):
        def log_message(self, format: str, *args: Any) -> None:
            pass

        def _send_json(self, code: int, payload: Any) -> None:
            body = json.dumps(payload, ensure_ascii=False).encode("utf-8")
            self.send_response(code)
            self.send_header("Content-Type", "application/json; charset=utf-8")
            self.send_header("Cache-Control", "no-store")
            self.send_header("Content-Length", str(len(body)))
            self.end_headers()
            self.wfile.write(body)

        def _read_json_body(self) -> Dict[str, Any]:
            length = int(self.headers.get("Content-Length", "0"))
            raw = self.rfile.read(length) if length > 0 else b"{}"
            return json.loads(raw.decode("utf-8"))

        def do_GET(self) -> None:
            path = self.path.split("?", 1)[0]
            if path == "/" or path == "/index.html":
                html = (WEB_DIR / "index.html").read_bytes()
                self.send_response(HTTPStatus.OK)
                self.send_header("Content-Type", "text/html; charset=utf-8")
                self.send_header("Cache-Control", "no-store")
                self.send_header("Content-Length", str(len(html)))
                self.end_headers()
                self.wfile.write(html)
            elif path == "/api/presets":
                self._send_json(HTTPStatus.OK, {"presets": list(session.presets.values())})
            elif path == "/api/state":
                self._send_json(HTTPStatus.OK, session.get_snapshot())
            elif path == "/api/frame.png":
                png = session.get_png()
                self.send_response(HTTPStatus.OK)
                self.send_header("Content-Type", "image/png")
                self.send_header("Cache-Control", "no-store")
                self.send_header("Content-Length", str(len(png)))
                self.end_headers()
                self.wfile.write(png)
            else:
                self.send_error(HTTPStatus.NOT_FOUND)

        def do_POST(self) -> None:
            path = self.path.split("?", 1)[0]
            try:
                body = self._read_json_body()
                if path == "/api/config":
                    self._send_json(HTTPStatus.OK, session.apply_config(body))
                elif path == "/api/key":
                    self._send_json(HTTPStatus.OK, session.send_key(str(body.get("key", ""))))
                elif path == "/api/log":
                    self._send_json(HTTPStatus.OK, session.inject_log(str(body.get("text", ""))))
                else:
                    self.send_error(HTTPStatus.NOT_FOUND)
            except Exception as exc:
                self._send_json(HTTPStatus.BAD_REQUEST, {"error": str(exc)})

    return SimHandler


def parse_set_override(expr: str) -> Tuple[str, Any]:
    if "=" not in expr:
        raise ValueError(f"Expected key=value, got {expr!r}")
    k, v = expr.split("=", 1)
    k = k.strip()
    if k in SYNC_KEYS_BOOL:
        return k, v.strip().lower() in ("1", "true", "yes", "on")
    if k in (
        "width",
        "height",
        "primary_boot_target",
        "ui_language",
        "update_ver_code",
        "trailing_boot_kb",
        "trailing_boot_hdr_ver",
        "super_parts",
        "battery_mv",
        "battery_req_mv",
        "late_night_hour",
        "late_night_min",
    ):
        return k, int(v.strip(), 0)
    return k, v


def main(argv: Optional[List[str]] = None) -> int:
    parser = argparse.ArgumentParser(description="PABL-FB Native-C Fastboot UI Simulator")
    parser.add_argument("--build-only", action="store_true", help="Compile native worker and exit")
    parser.add_argument("--rebuild", action="store_true", help="Force recompile native worker")
    parser.add_argument("--host", default="127.0.0.1", help="HTTP bind host (default: 127.0.0.1)")
    parser.add_argument("--port", type=int, default=8765, help="HTTP port (default: 8765)")
    parser.add_argument("--device", default="sm8750/lenovo-tb522", help="Initial device preset")
    parser.add_argument("--no-browser", action="store_true", help="Do not auto-open browser")
    parser.add_argument("--headless", action="store_true", help="Run headless render and exit")
    parser.add_argument("--width", type=int, default=0, help="Override width")
    parser.add_argument("--height", type=int, default=0, help="Override height")
    parser.add_argument("--set", action="append", default=[], help="Override config key=value")
    parser.add_argument("--keys", default="", help="Comma-separated key sequence (UP,DOWN,ENTER,RESET)")
    parser.add_argument("--log", default="", help="Inject a log line into the bottom 1/3 console")
    parser.add_argument("--dump-png", type=Path, default=None, help="Output PNG path in headless mode")
    args = parser.parse_args(argv)

    ensure_worker_built(force=args.rebuild)
    if args.build_only:
        return 0

    presets = load_presets()
    cfg = default_config(presets, args.device)
    patch: Dict[str, Any] = {}
    if args.width > 0:
        patch["width"] = args.width
    if args.height > 0:
        patch["height"] = args.height
    for expr in args.set:
        k, v = parse_set_override(expr)
        patch[k] = v

    session = SimulatorSession(cfg, presets)
    try:
        if patch:
            session.apply_config(patch)
        if args.keys:
            for k in [x.strip() for x in args.keys.split(",") if x.strip()]:
                session.send_key(k)
        if args.log:
            session.inject_log(args.log)

        if args.headless:
            snap = session.get_snapshot()
            if args.dump_png:
                args.dump_png.parent.mkdir(parents=True, exist_ok=True)
                args.dump_png.write_bytes(session.get_png())
            print(json.dumps(snap, ensure_ascii=False, indent=2))
            return 0

        server = ThreadingHTTPServer((args.host, args.port), make_handler(session))
        actual_port = server.server_address[1]
        url = f"http://{args.host}:{actual_port}/"
        print(f"[sim] Fastboot UI Simulator running at {url}")
        print("[sim] Controls: ArrowUp = Vol+, ArrowDown = Vol-, Enter = Power")
        if not args.no_browser:
            webbrowser.open(url)
        try:
            server.serve_forever()
        except KeyboardInterrupt:
            print("\n[sim] Shutting down...")
        finally:
            server.server_close()
        return 0
    finally:
        session.close()


if __name__ == "__main__":
    raise SystemExit(main())
