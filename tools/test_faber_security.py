"""Security regression tests for FaberCE v3.16.2 (Alert 4 hardening backport).

Extracts real functions from FaberCE C sources, compiles them with clang
into standalone executables, and runs both positive tests and negative controls.
"""
from __future__ import annotations

import os
import re
import shutil
import subprocess
from pathlib import Path

import pytest

ROOT = Path(__file__).resolve().parent.parent


def _read(rel: str) -> str:
    return (ROOT / rel).read_text(encoding="utf-8", errors="replace")


def _find_clang() -> str | None:
    return shutil.which("clang") or (
        r"C:\Program Files\LLVM\bin\clang.exe"
        if Path(r"C:\Program Files\LLVM\bin\clang.exe").is_file()
        else None
    )


def _extract_c_func(src: str, name: str) -> str:
    m = re.search(rf"^(?:static\s+)?[a-zA-Z0-9_ \t\*]+\b{re.escape(name)}\s*\([^;{{}}]*\)\s*\{{", src, re.M)
    assert m, f"Function {name} not found"
    i = m.end() - 1
    depth = 0
    in_sq = False
    in_dq = False
    while i < len(src):
        ch = src[i]
        if ch == "\\" and (in_sq or in_dq):
            i += 2
            continue
        if in_sq:
            if ch == "'":
                in_sq = False
        elif in_dq:
            if ch == '"':
                in_dq = False
        elif ch == "'":
            in_sq = True
        elif ch == '"':
            in_dq = True
        elif ch == "{":
            depth += 1
        elif ch == "}":
            depth -= 1
            if depth == 0:
                return src[m.start() : i + 1]
        i += 1
    raise AssertionError(f"Unclosed braces in {name}")


def _extract_struct_or_enum(src: str, keyword: str, name: str) -> str:
    m = re.search(rf"^{keyword}\s+{re.escape(name)}\s*\{{", src, re.M)
    assert m, f"{keyword} {name} not found"
    i = m.end() - 1
    depth = 0
    while i < len(src):
        if src[i] == "{":
            depth += 1
        elif src[i] == "}":
            depth -= 1
            if depth == 0:
                end = src.find(";", i)
                assert end != -1
                return src[m.start() : end + 1]
        i += 1
    raise AssertionError(f"Unclosed {keyword} {name}")


def _compile_and_run(tmp_path: Path, name: str, c_src: str, env: dict[str, str] | None = None) -> subprocess.CompletedProcess[str]:
    clang = _find_clang()
    if clang is None:
        pytest.skip("clang compiler not found")
    src_path = tmp_path / f"{name}.c"
    exe_path = tmp_path / f"{name}.exe"
    src_path.write_text(c_src, encoding="utf-8")
    comp = subprocess.run(
        [clang, "-std=gnu89", "-O2", "-D_CRT_SECURE_NO_WARNINGS", "-Wall", "-Wextra", "-Werror", "-Wno-unused-function", str(src_path), "-o", str(exe_path)],
        capture_output=True,
        text=True,
    )
    assert comp.returncode == 0, f"{name}.c compile failed:\n{comp.stderr}"
    run_env = os.environ.copy()
    if env:
        run_env.update(env)
    return subprocess.run([str(exe_path)], capture_output=True, text=True, env=run_env)


COMMON_OCEM_HARNESS = r"""
#include <math.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define OCEM_BVH_MAGIC             0x4856424FUL
#define OCEM_BVH_HEADER_BYTES      44U
#define OCEM_BVH_NODE_BYTES        16U
#define OCEM_BVH_TRI_BYTES         16U
#define OCEM_MAX_BVH_NODES         8388608UL
#define OCEM_MAX_BVH_VERTICES      4194304UL
#define OCEM_MAX_BVH_TRIANGLES     4194304UL
#define OCEM_CACHE_FILE_MAX_BYTES  0x40000000ULL

static uint16_t ocem_le16(uint8_t const *p)
{
    return (uint16_t)p[0] | ((uint16_t)p[1] << 8);
}

static uint32_t ocem_le32(uint8_t const *p)
{
    return (uint32_t)p[0] | ((uint32_t)p[1] << 8) |
        ((uint32_t)p[2] << 16) | ((uint32_t)p[3] << 24);
}

static float ocem_lef32(uint8_t const *p)
{
    union { uint32_t u; float f; } u;
    u.u = ocem_le32(p);
    return u.f;
}

static void ocem_w32(uint8_t *p, uint32_t v)
{
    p[0] = (uint8_t)(v & 0xFFU);
    p[1] = (uint8_t)((v >> 8) & 0xFFU);
    p[2] = (uint8_t)((v >> 16) & 0xFFU);
    p[3] = (uint8_t)((v >> 24) & 0xFFU);
}

static void ocem_wf32(uint8_t *p, float v)
{
    union { float f; uint32_t u; } u;
    u.f = v;
    ocem_w32(p, u.u);
}

static void bcdec_bc1(void const *src, void *dst, int pitch) { (void)src; (void)dst; (void)pitch; }
static void bcdec_bc2(void const *src, void *dst, int pitch) { (void)src; (void)dst; (void)pitch; }
static void bcdec_bc3(void const *src, void *dst, int pitch) { (void)src; (void)dst; (void)pitch; }
static void bcdec_bc4(void const *src, void *dst, int pitch) { (void)src; (void)dst; (void)pitch; }
static void bcdec_bc5(void const *src, void *dst, int pitch) { (void)src; (void)dst; (void)pitch; }
static void bcdec_bc7(void const *src, void *dst, int pitch) { (void)src; (void)dst; (void)pitch; }

struct chimera_stream_ctx
{
    void *fh;
    uint64_t read_off;
    uint64_t read_end;
    uint8_t *out_buf;
    uint32_t out_used;
    uint32_t out_cap;
};
"""


def _build_ocem_security_c(fault: tuple[str, str] | None = None) -> str:
    bvh_h = _read("port/linux/game/ocem_bvh.h")
    bvh_c = _read("port/linux/game/ocem_bvh.c")
    cache_c = _read("port/linux/game/ocem_cache.c")
    codecs_h = _read("port/linux/game/ocem_codecs.h")
    codecs_c = _read("port/linux/src/ocem_codecs.c")

    # Grab enum _ocem_bc_format_rgba
    m_enum = re.search(r"enum\s+\w*\s*\{[^}]*_ocem_bc_format_rgba[^}]*\}\s*;", codecs_h, re.S)
    assert m_enum, "_ocem_bc_format_rgba enum not found"

    extracted = "\n".join([
        _extract_struct_or_enum(bvh_h, "struct", "ocem_bvh_vec3"),
        _extract_struct_or_enum(bvh_h, "struct", "ocem_bvh_plane"),
        _extract_struct_or_enum(bvh_h, "struct", "ocem_bvh_node"),
        _extract_struct_or_enum(bvh_h, "struct", "ocem_bvh_tri"),
        _extract_struct_or_enum(bvh_h, "struct", "ocem_bvh"),
        m_enum.group(0),
        _extract_c_func(bvh_c, "bvh_dot3"),
        _extract_c_func(bvh_c, "bvh_compute_plane"),
        _extract_c_func(bvh_c, "ocem_bvh_unpack"),
        _extract_c_func(bvh_c, "ocem_bvh_dispose"),
        _extract_c_func(cache_c, "chimera_write_cb"),
        _extract_c_func(codecs_c, "ocem_bc_decode_surface"),
    ])
    if fault:
        before, after = fault
        assert before in extracted, f"Missing target snippet for negative control: {before}"
        extracted = extracted.replace(before, after, 1)

    driver = r"""
static void build_test_bvh_payload(uint8_t *buf, uint32_t right_node_val)
{
    uint8_t *p;
    memset(buf, 0, 44 + 3 * 12 + 3 * 16 + 2 * 16);
    ocem_w32(buf + 0, OCEM_BVH_MAGIC);
    ocem_w32(buf + 4, 1U);
    ocem_wf32(buf + 8, -10.0f); ocem_wf32(buf + 12, -10.0f); ocem_wf32(buf + 16, -10.0f);
    ocem_wf32(buf + 20, 10.0f);  ocem_wf32(buf + 24, 10.0f);  ocem_wf32(buf + 28, 10.0f);
    ocem_w32(buf + 32, 3U);
    ocem_w32(buf + 36, 3U);
    ocem_w32(buf + 40, 2U);

    p = buf + 44 + 3 * 12;
    ocem_w32(p + 12, right_node_val & 0x7FFFFFFFUL);
    p += 16;
    ocem_w32(p + 12, 0x81000000UL);
    p += 16;
    ocem_w32(p + 12, 0x81000001UL);
    p += 16;
    ocem_w32(p + 0, 0); ocem_w32(p + 4, 1); ocem_w32(p + 8, 2);
    p += 16;
    ocem_w32(p + 0, 0); ocem_w32(p + 4, 1); ocem_w32(p + 8, 2);
}

int main(void)
{
    uint8_t bvh_buf[44 + 3 * 12 + 3 * 16 + 2 * 16];
    struct ocem_bvh bvh;
    struct chimera_stream_ctx ctx;
    uint8_t out_pix[64];
    uint8_t src_pix[64];
    uint8_t payload[16];

    /* 1. BVH acyclic succeeds; self-loop (0) and back-edge (1) fail */
    build_test_bvh_payload(bvh_buf, 2U);
    if (!ocem_bvh_unpack(bvh_buf, (uint32_t)sizeof(bvh_buf), &bvh)) return 10;
    ocem_bvh_dispose(&bvh);

    build_test_bvh_payload(bvh_buf, 0U);
    if (ocem_bvh_unpack(bvh_buf, (uint32_t)sizeof(bvh_buf), &bvh)) { ocem_bvh_dispose(&bvh); return 11; }

    build_test_bvh_payload(bvh_buf, 1U);
    if (ocem_bvh_unpack(bvh_buf, (uint32_t)sizeof(bvh_buf), &bvh)) { ocem_bvh_dispose(&bvh); return 12; }

    /* 2. Chimera write cap / u32 wrap */
    memset(&ctx, 0, sizeof(ctx));
    ctx.out_used = 0xFFFFF000U;
    ctx.out_cap = 0xFFFFFFFFU;
    memset(payload, 0x41, sizeof(payload));
    if (chimera_write_cb(&ctx, payload, 0x2000UL) != 0) return 20;
    ctx.out_used = 0x3FFFF000U;
    ctx.out_cap = 0x40000000U;
    if (chimera_write_cb(&ctx, payload, (unsigned long)0x40000001UL) != 0) return 21;
    if (chimera_write_cb(&ctx, NULL, 4UL) != 0) return 22;

    memset(&ctx, 0, sizeof(ctx));
    ctx.out_cap = 64U;
    ctx.out_buf = (uint8_t *)malloc(ctx.out_cap);
    if (!ctx.out_buf) return 23;
    if (chimera_write_cb(&ctx, payload, sizeof(payload)) != 1 || ctx.out_used != sizeof(payload))
    {
        free(ctx.out_buf);
        return 24;
    }
    free(ctx.out_buf);

    /* 3. BC dimension cap / u32 wrap */
    {
        size_t big_sz = 16385U * 4U;
        uint8_t *big_src = (uint8_t *)calloc(1, big_sz);
        uint8_t *big_out = (uint8_t *)calloc(1, big_sz);
        if (!big_src || !big_out) { free(big_src); free(big_out); return 29; }
        if (ocem_bc_decode_surface(_ocem_bc_format_rgba, 16385u, 1u, big_src, (uint32_t)big_sz, big_out, 0) != 0)
        { free(big_src); free(big_out); return 30; }
        if (ocem_bc_decode_surface(_ocem_bc_format_rgba, 1u, 16385u, big_src, (uint32_t)big_sz, big_out, 0) != 0)
        { free(big_src); free(big_out); return 31; }
        free(big_src);
        free(big_out);
    }
    memset(src_pix, 0x7F, sizeof(src_pix));
    memset(out_pix, 0, sizeof(out_pix));
    if (ocem_bc_decode_surface(_ocem_bc_format_rgba, 65537u, 65537u, src_pix, sizeof(src_pix), out_pix, 0) != 0) return 32;
    if (ocem_bc_decode_surface(_ocem_bc_format_rgba, 4u, 4u, src_pix, sizeof(src_pix), out_pix, 0) != 1) return 33;

    return 0;
}
"""
    return COMMON_OCEM_HARNESS + "\n" + extracted + "\n" + driver


def test_ocem_bvh_chimera_bc_security(tmp_path: Path) -> None:
    run = _compile_and_run(tmp_path, "ocem_sec_ok", _build_ocem_security_c())
    assert run.returncode == 0, f"ocem_sec_ok failed rc={run.returncode}: {run.stderr}"


@pytest.mark.parametrize(
    "before,after",
    [
        (
            "if (i + 1U >= node_count || right <= i + 1U || right >= node_count)",
            "if (i + 1U >= node_count || right >= node_count)",
        ),
        (
            "if (len > (unsigned long)max_bytes || ctx->out_used > max_bytes - (uint32_t)len)\n\t\treturn 0;",
            "if (ctx->out_used + len > ctx->out_cap)\n\t\treturn 0;",
        ),
        (
            "if (!width || !height || width > 16384u || height > 16384u || !src_blocks || !out_rgba)",
            "if (!width || !height || !src_blocks || !out_rgba)",
        ),
    ],
)
def test_ocem_security_negative_controls(tmp_path: Path, before: str, after: str) -> None:
    run = _compile_and_run(tmp_path, "ocem_sec_neg", _build_ocem_security_c((before, after)))
    assert run.returncode != 0, "Negative control unexpectedly passed"


def test_faber_lite_loader_hardening(tmp_path: Path) -> None:
    loader_c = _read("port/faberlite_sdk/faber_lite_loader.c")
    assert "LoadLibraryExA(runtime_dll, NULL, LOAD_WITH_ALTERED_SEARCH_PATH)" in loader_c
    assert "LoadLibraryExA(local_dll, NULL, LOAD_WITH_ALTERED_SEARCH_PATH)" in loader_c
    assert 'LoadLibraryA("FaberOnlineLite.dll")' not in loader_c
    assert "fl_pid_is_digits(pid)" in loader_c

    fn = _extract_c_func(loader_c, "fl_pid_is_digits")
    c_src = (
        "#include <stddef.h>\n"
        + fn
        + r"""
int main(void) {
    if (fl_pid_is_digits(NULL) != 0) return 1;
    if (fl_pid_is_digits("") != 0) return 2;
    if (fl_pid_is_digits("12345") != 1) return 3;
    if (fl_pid_is_digits("1234567890123456") != 1) return 4;
    if (fl_pid_is_digits("12345678901234567") != 0) return 5;
    if (fl_pid_is_digits("123\\evil") != 0) return 6;
    if (fl_pid_is_digits("../123") != 0) return 7;
    if (fl_pid_is_digits("-1") != 0) return 8;
    return 0;
}
"""
    )
    run = _compile_and_run(tmp_path, "pid_digits_test", c_src)
    assert run.returncode == 0, f"pid_digits_test failed rc={run.returncode}"


def test_https_only_stats_and_community_net(tmp_path: Path) -> None:
    stats_c = _read("port/linux/game/firefight_stats.c")
    cnet_c = _read("port/linux/src/community_net.c")

    assert 'if (!url || strncmp(url, "https://", 8) != 0 || url[8] == \'\\0\')' in cnet_c
    assert "if (answer_size <= 0 || answer_size > 262144)" in cnet_c
    assert "#if defined(HALO_ANDROID) || defined(HALO_WEB)" in cnet_c

    def build_stats_test(fault: tuple[str, str] | None = None) -> str:
        code = "\n".join([
            _extract_c_func(stats_c, "stats_url_trim_https"),
            _extract_c_func(stats_c, "get_stats_telemetry_url"),
            _extract_c_func(stats_c, "firefight_stats_get_api_base_url"),
        ])
        if fault:
            before, after = fault
            assert before in code
            code = code.replace(before, after, 1)
        return (
            r"""
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#define DEFAULT_HALO_STATS_API_URL "https://halostats.cc/api/stats"
static const char *s_cfg_url = "";
static const char *config_string(const char *k) { return (k && strcmp(k, "stats.api_url") == 0) ? s_cfg_url : ""; }
"""
            + code
            + r"""
int main(void) {
    char out[256];
    s_cfg_url = "http://attacker.example/api/stats";
    firefight_stats_get_api_base_url(out, sizeof(out));
    if (strcmp(out, "https://halostats.cc") != 0) return 1;

    s_cfg_url = "attacker.example/no-scheme";
    firefight_stats_get_api_base_url(out, sizeof(out));
    if (strcmp(out, "https://halostats.cc") != 0) return 2;

    s_cfg_url = "  https://mirror.halostats.cc/api/stats/  ";
    firefight_stats_get_api_base_url(out, sizeof(out));
    if (strcmp(out, "https://mirror.halostats.cc") != 0) return 3;

    if (strcmp(get_stats_telemetry_url(), "https://mirror.halostats.cc/api/stats/") != 0) return 4;
    s_cfg_url = "http://downgrade.example/api/stats";
    if (strcmp(get_stats_telemetry_url(), DEFAULT_HALO_STATS_API_URL) != 0) return 5;
    return 0;
}
"""
        )

    run_ok = _compile_and_run(tmp_path, "https_ok", build_stats_test(), env={"HALO_STATS_URL": "http://evil.example"})
    assert run_ok.returncode == 0, f"https_ok failed rc={run_ok.returncode}"

    run_neg = _compile_and_run(
        tmp_path,
        "https_neg",
        build_stats_test(('return (strncmp(out, "https://", 8) == 0 && out[8] != \'\\0\') ? 1 : 0;', "return out[0] ? 1 : 0;")),
    )
    assert run_neg.returncode != 0


def test_forge_network_packs_and_markers_hardening(tmp_path: Path) -> None:
    net_c = _read("port/forge/src/forge_network.c")
    packs_c = _read("port/shared_forge/shared_forge_packs.c")
    tags_c = _read("port/forge/src/forge_runtime_tags.c")
    cache_c = _read("port/linux/game/ocem_cache.c")
    codecs_c = _read("port/linux/src/ocem_codecs.c")

    # Forge network: out-of-range machine_index fails closed before edit/rate checks
    intercept_fn = _extract_c_func(net_c, "forge_network_intercept_chat_packet")
    assert "if (machine_index < 0 || machine_index >= FORGE_MAX_CLIENT_MACHINES)\n\t\t\treturn 1;" in intercept_fn

    # SharedForge packs: unsigned 256 MiB file cap & NaN-safe float clamps
    assert "(unsigned long)sz > 256UL * 1024UL * 1024UL" in packs_c
    assert "if (!(e->scale >= 0.05f && e->scale <= 10.0f)) e->scale = 1.0f;" in packs_c
    assert "if (!(e->health_mult > 0.0f && e->health_mult <= 100.0f)) e->health_mult = 1.0f;" in packs_c
    assert "if (!(e->shield_mult > 0.0f && e->shield_mult <= 100.0f)) e->shield_mult = 1.0f;" in packs_c
    assert "if (!(e->speed_mult > 0.0f && e->speed_mult <= 100.0f)) e->speed_mult = 1.0f;" in packs_c

    # Compile NaN / Inf clamp test
    nan_c = r"""
#include <math.h>
#include <stdint.h>
static float clamp_scale(float v) { if (!(v >= 0.05f && v <= 10.0f)) v = 1.0f; return v; }
static float clamp_mult(float v) { if (!(v > 0.0f && v <= 100.0f)) v = 1.0f; return v; }
int main(void) {
    float nan_v = NAN, inf_v = INFINITY, ninf_v = -INFINITY;
    if (clamp_scale(nan_v) != 1.0f) return 1;
    if (clamp_scale(inf_v) != 1.0f) return 2;
    if (clamp_scale(ninf_v) != 1.0f) return 3;
    if (clamp_scale(2.5f) != 2.5f) return 4;
    if (clamp_mult(nan_v) != 1.0f) return 5;
    if (clamp_mult(101.0f) != 1.0f) return 6;
    if (clamp_mult(0.0f) != 1.0f) return 7;
    if (clamp_mult(2.0f) != 2.0f) return 8;
    return 0;
}
"""
    run_nan = _compile_and_run(tmp_path, "nan_clamp_test", nan_c)
    assert run_nan.returncode == 0, f"nan_clamp_test failed rc={run_nan.returncode}"

    # Marker safety: 16 MiB cap, safe basename rejecting ':' and '..'
    assert "emb->uncompressed_size > 16u * 1024u * 1024u" in tags_c
    assert "strchr(name, ':') != NULL" in tags_c
    safe_fn = _extract_c_func(tags_c, "forge_marker_name_is_safe")
    run_marker = _compile_and_run(
        tmp_path,
        "marker_name_test",
        "#include <string.h>\n"
        + safe_fn
        + r"""
int main(void) {
    if (forge_marker_name_is_safe("player_spawn.ftag") != 1) return 1;
    if (forge_marker_name_is_safe("C:evil.ftag") != 0) return 2;
    if (forge_marker_name_is_safe("../evil.ftag") != 0) return 3;
    if (forge_marker_name_is_safe("sub/evil.ftag") != 0) return 4;
    if (forge_marker_name_is_safe("sub\\evil.ftag") != 0) return 5;
    if (forge_marker_name_is_safe("") != 0) return 6;
    return 0;
}
""",
    )
    assert run_marker.returncode == 0, f"marker_name_test failed rc={run_marker.returncode}"

    # OCEM cache NULL out_pixels guard & Opus 0x01000000u cap
    assert "if (!out_pixels)\n\t\treturn 0;" in _extract_c_func(cache_c, "ocem_container_decode_texture_page_ex")
    assert "const uint32_t max_frames = 0x01000000u;" in _extract_c_func(codecs_c, "ocem_opus_decode_stream")
