"""Regression tests for FaberCE v2.30.0 Deduplicated Compressed Binary Xbox Tag Pack (FXBP v1)."""

import os
from pathlib import Path
import shutil
import struct
import subprocess
import tempfile

import pytest

ROOT = Path(__file__).resolve().parents[1]

ZLIB_SRCS = [
    "adler32.c",
    "crc32.c",
    "deflate.c",
    "inffast.c",
    "inflate.c",
    "inftrees.c",
    "trees.c",
    "uncompr.c",
    "zutil.c",
]

TEST_DRIVER_C = r"""
#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <stdint.h>

#include "forge_xbox_pack.h"

#define TEST_ASSERT(cond, msg) do { \
    if (!(cond)) { \
        fprintf(stderr, "ASSERTION FAILED at line %d: %s\n", __LINE__, (msg)); \
        return 1; \
    } \
} while (0)

enum test_field_type
{
    T_BLOCK = 0,
    T_DATA = 1,
    T_FILE_DATA = 2,
    T_REF = 3,
    T_TAG_IDX = 4,
    T_TERM = 11
};

struct test_schema_field
{
    short type;
    short size;
    short count;
    short flags;
    long offset;
    long maximum;
    long target_level;
    long target_offset;
    void const *definition;
    void *check;
    char const *name;
};

struct test_schema_def
{
    char const *name;
    long size;
    struct test_schema_field const *fields;
};

struct test_schema_group
{
    unsigned long group_tag;
    unsigned long parent_group_tags[2];
    struct test_schema_def const *definition;
};

static unsigned long const k_ref_any[2] = { 0u, 0u };

/* weap / scen root: ref0 at +0x28..+0x37 (model/shader), ref1 at +0x40..+0x4F (sound/udlg/sbsp) */
static struct test_schema_field const k_obj_fields[] = {
    { T_REF, 16, 1, 1, 0x28, 0, 0, 0, k_ref_any, NULL, "ref0" },
    { T_REF, 16, 1, 1, 0x40, 0, 0, 0, k_ref_any, NULL, "ref1" },
    { T_REF, 16, 1, 1, 0x50, 0, 0, 0, k_ref_any, NULL, "ref2" },
    { T_REF, 16, 1, 1, 0x60, 0, 0, 0, k_ref_any, NULL, "ref3" },
    { T_TERM, 0, 0, 0, 0, 0, 0, 0, NULL, NULL, NULL }
};
static struct test_schema_def const k_obj_def = { "obj", 0x70, k_obj_fields };
static struct test_schema_group const k_weap_grp = { 0x77656170u, { 0x6F626A65u, 0u }, &k_obj_def };
static struct test_schema_group const k_scen_grp = { 0x7363656Eu, { 0x6F626A65u, 0u }, &k_obj_def };

/* soso shader: tag_reference at +0xB0 */
static struct test_schema_field const k_soso_fields[] = {
    { T_REF, 16, 1, 1, 0xB0, 0, 0, 0, k_ref_any, NULL, "base_map" },
    { T_TERM, 0, 0, 0, 0, 0, 0, 0, NULL, NULL, NULL }
};
static struct test_schema_def const k_soso_def = { "soso", 0xC0, k_soso_fields };
static struct test_schema_group const k_soso_grp = { 0x736F736Fu, { 0x73686472u, 0u }, &k_soso_def };

/* bitm: 0x6C root + bitmaps block (48B element) at +0x60 */
static struct test_schema_field const k_bitm_elem_fields[] = {
    { T_TERM, 0, 0, 0, 0, 0, 0, 0, NULL, NULL, NULL }
};
static struct test_schema_def const k_bitm_elem_def = { "bitmap_data", 48, k_bitm_elem_fields };
static struct test_schema_field const k_bitm_fields[] = {
    { T_BLOCK, 12, 1, 0, 0x60, 256, 0, 0, &k_bitm_elem_def, NULL, "bitmaps" },
    { T_TERM, 0, 0, 0, 0, 0, 0, 0, NULL, NULL, NULL }
};
static struct test_schema_def const k_bitm_def = { "bitm", 0x6C, k_bitm_fields };
static struct test_schema_group const k_bitm_grp = { 0x6269746Du, { 0u, 0u }, &k_bitm_def };

/* snd!: 0xA4 root -> pitch_ranges (72B at +0x98) -> permutations (124B at +0x3C) */
static struct test_schema_field const k_snd_perm_fields[] = {
    { T_FILE_DATA, 20, 1, 0, 0x40, 0x400000, 0, 0, NULL, NULL, "samples" },
    { T_TERM, 0, 0, 0, 0, 0, 0, 0, NULL, NULL, NULL }
};
static struct test_schema_def const k_snd_perm_def = { "sound_permutation", 124, k_snd_perm_fields };
static struct test_schema_field const k_snd_pr_fields[] = {
    { T_BLOCK, 12, 1, 0, 0x3C, 256, 0, 0, &k_snd_perm_def, NULL, "permutations" },
    { T_TERM, 0, 0, 0, 0, 0, 0, 0, NULL, NULL, NULL }
};
static struct test_schema_def const k_snd_pr_def = { "sound_pitch_range", 72, k_snd_pr_fields };
static struct test_schema_field const k_snd_fields[] = {
    { T_BLOCK, 12, 1, 0, 0x98, 8, 0, 0, &k_snd_pr_def, NULL, "pitch_ranges" },
    { T_TERM, 0, 0, 0, 0, 0, 0, 0, NULL, NULL, NULL }
};
static struct test_schema_def const k_snd_def = { "snd!", 0xA4, k_snd_fields };
static struct test_schema_group const k_snd_grp = { 0x736E6421u, { 0u, 0u }, &k_snd_def };

/* mode: 0xE8 root -> geometries (48B at +0xD0) -> parts (104B at +36); shaders (32B at +0xDC) */
static struct test_schema_field const k_mod_part_fields[] = {
    { T_TERM, 0, 0, 0, 0, 0, 0, 0, NULL, NULL, NULL }
};
static struct test_schema_def const k_mod_part_def = { "mode_part", 104, k_mod_part_fields };
static struct test_schema_field const k_mod_geom_fields[] = {
    { T_BLOCK, 12, 1, 0, 36, 256, 0, 0, &k_mod_part_def, NULL, "parts" },
    { T_TERM, 0, 0, 0, 0, 0, 0, 0, NULL, NULL, NULL }
};
static struct test_schema_def const k_mod_geom_def = { "mode_geom", 48, k_mod_geom_fields };
static struct test_schema_field const k_mod_shdr_fields[] = {
    { T_REF, 16, 1, 1, 0x00, 0, 0, 0, k_ref_any, NULL, "shader" },
    { T_TERM, 0, 0, 0, 0, 0, 0, 0, NULL, NULL, NULL }
};
static struct test_schema_def const k_mod_shdr_def = { "mode_shader", 32, k_mod_shdr_fields };
static struct test_schema_field const k_mod_fields[] = {
    { T_BLOCK, 12, 1, 0, 0xD0, 256, 0, 0, &k_mod_geom_def, NULL, "geometries" },
    { T_BLOCK, 12, 1, 0, 0xDC, 256, 0, 0, &k_mod_shdr_def, NULL, "shaders" },
    { T_TERM, 0, 0, 0, 0, 0, 0, 0, NULL, NULL, NULL }
};
static struct test_schema_def const k_mod_def = { "mode", 0xE8, k_mod_fields };
static struct test_schema_group const k_mod_grp = { 0x6D6F6465u, { 0u, 0u }, &k_mod_def };

struct test_schema_group const *forge_runtime_schema_group_get(uint32_t group_tag)
{
    if (group_tag == 0x77656170u) return &k_weap_grp;
    if (group_tag == 0x7363656Eu) return &k_scen_grp;
    if (group_tag == 0x736F736Fu) return &k_soso_grp;
    if (group_tag == 0x6269746Du) return &k_bitm_grp;
    if (group_tag == 0x736E6421u) return &k_snd_grp;
    if (group_tag == 0x6D6F6465u) return &k_mod_grp;
    return NULL;
}

long rasterizer_xbox_bitmap_get_pixel_data_size(void const *bmp)
{
    uint8_t const *b = (uint8_t const *)bmp;
    int16_t w = *(int16_t const *)(b + 0x04);
    int16_t h = *(int16_t const *)(b + 0x06);
    int16_t d = *(int16_t const *)(b + 0x08);
    if (w <= 0 || h <= 0 || d <= 0)
        return 0;
    return (long)w * (long)h * (long)d;
}

static uint8_t *read_map_tag_buf(char const *path, uint32_t *out_sz)
{
    FILE *fp = fopen(path, "rb");
    uint8_t hdr[2048];
    uint32_t toff, tsz;
    uint8_t *buf;
    if (!fp) return NULL;
    if (fread(hdr, 1, sizeof(hdr), fp) != sizeof(hdr)) { fclose(fp); return NULL; }
    toff = *(uint32_t const *)(hdr + 0x10);
    tsz = *(uint32_t const *)(hdr + 0x14);
    buf = (uint8_t *)malloc(tsz);
    if (!buf || fseek(fp, (long)toff, SEEK_SET) != 0 || fread(buf, 1, tsz, fp) != tsz)
    {
        free(buf);
        fclose(fp);
        return NULL;
    }
    fclose(fp);
    *out_sz = tsz;
    return buf;
}

int main(int argc, char **argv)
{
    if (argc == 2 && strcmp(argv[1], "check_invalid") == 0)
    {
        TEST_ASSERT(forge_xbox_pack_is_valid() == 0, "truncated pack must fail validation");
        printf("INVALID PACK REJECTED\n");
        return 0;
    }

    {
        uint32_t t1_sz = 0, t2_sz = 0;
        uint8_t *t1 = read_map_tag_buf("map1.map", &t1_sz);
        uint8_t *t2 = read_map_tag_buf("map2.map", &t2_sz);
        struct forge_xbox_pack_builder *b;
        uint32_t mod_id, bitm_id, snd_id, crate_bitm_id;
        uint8_t *mini = NULL;
        uint32_t mini_sz = 0;
        uint8_t *blob = NULL;
        uint32_t blob_sz = 0;
        uint32_t dep_cnt = 0;
        uint32_t const *deps;
        uint32_t bitm_blob_id = 0, crate_blob_id = 0, snd_blob_id = 0;
        FILE *idx_fp;
        struct forge_xbox_pack_idx_header hdr;
        struct forge_xbox_pack_blob_entry blobs[8];
        int cleaned;

        TEST_ASSERT(t1 != NULL && t2 != NULL, "load synthetic maps");
        b = forge_xbox_pack_builder_begin();
        TEST_ASSERT(b != NULL, "builder begin");
        TEST_ASSERT(forge_xbox_pack_builder_add_map(b, "map1.map", t1, t1_sz, NULL, NULL) == 1, "add map1");
        TEST_ASSERT(forge_xbox_pack_builder_add_map(b, "map2.map", t2, t2_sz, NULL, NULL) == 1, "add map2");
        TEST_ASSERT(forge_xbox_pack_builder_finish_and_commit(b) == 1, "finish and commit");
        free(t1);
        free(t2);

        TEST_ASSERT(forge_xbox_pack_is_valid() == 1, "pack valid");
        /* Unique reachable tags across both maps: weap, mode, soso, bitm, snd!, scen, crate_bitm = 7 (udlg & sbsp skipped!) */
        TEST_ASSERT(forge_xbox_pack_tag_count() == 7u, "expected exactly 7 deduplicated reachable tags");
        TEST_ASSERT(forge_xbox_pack_find_tag(0x75646C67u, "sound\\dialog\\skipped") == 0u, "udlg must be excluded");
        TEST_ASSERT(forge_xbox_pack_find_tag(0x73627370u, "levels\\a10\\a10") == 0u, "sbsp must be excluded");

        /* Check header + blob deduplication/compression flags directly from xbox_pack.idx */
        idx_fp = fopen(FORGE_XBOX_PACK_IDX_PATH, "rb");
        TEST_ASSERT(idx_fp != NULL, "open xbox_pack.idx");
        TEST_ASSERT(fread(&hdr, sizeof(hdr), 1, idx_fp) == 1, "read idx header");
        TEST_ASSERT(hdr.magic == FORGE_XBOX_PACK_MAGIC, "FXBP magic");
        TEST_ASSERT(hdr.version == FORGE_XBOX_PACK_VERSION, "FXBP v1");
        TEST_ASSERT(hdr.source_map_count == 2u, "2 source maps");
        TEST_ASSERT(hdr.blob_count == 2u, "bitm blob deduped to 1 + snd blob 1 == 2 total blobs");
        fseek(idx_fp, (long)(sizeof(hdr) + hdr.tag_count * sizeof(struct forge_xbox_pack_tag_entry)), SEEK_SET);
        TEST_ASSERT(fread(blobs, sizeof(blobs[0]), hdr.blob_count, idx_fp) == hdr.blob_count, "read blob entries");
        fclose(idx_fp);

        /* Verify slash normalization + mod2 -> mode alias */
        mod_id = forge_xbox_pack_find_tag(0x6D6F6432u /* 'mod2' */, "WEAPONS/ar/ar_model");
        TEST_ASSERT(mod_id > 0u, "find mode via mod2 + forward slash CI");
        deps = forge_xbox_pack_get_tag_deps(mod_id, &dep_cnt);
        TEST_ASSERT(deps != NULL && dep_cnt == 1u, "mode has 1 shader dep");

        TEST_ASSERT(forge_xbox_pack_read_tag_buf(mod_id, &mini, &mini_sz) == 1 && mini != NULL, "read mode mini-buffer");
        {
            uint32_t g_addr = *(uint32_t const *)(mini + 0xD4u);
            uint32_t p_addr = *(uint32_t const *)(mini + (g_addr - FORGE_XBOX_PACK_MINI_BASE) + 40u);
            uint8_t const *part = mini + (p_addr - FORGE_XBOX_PACK_MINI_BASE);
            uint32_t tri_addr = *(uint32_t const *)(part + 76u);
            uint32_t vtx_addr = *(uint32_t const *)(part + 96u);
            TEST_ASSERT(tri_addr >= FORGE_XBOX_PACK_MINI_BASE && vtx_addr >= FORGE_XBOX_PACK_MINI_BASE, "mode buffers relocated in mini-buf");
            TEST_ASSERT(*(uint16_t const *)(mini + (tri_addr - FORGE_XBOX_PACK_MINI_BASE) + 0u) == 0u, "idx 0 match");
            TEST_ASSERT(*(uint16_t const *)(mini + (tri_addr - FORGE_XBOX_PACK_MINI_BASE) + 4u) == 2u, "idx 2 match");
            TEST_ASSERT(*(float const *)(mini + (vtx_addr - FORGE_XBOX_PACK_MINI_BASE)) > 1.24f, "vtx 0 match");
        }
        free(mini);

        /* Verify ar_bitm and crate_bitm share exact same blob_id and zlib compression */
        bitm_id = forge_xbox_pack_find_tag(0x6269746Du, "weapons\\ar\\ar_bitm");
        crate_bitm_id = forge_xbox_pack_find_tag(0x6269746Du, "scenery\\crate\\crate_bitm");
        TEST_ASSERT(bitm_id > 0u && crate_bitm_id > 0u && bitm_id != crate_bitm_id, "two distinct bitm tags");

        TEST_ASSERT(forge_xbox_pack_read_tag_buf(bitm_id, &mini, &mini_sz) == 1, "read ar_bitm");
        {
            uint32_t b_addr = *(uint32_t const *)(mini + 0x64u);
            bitm_blob_id = (uint32_t)(*(int32_t const *)(mini + (b_addr - FORGE_XBOX_PACK_MINI_BASE) + 0x18u));
        }
        free(mini);
        TEST_ASSERT(forge_xbox_pack_read_tag_buf(crate_bitm_id, &mini, &mini_sz) == 1, "read crate_bitm");
        {
            uint32_t b_addr = *(uint32_t const *)(mini + 0x64u);
            crate_blob_id = (uint32_t)(*(int32_t const *)(mini + (b_addr - FORGE_XBOX_PACK_MINI_BASE) + 0x18u));
        }
        free(mini);
        TEST_ASSERT(bitm_blob_id > 0u && bitm_blob_id == crate_blob_id, "pixel blobs deduplicated globally!");
        TEST_ASSERT((blobs[bitm_blob_id - 1u].kind_flags & FORGE_XBOX_PACK_BLOB_BITM) != 0u, "bitm blob flag");
        TEST_ASSERT((blobs[bitm_blob_id - 1u].kind_flags & FORGE_XBOX_PACK_BLOB_ZLIB) != 0u, "compressible bitm blob must be zlib-1 compressed");
        TEST_ASSERT(blobs[bitm_blob_id - 1u].stored_size < blobs[bitm_blob_id - 1u].raw_size, "compressed bitm smaller than raw");
        TEST_ASSERT(forge_xbox_pack_read_blob(bitm_blob_id, &blob, &blob_sz) == 1 && blob_sz == 256u, "read bitm blob");
        TEST_ASSERT(blob[0] == 0x5Au && blob[255] == 0x5Au, "bitm pixel content exact match");
        free(blob);

        /* Verify snd! ADPCM blob stored RAW (no ZLIB) */
        snd_id = forge_xbox_pack_find_tag(0x736E6421u, "sound\\ar_fire");
        TEST_ASSERT(snd_id > 0u, "find snd!");
        TEST_ASSERT(forge_xbox_pack_read_tag_buf(snd_id, &mini, &mini_sz) == 1, "read snd!");
        {
            uint32_t pr_addr = *(uint32_t const *)(mini + 0x9Cu);
            uint32_t pm_addr = *(uint32_t const *)(mini + (pr_addr - FORGE_XBOX_PACK_MINI_BASE) + 0x40u);
            uint8_t const *perm = mini + (pm_addr - FORGE_XBOX_PACK_MINI_BASE);
            int32_t smp_sz = *(int32_t const *)(perm + 0x40u);
            snd_blob_id = (uint32_t)(*(int32_t const *)(perm + 0x48u));
            TEST_ASSERT(smp_sz == 128, "snd permutation size 128");
        }
        free(mini);
        TEST_ASSERT(snd_blob_id > 0u && snd_blob_id != bitm_blob_id, "snd blob id valid");
        TEST_ASSERT((blobs[snd_blob_id - 1u].kind_flags & FORGE_XBOX_PACK_BLOB_SND) != 0u, "snd blob flag");
        TEST_ASSERT((blobs[snd_blob_id - 1u].kind_flags & FORGE_XBOX_PACK_BLOB_ZLIB) == 0u, "snd ADPCM blob must be stored raw");
        {
            uint8_t snd_into[128];
            uint32_t got = 0u;
            memset(snd_into, 0, sizeof(snd_into));
            TEST_ASSERT(forge_xbox_pack_read_blob_into(snd_blob_id, snd_into, sizeof(snd_into), &got) == 1 && got == 128u, "read_blob_into snd");
            TEST_ASSERT(snd_into[0] == 0xA5u && snd_into[127] == 0xA5u, "snd raw bytes match");
        }

        /* Verify legacy xbox_cache/*.map cleanup */
        cleaned = forge_xbox_pack_cleanup_legacy_xbox_cache();
        TEST_ASSERT(cleaned == 2, "cleanup deleted 2 dummy xbox_cache maps");
        forge_xbox_pack_close();
        printf("FXBP XBOX TAG PACK CHECKS PASSED\n");
    }
    return 0;
}
"""


def _build_synthetic_xbox_map(
    out_path: Path,
    map_name: str,
    tags_spec: list,
    pixel_payload: bytes = b"",
    sound_payload: bytes = b"",
) -> None:
    """Writes a minimal valid Xbox v5 cache .map with decompressed tag section + payloads >= 2048."""
    TAG_BASE = 0x80060000
    INST_OFF = 0x24
    HEADER_SZ = 2048

    pix_off = HEADER_SZ
    snd_off = HEADER_SZ + len(pixel_payload)
    if pixel_payload or sound_payload:
        tag_file_off = snd_off + len(sound_payload)
    else:
        tag_file_off = HEADER_SZ
    # Align tag_file_off
    tag_file_off = (tag_file_off + 15) & ~15

    tag_count = len(tags_spec)
    buf = bytearray(INST_OFF + tag_count * 32)
    struct.pack_into("<IIII", buf, 0x00, TAG_BASE + INST_OFF, 0, 0, tag_count)

    # First append tag path strings and resolve data blocks
    name_addrs = []
    for t in tags_spec:
        noff = len(buf)
        buf.extend(t["path"].encode("ascii") + b"\x00")
        name_addrs.append(TAG_BASE + noff)
    while len(buf) % 4 != 0:
        buf.append(0)

    data_addrs = []
    for idx, t in enumerate(tags_spec):
        doff = len(buf)
        buf.extend(t["build"](buf, TAG_BASE, idx))
        while len(buf) % 4 != 0:
            buf.append(0)
        data_addrs.append(TAG_BASE + doff)

    # Populate tag instance table
    for idx, t in enumerate(tags_spec):
        datum = 0xE1740000 | idx
        io = INST_OFF + idx * 32
        grp_val = int.from_bytes(t["group"].encode("ascii")[::-1], "little")
        struct.pack_into(
            "<IIIIIIII",
            buf,
            io,
            grp_val,
            0,
            0,
            datum,
            name_addrs[idx],
            data_addrs[idx],
            0,
            0,
        )

    # Finalize deferred callbacks (e.g. setting ref indices after all tags exist)
    for idx, t in enumerate(tags_spec):
        if "finalize" in t and t["finalize"]:
            t["finalize"](buf, TAG_BASE, data_addrs[idx] - TAG_BASE)

    hdr = bytearray(HEADER_SZ)
    total_len = tag_file_off + len(buf)
    struct.pack_into("<IIIIII", hdr, 0x00, 0x68656164, 5, total_len, 0, tag_file_off, len(buf))
    nb = map_name.encode("ascii")[:31]
    hdr[0x20:0x20 + len(nb)] = nb

    out_bytes = bytearray(total_len)
    out_bytes[:HEADER_SZ] = hdr
    if pixel_payload:
        out_bytes[pix_off:pix_off + len(pixel_payload)] = pixel_payload
    if sound_payload:
        out_bytes[snd_off:snd_off + len(sound_payload)] = sound_payload
    out_bytes[tag_file_off:tag_file_off + len(buf)] = buf
    out_path.write_bytes(bytes(out_bytes))


def _compile_and_run_pack_test(work_dir: Path, run_args: list = None) -> str:
    clang = shutil.which("clang") or r"C:\Program Files\LLVM\bin\clang.exe"
    assert Path(clang).exists() or shutil.which("clang"), "clang not found in PATH"

    zlib_dir = ROOT / "port/third_party/zlib"
    pack_inc = ROOT / "port/forge/include"

    objs = []
    # Compile zlib sources
    for zsrc in ZLIB_SRCS:
        src = zlib_dir / zsrc
        obj = work_dir / f"{src.stem}.o"
        cmd = [
            clang, "--target=i686-pc-windows-msvc", "-std=gnu89", "-O2",
            "-DZ_PREFIX", f"-I{zlib_dir}", "-c", str(src), "-o", str(obj),
        ]
        res = subprocess.run(cmd, text=True, capture_output=True)
        assert res.returncode == 0, f"zlib compile failed ({src.name}):\n{res.stderr}"
        objs.append(str(obj))

    # Compile forge_xbox_pack.c
    pack_obj = work_dir / "forge_xbox_pack.o"
    cmd = [
        clang, "--target=i686-pc-windows-msvc", "-std=gnu89", "-Wall", "-Wextra",
        "-DFORGE_XBOX_PACK_TEST_STANDALONE",
        f"-I{zlib_dir}", f"-I{pack_inc}",
        "-c", str(ROOT / "port/forge/src/forge_xbox_pack.c"), "-o", str(pack_obj),
    ]
    res = subprocess.run(cmd, text=True, capture_output=True)
    assert res.returncode == 0, f"forge_xbox_pack.c compile failed:\n{res.stderr}"
    objs.append(str(pack_obj))

    # Compile driver
    drv = work_dir / "driver_pack.c"
    drv.write_text(TEST_DRIVER_C, encoding="utf-8")
    drv_obj = work_dir / "driver_pack.o"
    cmd = [
        clang, "--target=i686-pc-windows-msvc", "-std=gnu89",
        f"-I{pack_inc}", "-c", str(drv), "-o", str(drv_obj),
    ]
    res = subprocess.run(cmd, text=True, capture_output=True)
    assert res.returncode == 0, f"driver compile failed:\n{res.stderr}"
    objs.append(str(drv_obj))

    exe = work_dir / "test_xbox_pack.exe"
    cmd = [clang, "--target=i686-pc-windows-msvc", "-fuse-ld=lld", *objs, "-o", str(exe)]
    res = subprocess.run(cmd, text=True, capture_output=True)
    assert res.returncode == 0, f"link failed:\n{res.stderr}\n{res.stdout}"

    run_res = subprocess.run([str(exe), *(run_args or [])], cwd=str(work_dir), text=True, capture_output=True)
    assert run_res.returncode == 0, f"test binary failed:\n{run_res.stdout}\n{run_res.stderr}"
    return run_res.stdout


def test_xbox_tag_pack_build_dedup_roundtrip_and_cleanup():
    with tempfile.TemporaryDirectory() as tmp:
        w = Path(tmp)
        legacy_dir = w / "Faber_data/cached_tags/xbox_cache"
        legacy_dir.mkdir(parents=True)
        (legacy_dir / "a10.map").write_bytes(b"LEGACY1")
        (legacy_dir / "bloodgulch.map").write_bytes(b"LEGACY2")

        pix_bytes = b"\x5A" * 256
        snd_bytes = b"\xA5" * 128
        pix_off = 2048
        snd_off = 2048 + len(pix_bytes)

        def fourcc_le(s: str) -> int:
            return int.from_bytes(s.encode("ascii")[::-1], "little")

        # Map 1: weap(0) -> mode(1) -> soso(2) -> bitm(3); weap(0) -> snd!(4), udlg(5), sbsp(6) + cycle to self
        def build_weap1(buf, base, self_idx):
            d = bytearray(0x70)
            return d

        def fin_weap1(buf, base, off):
            # ref0 -> mode(1), ref1 -> snd!(4), ref2 -> udlg(5), ref3 -> weap(0) cycle
            struct.pack_into("<IIII", buf, off + 0x28, fourcc_le("mode"), 0, 0, 0xE1740001)
            struct.pack_into("<IIII", buf, off + 0x40, fourcc_le("snd!"), 0, 0, 0xE1740004)
            struct.pack_into("<IIII", buf, off + 0x50, fourcc_le("udlg"), 0, 0, 0xE1740005)
            struct.pack_into("<IIII", buf, off + 0x60, fourcc_le("weap"), 0, 0, 0xE1740000)

        def build_mode1(buf, base, self_idx):
            idx_data = struct.pack("<HHH", 0, 1, 2)
            vtx_data = struct.pack("<fff", 1.25, 2.0, 3.0) + b"\x00" * (32 * 3 - 12)
            idx_addr = base + len(buf) + 0xE8
            vtx_addr = idx_addr + len(idx_data)
            part_addr = vtx_addr + len(vtx_data)
            geom_addr = part_addr + 104
            shdr_addr = geom_addr + 48

            d = bytearray(0xE8)
            struct.pack_into("<ff", d, 0x30, 1.0, 1.0)
            struct.pack_into("<II", d, 0xD0, 1, geom_addr)
            struct.pack_into("<II", d, 0xDC, 1, shdr_addr)

            part = bytearray(104)
            # tri_type=1 (strip, 1 tri => (1+2)*2 = 6 bytes), tri_addr, tb_hw=0, vtx_type=1 (compressed 32B), vtx_cnt=3, vtx_addr
            struct.pack_into("<h2xIIIh2xi", part, 68, 1, 1, idx_addr, 0, 1, 3)
            struct.pack_into("<II", part, 96, vtx_addr, 0)

            geom = bytearray(48)
            struct.pack_into("<II", geom, 36, 1, part_addr)

            shdr = bytearray(32)
            struct.pack_into("<IIII", shdr, 0, fourcc_le("soso"), 0, 0, 0xE1740002)

            return d + idx_data + vtx_data + part + geom + shdr

        def build_soso1(buf, base, self_idx):
            d = bytearray(0xC0)
            struct.pack_into("<IIII", d, 0xB0, fourcc_le("bitm"), 0, 0, 0xE1740003)
            return d

        def build_bitm(buf, base, self_idx):
            bmp_addr = base + len(buf) + 0x6C
            d = bytearray(0x6C)
            struct.pack_into("<II", d, 0x60, 1, bmp_addr)
            elem = bytearray(48)
            struct.pack_into("<hhhh", elem, 0x04, 16, 16, 1, 0)
            struct.pack_into("<ii", elem, 0x18, pix_off, len(pix_bytes))
            return d + elem

        def build_snd1(buf, base, self_idx):
            perm_addr = base + len(buf) + 0xA4
            pr_addr = perm_addr + 124
            d = bytearray(0xA4)
            struct.pack_into("<II", d, 0x98, 1, pr_addr)
            perm = bytearray(124)
            struct.pack_into("<iIii", perm, 0x40, len(snd_bytes), 0, snd_off, 0)
            pr = bytearray(72)
            struct.pack_into("<II", pr, 0x3C, 1, perm_addr)
            return d + perm + pr

        def build_empty(sz):
            return lambda buf, base, idx: bytearray(sz)

        _build_synthetic_xbox_map(
            w / "map1.map",
            "map1",
            [
                {"group": "weap", "path": "weapons\\ar\\ar", "build": build_weap1, "finalize": fin_weap1},
                {"group": "mode", "path": "weapons\\ar\\ar_model", "build": build_mode1},
                {"group": "soso", "path": "weapons\\ar\\ar_shader", "build": build_soso1},
                {"group": "bitm", "path": "weapons\\ar\\ar_bitm", "build": build_bitm},
                {"group": "snd!", "path": "sound\\ar_fire", "build": build_snd1},
                {"group": "udlg", "path": "sound\\dialog\\skipped", "build": build_empty(0x20)},
                {"group": "sbsp", "path": "levels\\a10\\a10", "build": build_empty(0x20)},
            ],
            pixel_payload=pix_bytes,
            sound_payload=snd_bytes,
        )

        # Map 2: duplicates ar/ar (skipped entirely!) + scen referencing crate_bitm whose pixels match ar_bitm!
        def fin_scen2(buf, base, off):
            struct.pack_into("<IIII", buf, off + 0x28, fourcc_le("bitm"), 0, 0, 0xE1740002)

        _build_synthetic_xbox_map(
            w / "map2.map",
            "map2",
            [
                {"group": "weap", "path": "weapons\\ar\\ar", "build": build_empty(0x70)},
                {"group": "scen", "path": "scenery\\crate\\crate", "build": build_empty(0x70), "finalize": fin_scen2},
                {"group": "bitm", "path": "scenery\\crate\\crate_bitm", "build": build_bitm},
            ],
            pixel_payload=pix_bytes,
            sound_payload=b"",
        )

        out = _compile_and_run_pack_test(w)
        assert "FXBP XBOX TAG PACK CHECKS PASSED" in out
        assert not legacy_dir.exists(), "Empty legacy xbox_cache/ directory should be removed"

        # Truncate xbox_pack.bin and verify forge_xbox_pack_is_valid() rejects it cleanly
        bin_path = w / "Faber_data/cached_tags/xbox_pack.bin"
        raw = bin_path.read_bytes()
        bin_path.write_bytes(raw[:-10])
        exe = w / "test_xbox_pack.exe"
        res = subprocess.run([str(exe), "check_invalid"], cwd=str(w), text=True, capture_output=True)
        assert res.returncode == 0 and "INVALID PACK REJECTED" in res.stdout


def test_xbox_tag_pack_runtime_wiring_and_updater_guards():
    rt_c = (ROOT / "port/forge/src/forge_runtime_tags.c").read_text(encoding="utf-8")
    upd_c = (ROOT / "port/linux/src/updater.c").read_text(encoding="utf-8")
    eng_h = (ROOT / "port/forge/include/forge_engine.h").read_text(encoding="utf-8")

    from faberce_bump import read_forge_version
    assert f'#define FORGE_VERSION_STRING "{read_forge_version()}"' in eng_h
    assert '#include "forge_xbox_pack.h"' in rt_c
    for sym in (
        "forge_xbox_pack_builder_begin(",
        "forge_xbox_pack_builder_add_map(",
        "forge_xbox_pack_builder_finish_and_commit(",
        "forge_xbox_pack_is_valid(",
        "forge_xbox_pack_cleanup_legacy_xbox_cache(",
        "forge_xbox_pack_delete_files(",
        "load_native_xbox_tag_from_pack(",
        "forge_preview_load_from_xbox_pack(",
    ):
        assert sym in rt_c, f"Missing {sym} in forge_runtime_tags.c"

    assert 'CreateDirectoryA("Faber_data/cached_tags/xbox_cache"' not in rt_c
    assert 'updater_str_has_prefix_ci(name, "Faber_data/cached_tags/xbox_pack.")' in upd_c
    holo_c = (ROOT / "port/linux/game/loading_hologram.c").read_text(encoding="utf-8")
    assert "#undef free" in holo_c
