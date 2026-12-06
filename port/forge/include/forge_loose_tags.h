#ifndef FORGE_LOOSE_TAGS_H
#define FORGE_LOOSE_TAGS_H
#pragma once

#include <stddef.h>
#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

struct tag_schema_group;

enum forge_resource_map_kind
{
	FORGE_RES_MAP_NONE    = 0,
	FORGE_RES_MAP_BITMAPS = 1,
	FORGE_RES_MAP_SOUNDS  = 2,
	FORGE_RES_MAP_LOC     = 3
};

enum forge_shared_asset_kind
{
	FORGE_ASSET_KIND_BITMAP_PIXELS = 1,
	FORGE_ASSET_KIND_SOUND_SAMPLES = 2,
	FORGE_ASSET_KIND_MODEL_VERTS   = 3,
	FORGE_ASSET_KIND_MODEL_TRIS    = 4,
	FORGE_ASSET_KIND_OTHER         = 5
};

struct forge_loose_sync_summary
{
	int roots_found;
	int roots_succeeded;
	int roots_failed;
	int files_deleted;
	int files_preserved;
	int res_map_hits;
	int shared_dedup_hits;
	int dirs_pruned;
	uint64_t bytes_saved;
	char report_path[260];
};

/* ---------- Layer 1: CE resource map index (bitmaps.map / sounds.map / loc.map) */
int forge_resource_map_build_index(int force_rebuild);
int forge_resource_map_lookup(
	uint32_t fourcc,
	char const *tag_path,
	int want_payload,
	int *out_map_type,
	uint32_t *out_item_index,
	uint32_t *out_offset,
	uint32_t *out_size);
int forge_resource_map_match_bytes(
	int map_type,
	char const *tag_path,
	uint8_t const *bytes,
	size_t len,
	uint32_t *out_item_index,
	uint32_t *out_offset,
	uint32_t *out_size);
int forge_resource_map_read_bytes(
	int map_type,
	uint32_t offset,
	uint32_t size,
	uint8_t **out_buf,
	size_t *out_len);

/* ---------- Layer 2: Content-addressed shared_assets.bin store + GC */
int forge_shared_assets_put(
	uint32_t kind,
	uint8_t const *data,
	size_t size,
	char out_sha256_hex[65],
	uint64_t *out_offset,
	uint32_t *out_size,
	int *out_was_dedup);
int forge_shared_assets_get(
	char const *sha256_hex,
	uint64_t offset,
	uint32_t size,
	uint8_t **out_buf,
	size_t *out_len);
int forge_shared_assets_gc(void);

/* ---------- Sync engine (Option B trigger + Option A consume-and-delete) */
int forge_loose_tags_has_pending_sources(void);
int forge_loose_tags_sync(int force_rebuild_res_idx, struct forge_loose_sync_summary *out_summary);
int forge_reset_loose_tags_cache(void);

/* ---------- Layer 3 integration helpers */
int forge_loose_find_floose_path(uint32_t group_tag, char const *tag_path, char *out_path, size_t out_sz);
void forge_loose_remove_tag_from_cache(uint32_t group_tag, char const *tag_path);
uint8_t *forge_decode_json_asset_blob(
	char const *json,
	size_t obj_start,
	size_t obj_end,
	char const *primary_key,
	char const *fallback_key,
	size_t *out_len,
	int *out_from_res_map);

/* ---------- Shared helpers exported by forge_runtime_tags.c */
struct tag_schema_group const *forge_runtime_schema_group_get(uint32_t group_tag);
void forge_make_safe_ocetags_stem(uint32_t grp, char const *tag_path, char *out_stem, size_t out_sz);
int forge_compress_ocetags_buffer_to_file(char const *out_path, uint8_t const *raw_buf, size_t raw_len);
uint8_t *forge_read_and_decompress_ocetags_file(char const *path, size_t *out_len, int *out_was_compressed);
void forge_evict_negative_dynamic_tag_cache(void);

int forge_ocetags_json_find_key_range(char const *buf, size_t start, size_t end, char const *key, size_t *out_val_pos);
int forge_ocetags_json_skip_value(char const *buf, size_t val_pos, size_t limit, size_t *out_next_pos);
int forge_ocetags_json_get_str(char const *buf, size_t start, size_t end, char const *key, char *out, size_t out_sz);
int forge_ocetags_json_get_u32(char const *buf, size_t start, size_t end, char const *key, uint32_t *out_val);
uint8_t *forge_ocetags_json_decode_base64_key(char const *buf, size_t start, size_t end, char const *key, size_t *out_len);
uint32_t forge_ocetags_group_str_to_fourcc(char const *s);

#ifdef __cplusplus
}
#endif

#endif /* FORGE_LOOSE_TAGS_H */
