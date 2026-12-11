/*
 * OpenCE : Faber ("FaberCE.exe")
 * Deduplicated Indexed Binary Xbox Tag Pack (FXBP v1)
 *
 * Replaces ~2.81 GB of uncompressed duplicate Xbox donor maps
 * (Faber_data\cached_tags\xbox_cache\*.map) with a compact, deduplicated,
 * O(1)-indexed binary store (xbox_pack.idx + xbox_pack.bin) that speeds up
 * both Forge 3D Spawn Palette previews and runtime Xbox tag loading.
 */

#ifndef FORGE_XBOX_PACK_H
#define FORGE_XBOX_PACK_H
#pragma once

#include <stddef.h>
#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

#define FORGE_XBOX_PACK_MAGIC      0x50425846u /* 'FXBP' little-endian */
#define FORGE_XBOX_PACK_VERSION    1u
#define FORGE_XBOX_PACK_MINI_BASE  0x80400000u

#define FORGE_XBOX_PACK_IDX_PATH   "Faber_data/cached_tags/xbox_pack.idx"
#define FORGE_XBOX_PACK_BIN_PATH   "Faber_data/cached_tags/xbox_pack.bin"
#define FORGE_XBOX_PACK_IDX_TMP    "Faber_data/cached_tags/xbox_pack.idx.tmp"
#define FORGE_XBOX_PACK_BIN_TMP    "Faber_data/cached_tags/xbox_pack.bin.tmp"

#define FORGE_XBOX_PACK_FLAG_ZLIB  0x0001u

#define FORGE_XBOX_PACK_BLOB_ZLIB  0x0001u
#define FORGE_XBOX_PACK_BLOB_BITM  0x0002u
#define FORGE_XBOX_PACK_BLOB_SND   0x0004u

/* 48-byte fixed header at start of xbox_pack.idx */
struct forge_xbox_pack_idx_header
{
	uint32_t magic;
	uint32_t version;
	uint32_t tag_count;
	uint32_t blob_count;
	uint32_t dep_total_count;
	uint32_t string_table_bytes;
	uint32_t source_map_count;
	uint32_t flags;
	uint64_t bin_file_size;
	uint32_t reserved0;
	uint32_t reserved1;
};

/* 48-byte fixed tag entry (1-based pack_tag_id = index + 1) */
struct forge_xbox_pack_tag_entry
{
	uint64_t data_offset;
	uint32_t group_tag;
	uint32_t parent_group0;
	uint32_t parent_group1;
	uint32_t path_offset;
	uint32_t stored_size;
	uint32_t raw_size;
	uint32_t dep_start;
	uint16_t dep_count;
	uint16_t flags;
	uint32_t path_len;
	uint32_t reserved;
};

/* 32-byte fixed blob entry (1-based blob_id = index + 1) */
struct forge_xbox_pack_blob_entry
{
	uint64_t data_offset;
	uint64_t fnv1a_64;
	uint32_t stored_size;
	uint32_t raw_size;
	uint32_t kind_flags;
	uint32_t reserved;
};

struct forge_xbox_pack_builder;

typedef void (*forge_xbox_pack_progress_fn)(float sub_frac, void *user);

/* Builder API (streams all unique Forge/Firefight/Armor tags + dedup blobs to .tmp, then atomic rename) */
struct forge_xbox_pack_builder *forge_xbox_pack_builder_begin(void);
int forge_xbox_pack_builder_add_map(
	struct forge_xbox_pack_builder *b,
	char const *decompressed_map_path,
	uint8_t const *tag_buf,
	uint32_t tag_sz,
	forge_xbox_pack_progress_fn progress_cb,
	void *progress_user);
int forge_xbox_pack_builder_finish_and_commit(struct forge_xbox_pack_builder *b);
void forge_xbox_pack_builder_abort(struct forge_xbox_pack_builder *b);

/* Reader API (keeps RAM hash index + persistent read-only FILE * on xbox_pack.bin) */
int forge_xbox_pack_is_valid(void);
int forge_xbox_pack_ensure_open(void);
void forge_xbox_pack_close(void);
uint32_t forge_xbox_pack_tag_count(void);
uint32_t forge_xbox_pack_find_tag(uint32_t group_tag, char const *tag_path);
int forge_xbox_pack_get_tag_info(
	uint32_t pack_tag_id,
	struct forge_xbox_pack_tag_entry *out_entry,
	char const **out_path);
uint32_t const *forge_xbox_pack_get_tag_deps(uint32_t pack_tag_id, uint32_t *out_count);
int forge_xbox_pack_read_tag_buf(uint32_t pack_tag_id, uint8_t **out_buf, uint32_t *out_raw_size);
int forge_xbox_pack_read_blob(uint32_t blob_id, uint8_t **out_buf, uint32_t *out_raw_size);
int forge_xbox_pack_read_blob_into(uint32_t blob_id, uint8_t *dst, uint32_t dst_cap, uint32_t *out_raw_size);

/* Maintenance & legacy cache migration */
void forge_xbox_pack_delete_files(void);
int forge_xbox_pack_cleanup_legacy_xbox_cache(void);

#ifdef __cplusplus
}
#endif

#endif
