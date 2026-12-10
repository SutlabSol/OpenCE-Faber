#!/usr/bin/env python3
"""
Clean-Room Procedural Forge Marker .ftag Builder for FaberCE.

Generates 100% original low-poly holographic geometric primitives in FTAG v1 format
(matching forge_runtime_tags.c load_hw_parts_from_ftag_file) for all 17 files in
Faber_data/cached_tags/markers/ and regenerates port/forge/src/forge_marker_ftags_embed.h.
Zero extracted Halo geometry or textures.
"""

from __future__ import annotations

import math
import struct
import zlib
from pathlib import Path

ROOT = Path(__file__).resolve().parent.parent
MARKERS_DIR = ROOT / "Faber_data" / "cached_tags" / "markers"
FORGE_ASSETS_MARKERS_DIR = ROOT / "port" / "forge" / "assets" / "cached_tags" / "markers"
EMBED_HDR = ROOT / "port" / "forge" / "src" / "forge_marker_ftags_embed.h"
SHADER_HINT = b"forge\\marker_translucent"


def _normalize(v: tuple[float, float, float]) -> tuple[float, float, float]:
    l = math.sqrt(v[0] * v[0] + v[1] * v[1] + v[2] * v[2])
    if l < 1e-6:
        return (0.0, 0.0, 1.0)
    return (v[0] / l, v[1] / l, v[2] / l)


def _pack_vertex(pos: tuple[float, float, float], norm: tuple[float, float, float], uv: tuple[float, float]) -> bytes:
    nx, ny, nz = _normalize(norm)
    # Orthogonal binormal & tangent within [-1, 1]
    bx, by, bz = _normalize((0.0, 1.0, 0.0) if abs(nx) > 0.8 else (1.0, 0.0, 0.0))
    tx, ty, tz = _normalize((ny * bz - nz * by, nz * bx - nx * bz, nx * by - ny * bx))
    return struct.pack(
        "<14f2h2f",
        pos[0], pos[1], pos[2],
        nx, ny, nz,
        bx, by, bz,
        tx, ty, tz,
        uv[0], uv[1],
        0, 0,
        1.0, 0.0,
    )


class MeshBuilder:
    """Accumulates independent triangle faces and packs them into a valid precompiled strip."""

    def __init__(self) -> None:
        self.verts: list[bytes] = []
        self.tris: list[tuple[int, int, int]] = []

    def add_quad(
        self,
        p0: tuple[float, float, float],
        p1: tuple[float, float, float],
        p2: tuple[float, float, float],
        p3: tuple[float, float, float],
    ) -> None:
        u = (p1[0] - p0[0], p1[1] - p0[1], p1[2] - p0[2])
        v = (p2[0] - p0[0], p2[1] - p0[1], p2[2] - p0[2])
        norm = (u[1] * v[2] - u[2] * v[1], u[2] * v[0] - u[0] * v[2], u[0] * v[1] - u[1] * v[0])
        base = len(self.verts)
        self.verts.append(_pack_vertex(p0, norm, (0.0, 0.0)))
        self.verts.append(_pack_vertex(p1, norm, (1.0, 0.0)))
        self.verts.append(_pack_vertex(p2, norm, (1.0, 1.0)))
        self.verts.append(_pack_vertex(p3, norm, (0.0, 1.0)))
        self.tris.append((base, base + 1, base + 2))
        self.tris.append((base, base + 2, base + 3))

    def add_tri(self, p0, p1, p2) -> None:
        u = (p1[0] - p0[0], p1[1] - p0[1], p1[2] - p0[2])
        v = (p2[0] - p0[0], p2[1] - p0[1], p2[2] - p0[2])
        norm = (u[1] * v[2] - u[2] * v[1], u[2] * v[0] - u[0] * v[2], u[0] * v[1] - u[1] * v[0])
        base = len(self.verts)
        self.verts.append(_pack_vertex(p0, norm, (0.0, 0.0)))
        self.verts.append(_pack_vertex(p1, norm, (1.0, 0.0)))
        self.verts.append(_pack_vertex(p2, norm, (0.5, 1.0)))
        self.tris.append((base, base + 1, base + 2))

    def add_box(self, cx: float, cy: float, cz: float, sx: float, sy: float, sz: float) -> None:
        hx, hy, hz = sx * 0.5, sy * 0.5, sz * 0.5
        x0, x1 = cx - hx, cx + hx
        y0, y1 = cy - hy, cy + hy
        z0, z1 = cz - hz, cz + hz
        self.add_quad((x0, y0, z1), (x1, y0, z1), (x1, y1, z1), (x0, y1, z1))  # top
        self.add_quad((x0, y1, z0), (x1, y1, z0), (x1, y0, z0), (x0, y0, z0))  # bot
        self.add_quad((x0, y0, z0), (x1, y0, z0), (x1, y0, z1), (x0, y0, z1))  # front
        self.add_quad((x1, y1, z0), (x0, y1, z0), (x0, y1, z1), (x1, y1, z1))  # back
        self.add_quad((x1, y0, z0), (x1, y1, z0), (x1, y1, z1), (x1, y0, z1))  # +x
        self.add_quad((x0, y1, z0), (x0, y0, z0), (x0, y0, z1), (x0, y1, z1))  # -x

    def add_prism(self, cx: float, cy: float, z0: float, z1: float, r: float, sides: int = 8) -> None:
        pts_b = [(cx + r * math.cos(2 * math.pi * i / sides), cy + r * math.sin(2 * math.pi * i / sides), z0) for i in range(sides)]
        pts_t = [(cx + r * math.cos(2 * math.pi * i / sides), cy + r * math.sin(2 * math.pi * i / sides), z1) for i in range(sides)]
        for i in range(sides):
            j = (i + 1) % sides
            self.add_quad(pts_b[i], pts_b[j], pts_t[j], pts_t[i])
            self.add_tri((cx, cy, z1), pts_t[i], pts_t[j])
            self.add_tri((cx, cy, z0), pts_b[j], pts_b[i])

    def add_ring(self, cx: float, cy: float, z0: float, z1: float, r_in: float, r_out: float, sides: int = 12) -> None:
        for i in range(sides):
            a0 = 2 * math.pi * i / sides
            a1 = 2 * math.pi * ((i + 1) % sides) / sides
            c0, s0, c1, s1 = math.cos(a0), math.sin(a0), math.cos(a1), math.sin(a1)
            b_o0 = (cx + r_out * c0, cy + r_out * s0, z0)
            b_o1 = (cx + r_out * c1, cy + r_out * s1, z0)
            t_o0 = (cx + r_out * c0, cy + r_out * s0, z1)
            t_o1 = (cx + r_out * c1, cy + r_out * s1, z1)
            b_i0 = (cx + r_in * c0, cy + r_in * s0, z0)
            b_i1 = (cx + r_in * c1, cy + r_in * s1, z0)
            t_i0 = (cx + r_in * c0, cy + r_in * s0, z1)
            t_i1 = (cx + r_in * c1, cy + r_in * s1, z1)
            self.add_quad(b_o0, b_o1, t_o1, t_o0)
            self.add_quad(b_i1, b_i0, t_i0, t_i1)
            self.add_quad(t_i0, t_o0, t_o1, t_i1)

    def add_octahedron(self, cx: float, cy: float, cz: float, rx: float, ry: float, rz: float) -> None:
        top = (cx, cy, cz + rz)
        bot = (cx, cy, cz - rz)
        eq = [(cx + rx, cy, cz), (cx, cy + ry, cz), (cx - rx, cy, cz), (cx, cy - ry, cz)]
        for i in range(4):
            j = (i + 1) % 4
            self.add_tri(top, eq[i], eq[j])
            self.add_tri(bot, eq[j], eq[i])

    def build_ftag_bytes(self, tag_name: str, radius: float) -> bytes:
        # Stitch triangles into a single precompiled triangle strip using degenerate connectors
        strip: list[int] = []
        for idx, (a, b, c) in enumerate(self.tris):
            if idx == 0:
                strip.extend([a, b, c])
            else:
                # Preserve winding parity across degenerate jump
                last = strip[-1]
                strip.append(last)
                strip.append(a)
                if len(strip) % 2 == 1:
                    strip.append(a)
                strip.extend([a, b, c])
        tri_count = len(strip) - 2
        vtx_count = len(self.verts)
        assert vtx_count >= 3 and tri_count >= 1
        assert all(0 <= idx < vtx_count for idx in strip)

        tn_bytes = tag_name.encode("ascii")[:255]
        tn_padded = tn_bytes + b"\x00" * (256 - len(tn_bytes))
        sh_bytes = SHADER_HINT[:127]
        sh_padded = sh_bytes + b"\x00" * (128 - len(sh_bytes))

        header = struct.pack("<4sIIf256sI", b"FTAG", 1, 0x7363656E, float(radius), tn_padded, 1)
        part_hdr = struct.pack("<ii128s", vtx_count, tri_count, sh_padded)
        vtx_blob = b"".join(self.verts)
        idx_blob = struct.pack(f"<{len(strip)}H", *strip)
        return header + part_hdr + vtx_blob + idx_blob


def build_marker_meshes() -> list[tuple[str, str, bytes]]:
    specs = []

    # 0. player_spawn / spawn_marker / firefight_spawn: octagonal pad + +X forward chevron arrow
    m = MeshBuilder()
    m.add_prism(0, 0, 0.0, 0.06, 0.34, 8)
    m.add_box(0.02, 0.0, 0.28, 0.36, 0.08, 0.08)
    m.add_tri((0.30, 0.0, 0.28), (0.06, 0.22, 0.28), (0.06, -0.22, 0.28))
    specs.append(("player_spawn.ftag", "spawn_marker.ftag", m.build_ftag_bytes("forge\\marker_spawn", 0.65)))

    # 1. teleporter_origin / teleporter_marker: dual concentric hex ring + plinth
    m = MeshBuilder()
    m.add_ring(0, 0, 0.0, 0.08, 0.28, 0.40, 12)
    m.add_ring(0, 0, 0.20, 0.62, 0.22, 0.28, 12)
    specs.append(("teleporter_origin.ftag", "teleporter_marker.ftag", m.build_ftag_bytes("forge\\marker_teleporter_in", 0.85)))

    # 2. teleporter_destination / teleporter_shield: portal gate arch + exit beacon
    m = MeshBuilder()
    m.add_prism(0, 0, 0.0, 0.06, 0.38, 8)
    m.add_box(0.0, -0.26, 0.38, 0.08, 0.08, 0.64)
    m.add_box(0.0, 0.26, 0.38, 0.08, 0.08, 0.64)
    m.add_box(0.0, 0.0, 0.72, 0.10, 0.60, 0.08)
    specs.append(("teleporter_destination.ftag", "teleporter_shield.ftag", m.build_ftag_bytes("forge\\marker_teleporter_out", 0.85)))

    # 3. race_marker / race_flag: twin checkpoint pylons + top bar + diamond
    m = MeshBuilder()
    m.add_box(0.0, -0.34, 0.36, 0.10, 0.10, 0.72)
    m.add_box(0.0, 0.34, 0.36, 0.10, 0.10, 0.72)
    m.add_box(0.0, 0.0, 0.74, 0.10, 0.78, 0.08)
    m.add_octahedron(0.0, 0.0, 0.42, 0.14, 0.14, 0.18)
    specs.append(("race_marker.ftag", "race_flag.ftag", m.build_ftag_bytes("forge\\marker_race", 0.90)))

    # 4. oddball_marker / oddball_skull: stepped pedestal + floating octahedron prism
    m = MeshBuilder()
    m.add_prism(0, 0, 0.0, 0.08, 0.30, 8)
    m.add_prism(0, 0, 0.08, 0.15, 0.20, 8)
    m.add_octahedron(0.0, 0.0, 0.48, 0.18, 0.18, 0.22)
    specs.append(("oddball_marker.ftag", "oddball_skull.ftag", m.build_ftag_bytes("forge\\marker_oddball", 0.70)))

    # 5. ctf_flag_marker / ctf_flag_pole: circular base + slender pole + crisp pennant
    m = MeshBuilder()
    m.add_prism(0, 0, 0.0, 0.06, 0.28, 10)
    m.add_prism(0, 0, 0.06, 1.05, 0.035, 6)
    m.add_tri((0.0, 0.0, 1.02), (0.46, 0.0, 0.86), (0.0, 0.0, 0.70))
    specs.append(("ctf_flag_marker.ftag", "ctf_flag_pole.ftag", m.build_ftag_bytes("forge\\marker_ctf", 1.15)))

    # 6. koth_marker / hill_marker: wide perimeter octagon boundary ring + central beacon pillar
    m = MeshBuilder()
    m.add_ring(0, 0, 0.0, 0.14, 0.72, 0.82, 8)
    m.add_prism(0, 0, 0.0, 0.90, 0.07, 6)
    specs.append(("koth_marker.ftag", "hill_marker.ftag", m.build_ftag_bytes("forge\\marker_koth", 1.15)))

    # 7. koth_beam / spawn_arrow: slender vertical beacon prism
    m = MeshBuilder()
    m.add_prism(0, 0, 0.0, 1.15, 0.07, 6)
    m.add_octahedron(0.0, 0.0, 1.25, 0.10, 0.10, 0.14)
    specs.append(("koth_beam.ftag", "spawn_arrow.ftag", m.build_ftag_bytes("forge\\marker_beam", 1.35)))

    return specs


def main() -> None:
    specs = build_marker_meshes()
    for d in (MARKERS_DIR, FORGE_ASSETS_MARKERS_DIR):
        d.mkdir(parents=True, exist_ok=True)
        for old in d.glob("*.ftag"):
            old.unlink()
        for primary, alias, blob in specs:
            (d / primary).write_bytes(blob)
            (d / alias).write_bytes(blob)
        (d / "firefight_spawn.ftag").write_bytes(specs[0][2])

    # Regenerate embedded header
    lines = [
        "/* Auto-generated clean-room procedural 3D marker .ftag bundles (zlib-compressed) */",
        "/* Generated by tools/generate_procedural_markers.py - zero extracted Halo geometry */",
        "#ifndef FORGE_MARKER_FTAGS_EMBED_H",
        "#define FORGE_MARKER_FTAGS_EMBED_H",
        "#include <stdint.h>",
        "",
        "struct forge_embedded_marker_ftag {",
        "\tchar const *primary_name;",
        "\tchar const *alias_name;",
        "\tuint32_t uncompressed_size;",
        "\tuint32_t compressed_size;",
        "\tuint8_t const *compressed_data;",
        "};",
        "",
    ]
    table = []
    total_raw = 0
    total_comp = 0
    for idx, (primary, alias, raw) in enumerate(specs):
        comp = zlib.compress(raw, 9)
        total_raw += len(raw)
        total_comp += len(comp)
        lines.append(f"static uint8_t const s_embedded_marker_ftag_{idx}[{len(comp)}] = {{")
        for off in range(0, len(comp), 16):
            row = ", ".join(f"0x{b:02X}u" for b in comp[off : off + 16])
            lines.append(f"\t{row},")
        lines.append("};")
        lines.append("")
        table.append(f'\t{{ "{primary}", "{alias}", {len(raw)}u, {len(comp)}u, s_embedded_marker_ftag_{idx} }},')

    lines.append(f"static struct forge_embedded_marker_ftag const g_embedded_marker_ftags[{len(specs)}] = {{")
    lines.extend(table)
    lines.append("};")
    lines.append("")
    lines.append("#endif /* FORGE_MARKER_FTAGS_EMBED_H */")
    lines.append("")
    EMBED_HDR.write_text("\n".join(lines), encoding="utf-8", newline="\n")
    print(f"Generated 17 clean-room procedural .ftag markers ({total_raw/1024:.1f} KB raw, {total_comp/1024:.1f} KB compressed) -> {EMBED_HDR}")


if __name__ == "__main__":
    main()
