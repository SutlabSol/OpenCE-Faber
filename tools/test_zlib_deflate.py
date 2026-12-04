"""Prefix-isolated zlib 1.3.2 deflate + inflate round-trip and adversarial bounds tests."""
import subprocess

from mcc_test_support import ZLIB_FLAGS, compile_tool, compile_zlib

TEST_C = r'''
#include "zlib_prefixed.h"
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define CHECK(x) do { if (!(x)) { fprintf(stderr, "line %d: %s\n", __LINE__, #x); return 1; } } while (0)

static z_stream def_strm;
static int def_ready;

static unsigned compress_block(uint8_t const *in, unsigned in_len, uint8_t *out, unsigned out_cap, int level)
{
    int rc;
    unsigned produced;
    if (def_ready) {
        deflateEnd(&def_strm);
        def_ready = 0;
    }
    memset(&def_strm, 0, sizeof(def_strm));
    if (deflateInit2(&def_strm, level, Z_DEFLATED, 15, 6, Z_DEFAULT_STRATEGY) != Z_OK)
        return 0;
    def_ready = 1;
    if (deflateReset(&def_strm) != Z_OK)
        return 0;
    def_strm.next_in = (Bytef *)(uintptr_t)in;
    def_strm.avail_in = in_len;
    def_strm.next_out = out;
    def_strm.avail_out = out_cap;
    rc = deflate(&def_strm, Z_FINISH);
    produced = (unsigned)(out_cap - def_strm.avail_out);
    if (rc != Z_STREAM_END || def_strm.avail_in != 0 || !produced)
        return 0;
    return produced;
}

static int inflate_exact(uint8_t const *in, unsigned in_len, uint8_t *out, unsigned out_len)
{
    z_stream strm;
    int rc;
    memset(&strm, 0, sizeof(strm));
    if (inflateInit(&strm) != Z_OK)
        return 0;
    strm.next_in = (Bytef *)(uintptr_t)in;
    strm.avail_in = in_len;
    strm.next_out = out;
    strm.avail_out = out_len;
    rc = inflate(&strm, Z_FINISH);
    inflateEnd(&strm);
    return rc == Z_STREAM_END && strm.avail_in == 0 && strm.total_out == out_len;
}

static void fill_compressible(uint8_t *buf, unsigned len, unsigned seed)
{
    unsigned i;
    for (i = 0; i < len; i++)
        buf[i] = (uint8_t)(((i >> 3) + seed) & 0x0F);
}

static void fill_random(uint8_t *buf, unsigned len, unsigned seed)
{
    unsigned i;
    uint32_t x = seed * 2654435761u + 1u;
    for (i = 0; i < len; i++) {
        x = x * 1664525u + 1013904223u;
        buf[i] = (uint8_t)(x >> 24);
    }
}

static int check_round_trip(unsigned sz, int level)
{
    uint8_t *raw = malloc(sz);
    uint8_t *zbuf = malloc(sz);
    uint8_t *out = malloc(sz);
    unsigned zlen;
    CHECK(raw && zbuf && out);
    fill_compressible(raw, sz, (unsigned)level + sz);
    zlen = compress_block(raw, sz, zbuf, sz - 1u, level);
    CHECK(zlen > 0 && zlen < sz);
    memset(out, 0xAA, sz);
    CHECK(inflate_exact(zbuf, zlen, out, sz));
    CHECK(memcmp(raw, out, sz) == 0);

    /* Truncated stream must be rejected */
    CHECK(!inflate_exact(zbuf, zlen - 1u, out, sz));

    /* Trailing extra byte must be rejected */
    {
        uint8_t *trail = malloc(zlen + 1u);
        CHECK(trail != NULL);
        memcpy(trail, zbuf, zlen);
        trail[zlen] = 0x42;
        CHECK(!inflate_exact(trail, zlen + 1u, out, sz));
        free(trail);
    }

    free(raw);
    free(zbuf);
    free(out);
    return 0;
}

static int check_zip_bomb(unsigned sz)
{
    uint8_t *bomb_in = calloc(sz + 1u, 1);
    uint8_t *zbuf = malloc(sz);
    uint8_t *out = malloc(sz);
    unsigned zlen;
    CHECK(bomb_in && zbuf && out);
    zlen = compress_block(bomb_in, sz + 1u, zbuf, sz, 3);
    CHECK(zlen > 0 && zlen < sz);
    CHECK(!inflate_exact(zbuf, zlen, out, sz));
    free(bomb_in);
    free(zbuf);
    free(out);
    return 0;
}

static int check_incompressible_cap(unsigned sz)
{
    uint8_t *rnd = malloc(sz);
    uint8_t *zbuf = malloc(sz);
    unsigned zlen;
    CHECK(rnd && zbuf);
    fill_random(rnd, sz, sz + 99u);
    zlen = compress_block(rnd, sz, zbuf, sz - 1u, 3);
    CHECK(zlen == 0);
    free(rnd);
    free(zbuf);
    return 0;
}

int main(void)
{
    if (check_round_trip(65536u, 1)) return 1;
    if (check_round_trip(65536u, 3)) return 1;
    if (check_round_trip(262144u, 1)) return 1;
    if (check_round_trip(262144u, 3)) return 1;
    if (check_zip_bomb(65536u)) return 1;
    if (check_zip_bomb(262144u)) return 1;
    if (check_incompressible_cap(65536u)) return 1;
    if (check_incompressible_cap(262144u)) return 1;
    if (def_ready) deflateEnd(&def_strm);
    return 0;
}
'''


def test_zlib_deflate_round_trip_and_bounds(tmp_path):
    src = tmp_path / "test_zlib.c"
    src.write_text(TEST_C)
    zobjs = compile_zlib(tmp_path)
    exe = compile_tool(tmp_path, [src, *zobjs], extra_flags=ZLIB_FLAGS)
    result = subprocess.run([str(exe)], capture_output=True, text=True, timeout=60)
    assert result.returncode == 0, result.stderr
