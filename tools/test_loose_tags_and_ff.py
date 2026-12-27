"""M1 regression tests for:
1. Faber_data/ unification & OpenCE Forge/ legacy migration
2. Loose Blam & .ocetags 3-layer deduplication (resource_maps.idx, shared_assets.bin + GC)
3. Option B pending check / sync & Option A selective consume-and-delete
4. RESET LOOSE TAGS cache clearing
5. struct game_variant_options v3 (0x78 = 120B), v2->v3 upgrade, and loadout presets 0..5
"""

import os
from pathlib import Path
import shutil
import struct
import subprocess
import sys
import tempfile

import pytest

ROOT = Path(__file__).resolve().parents[1]

SOURCE_INCLUDE_DIRS = [
    "source",
    "source/main",
    "source/cseries",
    "source/sound",
    "source/bink",
    "source/saved films",
    "source/saved games",
    "source/cache",
    "source/units",
    "source/text",
    "source/tag_files",
    "source/structures",
    "source/shell",
    "source/shaders",
    "source/scenario",
    "source/render",
    "source/rasterizer",
    "source/physics",
    "source/objects",
    "source/objects/widgets",
    "source/networking",
    "source/models",
    "source/memory",
    "source/memory/zlib",
    "source/math",
    "source/tool",
    "source/items",
    "source/interface",
    "source/input",
    "source/hs",
    "source/game",
    "source/effects",
    "source/editor",
    "source/dialogs",
    "source/devices",
    "source/cutscene",
    "source/camera",
    "source/bungie_net",
    "source/bitmaps",
    "source/ai",
]

TEST_DRIVER_C = r"""
#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <stdint.h>
#include <stddef.h>

#include "forge_loose_tags.h"

/* ---------- Minimal Halo/Win32 runtime stubs for forge_loose_tags.o ---------- */

void *csmemset(void *dst, long c, unsigned long n) { return memset(dst, (int)c, (size_t)n); }
void *csmemcpy(void *dst, void const *src, unsigned long n) { return memcpy(dst, src, (size_t)n); }
int csmemcmp(void const *a, void const *b, unsigned long n) { return memcmp(a, b, (size_t)n); }
long csstrlen(char const *s) { return s ? (long)strlen(s) : 0; }
int csstrcmp(char const *a, char const *b) { return strcmp(a, b); }
int csstrncmp(char const *a, char const *b, unsigned long n) { return strncmp(a, b, (size_t)n); }
char *csstrcpy(char *dst, char const *src) { return strcpy(dst, src); }

int __stdcall halo_xbox_CreateDirectoryA(LPCSTR lpPathName, LPSECURITY_ATTRIBUTES sa)
{
	return CreateDirectoryA(lpPathName, sa) ? 1 : 0;
}

HANDLE __stdcall halo_xbox_FindFirstFileA(LPCSTR lpFileName, LPWIN32_FIND_DATAA lpFindFileData)
{
	return FindFirstFileA(lpFileName, lpFindFileData);
}

int __stdcall halo_xbox_FindNextFileA(HANDLE hFindFile, LPWIN32_FIND_DATAA lpFindFileData)
{
	return FindNextFileA(hFindFile, lpFindFileData) ? 1 : 0;
}

int __stdcall halo_xbox_CloseHandle(HANDLE hObject)
{
	return FindClose(hObject) ? 1 : 0;
}

int __stdcall halo_xbox_GetFileAttributesExA(LPCSTR lpFileName, int fInfoLevelId, LPVOID lpFileInformation)
{
	return GetFileAttributesExA(lpFileName, (GET_FILEEX_INFO_LEVELS)fInfoLevelId, lpFileInformation) ? 1 : 0;
}

int __stdcall halo_xbox_RemoveDirectoryA(LPCSTR lpPathName)
{
	return RemoveDirectoryA(lpPathName) ? 1 : 0;
}

int halo_windows_rename(char const *old_path, char const *new_path)
{
	if (!old_path || !new_path)
		return -1;
	DeleteFileA(new_path);
	return MoveFileA(old_path, new_path) ? 0 : -1;
}

long tag_loaded(uint32_t group_tag, char const *name)
{
	(void)group_tag;
	(void)name;
	return -1;
}

void forge_evict_negative_dynamic_tag_cache(void)
{
}

struct test_tag_schema_field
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

struct test_tag_schema_definition
{
	char const *name;
	long size;
	struct test_tag_schema_field const *fields;
};

struct test_tag_schema_group
{
	unsigned long group_tag;
	unsigned long parent_group_tags[2];
	struct test_tag_schema_definition const *definition;
};

static unsigned long const k_ref_bitm_groups[2] = { 0x6269746Du /* 'bitm' */, 0 };
static struct test_tag_schema_field const k_scen_fields[2] = {
	{ 3 /* _tag_schema_reference */, 16, 1, 1, 40, 0, 0, 0, k_ref_bitm_groups, NULL, "model" },
	{ 11 /* _tag_schema_terminator */, 0, 0, 0, 0, 0, 0, 0, NULL, NULL, NULL }
};
static struct test_tag_schema_field const k_bitm_fields[1] = {
	{ 11 /* _tag_schema_terminator */, 0, 0, 0, 0, 0, 0, 0, NULL, NULL, NULL }
};
static struct test_tag_schema_definition const k_scen_def = { "scenery_definition", 508, k_scen_fields };
static struct test_tag_schema_definition const k_bitm_def = { "bitmap_group", 108, k_bitm_fields };
static struct test_tag_schema_group const k_scen_group = { 0x7363656Eu, { 0x6F626A65u, 0 }, &k_scen_def };
static struct test_tag_schema_group const k_bitm_group = { 0x6269746Du, { 0, 0 }, &k_bitm_def };

void forge_runtime_reload_catalogs(void) {}
struct tag_schema_group const *forge_runtime_schema_group_get(uint32_t group_tag)
{
	if (group_tag == 0x7363656Eu) return (struct tag_schema_group const *)&k_scen_group;
	if (group_tag == 0x6269746Du) return (struct tag_schema_group const *)&k_bitm_group;
	return NULL;
}

void forge_make_safe_ocetags_stem(uint32_t grp, char const *tag_path, char *out_stem, size_t out_sz)
{
	size_t i = 0;
	(void)grp;
	if (!out_stem || out_sz == 0)
		return;
	for (; tag_path && tag_path[i] && i + 1 < out_sz; i++)
	{
		char c = tag_path[i];
		out_stem[i] = ((c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') || (c >= '0' && c <= '9') || c == '_' || c == '-') ? c : '_';
	}
	out_stem[i] = '\0';
}

int forge_compress_ocetags_buffer_to_file(char const *out_path, uint8_t const *raw_buf, size_t raw_len)
{
	FILE *fp = fopen(out_path, "wb");
	size_t w;
	if (!fp) return 0;
	w = fwrite(raw_buf, 1, raw_len, fp);
	fclose(fp);
	return w == raw_len ? 1 : 0;
}

uint8_t *forge_read_and_decompress_ocetags_file(char const *path, size_t *out_len, int *out_was_compressed)
{
	FILE *fp = fopen(path, "rb");
	long sz;
	uint8_t *buf;
	if (out_was_compressed) *out_was_compressed = 0;
	if (!fp) return NULL;
	fseek(fp, 0, SEEK_END);
	sz = ftell(fp);
	fseek(fp, 0, SEEK_SET);
	if (sz <= 0) { fclose(fp); return NULL; }
	buf = (uint8_t *)malloc((size_t)sz + 1u);
	if (!buf) { fclose(fp); return NULL; }
	fread(buf, 1, (size_t)sz, fp);
	buf[sz] = '\0';
	fclose(fp);
	if (out_len) *out_len = (size_t)sz;
	return buf;
}

uint32_t forge_ocetags_group_str_to_fourcc(char const *s)
{
	if (!s || strlen(s) < 4) return 0;
	return ((uint32_t)(uint8_t)s[0] << 24) | ((uint32_t)(uint8_t)s[1] << 16) |
	       ((uint32_t)(uint8_t)s[2] << 8)  | ((uint32_t)(uint8_t)s[3]);
}

int forge_ocetags_json_find_key_range(char const *json, size_t s, size_t e, char const *key, size_t *out_val_pos)
{
	char pat[128];
	char const *found;
	size_t idx;
	snprintf(pat, sizeof(pat), "\"%s\"", key);
	for (idx = s; idx + strlen(pat) < e; idx++)
	{
		if (memcmp(json + idx, pat, strlen(pat)) == 0)
		{
			size_t p = idx + strlen(pat);
			while (p < e && (json[p] == ' ' || json[p] == '\t' || json[p] == '\r' || json[p] == '\n')) p++;
			if (p < e && json[p] == ':')
			{
				p++;
				while (p < e && (json[p] == ' ' || json[p] == '\t' || json[p] == '\r' || json[p] == '\n')) p++;
				if (out_val_pos) *out_val_pos = p;
				return 1;
			}
		}
	}
	(void)found;
	return 0;
}

int forge_ocetags_json_skip_value(char const *json, size_t pos, size_t end, size_t *out_next)
{
	size_t p = pos;
	int depth = 0;
	int in_str = 0;
	if (p >= end) return 0;
	if (json[p] == '"')
	{
		p++;
		while (p < end)
		{
			if (json[p] == '\\' && p + 1 < end) { p += 2; continue; }
			if (json[p] == '"') { *out_next = p + 1; return 1; }
			p++;
		}
		return 0;
	}
	if (json[p] == '{' || json[p] == '[')
	{
		char open = json[p], close = (open == '{') ? '}' : ']';
		depth = 1;
		p++;
		while (p < end && depth > 0)
		{
			if (json[p] == '"' && !in_str) in_str = 1;
			else if (json[p] == '"' && in_str && json[p - 1] != '\\') in_str = 0;
			else if (!in_str)
			{
				if (json[p] == open) depth++;
				else if (json[p] == close) depth--;
			}
			p++;
		}
		*out_next = p;
		return depth == 0;
	}
	while (p < end && json[p] != ',' && json[p] != '}' && json[p] != ']') p++;
	*out_next = p;
	return 1;
}

int forge_ocetags_json_get_str(char const *json, size_t s, size_t e, char const *key, char *out, size_t out_sz)
{
	size_t vp = 0, ve = 0, len;
	if (!forge_ocetags_json_find_key_range(json, s, e, key, &vp)) return 0;
	if (vp >= e || json[vp] != '"') return 0;
	if (!forge_ocetags_json_skip_value(json, vp, e, &ve)) return 0;
	len = (ve - 1) - (vp + 1);
	if (len >= out_sz) len = out_sz - 1;
	memcpy(out, json + vp + 1, len);
	out[len] = '\0';
	return 1;
}

int forge_ocetags_json_get_u32(char const *json, size_t s, size_t e, char const *key, uint32_t *out)
{
	size_t vp = 0;
	if (!forge_ocetags_json_find_key_range(json, s, e, key, &vp)) return 0;
	if (out) *out = (uint32_t)strtoul(json + vp, NULL, 10);
	return 1;
}

static int b64_val(char c)
{
	if (c >= 'A' && c <= 'Z') return c - 'A';
	if (c >= 'a' && c <= 'z') return c - 'a' + 26;
	if (c >= '0' && c <= '9') return c - '0' + 52;
	if (c == '+') return 62;
	if (c == '/') return 63;
	return -1;
}

uint8_t *forge_ocetags_json_decode_base64_key(char const *json, size_t s, size_t e, char const *key, size_t *out_len)
{
	size_t vp = 0, ve = 0, slen;
	uint8_t *out;
	size_t o = 0, i;
	if (!forge_ocetags_json_find_key_range(json, s, e, key, &vp) || json[vp] != '"') return NULL;
	if (!forge_ocetags_json_skip_value(json, vp, e, &ve)) return NULL;
	slen = (ve - 1) - (vp + 1);
	out = (uint8_t *)malloc((slen * 3u) / 4u + 4u);
	if (!out) return NULL;
	for (i = vp + 1; i + 3 < ve - 1; i += 4)
	{
		int v0 = b64_val(json[i]), v1 = b64_val(json[i + 1]);
		int v2 = json[i + 2] == '=' ? 0 : b64_val(json[i + 2]);
		int v3 = json[i + 3] == '=' ? 0 : b64_val(json[i + 3]);
		uint32_t tri = ((uint32_t)v0 << 18) | ((uint32_t)v1 << 12) | ((uint32_t)v2 << 6) | (uint32_t)v3;
		out[o++] = (uint8_t)((tri >> 16) & 0xFF);
		if (json[i + 2] != '=') out[o++] = (uint8_t)((tri >> 8) & 0xFF);
		if (json[i + 3] != '=') out[o++] = (uint8_t)(tri & 0xFF);
	}
	if (out_len) *out_len = o;
	return out;
}

/* ---------- Legacy folder migration copy (exact logic from forge_runtime_tags.c) ---------- */
static void test_migrate_dir_recursive(char const *src_dir, char const *dst_dir)
{
	char pat[512];
	WIN32_FIND_DATAA fd;
	HANDLE h;
	CreateDirectoryA(dst_dir, NULL);
	snprintf(pat, sizeof(pat), "%s\\*", src_dir);
	h = FindFirstFileA(pat, &fd);
	if (h != INVALID_HANDLE_VALUE)
	{
		do
		{
			char s_sub[512], d_sub[512];
			if (strcmp(fd.cFileName, ".") == 0 || strcmp(fd.cFileName, "..") == 0)
				continue;
			snprintf(s_sub, sizeof(s_sub), "%s\\%s", src_dir, fd.cFileName);
			snprintf(d_sub, sizeof(d_sub), "%s\\%s", dst_dir, fd.cFileName);
			if (fd.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY)
			{
				test_migrate_dir_recursive(s_sub, d_sub);
				RemoveDirectoryA(s_sub);
			}
			else
			{
				DWORD dst_attr = GetFileAttributesA(d_sub);
				if (dst_attr == INVALID_FILE_ATTRIBUTES)
				{
					if (!MoveFileA(s_sub, d_sub))
					{
						if (CopyFileA(s_sub, d_sub, TRUE))
							DeleteFileA(s_sub);
					}
				}
				else
				{
					DeleteFileA(s_sub);
				}
			}
		} while (FindNextFileA(h, &fd));
		FindClose(h);
	}
	RemoveDirectoryA(src_dir);
}

#define ASSERT_TRUE(cond, msg) do { if (!(cond)) { fprintf(stderr, "FAIL: %s (line %d)\n", (msg), __LINE__); return 1; } } while (0)

int main(void)
{
	/* 1. Test legacy OpenCE Forge/ -> Faber_data/ migration */
	{
		DWORD a;
		ASSERT_TRUE(GetFileAttributesA("OpenCE Forge") != INVALID_FILE_ATTRIBUTES, "precondition OpenCE Forge exists");
		CreateDirectoryA("Faber_data", NULL);
		test_migrate_dir_recursive("OpenCE Forge", "Faber_data");
		a = GetFileAttributesA("OpenCE Forge");
		ASSERT_TRUE(a == INVALID_FILE_ATTRIBUTES, "OpenCE Forge folder removed after migration");
		ASSERT_TRUE(GetFileAttributesA("Faber_data\\migrated_note.txt") != INVALID_FILE_ATTRIBUTES, "Faber_data/migrated_note.txt exists");
	}

	/* 2. Test Layer 1 resource_maps.idx against synthetic custom_maps/bitmaps.map & sounds.map */
	{
		int mt = 0;
		uint32_t idx = 0, off = 0, sz = 0;
		uint8_t *read_back = NULL;
		size_t read_len = 0;
		int ok = forge_resource_map_build_index(1);
		ASSERT_TRUE(ok == 1, "forge_resource_map_build_index succeeded");
		ASSERT_TRUE(forge_resource_map_lookup('bitm', "weapons\\test\\test_bmp", 1, &mt, &idx, &off, &sz), "resource map bitmaps lookup hit");
		ASSERT_TRUE(mt == FORGE_RES_MAP_BITMAPS && sz == 16u, "resource map bitmap size match");
		ASSERT_TRUE(forge_resource_map_read_bytes(mt, off, sz, &read_back, &read_len) && read_len == 16u, "resource map payload readable");
		free(read_back);
	}

	/* 3. Test Layer 2 shared_assets.bin deduplication + GC */
	{
		uint8_t blob1[64], blob2[64];
		char sha1[65], sha2[65];
		uint64_t off1 = 0, off2 = 0;
		uint32_t sz1 = 0, sz2 = 0;
		int dedup1 = -1, dedup2 = -1;
		int i;
		for (i = 0; i < 64; i++) blob1[i] = (uint8_t)(i * 3 + 7);
		memcpy(blob2, blob1, 64);
		ASSERT_TRUE(forge_shared_assets_put(FORGE_ASSET_KIND_BITMAP_PIXELS, blob1, sizeof(blob1), sha1, &off1, &sz1, &dedup1), "put blob1");
		ASSERT_TRUE(dedup1 == 0, "first put was_dedup == 0");
		ASSERT_TRUE(forge_shared_assets_put(FORGE_ASSET_KIND_BITMAP_PIXELS, blob2, sizeof(blob2), sha2, &off2, &sz2, &dedup2), "put duplicate blob2");
		ASSERT_TRUE(dedup2 == 1 && strcmp(sha1, sha2) == 0 && off1 == off2, "second put was_dedup == 1 at identical SHA-256 & offset");
		ASSERT_TRUE(forge_shared_assets_gc() == 1, "GC ran cleanly");
	}

	/* 4. Test Option B (pending detection + sync) and Option A (selective consume-and-delete) */
	{
		struct forge_loose_sync_summary sum;
		int synced;
		FILE *mfp;
		char line[512];
		int saw_custom_c = 0;
		memset(&sum, 0, sizeof(sum));
		ASSERT_TRUE(forge_loose_tags_has_pending_sources() == 1, "pending sources detected in Faber_data/custom_tags");
		synced = forge_loose_tags_sync(0, &sum);
		fprintf(stderr, "SYNC SUMMARY: found=%d ok=%d fail=%d del=%d pres=%d res=%d dedup=%d dirs=%d\n",
			sum.roots_found, sum.roots_succeeded, sum.roots_failed, sum.files_deleted, sum.files_preserved, sum.res_map_hits, sum.shared_dedup_hits, sum.dirs_pruned);
		{
			FILE *rfp = fopen("Faber_data\\cached_tags\\sync_report.log", "r");
			char rbuf[512];
			while (rfp && fgets(rbuf, sizeof(rbuf), rfp)) fprintf(stderr, "REPORT: %s", rbuf);
			if (rfp) fclose(rfp);
		}
		ASSERT_TRUE(synced == 1, "forge_loose_tags_sync succeeded");
		ASSERT_TRUE(sum.roots_succeeded >= 2, "at least 2 roots succeeded (.scenery + .ocetags)");
		ASSERT_TRUE(sum.roots_failed >= 1, "broken root tag failed cleanly as expected");
		ASSERT_TRUE(sum.files_deleted >= 2, "succeeded root + dep deleted under Option A");
		ASSERT_TRUE(sum.files_preserved >= 2, "broken root + README.txt preserved under Option A");
		ASSERT_TRUE(GetFileAttributesA("Faber_data\\custom_tags\\valid_pack\\crate.scenery") == INVALID_FILE_ATTRIBUTES, "succeeded crate.scenery deleted");
		ASSERT_TRUE(GetFileAttributesA("Faber_data\\custom_tags\\valid_pack\\crate.bitmap") == INVALID_FILE_ATTRIBUTES, "succeeded crate.bitmap deleted");
		ASSERT_TRUE(GetFileAttributesA("Faber_data\\custom_tags\\valid_pack") == INVALID_FILE_ATTRIBUTES, "empty valid_pack dir pruned");
		ASSERT_TRUE(GetFileAttributesA("Faber_data\\custom_tags\\broken_root.scenery") != INVALID_FILE_ATTRIBUTES, "broken_root.scenery preserved");
		ASSERT_TRUE(GetFileAttributesA("Faber_data\\custom_tags\\README.txt") != INVALID_FILE_ATTRIBUTES, "unreferenced README.txt preserved");
		ASSERT_TRUE(GetFileAttributesA("Faber_data\\cached_tags\\sync_report.log") != INVALID_FILE_ATTRIBUTES, "sync_report.log generated");

		mfp = fopen("Faber_data\\cached_tags\\loose_manifest.txt", "r");
		ASSERT_TRUE(mfp != NULL, "loose_manifest.txt created");
		while (fgets(line, sizeof(line), mfp))
		{
			if (strstr(line, "valid_pack") || strstr(line, "test_oce"))
				saw_custom_c = 1;
		}
		fclose(mfp);
		ASSERT_TRUE(saw_custom_c == 1, "loose_manifest.txt lists synced [C] tags");
	}

	/* 5. Test RESET LOOSE TAGS */
	{
		ASSERT_TRUE(forge_reset_loose_tags_cache() == 1, "forge_reset_loose_tags_cache succeeded");
		ASSERT_TRUE(GetFileAttributesA("Faber_data\\cached_tags\\loose_manifest.txt") == INVALID_FILE_ATTRIBUTES, "loose_manifest.txt removed");
		ASSERT_TRUE(GetFileAttributesA("Faber_data\\custom_tags\\README.txt") != INVALID_FILE_ATTRIBUTES, "custom_tags/ untouched by reset");
		ASSERT_TRUE(GetFileAttributesA("Faber_data\\cached_tags\\installed_tags\\keep_me.txt") != INVALID_FILE_ATTRIBUTES, "installed_tags/ untouched by reset");
	}

	printf("ALL LOOSE TAGS + MIGRATION CHECKS PASSED\n");
	return 0;
}
"""


ABI_DRIVER_C = r"""
#include <stdio.h>
#include <stddef.h>
#include <string.h>

#include "cseries/cseries.h"
#include "halo_port_limits.h"
#include "halo_firefight.h"
#include "game/game_engine.h"

#define ASSERT_EQ(a, b, msg) do { if ((a) != (b)) { fprintf(stderr, "FAIL: %s (got %ld expected %ld)\n", (msg), (long)(a), (long)(b)); return 1; } } while (0)

void *csmemset(void *dst, long c, unsigned long n)
{
	unsigned char *p = (unsigned char *)dst;
	unsigned long i;
	for (i = 0; i < n; i++) p[i] = (unsigned char)c;
	return dst;
}

int main(void)
{
	struct game_variant_options opts;
	ASSERT_EQ(sizeof(struct game_variant_options), 0x78, "sizeof(game_variant_options) == 0x78 (120B)");
	ASSERT_EQ(GAME_VARIANT_OPTIONS_V2_SIZE, 0x58, "GAME_VARIANT_OPTIONS_V2_SIZE == 0x58");
	ASSERT_EQ(HALO_PORT_NETWORK_GAME_LOCAL_DATA_OFFSET - HALO_PORT_NETWORK_GAME_PLAYERS_END, 0x82, "network game local data offset +0x82");
	ASSERT_EQ(NUMBER_OF_BUILT_IN_FIREFIGHT_PROFILES, 15, "15 built-in M1-M4 Firefight profiles");

	memset(&opts, 0, sizeof(opts));
	opts.firefight_player_faction_mode = _firefight_loadout_fiesta; /* 5 */
	opts.firefight_round_1_vehicle = _ff_round_veh_rocket_warthog;
	opts.firefight_bonus_duration_sec = 90;
	ASSERT_EQ(opts.firefight_player_faction_mode, 5, "preset 5 fits without truncation");
	ASSERT_EQ(opts.firefight_round_1_vehicle, 2, "round_1_vehicle stored cleanly");
	ASSERT_EQ(opts.firefight_bonus_duration_sec, 90, "bonus_duration_sec stored cleanly");
	printf("ABI v3 0x78 CHECKS PASSED\n");
	return 0;
}
"""


def _be32(v):
    return struct.pack(">I", v)


def _be16(v):
    return struct.pack(">H", v)


def _le32(v):
    return struct.pack("<I", v)


def write_synthetic_blam_tag(path: Path, group_fourcc: str, body: bytes):
    """Build valid 64-byte big-endian Halo 1 HEK Blam tag header + body."""
    path.parent.mkdir(parents=True, exist_ok=True)
    hdr = bytearray(64)
    hdr[0x24:0x28] = group_fourcc.encode("latin-1")
    struct.pack_into(">I", hdr, 0x28, 0)         # crc
    struct.pack_into(">I", hdr, 0x2C, 64)        # header size
    struct.pack_into(">h", hdr, 0x36, 1)         # version
    hdr[0x3C:0x40] = b"blam"                     # engine id
    path.write_bytes(bytes(hdr) + body)


def write_synthetic_resource_map(path: Path, map_type: int, entries: list):
    """entries = [(name, payload_bytes)] -> Halo CE bitmaps.map/sounds.map binary layout."""
    path.parent.mkdir(parents=True, exist_ok=True)
    # Minimal resource map header: [u32 type][u32 names_offset][u32 items_offset][u32 count]
    names_blob = bytearray()
    payload_blob = bytearray()
    items = []
    header_size = 16
    for name, payload in entries:
        p_off = header_size + len(payload_blob)
        payload_blob += payload
        n_off = len(names_blob)
        names_blob += name.encode("latin-1") + b"\x00"
        items.append((n_off, len(payload), p_off))
    names_offset = header_size + len(payload_blob)
    items_offset = names_offset + len(names_blob)
    out = bytearray()
    out += _le32(map_type) + _le32(names_offset) + _le32(items_offset) + _le32(len(entries))
    out += payload_blob
    out += names_blob
    for n_off, p_sz, p_off in items:
        out += _le32(n_off) + _le32(p_sz) + _le32(p_off)
    path.write_bytes(bytes(out))


def build_and_run_driver(work_dir: Path, source_files: list, extra_defines: list, exe_name: str):
    os.environ["PATH"] = r"C:\Program Files\LLVM\bin;" + os.environ.get("PATH", "")
    halo_cflags = [
        "clang",
        "--target=i686-pc-windows-msvc",
        "-fuse-ld=lld",
        "-fms-extensions",
        "-fcommon",
        "-fwrapv",
        "-std=gnu89",
        "-w",
        "-D_USE_32BIT_TIME_T",
        "-D_CRT_SECURE_NO_WARNINGS",
        "-D_CRT_NONSTDC_NO_WARNINGS",
        "-I", str(ROOT / "port/windows/include/crt"),
        "-I", str(ROOT / "port/windows/include"),
        "-iquote", str(ROOT / "port/linux/include"),
        "-iquote", str(ROOT / "port/linux/game"),
        "-I", str(ROOT / "port/include/xdk"),
        "-I", str(ROOT / "port/forge/include"),
        "-I", str(ROOT / "port/third_party/zlib"),
        *[f"-I{ROOT / d}" for d in SOURCE_INCLUDE_DIRS],
        "-idirafter", str(ROOT / "port/windows/include/posix"),
        "-DDEBUG",
        "-Dxbox",
        *extra_defines,
    ]
    plain_win32_cflags = [
        "clang",
        "--target=i686-pc-windows-msvc",
        "-fuse-ld=lld",
        "-std=gnu89",
        "-w",
        "-D_CRT_SECURE_NO_WARNINGS",
        "-I", str(ROOT / "port/forge/include"),
        *extra_defines,
    ]
    objs = []
    for idx, (src, use_prefix) in enumerate(source_files):
        obj = work_dir / f"obj_{idx}_{src.stem}.o"
        if use_prefix:
            cmd = [
                *halo_cflags,
                "-include", str(ROOT / "port/windows/include/halo_windows_prefix.h"),
                "-include", str(ROOT / "build/windows/halo_msvc_tags.h"),
                "-c", str(src), "-o", str(obj),
            ]
        else:
            cmd = [*plain_win32_cflags, "-c", str(src), "-o", str(obj)]
        res = subprocess.run(cmd, text=True, capture_output=True)
        assert res.returncode == 0, f"compile failed for {src}:\n{res.stderr}\n{res.stdout}"
        objs.append(str(obj))

    exe = work_dir / exe_name
    link_cmd = ["clang", "--target=i686-pc-windows-msvc", "-fuse-ld=lld", *objs, "-o", str(exe)]
    res = subprocess.run(link_cmd, text=True, capture_output=True)
    assert res.returncode == 0, f"link failed:\n{res.stderr}\n{res.stdout}"
    run_res = subprocess.run([str(exe)], cwd=str(work_dir), text=True, capture_output=True)
    assert run_res.returncode == 0, f"test binary failed ({run_res.returncode}):\n{run_res.stdout}\n{run_res.stderr}"
    return run_res.stdout


def test_loose_tags_migration_and_dedup():
    with tempfile.TemporaryDirectory() as tmp:
        w = Path(tmp)
        # Setup legacy OpenCE Forge/
        (w / "OpenCE Forge").mkdir()
        (w / "OpenCE Forge/migrated_note.txt").write_text("legacy", encoding="utf-8")

        # Setup Faber_data/installed_tags/keep_me.txt (must survive reset)
        (w / "Faber_data/cached_tags/installed_tags").mkdir(parents=True)
        (w / "Faber_data/cached_tags/installed_tags/keep_me.txt").write_text("keep", encoding="utf-8")

        # Setup synthetic custom_maps/bitmaps.map
        write_synthetic_resource_map(
            w / "custom_maps/bitmaps.map",
            1,
            [("weapons\\test\\test_bmp__pixels", b"PIXEL_16_BYTES!!")],
        )
        write_synthetic_resource_map(w / "custom_maps/sounds.map", 2, [])
        write_synthetic_resource_map(w / "custom_maps/loc.map", 3, [])

        # Setup Faber_data/custom_tags/: valid_pack/{crate.scenery, crate.bitmap}, broken_root.scenery, README.txt, test_oce.ocetags
        vp = w / "Faber_data/custom_tags/valid_pack"
        vp.mkdir(parents=True)

        # crate.bitmap: minimal bitmap_group (0x6C bytes) with 0 sequences, 0 bitmaps -> valid minimal tag
        write_synthetic_blam_tag(vp / "crate.bitmap", "bitm", b"\x00" * 108)

        # crate.scenery: 508-byte object_definition referencing valid_pack\crate.bitmap at offset 40
        scen_body = bytearray(508)
        dep_str = b"valid_pack\\crate"
        scen_body[40:44] = b"bitm"
        struct.pack_into(">I", scen_body, 48, len(dep_str))
        write_synthetic_blam_tag(vp / "crate.scenery", "scen", bytes(scen_body) + dep_str + b"\x00")
        # Also write crate.bitmap reference in a broken root with truncated body (< 64 bytes -> fails parser -> Option A preserves it!)
        (w / "Faber_data/custom_tags/broken_root.scenery").write_bytes(b"SHORT_CORRUPT")
        (w / "Faber_data/custom_tags/README.txt").write_text("Keep unreferenced docs", encoding="utf-8")

        # Minimal valid .ocetags JSON
        (w / "Faber_data/custom_tags/test_oce.ocetags").write_text(
            '{\n  "formatVersion": 5,\n  "itemName": "Test OCE Scenery",\n  "tags": [\n'
            '    { "group": "scen", "path": "custom\\\\test_oce", "originalIndex": 0, "data": "AAAA" }\n'
            "  ]\n}\n",
            encoding="utf-8",
        )

        driver = w / "driver_loose.c"
        driver.write_text(TEST_DRIVER_C, encoding="utf-8")
        out = build_and_run_driver(
            w,
            [
                (ROOT / "port/forge/src/forge_loose_tags.c", True),
                (driver, False),
            ],
            [],
            "test_loose.exe",
        )
        assert "ALL LOOSE TAGS + MIGRATION CHECKS PASSED" in out


def test_variant_options_v3_abi():
    with tempfile.TemporaryDirectory() as tmp:
        w = Path(tmp)
        driver = w / "driver_abi.c"
        driver.write_text(ABI_DRIVER_C, encoding="utf-8")
        out = build_and_run_driver(
            w,
            [(driver, True)],
            [],
            "test_abi.exe",
        )
        assert "ABI v3 0x78 CHECKS PASSED" in out


def test_firefight_7page_menu_and_profiles():
    import re
    import xml.etree.ElementTree as ET

    strings_path = ROOT / "port/assets/menus/ce/strings.xml"
    xml_path = ROOT / "port/assets/menus/ce/main_menu.settings_select.multiplayer_setup.playlist_edit.game_type_select.xml"
    menu_c = (ROOT / "port/linux/game/menu_functions.c").read_text(encoding="utf-8")
    playlist_c = (ROOT / "source/saved games/playlist_profile.c").read_text(encoding="utf-8")

    m_pages = re.search(r"#define FF_SETTINGS_PAGE_COUNT\s+(\d+)", menu_c)
    m_guard = re.search(r"#define FF_UNIT_GUARD_HELP_STRING_INDEX\s+(\d+)", menu_c)
    assert m_pages and int(m_pages.group(1)) == 7
    assert m_guard and int(m_guard.group(1)) == 262

    tree_s = ET.parse(strings_path)
    strings_map = {
        s.attrib["name"]: [el.attrib["text"] for el in s.findall("string")]
        for s in tree_s.findall(".//strings")
    }
    prefix = "main_menu/settings_select/multiplayer_setup/playlist_edit/firefight_edit"
    assert len(strings_map[f"{prefix}/var_ff_page"]) == 7
    assert len(strings_map[f"{prefix}/firefight_labels"]) == 68
    assert len(strings_map[f"{prefix}/cap_firefight"]) == 263
    assert "CANNOT DISABLE ALL ENEMY TYPES" in strings_map[f"{prefix}/cap_firefight"][262]

    tree_w = ET.parse(xml_path)
    widgets = {w.attrib["name"]: w for w in tree_w.findall(".//widget")}
    ff_menu = widgets[f"{prefix}/firefight_options_menu"]
    spinner_total = 0
    for ch in ff_menu.findall("child"):
        rname = ch.attrib["widget"]
        base = rname.split("/")[-1]
        assert len(base) <= 31, f"widget name too long (>31): {base}"
        rw = widgets.get(rname)
        assert rw is not None
        if not base.startswith("op_ff"):
            continue
        if base.startswith("op_ff5_") or base.startswith("op_ff6_"):
            assert rw.attrib.get("color") == "#FF2896FF"
            assert rw.attrib.get("bitmap") == "bitmaps/option_bkds"
        for rch in rw.findall("child"):
            cw = widgets.get(rch.attrib["widget"])
            assert cw is not None
            cbase = cw.attrib["name"].split("/")[-1]
            assert len(cbase) <= 31, f"child widget name too long (>31): {cbase}"
            if cw.attrib.get("type") == "spinner":
                spinner_total += len(strings_map[cw.attrib["string_list"]])
    assert spinner_total == 262

    expected_builders = [
        "build_game_variant_firefight",
        "build_game_variant_generator_defense",
        "build_game_variant_gruntpocalypse",
        "build_game_variant_rocketfight",
        "build_game_variant_floodfight",
        "build_game_variant_mythic_firefight",
        "build_game_variant_sniperfight",
        "build_game_variant_fiesta_fight",
        "build_game_variant_boss_rush",
        "build_game_variant_low_g_chaos",
        "build_game_variant_ff_koth",
        "build_game_variant_ff_requisition",
        "build_game_variant_ff_escalation",
        "build_game_variant_ff_versus",
        "build_game_variant_ff_director",
    ]
    for sym in expected_builders:
        assert sym in playlist_c, f"Missing built-in Firefight profile builder: {sym}"


def test_windows_release_packaging_and_legacy_cleanup():
    pkg_dir = ROOT / "build/windows"
    assert (pkg_dir / "FaberCE.exe").is_file()
    assert (pkg_dir / "SDL3.dll").is_file()
    assert (pkg_dir / "Faber_data").is_dir()
    assert not (pkg_dir / "OpenCE Forge").exists()
    for rel in [
        "Faber_data/ui/radial/radial_ring_9.png",
        "Faber_data/ui/radial/radial_ring_11.png",
        "Faber_data/ui/radial/icon_firefight.png",
        "brokers.txt",
        "masters.txt",
        "README.md",
        "LICENSE.txt",
    ]:
        assert (pkg_dir / rel).exists(), f"Missing release file: {rel}"


def test_v2131_bug_sweep_guards():
    eng_h = (ROOT / "port/forge/include/forge_engine.h").read_text(encoding="utf-8")
    from faberce_bump import read_forge_version
    assert f'#define FORGE_VERSION_STRING "{read_forge_version()}"' in eng_h

    hud_c = (ROOT / "port/linux/game/firefight_hud.c").read_text(encoding="utf-8")
    for tok in ("console_is_active()", "network_chat_is_text_typing()", "ui_widgets_active()", "scroll_top"):
        assert tok in hud_c, f"Missing HUD guard/polish token: {tok}"
    assert "0x602896FF" not in hud_c

    net_c = (ROOT / "port/linux/game/firefight_network.c").read_text(encoding="utf-8")
    dir_section = net_c[net_c.index('"!FFDIR:"'):]
    assert "distributed_machine_has_player" in dir_section

    gen_c = (ROOT / "port/linux/game/firefight_generators.c").read_text(encoding="utf-8")
    assert "_ff_trig_cond_generator_lost" in gen_c


def test_v2140_cosmetics_and_fixes_guards():
    lights_c = (ROOT / "source/objects/object_lights.c").read_text(encoding="utf-8")
    assert "datum_try_and_get(light_data, light_index)" in lights_c
    assert "_object_has_attached_lights_bit" in lights_c
    assert "scene_point_light_count" in lights_c

    objects_c = (ROOT / "source/objects/objects.c").read_text(encoding="utf-8")
    assert "_object_attachment_type_light" in objects_c

    main_c = (ROOT / "source/main/main.c").read_text(encoding="utf-8")
    assert "HALO_EDITOR_BRIDGE_PORT" in main_c
    assert "HALO_BOTS" in main_c

    ff_h = (ROOT / "port/linux/include/halo_firefight.h").read_text(encoding="utf-8")
    assert "#define FIREFIGHT_EMBLEM_FOREGROUND_COUNT 196" in ff_h
    assert "#define FIREFIGHT_EMBLEM_HALO3_COUNT 47" in ff_h
    assert "#define FIREFIGHT_EMBLEM_HALO4_START 47" in ff_h
    assert "#define FIREFIGHT_EMBLEM_S2_START 164" in ff_h
    assert "#define FIREFIGHT_EMBLEM_BACKGROUND_COUNT 16" in ff_h
    assert "#define FIREFIGHT_NAMEPLATE_COUNT 84" in ff_h
    assert "#define FIREFIGHT_MASTERY_WEAPON_COUNT 10" in ff_h

    stats_c = (ROOT / "port/linux/game/firefight_stats.c").read_text(encoding="utf-8")
    assert "WEAPON_KILLS:" in stats_c
    assert r'\"weapon_kills\"' in stats_c

    menu_tags_c = (ROOT / "port/linux/game/menu_tags.c").read_text(encoding="utf-8")
    assert "always_hidden_profile_items" in menu_tags_c
    assert "name_profile_item" in menu_tags_c
    assert "color_profile_item" in menu_tags_c
    assert "top_row_bg" in menu_tags_c

    prof_xml = (ROOT / "port/assets/menus/ce/main_menu.player_profiles_select.xml").read_text(encoding="utf-8")
    assert "color_edit/color_right_pic" in prof_xml

    main_xml = (ROOT / "port/assets/menus/ce/main_menu.xml").read_text(encoding="utf-8")
    assert "main_menu/faber_logo" not in main_xml

    menu_fn_c = (ROOT / "port/linux/game/menu_functions.c").read_text(encoding="utf-8")
    assert "faber_logo" in menu_fn_c
    assert "emblem_saved" in menu_fn_c


def test_v2150_hd_ui_map_and_credits_guards():
    cache_win_c = (ROOT / "source/cache/cache_files_windows.c").read_text(encoding="utf-8")
    assert "MAIN_MENU_CACHE_FILE_MAXIMUM_SIZE = 0x08000000" in cache_win_c
    assert "memset(&blank_header, 0, sizeof(blank_header))" in cache_win_c

    ui_maps_c = (ROOT / "port/linux/game/ui_maps.c").read_text(encoding="utf-8")
    assert "#define XBOX_MAIN_MENU_CACHE_MAX_BYTES 0x08000000UL" in ui_maps_c
    assert "128 MB" in ui_maps_c
    assert "35 MB" not in ui_maps_c

    ui_widget_c = (ROOT / "source/interface/ui_widget.c").read_text(encoding="utf-8")
    assert "ui_widget_bitmap_use_hd_scaling" in ui_widget_c
    assert "_bitmap_group_ui_fit_bounds_bit" in ui_widget_c

    menu_files_c = (ROOT / "port/linux/src/menu_files.c").read_text(encoding="utf-8")
    assert "halo_menus_art_is_disk_override" in menu_files_c
    menu_tags_c = (ROOT / "port/linux/game/menu_tags.c").read_text(encoding="utf-8")
    assert "halo_menus_art_is_disk_override" in menu_tags_c
    assert '!strncmp(name, "main_menu/", 10)' in menu_tags_c

    hud_hires_c = (ROOT / "port/linux/src/hud_hires.c").read_text(encoding="utf-8")
    assert "hud_hires_asset_is_title" in hud_hires_c
    hud_hires_tags_c = (ROOT / "port/linux/game/hud_hires_tags.c").read_text(encoding="utf-8")
    assert "hud_hires_asset_is_title" in hud_hires_tags_c
    assert "ui_maps_use_map_style()" in hud_hires_tags_c

    assert (ROOT / "CREDITS.MD").is_file()
    win_build_py = (ROOT / "tools/windows_build.py").read_text(encoding="utf-8")
    assert '("CREDITS.MD", "CREDITS.MD")' in win_build_py


def test_v2160_profile_nameplate_skulls_and_spartan_guards():
    assert not (ROOT / "port/linux/game/hd_spartan_data.h").exists()
    ff_h = (ROOT / "port/linux/include/halo_firefight.h").read_text(encoding="utf-8")
    assert "firefight_draw_hd_spartan" not in ff_h
    assert "_ach_skull_collector," in ff_h
    assert "firefight_stats_nameplate_unlock_details(" in ff_h

    ff_hud_c = (ROOT / "port/linux/game/firefight_hud.c").read_text(encoding="utf-8")
    assert "firefight_draw_hd_spartan" not in ff_hud_c

    cfg_c = (ROOT / "port/linux/src/port_config.c").read_text(encoding="utf-8")
    assert '"display.nameplate_enabled"' in cfg_c
    assert '"display.nameplate_corner"' in cfg_c

    ce_dir = ROOT / "port/assets/menus/ce"
    for xml_p in ce_dir.glob("*.xml"):
        txt = xml_p.read_text(encoding="utf-8")
        assert '<child widget="main_menu/current_profile_name"' not in txt, f"Stray current_profile_name in {xml_p.name}"

    ui_widget_c = (ROOT / "source/interface/ui_widget.c").read_text(encoding="utf-8")
    assert "menu_functions_handle_pointer(&pointer)" in ui_widget_c

    menu_fn_c = (ROOT / "port/linux/game/menu_functions.c").read_text(encoding="utf-8")
    for tok in ("PROFILE_STEP_NAMEPLATE", "menu_chief_draw(", "menu_functions_handle_pointer", "skulls_get_unlock_info"):
        assert tok in menu_fn_c, f"Missing token {tok} in menu_functions.c"

    stats_c = (ROOT / "port/linux/game/firefight_stats.c").read_text(encoding="utf-8")
    assert '"skull_collector"' in stats_c
    assert 'L"HEADHUNTER"' in stats_c

    skulls_c = (ROOT / "port/linux/game/skulls.c").read_text(encoding="utf-8")
    assert "finding_random(0x5050UL)" in skulls_c
    assert "skulls_evaluate_deterministic_unlocks" in skulls_c
    assert "s_skull_unlock_rules[NUMBER_OF_SKULLS]" in skulls_c
    for cat, expected in [
        ("_skull_cat_starter", 1),
        ("_skull_cat_legendary_map", 10),
        ("_skull_cat_super_elite", 9),
        ("_skull_cat_firefight_set", 10),
        ("_skull_cat_milestone", 10),
    ]:
        # Count rule entries specifically inside s_skull_unlock_rules[]
        tbl_start = skulls_c.index("s_skull_unlock_rules[NUMBER_OF_SKULLS] =")
        tbl_end = skulls_c.index("};", tbl_start)
        tbl = skulls_c[tbl_start:tbl_end]
        assert tbl.count("{ " + cat + ",") == expected, f"Category {cat} count mismatch"

    cs_c = (ROOT / "port/linux/game/campaign_score.c").read_text(encoding="utf-8")
    assert "campaign_score_skulls_multiplier_for_set(" in cs_c


def test_v2170_social_events_armor_and_halostats_guards():
    forge_h = (ROOT / "port/forge/include/forge_engine.h").read_text(encoding="utf-8")
    from faberce_bump import read_forge_version
    assert f'#define FORGE_VERSION_STRING "{read_forge_version()}"' in forge_h

    ff_h = (ROOT / "port/linux/include/halo_firefight.h").read_text(encoding="utf-8")
    assert "#define FIREFIGHT_NAMEPLATE_COUNT 84" in ff_h
    assert "#define FIREFIGHT_NAMEPLATE_EVENT_START 56" in ff_h
    assert "#define FIREFIGHT_NAMEPLATE_FLAG_START 60" in ff_h

    for mod in ("faber_events.c", "faber_armor.c", "faber_social.c"):
        assert (ROOT / "port/linux/game" / mod).is_file(), f"Missing {mod}"

    menu_fn_c = (ROOT / "port/linux/game/menu_functions.c").read_text(encoding="utf-8")
    for tok in ("PROFILE_STEP_ARMOR", "faber_events_update", "faber_social_draw", "menu_chief_draw_loadout("):
        assert tok in menu_fn_c, f"Missing token {tok} in menu_functions.c"

    ro_c = (ROOT / "source/render/render_objects.c").read_text(encoding="utf-8")
    assert "faber_armor_render_override" in ro_c

    np_dir = ROOT / "Faber_data/cosmetics/nameplates"
    assert not list(np_dir.rglob("*.fnp")) if np_dir.is_dir() else True
    assert (ROOT / "Faber_data/cosmetics/armor_packs/README.txt").is_file()

    win_build_py = (ROOT / "tools/windows_build.py").read_text(encoding="utf-8")
    assert "Faber_data/cosmetics" in win_build_py


def test_v2180_security_gametypes_and_challenges_guards():
    forge_h = (ROOT / "port/forge/include/forge_engine.h").read_text(encoding="utf-8")
    from faberce_bump import read_forge_version
    assert f'#define FORGE_VERSION_STRING "{read_forge_version()}"' in forge_h

    ff_h = (ROOT / "port/linux/include/halo_firefight.h").read_text(encoding="utf-8")
    for tok in ("FIREFIGHT_MP_GAMETYPE_COUNT", "firefight_gametype_stats", "firefight_stats_build_signed_headers"):
        assert tok in ff_h, f"Missing {tok} in halo_firefight.h"

    ff_c = (ROOT / "port/linux/game/firefight_stats.c").read_text(encoding="utf-8")
    for tok in (
        "faber_hmac_sha256_hex",
        "session_is_tainted_for_competitive",
        "select_active_challenge_indices",
        "classify_mp_gametype_and_mods",
        "build_ranked_match_id",
        "firefight_stats_build_signed_headers",
    ):
        assert tok in ff_c, f"Missing {tok} in firefight_stats.c"

    soc_c = (ROOT / "port/linux/game/faber_social.c").read_text(encoding="utf-8")
    assert "firefight_stats_build_signed_headers" in soc_c

    web_root = next(
        (
            c
            for c in (
                ROOT.parent.parent / "FaberOnline" / "FaberOnline - Testing" / "web" / "faberlive",
                ROOT.parent.parent / "FaberOnline" / "FaberOnline - Main" / "web" / "faberlive",
                ROOT.parent / "halostats-web",
            )
            if c.is_dir()
        ),
        ROOT.parent / "halostats-web",
    )
    if web_root.is_dir():
        assert (web_root / "functions" / "_lib" / "security.js").is_file()
        sec_js = (web_root / "functions" / "_lib" / "security.js").read_text(encoding="utf-8")
        for tok in ("verifyGameClientRequest", "hashPasswordPBKDF2", "recomputeAchievements"):
            assert tok in sec_js, f"Missing {tok} in security.js"

        app_js = (web_root / "app.js").read_text(encoding="utf-8")
        assert "Math.min(9," not in app_js
        assert "login_with_code" in app_js
        assert "CHALLENGE_POOL" in app_js


def test_v2181_bug_sweep_and_upstream_sync_guards():
    menu_tags_c = (ROOT / "port/linux/game/menu_tags.c").read_text(encoding="utf-8")
    assert "is_opence_accent_rgb" in menu_tags_c
    assert "is_opence_accent_color(&build.map_accent_color)" not in menu_tags_c

    cs_h = (ROOT / "port/linux/game/campaign_score.h").read_text(encoding="utf-8")
    assert "real campaign_score_difficulty_multiplier_for(short difficulty);" in cs_h

    ev_c = (ROOT / "port/linux/game/faber_events.c").read_text(encoding="utf-8")
    assert 'strstr(s_answer, "\\"events\\"") != NULL' in ev_c
    assert "32768" in ev_c

    ff_c = (ROOT / "port/linux/game/firefight_stats.c").read_text(encoding="utf-8")
    assert "void platform_log(const char *format, ...);" in ff_c


def test_v2200_ui_flags_emblems_3d_armor_and_preview_guards():
    import re

    ff_c = (ROOT / "port/linux/game/firefight_stats.c").read_text(encoding="utf-8")
    menu_fn = (ROOT / "port/linux/game/menu_functions.c").read_text(encoding="utf-8")
    bake_py = (ROOT / "tools/bake_emblem_nameplate_assets.py").read_text(encoding="utf-8")

    m_codes = re.search(r"s_country_codes\[FIREFIGHT_NAMEPLATE_FLAG_COUNT\]\s*=\s*\{(.*?)\};", ff_c, re.S)
    m_names = re.search(r"s_country_names\[FIREFIGHT_NAMEPLATE_FLAG_COUNT\]\s*=\s*\{(.*?)\};", ff_c, re.S)
    assert m_codes and m_names
    c_codes = re.findall(r'"([A-Z]{2})"', m_codes.group(1))
    c_names = re.findall(r'"([^"]+)"', m_names.group(1))
    assert len(c_codes) == 24 and len(c_names) == 24

    for idx, (code, name) in enumerate(zip(c_codes, c_names)):
        np_id = 60 + idx
        assert f'L"Flag: {name}"' in menu_fn, f"Menu nameplate {np_id} name mismatch for {name}"
        assert f'"{code.lower()}"' in bake_py, f"Missing {code.lower()} in bake_emblem_nameplate_assets.py"

    web_root = next(
        (
            c
            for c in (
                ROOT.parent.parent / "FaberOnline" / "FaberOnline - Testing" / "web" / "faberlive",
                ROOT.parent.parent / "FaberOnline" / "FaberOnline - Main" / "web" / "faberlive",
                ROOT.parent / "halostats-web",
            )
            if c.is_dir()
        ),
        ROOT.parent / "halostats-web",
    )
    if web_root.is_dir():
        app_js = (web_root / "app.js").read_text(encoding="utf-8")
        m_web = re.search(r"COUNTRY_FLAGS\s*=\s*\[(.*?)\];", app_js, re.S)
        assert m_web
        web_codes = re.findall(r'''code:\s*["']([A-Z]{2})["']''', m_web.group(1))
        web_names = re.findall(r'''name:\s*["']([^"']+)["']''', m_web.group(1))
        assert web_codes == c_codes, f"Web country codes mismatch: {web_codes} != {c_codes}"
        assert web_names == c_names, f"Web country names mismatch: {web_names} != {c_names}"
        for np_id in range(60, 84):
            assert (web_root / "nameplates" / f"np_{np_id:02d}.png").is_file(), f"Missing web np_{np_id:02d}.png"

    readme = (ROOT / "README.md").read_text(encoding="utf-8")
    assert "DropIn" not in readme and "Option B: Drop-In" not in readme

    soc_c = (ROOT / "port/linux/game/faber_social.c").read_text(encoding="utf-8")
    assert re.search(r"real_argb_color\b[^;\n]*=\s*\{\s*\{", soc_c) is None, "Nested braces in real_argb_color!"
    assert "faber_social_drawer_top_y" in soc_c
    assert "_faber_chat_clan" in soc_c and "_faber_chat_friends" in soc_c

    mc_h = (ROOT / "port/linux/game/menu_chief.h").read_text(encoding="utf-8")
    mc_c = (ROOT / "port/linux/game/menu_chief.c").read_text(encoding="utf-8")
    assert "menu_chief_draw_loadout" in mc_h and "menu_chief_draw_loadout" in mc_c
    assert "NONE, 0, RENDER_MODEL_MENU_FLAG" in mc_c

    models_c = (ROOT / "source/models/models.c").read_text(encoding="utf-8")
    cache_c = (ROOT / "source/cache/cache_files.c").read_text(encoding="utf-8")
    tex_c = (ROOT / "source/cache/xbox_texture_cache.c").read_text(encoding="utf-8")
    assert "_render_model_menu_bit" in models_c
    assert "menu_chief_tags_loaded" in cache_c and "menu_chief_tags_unloaded" in cache_c
    assert "menu_chief_bitmap_read" in tex_c

    rt_c = (ROOT / "port/forge/src/forge_runtime_tags.c").read_text(encoding="utf-8")
    assert "+ 36" in rt_c
    assert "forge_preview_append_donor_model" in rt_c


def test_v2201_bug_sweep_polish_guards():
    forge_h = (ROOT / "port/forge/include/forge_engine.h").read_text(encoding="utf-8")
    from faberce_bump import read_forge_version
    assert f'#define FORGE_VERSION_STRING "{read_forge_version()}"' in forge_h

    mc_c = (ROOT / "port/linux/game/menu_chief.c").read_text(encoding="utf-8")
    for tok in ("halo_screen_ui_offset_current", r"elite_special\\elite_special", "pose_valid"):
        assert tok in mc_c, f"Missing {tok} in menu_chief.c"

    soc_h = (ROOT / "port/linux/include/faber_social.h").read_text(encoding="utf-8")
    soc_c = (ROOT / "port/linux/game/faber_social.c").read_text(encoding="utf-8")
    for tok in ("faber_social_handle_back", "faber_social_recently_closed_esc"):
        assert tok in soc_h and tok in soc_c
    for tok in ("hud_get_font_index", "halo_screen_ui_offset_current"):
        assert tok in soc_c

    fh_c = (ROOT / "port/forge/src/forge_hooks.c").read_text(encoding="utf-8")
    for tok in ("faber_social_update", "faber_social_draw", "faber_social_is_typing", "faber_social_recently_closed_esc"):
        assert tok in fh_c, f"Missing {tok} in forge_hooks.c"

    mf_c = (ROOT / "port/linux/game/menu_functions.c").read_text(encoding="utf-8")
    assert "faber_social_is_typing" in mf_c
    assert "faber_social_handle_back" in mf_c


def test_v2202_chat_emblem_colors_and_gamemode_cleanup_guards():
    import json
    import re

    forge_h = (ROOT / "port/forge/include/forge_engine.h").read_text(encoding="utf-8")
    from faberce_bump import read_forge_version
    assert f'#define FORGE_VERSION_STRING "{read_forge_version()}"' in forge_h

    soc_c = (ROOT / "port/linux/game/faber_social.c").read_text(encoding="utf-8")
    net_chat_c = (ROOT / "port/linux/game/network_chat.c").read_text(encoding="utf-8")
    assert "faber_social_is_main_menu" in soc_c
    assert "_key_u" in net_chat_c
    assert "_key_f11" not in soc_c and "[F11]" not in soc_c
    assert "(halo_screen_width() - 640) / 2" in soc_c

    mf_c = (ROOT / "port/linux/game/menu_functions.c").read_text(encoding="utf-8")
    m_col = re.search(r"g_halo_color_names\[FIREFIGHT_EMBLEM_COLOR_COUNT\]\s*=\s*\{(.*?)\};", mf_c, re.S)
    assert m_col, "Missing g_halo_color_names in menu_functions.c"
    names = re.findall(r'L"([^"]+)"', m_col.group(1))
    assert names == [
        "White", "Black", "Red", "Blue", "Gray", "Yellow", "Green", "Pink", "Purple",
        "Cyan", "Cobalt", "Orange", "Teal", "Sage", "Brown", "Tan", "Maroon", "Salmon",
    ], f"Emblem color names mismatch: {names}"

    # Verify GAMEMODE Creation Hub and Dedicated Server entries, screens, handlers & assets are removed
    for rel, pat in [
        ("tools/port_settings.py", r"gm_creation_hub_item|gm_dedi_server_item|def _creation_hub_screen|def _dedi_server_screen"),
        ("port/assets/menus/ce/main_menu.multiplayer_type_select.xml", r"gm_creation_hub_item|gm_dedi_server_item|creation_hub_screen|dedi_server_screen"),
        ("port/linux/game/menu_tags.c", r"gamemode select creation hub|gamemode select dedi server|dedi server init|port tags init"),
        ("port/linux/game/menu_functions.c", r"gamemode_select_creation_hub|gamemode_select_dedi_server|dedi_server_init|tags_screen_reset"),
    ]:
        txt = (ROOT / rel).read_text(encoding="utf-8")
        assert re.search(pat, txt) is None, f"Stale reference matched {pat} in {rel}"

    for gone_rel in [
        "port/assets/menus/ce/port/gamemode/creation_hub_logo__0.png",
        "port/assets/menus/ce/port/gamemode/dedi_server_logo__0.png",
        "port/assets/menus/ce/port/main_menu/multiplayer_type_select/header_creation_hub.png",
        "port/assets/menus/ce/port/main_menu/multiplayer_type_select/header_dedi_server.png",
    ]:
        assert not (ROOT / gone_rel).exists(), f"Obsolete asset still on disk: {gone_rel}"

    manifest = json.loads((ROOT / "port/assets/menus/menus.json").read_text(encoding="utf-8"))
    files_set = set(manifest.get("files", []))
    for gone_entry in [
        "ce/port/gamemode/creation_hub_logo__0.png",
        "ce/port/gamemode/dedi_server_logo__0.png",
        "ce/port/main_menu/multiplayer_type_select/header_creation_hub.png",
        "ce/port/main_menu/multiplayer_type_select/header_dedi_server.png",
    ]:
        assert gone_entry not in files_set, f"Obsolete manifest entry still in menus.json: {gone_entry}"


def test_v2210_halo3_halo4_164_emblems_and_grid_guards():
    import re
    ff_h = (ROOT / "port/linux/include/halo_firefight.h").read_text(encoding="utf-8")
    assert "#define FIREFIGHT_EMBLEM_FOREGROUND_COUNT 196" in ff_h
    assert "#define FIREFIGHT_EMBLEM_HALO3_COUNT 47" in ff_h
    assert "#define FIREFIGHT_EMBLEM_HALO4_START 47" in ff_h
    assert "#define FIREFIGHT_EMBLEM_S2_START 164" in ff_h

    hud_c = (ROOT / "port/linux/game/firefight_hud.c").read_text(encoding="utf-8")
    assert "s_hw_icon_cache[128]" in hud_c

    stats_c = (ROOT / "port/linux/game/firefight_stats.c").read_text(encoding="utf-8")
    from faberce_bump import read_forge_version
    _fv = read_forge_version()
    assert f'"client_version": "{_fv}"' in stats_c or f'\\"client_version\\": \\"{_fv}\\"' in stats_c
    assert '"HALO 3 CLASSIC"' in stats_c
    assert '"HALO 4 CLASSIC"' in stats_c
    assert '"SEASON 2"' in stats_c

    mf_c = (ROOT / "port/linux/game/menu_functions.c").read_text(encoding="utf-8")
    m_fg = re.search(r"g_emblem_fg_names\[FIREFIGHT_EMBLEM_FOREGROUND_COUNT\]\s*=\s*\{(.*?)\};", mf_c, re.S)
    assert m_fg, "Missing g_emblem_fg_names in menu_functions.c"
    fg_names = re.findall(r'L"([^"]+)"', m_fg.group(1))
    assert len(fg_names) == 196, f"Expected 196 emblem names, got {len(fg_names)}"
    assert len({n.lower() for n in fg_names[:164]}) == 164, "Duplicate emblem name found in H3/H4 g_emblem_fg_names"
    assert len({n.lower() for n in fg_names[164:]}) == 32, "Duplicate emblem name found in Season 2 g_emblem_fg_names"
    assert "PROFILE_STEP_EMBLEM_GRID" in mf_c
    assert "em_grid_collect" in mf_c

    halostats_dir = next(
        (
            c
            for c in (
                ROOT.parent.parent / "FaberOnline" / "FaberOnline - Testing" / "web" / "faberlive",
                ROOT.parent.parent / "FaberOnline" / "FaberOnline - Main" / "web" / "faberlive",
                ROOT.parent / "halostats-web",
            )
            if c.is_dir()
        ),
        ROOT.parent / "halostats-web",
    )
    if halostats_dir.is_dir():
        app_js = (halostats_dir / "app.js").read_text(encoding="utf-8")
        assert "emblems_fg_atlas.png?v=" in app_js
        assert "emblems_bg_atlas.png?v=" in app_js
        assert "% 196" in app_js or "% 164" in app_js
        assert "Math.floor(fgW / tile)" in app_js
        idx_html = (halostats_dir / "index.html").read_text(encoding="utf-8")
        assert "FABERONLINE" in idx_html or "v2.30.0" in idx_html or "v2.27.3" in idx_html
        assert (halostats_dir / "emblems_fg_atlas.png").exists()


def test_v2211_forge_social_ui_and_emblem_grid_polish_guards():
    hud_c = (ROOT / "port/linux/game/firefight_hud.c").read_text(encoding="utf-8")
    for fn in ("firefight_draw_social_box", "firefight_draw_social_pill", "firefight_draw_social_button", "firefight_draw_social_divider"):
        assert fn in hud_c, f"Missing {fn} in firefight_hud.c"

    soc_c = (ROOT / "port/linux/game/faber_social.c").read_text(encoding="utf-8")
    assert "ui_theme_font" in soc_c
    assert "ui_theme_accent_color" in soc_c
    assert "firefight_draw_social_box" in soc_c
    assert "firefight_draw_social_pill" in soc_c
    assert "firefight_draw_social_button" in soc_c

    mf_c = (ROOT / "port/linux/game/menu_functions.c").read_text(encoding="utf-8")
    assert 'L"SELECT EMBLEM"' in mf_c
    assert "firefight_draw_player_emblem(468, 161, 84" in mf_c

    for png in (
        "port/assets/social/social_forge_panel_header.png",
        "port/assets/social/social_forge_panel_plain.png",
        "port/assets/social/social_forge_drawer_right.png",
        "port/assets/social/social_forge_side_tab_normal.png",
        "port/assets/social/social_forge_side_tab_focus.png",
        "port/assets/social/social_forge_pill_normal.png",
        "port/assets/social/social_forge_pill_active.png",
        "port/assets/social/social_forge_btn_normal.png",
        "port/assets/social/social_forge_btn_focus.png",
    ):
        assert (ROOT / png).exists(), f"Missing baked Forge social PNG: {png}"


def test_v2212_forge_social_uv_and_side_tab_guards():
    hud_c = (ROOT / "port/linux/game/firefight_hud.c").read_text(encoding="utf-8")
    ff_h = (ROOT / "port/linux/include/halo_firefight.h").read_text(encoding="utf-8")
    soc_c = (ROOT / "port/linux/game/faber_social.c").read_text(encoding="utf-8")

    social_block_idx = hud_c.find("Baked Social Menu & Service Record Forge UI Texture Renderers")
    assert social_block_idx != -1, "Missing social renderer section in firefight_hud.c"
    social_block = hud_c[social_block_idx:]
    assert "ff_draw_bitmap_uv(" in social_block
    assert "draw_bitmap_in_rect(" not in social_block, "draw_bitmap_in_rect must not be used in social 9/3-slice/icon renderers"
    for sym in ("ff_draw_3slice_v(", "firefight_draw_social_drawer_right(", "firefight_draw_social_side_tab("):
        assert sym in social_block, f"Missing {sym} in firefight_hud.c"
    assert "firefight_draw_social_drawer_right(" in ff_h
    assert "firefight_draw_social_side_tab(" in ff_h

    assert "halo_screen_ui_offset(FALSE)" in soc_c
    assert "s_drawer_slide" in soc_c
    assert 'static char const *const s_vert[6] = { "S", "O", "C", "I", "A", "L" };' not in soc_c, "Vertical SOCIAL tab removed in v3.21.8 in favor of FaberOnline [Alt+F1] overlay"
    assert '"[F10] SOCIAL (%d)"' not in soc_c, "Old bottom-left Social button should be removed"
    assert '"CHAT"' in soc_c
    assert '"CHAT *"' in soc_c

    for png in (
        "port/assets/social/social_forge_drawer_right.png",
        "port/assets/social/social_forge_side_tab_normal.png",
        "port/assets/social/social_forge_side_tab_focus.png",
    ):
        assert (ROOT / png).exists(), f"Missing baked Forge social PNG: {png}"


def test_v2220_custom_ui_3d_chat_headers_and_online_presence_guards():
    for obsolete in (
        "port/linux/game/hd_spartan_data.h",
        "tools/bake_hd_spartan_asset.py",
        "port/assets/profile/hd_spartan_mk5_source.jpg",
    ):
        assert not (ROOT / obsolete).exists(), f"Obsolete 2D Spartan asset still exists: {obsolete}"

    for fname in ("port/linux/include/halo_firefight.h", "port/linux/game/firefight_hud.c", "port/linux/game/menu_functions.c"):
        txt = (ROOT / fname).read_text(encoding="utf-8")
        assert "firefight_draw_hd_spartan" not in txt, f"Obsolete firefight_draw_hd_spartan reference in {fname}"

    chief_c = (ROOT / "port/linux/game/menu_chief.c").read_text(encoding="utf-8")
    assert "cache_files_loaded_scenario_type()" in chief_c
    assert 'strcmp(map_name, "ui") != 0' not in chief_c

    cache_c = (ROOT / "source/cache/cache_files.c").read_text(encoding="utf-8")
    spv3_mods_pos = cache_c.find('mods_tags_loaded("ui");')
    spv3_chief_pos = cache_c.find("menu_chief_tags_loaded(cache_file_globals.header.name);", spv3_mods_pos)
    ce_mods_pos = cache_c.find("mods_tags_loaded(stripped_scenario_name);")
    ce_chief_pos = cache_c.find("menu_chief_tags_loaded(cache_file_globals.header.name);", ce_mods_pos)
    xbox_mods_pos = cache_c.find("mods_tags_loaded(stripped_scenario_name);", ce_mods_pos + 1)
    xbox_chief_pos = cache_c.find("menu_chief_tags_loaded(cache_file_globals.header.name);", xbox_mods_pos)
    assert spv3_mods_pos != -1 and spv3_chief_pos > spv3_mods_pos
    assert ce_mods_pos != -1 and ce_chief_pos > ce_mods_pos
    assert xbox_mods_pos != -1 and xbox_chief_pos > xbox_mods_pos

    mf_c = (ROOT / "port/linux/game/menu_functions.c").read_text(encoding="utf-8")
    assert "armor_hall_row_count(" in mf_c
    assert "armor_hall_logical_row(" in mf_c

    net_c = (ROOT / "port/linux/src/community_net.c").read_text(encoding="utf-8")
    assert "char headers[1024];" in net_c

    cfg_c = (ROOT / "port/linux/src/port_config.c").read_text(encoding="utf-8")
    assert '"social.status"' in cfg_c

    soc_c = (ROOT / "port/linux/game/faber_social.c").read_text(encoding="utf-8")
    for sym in ("s_online_players", "_social_tab_online", "faber_social_cycle_status", "s_action_kind", '"status"'):
        assert sym in soc_c, f"Missing {sym} in faber_social.c"

    social_js_path = next(
        (
            c / "functions/api/social.js"
            for c in (
                ROOT.parent.parent / "FaberOnline" / "FaberOnline - Testing" / "web" / "faberlive",
                ROOT.parent.parent / "FaberOnline" / "FaberOnline - Main" / "web" / "faberlive",
                ROOT.parent / "halostats-web",
            )
            if (c / "functions/api/social.js").is_file()
        ),
        ROOT.parent / "halostats-web/functions/api/social.js",
    )
    if social_js_path.is_file():
        social_js = social_js_path.read_text(encoding="utf-8")
        assert "presence_status" in social_js
        assert "online_players" in social_js


def test_v2240_hologram_elite_death_social_and_editor_guards():
    eng_h = (ROOT / "port/forge/include/forge_engine.h").read_text(encoding="utf-8")
    from faberce_bump import read_forge_version
    assert f'#define FORGE_VERSION_STRING "{read_forge_version()}"' in eng_h

    models_h = (ROOT / "source/models/models.h").read_text(encoding="utf-8")
    models_c = (ROOT / "source/models/models.c").read_text(encoding="utf-8")
    assert "model_port_ready_for_render" in models_h
    assert "model_port_ready_for_render" in models_c

    ro_c = (ROOT / "source/render/render_objects.c").read_text(encoding="utf-8")
    assert "rasterizer_memory_alloc(armor_colors" in ro_c

    fa_c = (ROOT / "port/linux/game/faber_armor.c").read_text(encoding="utf-8")
    assert "faber_armor_on_map_load" in fa_c
    override_idx = fa_c.index("faber_armor_render_override(")
    assert "forge_resolve_engine_tag" not in fa_c[override_idx:]

    game_c = (ROOT / "source/game/game.c").read_text(encoding="utf-8")
    assert "faber_armor_on_map_load" in game_c
    assert "loading_hologram_load_finish" in game_c

    soc_c = (ROOT / "port/linux/game/faber_social.c").read_text(encoding="utf-8")
    assert "s_drawer_reopen_after_profile" in soc_c

    cfg_c = (ROOT / "port/linux/src/port_config.c").read_text(encoding="utf-8")
    assert '"display.hologram_loading"' in cfg_c
    assert '"display.hologram_loading_seconds"' in cfg_c

    txt_c = (ROOT / "port/linux/src/text_hires.c").read_text(encoding="utf-8")
    assert "text_hires_rasterize_banner" in txt_c

    scen_c = (ROOT / "source/scenario/scenario.c").read_text(encoding="utf-8")
    assert "scenario_rebind_structure_bsp_zero" in scen_c

    hs_c = (ROOT / "source/hs/hs.c").read_text(encoding="utf-8")
    assert "hologram_preview" in hs_c

    assert (ROOT / "port/linux/game/loading_hologram.c").is_file()
    assert (ROOT / "port/linux/src/loading_hologram_gl.c").is_file()


def test_v2241_unified_hologram_download_and_cache_guards():
    emb_py = (ROOT / "tools/embed_assets.py").read_text(encoding="utf-8")
    assert "OpenCE-Regular.ttf" in emb_py

    wb_py = (ROOT / "tools/windows_build.py").read_text(encoding="utf-8")
    assert "OpenCE-OFL.txt" in wb_py

    gi = (ROOT / ".gitignore").read_text(encoding="utf-8")
    assert "Faber_data/hologram_cache/" in gi

    upd_c = (ROOT / "port/linux/src/updater.c").read_text(encoding="utf-8")
    assert "Faber_data/hologram_cache/" in upd_c

    assert (ROOT / "port/assets/loading/loading_bar_track.png").is_file()
    assert (ROOT / "port/assets/loading/loading_bar_fill.png").is_file()
    assert (ROOT / "port/linux/src/loading_hologram_bar_data.h").is_file()

    cfg_c = (ROOT / "port/linux/src/port_config.c").read_text(encoding="utf-8")
    assert '{ "display.hologram_loading_seconds", _config_integer, "4"' in cfg_c

    holo_c = (ROOT / "port/linux/game/loading_hologram.c").read_text(encoding="utf-8")
    assert "TAG_DATA_ADDRESS(mat->compressed_vertex_data)" in holo_c
    assert "VERTEX_BUFFER_BASE_ADDRESS" not in holo_c

    gl_c = (ROOT / "port/linux/src/loading_hologram_gl.c").read_text(encoding="utf-8")
    assert "loading_hologram_gl_morph_to(" in gl_c

    d3d_c = (ROOT / "port/linux/src/d3d8_gl.c").read_text(encoding="utf-8")
    assert "loading_hologram_present_overlay_if_active()" in d3d_c

    ms_c = (ROOT / "port/linux/game/map_share.c").read_text(encoding="utf-8")
    assert "loading_hologram_download_tick(" in ms_c

    mcc_s_c = (ROOT / "port/linux/game/mcc_share.c").read_text(encoding="utf-8")
    assert "loading_hologram_download_tick(" in mcc_s_c

    frt_c = (ROOT / "port/forge/src/forge_runtime_tags.c").read_text(encoding="utf-8")
    assert "loading_hologram_cache_on_xbox_map(" in frt_c


def test_v2242_hud_pause_chat_and_ring_dive_guards():
    txt_c = (ROOT / "port/linux/src/text_hires.c").read_text(encoding="utf-8")
    assert "max_x - min_x" in txt_c
    assert "max_y - min_y" in txt_c

    cs_c = (ROOT / "port/linux/game/campaign_score.c").read_text(encoding="utf-8")
    assert "CAMPAIGN_SCORE_PANEL_MARGIN = 14" in cs_c

    fh_c = (ROOT / "port/forge/src/forge_hooks.c").read_text(encoding="utf-8")
    assert "pause_dialog_bkd" in fh_c
    assert "button_key" in fh_c
    assert "target_list_y" in fh_c

    net_chat_c = (ROOT / "port/linux/game/network_chat.c").read_text(encoding="utf-8")
    assert "network_chat_push_social(" in net_chat_c
    assert "_chat_channel_social_global" in net_chat_c

    holo_c = (ROOT / "port/linux/game/loading_hologram.c").read_text(encoding="utf-8")
    assert "#define HOLO_FILE_VERSION          4u" in holo_c
    assert "holo_dxt1_sample_rgb(" in holo_c
    assert "halo inner ring" in holo_c
    assert "halo outer ring" in holo_c

    gl_c = (ROOT / "port/linux/src/loading_hologram_gl.c").read_text(encoding="utf-8")
    assert "ring_dive_active" in gl_c
    assert "vRingMode" in gl_c


def test_v2243_bsp_pacing_ce_bar_and_download_labels():
    holo_c = (ROOT / "port/linux/game/loading_hologram.c").read_text(encoding="utf-8")
    assert "0.45f * pt->meta + 0.32f * norm_r + 0.23f * holo_rng_01(&rng)" in holo_c
    assert "[ESC] BACK TO MENU" in holo_c

    bake_py = (ROOT / "tools/bake_loading_bar_assets.py").read_text(encoding="utf-8")
    assert "def build_fill_image" in bake_py

    txt_h = (ROOT / "port/linux/src/text_hires.h").read_text(encoding="utf-8")
    assert "text_hires_rasterize_banner_ex" in txt_h

    gl_c = (ROOT / "port/linux/src/loading_hologram_gl.c").read_text(encoding="utf-8")
    assert "total_sec * 0.85f" in gl_c
    assert "pending_bot_text" in gl_c
    assert "pending_top_text" in gl_c
    assert "GL_UNPACK_ROW_LENGTH" in gl_c
    assert "fillMask" in gl_c

    ms_c = (ROOT / "port/linux/game/map_share.c").read_text(encoding="utf-8")
    dl_idx = ms_c.index("loading_hologram_download_tick(1,")
    font_idx = ms_c.index("interface_get_tag_index(_interface_font_terminal)", ms_c.index("map_share_render("))
    assert dl_idx < font_idx

    mcc_s_c = (ROOT / "port/linux/game/mcc_share.c").read_text(encoding="utf-8")
    mdl_idx = mcc_s_c.index("loading_hologram_download_tick(1,")
    mfont_idx = mcc_s_c.index("interface_get_tag_index(_interface_font_terminal)", mcc_s_c.index("mcc_share_game_render_ex("))
    assert mdl_idx < mfont_idx


def test_v2244_profile_full_spartan_and_dark_blue_bar():
    mf_c = (ROOT / "port/linux/game/menu_functions.c").read_text(encoding="utf-8")
    assert "boolean show_stats = FALSE;" in mf_c
    assert "menu_chief_draw_loadout(436, 108, 586, 396, &sel_ar, (profile_list.step != PROFILE_STEP_SELECT))" in mf_c

    gl_c = (ROOT / "port/linux/src/loading_hologram_gl.c").read_text(encoding="utf-8")
    assert "vec3(0.038, 0.112, 0.245)" in gl_c
    assert "vec3(0.76, 0.91, 1.00)" in gl_c
    assert "float y_text_bot = 0.096f;" in gl_c


def test_v2245_firefight_hostile_marine_scoring():
    ff_h = (ROOT / "port/linux/include/halo_firefight.h").read_text(encoding="utf-8")
    ff_c = (ROOT / "port/linux/game/firefight.c").read_text(encoding="utf-8")
    cs_c = (ROOT / "port/linux/game/campaign_score.c").read_text(encoding="utf-8")
    gen_c = (ROOT / "port/linux/game/firefight_generators.c").read_text(encoding="utf-8")

    assert "firefight_team_is_hostile_to_players" in ff_h and "firefight_team_is_hostile_to_players" in ff_c
    assert "firefight_is_tracked_enemy_unit" in ff_h and "firefight_is_tracked_enemy_unit" in ff_c
    assert "firefight_team_is_hostile_to_players(attacker_team_index)" in gen_c
    assert "firefight_is_tracked_enemy_unit(unit_index)" in cs_c
    assert "base = -base;" in cs_c


if __name__ == "__main__":
    sys.exit(pytest.main([__file__, "-v"]))
