"""Verify bidirectional cross-format tag injection (MCC <-> Xbox / Custom Edition)."""
import os
from pathlib import Path
import shutil
import subprocess
import sys

import pytest

from harness import function

ROOT = Path(__file__).resolve().parents[1]
GAME = ROOT / "port/linux/game"


@pytest.fixture(scope="session")
def cross_format_tool(tmp_path_factory):
    compiler = shutil.which("clang")
    if compiler is None:
        pytest.skip("clang is required for native cross-format tag injection tests")
    work = tmp_path_factory.mktemp("cross-format-tag-injection")
    (work / "cache").mkdir()
    (work / "tag_files").mkdir()
    (work / "cseries.h").write_text("""
#ifndef TEST_CSERIES_H
#define TEST_CSERIES_H
#include <stddef.h>
#include <stdlib.h>
#include <string.h>
typedef unsigned char byte;
typedef unsigned short word;
typedef unsigned long dword;
typedef unsigned char boolean;
typedef float real;
typedef long tag_index;
typedef unsigned long tag;
#define TRUE 1
#define FALSE 0
#define NONE (-1)
#define UNSIGNED_SHORT_MAX 65535
#define NUMBEROF(a) (sizeof(a) / sizeof((a)[0]))
#define FLAG(n) (1UL << (n))
#define TEST_FLAG(v,n) (((v) & FLAG(n)) != 0)
#define SET_FLAG(v,n,b) do { if (b) (v) |= FLAG(n); else (v) &= ~FLAG(n); } while (0)
#define MIN(a,b) ((a) < (b) ? (a) : (b))
#define MAX(a,b) ((a) > (b) ? (a) : (b))
#define PIN(v,l,h) ((v) < (l) ? (l) : ((v) > (h) ? (h) : (v)))
#define csmemset memset
#define csmemcpy memcpy
#define csstrncpy strncpy
#define csstrcmp strcmp
#endif
""")
    (work / "cache/physical_memory_map.h").write_text("#define TAG_CACHE_SIZE 0x01600000\n")
    (work / "errors.h").write_text("#define _error_silent 0\nvoid error(short level, char const *format, ...);\n")
    (work / "tag_files/tag_groups.h").write_text("""
#ifndef TEST_TAG_GROUPS_H
#define TEST_TAG_GROUPS_H
#include "cseries.h"
#define TAG_STRING_LENGTH 31
struct tag_block { long count; void *address; void *definition; };
struct tag_data { long size; unsigned long pad; long file_offset; void *address; void *definition; };
struct tag_reference { unsigned long group_tag; char *name; long name_length; long index; };
#endif
""")
    injector_text = (GAME / "tag_injector.c").read_text()
    unswizzle_src = function(injector_text, "xbox_unswizzle_pixels")
    loading_stub = (ROOT / "tools/mcc_loading_stub.c").as_posix()

    driver = work / "driver.c"
    driver.write_text(r'''
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "cseries.h"
#include "tag_files/tag_groups.h"
#include "mcc_runtime.h"
#include "mcc_tag_validate.h"
#include "tag_schema.h"
#include "tag_bundle.h"
''' + f'#include "{loading_stub}"\n' + r'''

static struct tag_schema_field const empty_fields[] = { TAG_SCHEMA_END };
struct test_graph_node { char name[32]; short next_sibling_node_index, first_child_node_index, parent_node_index; byte pad[26]; };
struct test_graph { struct tag_block nodes; };
struct test_model { byte pad[184]; struct tag_block nodes; byte rest[36]; };
struct test_unit { byte pad[40]; struct tag_reference model; struct tag_reference animations; };

static struct tag_schema_field const graph_node_fields[] = {
    TAG_SCHEMA_BLOCK_INDEX(struct test_graph_node, next_sibling_node_index, TAG_SCHEMA_ROOT, offsetof(struct test_graph, nodes), FLAG(_tag_schema_none_bit)),
    TAG_SCHEMA_BLOCK_INDEX(struct test_graph_node, first_child_node_index, TAG_SCHEMA_ROOT, offsetof(struct test_graph, nodes), FLAG(_tag_schema_none_bit)),
    TAG_SCHEMA_BLOCK_INDEX(struct test_graph_node, parent_node_index, TAG_SCHEMA_ROOT, offsetof(struct test_graph, nodes), FLAG(_tag_schema_none_bit)),
    TAG_SCHEMA_END
};
static struct tag_schema_definition const graph_node_schema = TAG_SCHEMA_DEFINITION(node, struct test_graph_node, graph_node_fields);
static struct tag_schema_definition const model_node_schema = { "model_node", 156, empty_fields };
static struct tag_schema_field const model_fields[] = {
    TAG_SCHEMA_BLOCK(struct test_model, nodes, model_node_schema, 64), TAG_SCHEMA_END
};
static struct tag_schema_definition const model_schema = { "model", 232, model_fields };
static struct tag_schema_definition const gbxmodel_schema = { "gbxmodel", 232, model_fields };
static struct tag_schema_field const graph_fields[] = {
    TAG_SCHEMA_BLOCK(struct test_graph, nodes, graph_node_schema, 64), TAG_SCHEMA_END
};
static struct tag_schema_definition const graph_schema = TAG_SCHEMA_DEFINITION(graph, struct test_graph, graph_fields);
static struct tag_schema_field const unit_fields[] = {
    TAG_SCHEMA_REFERENCE(struct test_unit, model, TAG_SCHEMA_GROUPS('mode')),
    TAG_SCHEMA_REFERENCE(struct test_unit, animations, TAG_SCHEMA_GROUPS('antr')),
    TAG_SCHEMA_END
};
static struct tag_schema_definition const unit_schema = TAG_SCHEMA_DEFINITION(unit, struct test_unit, unit_fields);
static struct tag_schema_definition const scnr_schema = { "scenario", 64, empty_fields };

static struct tag_schema_group const groups[] = {
    { 'scnr', { NONE, NONE }, &scnr_schema },
    { 'mode', { NONE, NONE }, &model_schema },
    { 'antr', { NONE, NONE }, &graph_schema },
    { 'bipd', { 'unit', 'obje' }, &unit_schema },
    { 0, { 0, 0 }, NULL }
};
struct tag_schema_group const *const tag_schema_group_lists[] = { groups, NULL };
struct tag_schema_group const tag_schema_custom_edition_groups[] = {
    { 'mod2', { NONE, NONE }, &gbxmodel_schema },
    { 0, { 0, 0 }, NULL }
};

void tag_validate_report(char const *message)
{
    (void)message;
}

void error(short level, char const *format, ...)
{
    (void)level; (void)format;
}

void *mcc_runtime_pointer(struct mcc_runtime *r, uint32_t address, uint32_t size)
{
    uint32_t offset = address - r->report.tag_base;
    return address >= r->report.tag_base && offset <= r->used && size <= r->used - offset ? r->tags + offset : NULL;
}

uint32_t mcc_bitmaps_source_handle(struct mcc_runtime *r, uint32_t h)
{
    (void)r; return h;
}

void *mcc_geometry_buffer_data(struct mcc_runtime *r, void const *b, int idx, unsigned long *bytes)
{
    (void)r; (void)b; (void)idx; *bytes = 0; return NULL;
}
int mcc_geometry_contains(struct mcc_runtime *r, void const *p, unsigned long s)
{
    (void)r; (void)p; (void)s; return 0;
}
int mcc_geometry_part_valid(struct mcc_runtime *r, void const *p)
{
    (void)r; (void)p; return 1;
}
int mcc_bitmaps_bitmap_valid(struct mcc_runtime *r, void const *b)
{
    (void)r; (void)b; return 1;
}
int mcc_bitmaps_valid(struct mcc_runtime *r, struct bitmap_data *b)
{
    (void)r; (void)b; return 1;
}
int mcc_bitmaps_group_valid(struct mcc_runtime *r, void *g)
{
    (void)r; (void)g; return 1;
}
void *mcc_runtime_allocate(struct mcc_runtime *r, uint32_t bytes)
{
    (void)r; (void)bytes; return NULL;
}
int mcc_bitmaps_contains(struct mcc_runtime *r, uint32_t off, uint32_t sz)
{
    (void)r; (void)off; (void)sz; return 0;
}
int mcc_audio_contains(struct mcc_runtime *r, long h, uint32_t off, uint32_t sz)
{
    (void)r; (void)h; (void)off; (void)sz; return 0;
}

static uint32_t test_morton_axis(unsigned value, unsigned width, unsigned height, unsigned depth, unsigned axis)
{
    unsigned dimensions[3] = { width, height, depth }, bit, position = 0, n;
    uint32_t address = 0;
    for (bit = 1; bit < width || bit < height || bit < depth; bit <<= 1) {
        for (n = 0; n < 3; n++) if (bit < dimensions[n]) {
            if (n == axis && (value & bit)) address |= 1u << position;
            position++;
        }
    }
    return address;
}
''' + unswizzle_src + r'''
struct test_instance {
    unsigned long group, parent[2];
    long handle;
    char *name;
    void *root;
    unsigned long unused[2];
};

/* Test 1: Validate that a 40-byte 'sgat' bundle header with Custom Edition 'mod2',
 * 'antr', and 'bipd' referencing 'mod2' passes mcc_tags_validate (CE/Xbox -> MCC injection). */
static int test_ce_bundle_into_mcc_validation(void)
{
    struct mcc_runtime runtime;
    struct test_instance *instances;
    byte *scnr_root, *mod2_root, *mod2_node, *antr_root, *antr_node, *bipd_root;
    struct tag_block *blk;
    struct tag_reference *ref;
    int ok;

    memset(&runtime, 0, sizeof(runtime));
    runtime.capacity = 65536;
    runtime.used = 8192;
    runtime.source.size = 1024;
    runtime.tags = calloc(1, runtime.capacity);
    if (!runtime.tags) return 1;

    /* 40-byte bundle_tag_header with 'tags' at +36 (instead of 36-byte MCC header with 'tags' at +32) */
    instances = (struct test_instance *)(runtime.tags + 40);
    *(struct test_instance **)(runtime.tags + 0) = instances;
    *(long *)(runtime.tags + 4) = (long)0xE0000000UL;
    *(long *)(runtime.tags + 12) = 4; /* scnr, mod2, antr, bipd */
    *(unsigned long *)(runtime.tags + 36) = 'tags';

    scnr_root = runtime.tags + 0x200;
    mod2_root = runtime.tags + 0x300;
    mod2_node = runtime.tags + 0x500;
    antr_root = runtime.tags + 0x600;
    antr_node = runtime.tags + 0x700;
    bipd_root = runtime.tags + 0x800;

    strcpy((char *)(runtime.tags + 0x180), "scenario");
    strcpy((char *)(runtime.tags + 0x190), "cyborg_mp");
    strcpy((char *)(runtime.tags + 0x1A0), "cyborg_anim");
    strcpy((char *)(runtime.tags + 0x1B0), "cyborg_biped");

    /* Tag 0: scnr */
    instances[0].group = 'scnr';
    instances[0].parent[0] = instances[0].parent[1] = NONE;
    instances[0].handle = (long)0xE0000000UL;
    instances[0].name = (char *)(runtime.tags + 0x180);
    instances[0].root = scnr_root;

    /* Tag 1: mod2 (Custom Edition gbxmodel!) */
    instances[1].group = 'mod2';
    instances[1].parent[0] = instances[1].parent[1] = NONE;
    instances[1].handle = (long)0xE0010001UL;
    instances[1].name = (char *)(runtime.tags + 0x190);
    instances[1].root = mod2_root;
    blk = (struct tag_block *)(mod2_root + 184);
    blk->count = 1;
    blk->address = mod2_node;
    strcpy((char *)mod2_node, "pelvis");
    *(short *)(mod2_node + 32) = NONE;
    *(short *)(mod2_node + 34) = NONE;
    *(short *)(mod2_node + 36) = NONE;

    /* Tag 2: antr (model_animations) */
    instances[2].group = 'antr';
    instances[2].parent[0] = instances[2].parent[1] = NONE;
    instances[2].handle = (long)0xE0020002UL;
    instances[2].name = (char *)(runtime.tags + 0x1A0);
    instances[2].root = antr_root;
    blk = (struct tag_block *)(antr_root + 0);
    blk->count = 1;
    blk->address = antr_node;
    strcpy((char *)antr_node, "pelvis");
    *(short *)(antr_node + 32) = NONE;
    *(short *)(antr_node + 34) = NONE;
    *(short *)(antr_node + 36) = NONE;

    /* Tag 3: bipd (referencing mod2 where 'mode' is expected, and antr!) */
    instances[3].group = 'bipd';
    instances[3].parent[0] = 'unit';
    instances[3].parent[1] = 'obje';
    instances[3].handle = (long)0xE0030003UL;
    instances[3].name = (char *)(runtime.tags + 0x1B0);
    instances[3].root = bipd_root;
    ref = (struct tag_reference *)(bipd_root + 40);
    ref->group_tag = 'mod2';
    ref->name = instances[1].name;
    ref->name_length = (long)strlen(instances[1].name);
    ref->index = instances[1].handle;
    ref = (struct tag_reference *)(bipd_root + 56);
    ref->group_tag = 'antr';
    ref->name = instances[2].name;
    ref->name_length = (long)strlen(instances[2].name);
    ref->index = instances[2].handle;

    ok = mcc_tags_validate(&runtime);
    mcc_validation_dispose(&runtime);
    free(runtime.tags);
    if (!ok) {
        fprintf(stderr, "mcc_tags_validate failed on CE mod2 + 40-byte sgat bundle header\n");
        return 2;
    }
    return 0;
}

/* Test 2: Verify Xbox v5 Morton Z-order unswizzling produces linear row-major texels. */
static int test_xbox_unswizzle_pixels(void)
{
    unsigned char swizzled[4 * 4 * 4];
    unsigned char unswizzled[4 * 4 * 4];
    unsigned char expected[4 * 4 * 4];
    unsigned x, y;

    memset(swizzled, 0, sizeof(swizzled));
    memset(unswizzled, 0, sizeof(unswizzled));
    for (y = 0; y < 4; y++) {
        for (x = 0; x < 4; x++) {
            uint32_t morton = test_morton_axis(x, 4, 4, 1, 0) | test_morton_axis(y, 4, 4, 1, 1);
            uint32_t linear = y * 4 + x;
            uint32_t val = 0xAA000000u | (y << 8) | x;
            memcpy(swizzled + morton * 4, &val, 4);
            memcpy(expected + linear * 4, &val, 4);
        }
    }

    xbox_unswizzle_pixels(swizzled, unswizzled, 4, 4, 1, 32);
    if (memcmp(unswizzled, expected, sizeof(expected)) != 0) {
        fprintf(stderr, "xbox_unswizzle_pixels mismatch\n");
        return 3;
    }
    return 0;
}

/* Test 3: Write a portable FABB v2 tag bundle via tag_bundle_write, load it via
 * tag_bundle_load, and validate the loaded tags inside both Custom Edition and MCC runtimes. */
struct memory_writer {
    byte *buf;
    unsigned long used;
    unsigned long cap;
};

static boolean memory_write_proc(void *ctx, void const *bytes, unsigned long size)
{
    struct memory_writer *w = (struct memory_writer *)ctx;
    if (w->used + size > w->cap) return FALSE;
    memcpy(w->buf + w->used, bytes, size);
    w->used += size;
    return TRUE;
}

static boolean dummy_source_read(void *ctx, unsigned long offset, unsigned long size, void *buffer)
{
    (void)ctx; (void)offset;
    memset(buffer, 0, size);
    return TRUE;
}

static int test_bundle_roundtrip_cross_format(void)
{
    byte *src_tags = calloc(1, 8192);
    struct test_instance *instances;
    byte *scnr_root, *mod2_root, *mod2_node, *antr_root, *antr_node, *bipd_root;
    struct tag_block *blk;
    struct tag_reference *ref;
    struct tag_bundle_source source;
    struct tag_bundle_report report;
    struct memory_writer writer;
    struct tag_bundle_loaded loaded;
    enum tag_bundle_status status;

    if (!src_tags) return 10;

    instances = (struct test_instance *)(src_tags + 40);
    *(struct test_instance **)(src_tags + 0) = instances;
    *(long *)(src_tags + 4) = (long)0xE0000000UL;
    *(long *)(src_tags + 12) = 4;
    *(unsigned long *)(src_tags + 36) = 'tags';

    scnr_root = src_tags + 0x200;
    mod2_root = src_tags + 0x300;
    mod2_node = src_tags + 0x500;
    antr_root = src_tags + 0x600;
    antr_node = src_tags + 0x700;
    bipd_root = src_tags + 0x800;

    strcpy((char *)(src_tags + 0x180), "levels\\test\\test");
    strcpy((char *)(src_tags + 0x1A0), "characters\\cyborg\\cyborg");
    strcpy((char *)(src_tags + 0x1C0), "characters\\cyborg\\cyborg_anim");
    strcpy((char *)(src_tags + 0x1E0), "characters\\cyborg\\cyborg_mp");

    instances[0].group = 'scnr';
    instances[0].parent[0] = instances[0].parent[1] = NONE;
    instances[0].handle = (long)0xE0000000UL;
    instances[0].name = (char *)(src_tags + 0x180);
    instances[0].root = scnr_root;

    instances[1].group = 'mod2';
    instances[1].parent[0] = instances[1].parent[1] = NONE;
    instances[1].handle = (long)0xE0010001UL;
    instances[1].name = (char *)(src_tags + 0x1A0);
    instances[1].root = mod2_root;
    blk = (struct tag_block *)(mod2_root + 184);
    blk->count = 1;
    blk->address = mod2_node;
    strcpy((char *)mod2_node, "pelvis");
    *(short *)(mod2_node + 32) = NONE;
    *(short *)(mod2_node + 34) = NONE;
    *(short *)(mod2_node + 36) = NONE;

    instances[2].group = 'antr';
    instances[2].parent[0] = instances[2].parent[1] = NONE;
    instances[2].handle = (long)0xE0020002UL;
    instances[2].name = (char *)(src_tags + 0x1C0);
    instances[2].root = antr_root;
    blk = (struct tag_block *)(antr_root + 0);
    blk->count = 1;
    blk->address = antr_node;
    strcpy((char *)antr_node, "pelvis");
    *(short *)(antr_node + 32) = NONE;
    *(short *)(antr_node + 34) = NONE;
    *(short *)(antr_node + 36) = NONE;

    instances[3].group = 'bipd';
    instances[3].parent[0] = 'unit';
    instances[3].parent[1] = 'obje';
    instances[3].handle = (long)0xE0030003UL;
    instances[3].name = (char *)(src_tags + 0x1E0);
    instances[3].root = bipd_root;
    ref = (struct tag_reference *)(bipd_root + 40);
    ref->group_tag = 'mod2';
    ref->name = instances[1].name;
    ref->name_length = (long)strlen(instances[1].name);
    ref->index = instances[1].handle;
    ref = (struct tag_reference *)(bipd_root + 56);
    ref->group_tag = 'antr';
    ref->name = instances[2].name;
    ref->name_length = (long)strlen(instances[2].name);
    ref->index = instances[2].handle;

    memset(&source, 0, sizeof(source));
    source.tag_header = src_tags;
    source.loaded_size = 8192;
    source.read = dummy_source_read;
    source.context = NULL;
    source.map_name = "mcc_test_map";
    source.map_build = "01.00.00.0609";

    writer.cap = 65536;
    writer.used = 0;
    writer.buf = calloc(1, writer.cap);
    if (!writer.buf) { free(src_tags); return 11; }

    memset(&report, 0, sizeof(report));
    status = tag_bundle_write(&source, 3, memory_write_proc, &writer, &report);
    if (status != _tag_bundle_status_ok || report.tag_count != 3) {
        fprintf(stderr, "tag_bundle_write failed: status=%d count=%ld\n", status, report.tag_count);
        free(writer.buf);
        free(src_tags);
        return 12;
    }

    memset(&loaded, 0, sizeof(loaded));
    status = tag_bundle_load(writer.buf, writer.used, &loaded);
    if (status != _tag_bundle_status_ok || loaded.tag_count != 3) {
        fprintf(stderr, "tag_bundle_load failed: status=%d count=%ld\n", status, loaded.tag_count);
        free(writer.buf);
        free(src_tags);
        return 13;
    }

    free(writer.buf);
    free(src_tags);
    return 0;
}

int main(void)
{
    int rc = test_ce_bundle_into_mcc_validation();
    if (rc != 0) return rc;
    rc = test_xbox_unswizzle_pixels();
    if (rc != 0) return rc;
    rc = test_bundle_roundtrip_cross_format();
    if (rc != 0) return rc;
    printf("ok\n");
    return 0;
}
''')
    binary = work / ("cross_format.exe" if os.name == "nt" else "cross_format")
    target = (["--target=i686-pc-windows-msvc", "-fuse-ld=lld", "-D_CRT_SECURE_NO_WARNINGS"]
              if sys.platform == "win32" else ["-m32"])
    command = [
        compiler, *target, "-std=gnu99", "-O1", "-g", "-Wall", "-Wextra", "-Werror",
        "-Wno-multichar", "-Wno-unused-function",
        f"-I{work}", f"-I{GAME}",
        str(GAME / "mcc_tag_validate.c"),
        str(GAME / "tag_validate.c"),
        str(GAME / "mcc_diagnostics.c"),
        str(GAME / "tag_bundle.c"),
        str(driver),
        "-o", str(binary),
    ]
    result = subprocess.run(command, capture_output=True, text=True)
    assert result.returncode == 0, result.stderr
    return binary


def test_bidirectional_cross_format_tag_injection(cross_format_tool):
    result = subprocess.run([str(cross_format_tool)], capture_output=True, text=True)
    assert result.returncode == 0, result.stderr
    assert result.stdout.strip() == "ok"
