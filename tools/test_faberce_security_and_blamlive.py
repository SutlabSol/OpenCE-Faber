"""Unit tests for FaberCE v3.27.0 IO guards, Ed25519 global bans, and BlamLive ticket parsing."""
from __future__ import annotations

import os
import subprocess
import sys
import tempfile
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]


def _find_clang() -> str:
    for cand in (r"C:\Program Files\LLVM\bin\clang.exe", "clang"):
        if cand == "clang" or Path(cand).is_file():
            return cand
    return "clang"


def test_faberce_security_and_blamlive_c89() -> None:
    clang = _find_clang()
    with tempfile.TemporaryDirectory() as tmp:
        tmp_path = Path(tmp)
        harness = tmp_path / "harness.c"
        exe = tmp_path / ("harness.exe" if os.name == "nt" else "harness")
        safe_root = tmp_path / "root"
        safe_root.mkdir()
        inside = safe_root / "maps" / "test.map"
        inside.parent.mkdir()
        inside.write_bytes(b"ok")
        outside = tmp_path / "evil.map"
        outside.write_bytes(b"nope")

        # Build test harness compiling sf_io_guard.c (with plain/prefixed zlib stubbed or real),
        # server_global_bans.c (with real Monocypher p2p_ed25519_verify!), and faber_blam_live_ce.c
        root_esc = str(safe_root).replace("\\", "\\\\")
        inside_esc = str(inside).replace("\\", "\\\\")
        outside_esc = str(outside).replace("\\", "\\\\")

        harness.write_text(
            f"""
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <assert.h>

#include "port/shared_forge/sf_io_guard.h"
#include "port/linux/game/server_global_bans.h"
#include "port/linux/game/faber_blam_live_ce.h"
#include "monocypher.h"
#include "monocypher-ed25519.h"
#include "port/third_party/zlib/zlib_prefixed.h"

int p2p_ed25519_verify(const unsigned char *public_key, const void *message, int size, const unsigned char *signature)
{{
    if (!public_key || !signature || size < 0 || (!message && size > 0)) return 0;
    return crypto_ed25519_check(signature, public_key, (const unsigned char *)message, (size_t)size) == 0;
}}

static const char *s_cfg_global_bans = "auto";
static const char *s_cfg_url = "https://halostats.cc/api/blam-live/bans";
static const char *s_cfg_pubkey = "";

const char *config_string(const char *name)
{{
    if (!strcmp(name, "server.global_bans")) return s_cfg_global_bans;
    if (!strcmp(name, "server.global_bans_url")) return s_cfg_url;
    if (!strcmp(name, "server.global_bans_pubkey")) return s_cfg_pubkey;
    return "";
}}
int config_boolean(const char *name)
{{
    (void)name;
    return 0;
}}
int community_net_get(const char *url, const char *headers, int answer_max)
{{
    (void)url; (void)headers; (void)answer_max;
    return 0;
}}
int community_net_post_url(const char *url, const char *headers, const char *body, int answer_max)
{{
    (void)url; (void)headers; (void)body; (void)answer_max;
    return 0;
}}
int community_net_poll(int ticket, int *status, char *answer, int size)
{{
    (void)ticket; (void)status; (void)answer; (void)size;
    return -2;
}}

static void to_hex(const unsigned char *in, int n, char *out)
{{
    static const char hx[] = "0123456789abcdef";
    int i;
    for (i = 0; i < n; i++) {{
        out[i * 2] = hx[(in[i] >> 4) & 0xF];
        out[i * 2 + 1] = hx[in[i] & 0xF];
    }}
    out[n * 2] = 0;
}}

static void json_escape(const char *src, char *dst, size_t cap)
{{
    size_t pos = 0;
    while (*src && pos + 2 < cap) {{
        if (*src == '"' || *src == '\\\\') {{
            dst[pos++] = '\\\\';
            dst[pos++] = *src++;
        }} else {{
            dst[pos++] = *src++;
        }}
    }}
    dst[pos] = 0;
}}

static int test_deflate(unsigned char *dst, size_t *dst_len, const unsigned char *src, size_t src_len, int level)
{{
    z_stream s;
    int rc;
    memset(&s, 0, sizeof(s));
    s.next_in = (Bytef *)src;
    s.avail_in = (uInt)src_len;
    s.next_out = (Bytef *)dst;
    s.avail_out = (uInt)*dst_len;
    if (z_deflateInit(&s, level) != Z_OK) return 0;
    rc = z_deflate(&s, Z_FINISH);
    *dst_len = (size_t)s.total_out;
    z_deflateEnd(&s);
    return rc == Z_STREAM_END;
}}

int main(void)
{{
    unsigned char seed[32];
    unsigned char pub[32];
    unsigned char sig[64];
    char pub_hex[65];
    char sig_hex[129];
    char payload[1024];
    char esc_payload[2048];
    char envelope[4096];
    char reason[128];
    unsigned char zeros[256 * 1024];
    unsigned char zbuf[65536];
    size_t zlen = sizeof(zbuf);
    unsigned char outbuf[300 * 1024];
    size_t got = 0;
    char tok[1024];
    unsigned long exp = 0;
    int i;

    /* 1. Path traversal vectors */
    assert(sf_path_is_safe_rel("maps/bloodgulch.map") == 1);
    assert(sf_path_is_safe_rel("ui\\\\hud.bin") == 1);
    assert(sf_path_is_safe_rel("../evil.map") == 0);
    assert(sf_path_is_safe_rel("a/../../evil.map") == 0);
    assert(sf_path_is_safe_rel("a\\\\..\\\\evil.map") == 0);
    assert(sf_path_is_safe_rel("/etc/passwd") == 0);
    assert(sf_path_is_safe_rel("C:\\\\Windows\\\\System32") == 0);
    assert(sf_path_is_safe_rel("foo:bar") == 0);
    assert(sf_path_is_safe_rel("foo./bar") == 0);
    assert(sf_path_is_safe_rel("foo/bar ") == 0);
    assert(sf_path_is_safe_rel("maps/CON.txt") == 0);
    assert(sf_path_is_safe_rel("NUL") == 0);
    assert(sf_path_is_safe_rel("com1.map") == 0);
    assert(sf_path_is_safe_rel("LPT9") == 0);
    assert(sf_path_is_safe_rel("bad\\x7fname") == 0);
    assert(sf_path_is_safe_rel("") == 0);

    /* 2. Root containment */
    assert(sf_path_within_root("{root_esc}", "{inside_esc}") == 1);
    assert(sf_path_within_root("{root_esc}", "{outside_esc}") == 0);

    /* 3. Zlib bomb rejection vs normal roundtrip */
    memset(zeros, 0, sizeof(zeros));
    assert(test_deflate(zbuf, &zlen, zeros, sizeof(zeros), Z_BEST_COMPRESSION) == 1);
    assert(zlen < 2048); /* >128:1 ratio */
    assert(sf_zlib_decompress_bounded(zbuf, zlen, outbuf, sizeof(outbuf), &got, sizeof(outbuf), 64u) == 0);
    /* Normal low-ratio payload succeeds */
    for (i = 0; i < 4096; i++) zeros[i] = (unsigned char)((i * 73 + 19) & 0xFF);
    zlen = sizeof(zbuf);
    assert(test_deflate(zbuf, &zlen, zeros, 4096, Z_DEFAULT_COMPRESSION) == 1);
    assert(sf_zlib_decompress_bounded(zbuf, zlen, outbuf, 4096, &got, 4096, 64u) == 1);
    assert(got == 4096 && memcmp(outbuf, zeros, 4096) == 0);

    /* 4. Global bans auto/explicit-disable under HALO_SUITE_MODE=faberce */
#ifdef _WIN32
    _putenv("HALO_SUITE_MODE=faberce");
#else
    setenv("HALO_SUITE_MODE", "faberce", 1);
#endif
    s_cfg_global_bans = "auto";
    assert(server_global_bans_enabled() == 1);
    s_cfg_global_bans = "false";
    assert(server_global_bans_enabled() == 0);
    s_cfg_global_bans = "true";
    assert(server_global_bans_enabled() == 1);
    server_global_bans_set_enabled(0);
    assert(server_global_bans_enabled() == 0);
    server_global_bans_set_enabled(-1);
    assert(server_global_bans_enabled() == 1);

    /* 5. Real Monocypher Ed25519 banlist verification, tamper, expiry, and IP filter */
    {{
        unsigned char sk[64];
        for (i = 0; i < 32; i++) seed[i] = (unsigned char)(i + 1);
        crypto_ed25519_key_pair(sk, pub, seed);
        to_hex(pub, 32, pub_hex);

        snprintf(payload, sizeof(payload),
            "{{\\"bans\\":[{{\\"action_id\\":\\"a1\\",\\"expires_at\\":0,\\"player_id\\":\\"FBR-CHEAT1\\",\\"reason\\":\\"cheat {{aim}} [v2]\\"}},"
            "{{\\"action_id\\":\\"a2\\",\\"expires_at\\":0,\\"player_id\\":\\"203.0.113.9\\",\\"reason\\":\\"ip ignored\\"}}],"
            "\\"expires_at\\":2000000000,\\"generated_at\\":1700000000,\\"schema\\":1}}");
        crypto_ed25519_sign(sig, sk, (const unsigned char *)payload, (size_t)strlen(payload));
    }}
    to_hex(sig, 64, sig_hex);
    json_escape(payload, esc_payload, sizeof(esc_payload));
    snprintf(envelope, sizeof(envelope),
        "{{\\"ok\\":true,\\"payload\\":\\"%s\\",\\"sig_hex\\":\\"%s\\"}}", esc_payload, sig_hex);

    /* Accepted with valid sig */
    assert(server_global_bans_apply_json(envelope, pub_hex, 1700000100UL, 0) == 1);
    assert(server_global_bans_count() == 1);
    assert(server_global_bans_check("FBR-CHEAT1", NULL, NULL, reason, (int)sizeof(reason)) == 1);
    assert(strcmp(reason, "cheat {{aim}} [v2]") == 0);
    assert(server_global_bans_check("203.0.113.9", NULL, NULL, NULL, 0) == 0);
    assert(server_global_bans_check("FBR-CLEAN9", NULL, NULL, NULL, 0) == 0);

    /* Expired snapshot rejected */
    assert(server_global_bans_apply_json(envelope, pub_hex, 2000000001UL, 0) == 0);

    /* Tampered signature rejected */
    sig_hex[0] = (sig_hex[0] == '0') ? '1' : '0';
    snprintf(envelope, sizeof(envelope),
        "{{\\"ok\\":true,\\"payload\\":\\"%s\\",\\"sig_hex\\":\\"%s\\"}}", esc_payload, sig_hex);
    assert(server_global_bans_apply_json(envelope, pub_hex, 1700000100UL, 0) == 0);

    /* 6. Live ticket JSON parsing */
    assert(faber_blam_live_parse_ticket_json(
        "{{\\"ok\\":true,\\"ticket\\":\\"v1.abcDEF123456.0123456789abcdef\\",\\"expires_at\\":1900000000}}",
        tok, (int)sizeof(tok), &exp) == 1);
    assert(exp == 1900000000UL && strncmp(tok, "v1.", 3) == 0);
    assert(faber_blam_live_parse_ticket_json("{{\\"ticket\\":\\"bad\\"}}", tok, (int)sizeof(tok), &exp) == 0);

    printf("ALL FABERCE SECURITY & BLAMLIVE CHECKS PASSED\\n");
    return 0;
}}
""",
            encoding="utf-8",
        )

        zlib_dir = ROOT / "port" / "third_party" / "zlib"
        mono_c = ROOT / "port" / "third_party" / "monocypher" / "monocypher.c"
        mono_ed = ROOT / "port" / "third_party" / "monocypher" / "monocypher-ed25519.c"
        # Minimal zlib inflate/deflate sources
        zlib_srcs = [
            str(zlib_dir / name)
            for name in ("adler32.c", "crc32.c", "deflate.c", "inffast.c", "inflate.c", "inftrees.c", "trees.c", "uncompr.c", "zutil.c")
        ]
        # Compile our 3 new modules under strict C89 (-std=gnu89 -Wall -Wextra) first
        our_srcs = [
            str(ROOT / "port" / "shared_forge" / "sf_io_guard.c"),
            str(ROOT / "port" / "linux" / "game" / "server_global_bans.c"),
            str(ROOT / "port" / "linux" / "game" / "faber_blam_live_ce.c"),
        ]
        objs = []
        env = os.environ.copy()
        if os.name == "nt":
            env["PATH"] = r"C:\Program Files\LLVM\bin;" + env.get("PATH", "")
        for idx, src in enumerate(our_srcs):
            obj = tmp_path / f"ours_{idx}.o"
            c89 = [
                clang, "-c", "-std=gnu89", "-Wall", "-Wextra",
                "-DZ_PREFIX", "-DSF_IO_GUARD_NO_ZSTD",
                f"-I{ROOT}", f"-I{zlib_dir}",
                src, "-o", str(obj),
            ]
            cres = subprocess.run(c89, capture_output=True, text=True, env=env)
            assert cres.returncode == 0, f"C89 compile failed for {src}:\n{cres.stdout}\n{cres.stderr}"
            objs.append(str(obj))

        cmd = [
            clang,
            "-std=gnu99",
            "-Wall",
            "-Wno-unused-function",
            "-DZ_PREFIX",
            "-DSF_IO_GUARD_NO_ZSTD",
            f"-I{ROOT}",
            f"-I{zlib_dir}",
            f"-I{ROOT / 'port' / 'third_party' / 'monocypher'}",
            str(harness),
            *objs,
            str(mono_c),
            str(mono_ed),
            *zlib_srcs,
            "-o",
            str(exe),
        ]
        res = subprocess.run(cmd, capture_output=True, text=True, env=env)
        assert res.returncode == 0, f"Compile failed:\n{res.stdout}\n{res.stderr}"
        run_res = subprocess.run([str(exe)], capture_output=True, text=True, env=env)
        assert run_res.returncode == 0, f"Test run failed:\n{run_res.stdout}\n{run_res.stderr}"
        assert "ALL FABERCE SECURITY & BLAMLIVE CHECKS PASSED" in run_res.stdout


if __name__ == "__main__":
    test_faberce_security_and_blamlive_c89()
    print("OK")
