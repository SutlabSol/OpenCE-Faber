"""Tests for Mantle Editor Bridge (Protocol v1) in FaberCE.exe.

Covers:
1. 100% dormancy when HALO_EDITOR_BRIDGE_PORT / HALO_EDITOR_BRIDGE_TOKEN are unset.
2. Authentication (401 on missing/wrong Bearer token) and CSRF protection (403 on Origin header).
3. Protocol v1 endpoints:
   - GET /mantle/capabilities
   - POST /mantle/console (>256-byte command + output capture)
   - GET /mantle/camera & POST /mantle/camera (flycam & teleport_player)
   - POST /mantle/tag/read & POST /mantle/tag/write (round-trip, 409 baseline_mismatch, 400 OOB)
   - POST /mantle/bitmap/update (RGBA8888 GL override) & DELETE /mantle/bitmap/overrides
   - POST /mantle/map/reload (in-process map switch + pose restore)
   - GET /mantle/telemetry & POST /mantle/window
"""

from __future__ import annotations

import base64
import http.client
import json
import os
import socket
import struct
import subprocess
import time
from pathlib import Path

import pytest

ROOT = Path(__file__).resolve().parent.parent
EXE = ROOT / "build" / "windows" / "FaberCE.exe"
CUSTOM_MAPS_DIR = ROOT / "build" / "windows" / "custom_maps"
MAPS_DIR = ROOT / "build" / "windows" / "maps"


def _free_port() -> int:
    with socket.socket(socket.AF_INET, socket.SOCK_STREAM) as s:
        s.bind(("127.0.0.1", 0))
        return int(s.getsockname()[1])


def _port_open(port: int) -> bool:
    try:
        with socket.create_connection(("127.0.0.1", port), timeout=0.25):
            return True
    except OSError:
        return False


def _http_req(
    port: int,
    method: str,
    path: str,
    token: str | None = None,
    body: bytes | dict | None = None,
    extra_headers: dict[str, str] | None = None,
) -> tuple[int, dict]:
    headers: dict[str, str] = {}
    raw_body = b""
    if isinstance(body, dict):
        raw_body = json.dumps(body).encode("utf-8")
        headers["Content-Type"] = "application/json"
    elif isinstance(body, bytes):
        raw_body = body
        headers["Content-Type"] = "application/octet-stream"
    if token is not None:
        headers["Authorization"] = f"Bearer {token}"
    if extra_headers:
        headers.update(extra_headers)
    conn = http.client.HTTPConnection("127.0.0.1", port, timeout=15.0)
    try:
        conn.request(method, path, body=raw_body, headers=headers)
        resp = conn.getresponse()
        data = resp.read().decode("utf-8", errors="replace")
        return resp.status, json.loads(data) if data else {}
    finally:
        conn.close()


def _wait_bridge(port: int, token: str, timeout: float = 20.0) -> dict:
    deadline = time.monotonic() + timeout
    while time.monotonic() < deadline:
        try:
            code, payload = _http_req(port, "GET", "/mantle/capabilities", token=token)
            if code == 200 and payload.get("ok"):
                return payload
        except (OSError, http.client.HTTPException, json.JSONDecodeError):
            time.sleep(0.15)
    raise AssertionError(f"Mantle bridge did not answer on 127.0.0.1:{port} within {timeout}s")


def _wait_in_game(port: int, token: str, expected_substring: str = "", timeout: float = 20.0) -> dict:
    deadline = time.monotonic() + timeout
    last = {}
    while time.monotonic() < deadline:
        code, cam = _http_req(port, "GET", "/mantle/camera", token=token)
        if code == 200 and cam.get("inGame") and not cam.get("inUiMap") and cam.get("player", {}).get("spawned"):
            if not expected_substring:
                return cam
            tc, tel = _http_req(port, "GET", "/mantle/telemetry", token=token)
            if tc == 200 and expected_substring.lower() in tel.get("mapName", "").lower():
                return cam
        last = cam
        time.sleep(0.2)
    raise AssertionError(f"Map did not enter active spawned state ({expected_substring!r}); last={last}")


def _find_bitmap_tag_in_ce_map(map_path: Path) -> tuple[int, int] | None:
    """Parse CE map header + tag index quickly to find a valid 'bitm' absolute index + tagId."""
    with map_path.open("rb") as f:
        hdr = f.read(0x800)
        if len(hdr) < 0x800 or hdr[0:4] != b"head":
            return None
        tag_offset, tag_size = struct.unpack_from("<II", hdr, 0x10)
        f.seek(tag_offset)
        idx_hdr = f.read(0x28)
        if len(idx_hdr) < 0x28 or idx_hdr[0x24:0x28] != b"tags":
            return None
        count = struct.unpack_from("<I", idx_hdr, 0x0C)[0]
        for i in range(min(count, 4096)):
            entry = f.read(0x20)
            if len(entry) < 0x20:
                break
            grp = entry[0:4]
            tag_id = struct.unpack_from("<I", entry, 0x0C)[0]
            # 'bitm' stored little-endian in Halo cache tag index
            if grp in (b"mtib", b"bitm"):
                return i, tag_id
    return None


@pytest.mark.skipif(not EXE.exists(), reason="build/windows/FaberCE.exe not built")
def test_mantle_bridge_dormant_by_default() -> None:
    port = 39423
    assert not _port_open(port), f"Unexpected process already listening on {port}"
    env = os.environ.copy()
    for key in (
        "HALO_EDITOR_BRIDGE_PORT",
        "HALO_EDITOR_BRIDGE_TOKEN",
        "HALO_BOOT_MAP",
        "HALO_BOOT_SPAWN",
    ):
        env.pop(key, None)
    env["HALO_HIDDEN_WINDOW"] = "true"
    proc = subprocess.Popen(
        [str(EXE)],
        cwd=str(EXE.parent),
        env=env,
        stdout=subprocess.DEVNULL,
        stderr=subprocess.DEVNULL,
    )
    try:
        time.sleep(2.5)
        assert not _port_open(port), "Mantle bridge bound a socket even though env vars were unset"
    finally:
        proc.terminate()
        proc.wait(timeout=5)


@pytest.mark.skipif(not EXE.exists(), reason="build/windows/FaberCE.exe not built")
def test_mantle_bridge_protocol_v1_e2e() -> None:
    ce_maps = []
    if CUSTOM_MAPS_DIR.exists():
        for p in sorted(CUSTOM_MAPS_DIR.glob("*.map")):
            stem = p.stem.lower()
            if stem in ("bitmaps", "sounds", "loc") or "ui" in stem:
                continue
            ce_maps.append(p)
    if len(ce_maps) < 1:
        pytest.skip("No custom_maps/<map>.map available for live Mantle Bridge E2E")

    boot_map = ce_maps[0]
    reload_map = ce_maps[1] if len(ce_maps) > 1 else ce_maps[0]
    boot_name = f"custom_maps\\{boot_map.stem}"
    reload_name = f"custom_maps\\{reload_map.stem}"
    bitm_info = _find_bitmap_tag_in_ce_map(boot_map)

    port = _free_port()
    token = "testtoken123"
    env = os.environ.copy()
    env["HALO_EDITOR_BRIDGE_PORT"] = str(port)
    env["HALO_EDITOR_BRIDGE_TOKEN"] = token
    env["HALO_BOOT_MAP"] = boot_name
    env["HALO_HIDDEN_WINDOW"] = "true"

    proc = subprocess.Popen(
        [str(EXE)],
        cwd=str(EXE.parent),
        env=env,
        stdout=subprocess.DEVNULL,
        stderr=subprocess.DEVNULL,
    )
    try:
        caps = _wait_bridge(port, token)
        assert caps["runtime"] == "faber_ce"
        assert caps["protocol"] == 1
        assert caps["version"] and "." in caps["version"]
        assert all(caps["capabilities"].values())

        # Auth & Origin security gates
        c401, _ = _http_req(port, "GET", "/mantle/capabilities", token=None)
        assert c401 == 401
        c401b, _ = _http_req(port, "GET", "/mantle/capabilities", token="wrong")
        assert c401b == 401
        c403, j403 = _http_req(
            port,
            "GET",
            "/mantle/capabilities",
            token=token,
            extra_headers={"Origin": "http://evil.example"},
        )
        assert c403 == 403
        assert j403.get("error") == "origin_forbidden"

        # Wait until HALO_BOOT_MAP spawns Player 0
        cam0 = _wait_in_game(port, token, boot_map.stem)
        assert cam0["inGame"] is True and cam0["inUiMap"] is False

        # Console execution > 256 bytes
        long_cmd = "(begin " + " ".join(["(cls)"] * 50) + " (cls))"
        assert len(long_cmd) > 256
        ccode, cres = _http_req(port, "POST", "/mantle/console", token=token, body={"command": long_cmd})
        assert ccode == 200 and cres["ok"] is True

        # Camera flycam + teleport_player
        tp_code, tp_res = _http_req(
            port,
            "POST",
            "/mantle/camera",
            token=token,
            body={"mode": "teleport_player", "x": 1.0, "y": -1.0, "z": 2.0, "yawDeg": 45.0},
        )
        assert tp_code == 200 and tp_res["ok"] is True
        time.sleep(0.15)
        tp_get_code, tp_get = _http_req(port, "GET", "/mantle/camera", token=token)
        assert tp_get_code == 200 and abs(tp_get["player"]["x"] - 1.0) < 0.5

        tcode, tres = _http_req(
            port,
            "POST",
            "/mantle/camera",
            token=token,
            body={"mode": "flycam", "x": 1.25, "y": -2.5, "z": 3.75, "fx": 1.0, "fy": 0.0, "fz": 0.0},
        )
        assert tcode == 200 and tres["ok"] is True
        time.sleep(0.2)
        gc_code, gc = _http_req(port, "GET", "/mantle/camera", token=token)
        assert gc_code == 200 and gc["flycam"] is True
        assert abs(gc["camera"]["x"] - 1.25) < 0.25

        # Tag read/write + 409 baseline_mismatch + 400 OOB
        rcode, rres = _http_req(
            port, "POST", "/mantle/tag/read", token=token, body={"address": "0x40440000", "length": 16}
        )
        assert rcode == 200 and rres["ok"] is True
        orig_bytes = base64.b64decode(rres["dataBase64"])
        assert len(orig_bytes) == 16

        # Safe round-trip write at unused header padding byte offset +4 (restore immediately)
        orig4 = base64.b64encode(orig_bytes[4:8]).decode("ascii")
        pat4 = base64.b64encode(b"MNTL").decode("ascii")
        w_ok, w_res = _http_req(
            port,
            "POST",
            "/mantle/tag/write",
            token=token,
            body={"address": "0x40440004", "dataBase64": pat4, "expectedBase64": orig4},
        )
        assert w_ok == 200 and w_res["ok"] is True
        r2code, r2res = _http_req(
            port, "POST", "/mantle/tag/read", token=token, body={"address": "0x40440004", "length": 4}
        )
        assert r2code == 200 and base64.b64decode(r2res["dataBase64"]) == b"MNTL"
        w_rest, _ = _http_req(
            port,
            "POST",
            "/mantle/tag/write",
            token=token,
            body={"address": "0x40440004", "dataBase64": orig4, "expectedBase64": pat4},
        )
        assert w_rest == 200

        # Mismatch check
        bad_base = base64.b64encode(b"\x00" * 4).decode("ascii")
        if orig_bytes[:4] != b"\x00\x00\x00\x00":
            mm_code, mm_res = _http_req(
                port,
                "POST",
                "/mantle/tag/write",
                token=token,
                body={
                    "address": "0x40440000",
                    "dataBase64": bad_base,
                    "expectedBase64": bad_base,
                },
            )
            assert mm_code == 409 and mm_res.get("error") == "baseline_mismatch"

        # OOB check
        oob_code, _ = _http_req(
            port, "POST", "/mantle/tag/read", token=token, body={"address": "0x7FFF0000", "length": 16}
        )
        assert oob_code == 400

        # Bitmap override + clear
        if bitm_info is not None:
            ti, tid = bitm_info
            magenta = bytes([255, 0, 255, 255]) * (64 * 64)
            bcode, bres = _http_req(
                port,
                "POST",
                f"/mantle/bitmap/update?tagIndex={ti}&bitmapIndex=0&width=64&height=64&format=rgba8888&tagId={tid}",
                token=token,
                body=magenta,
            )
            assert bcode == 200 and bres["ok"] is True
            dcode, dres = _http_req(port, "DELETE", "/mantle/bitmap/overrides", token=token)
            assert dcode == 200 and dres["ok"] is True

        # Telemetry & window control
        tel_code, tel = _http_req(port, "GET", "/mantle/telemetry", token=token)
        assert tel_code == 200 and tel["ok"] is True
        assert tel["pools"]["tagSpaceUsedBytes"] > 0
        assert tel["pools"]["objectsMax"] >= 2048

        wcode, wres = _http_req(port, "POST", "/mantle/window", token=token, body={"alwaysOnTop": False, "focus": False})
        assert wcode == 200 and wres["ok"] is True and wres["windowRect"]["width"] > 0

        # In-process map reload + pose restore
        mcode, mres = _http_req(
            port,
            "POST",
            "/mantle/map/reload",
            token=token,
            body={
                "mapName": reload_name,
                "restorePose": True,
                "spawnOverride": {"x": 2.0, "y": 1.0, "z": 2.5, "yawDeg": 90.0},
            },
        )
        assert mcode == 200 and mres["queued"] is True
        cam_after = _wait_in_game(port, token, reload_map.stem, timeout=25.0)
        assert abs(cam_after["player"]["x"] - 2.0) < 1.5
    finally:
        proc.terminate()
        try:
            proc.wait(timeout=5)
        except subprocess.TimeoutExpired:
            proc.kill()
