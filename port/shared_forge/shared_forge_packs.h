#ifndef SHARED_FORGE_PACKS_H
#define SHARED_FORGE_PACKS_H

#include <stddef.h>
#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

#define SF_PACK_MAGIC            0x4B50464Fu /* 'OFPK' LE */
#define SF_OFTI_MAGIC            0x4954464Fu /* 'OFTI' LE */
#define SF_OFTP_MAGIC            0x5054464Fu /* 'OFTP' LE */
#define SF_PACK_VERSION          1u
#define SF_PACK_HEADER_BYTES     96u
#define SF_PACK_CHUNK_DESC_BYTES 40u
#define SF_PACK_ENTRY_DESC_BYTES 688u

#define SF_PACK_CODEC_RAW        0u
#define SF_PACK_CODEC_ZSTD       1u
#define SF_PACK_CODEC_ZLIB       2u

#define SF_PACK_MAX_PACKS        64
#define SF_PACK_MAX_ENTRIES      2048

#define SF_PACK_ENTRY_FLAG_PLACEABLE  1u
#define SF_PACK_ENTRY_FLAG_VALIDATED  2u
#define SF_PACK_ENTRY_FLAG_SHARED_DEP 4u

struct shared_forge_pack_info
{
	int active;
	int enabled;
	char id[64];
	char name[64];
	char version[32];
	char author[64];
	char license[32];
	char category[32];
	char description[160];
	char file_path[512];
	char sha256_hex[68];
	uint32_t chunk_count;
	uint32_t entry_count;
	uint32_t entry_start;
	uint64_t total_raw_bytes;
	uint64_t total_stored_bytes;
	int sha256_valid;
};

struct shared_forge_pack_entry
{
	int active;
	int pack_index;
	uint32_t group_tag;
	uint32_t flags;
	char tag_path[256];
	char display_name[64];
	char source_map[64];
	char source_tag_path[256];
	uint32_t chunk_index;
	float scale;
	uint16_t color_perm;
	uint16_t physics_mode;
	float health_mult;
	float shield_mult;
	float speed_mult;
};

void shared_forge_packs_init(void);
void shared_forge_packs_scan(int force);

int shared_forge_packs_count(void);
struct shared_forge_pack_info const *shared_forge_packs_get(int index);
int shared_forge_packs_toggle_enabled(int index);
int shared_forge_packs_install_copy(char const *src_ofpack_path, char *err_buf, size_t err_sz);
int shared_forge_packs_remove(int index);

int shared_forge_packs_entry_count(void);
struct shared_forge_pack_entry const *shared_forge_packs_entry_get(int index);
struct shared_forge_pack_entry const *shared_forge_packs_find_entry(uint32_t group_tag, char const *tag_path);

/* Reads & decompresses the chunk referenced by an entry directly from its .ofpack file.
 * Caller must free(*out_buf). Returns 1 on success. */
int shared_forge_packs_read_entry_payload(
	struct shared_forge_pack_entry const *entry,
	uint8_t **out_buf,
	size_t *out_sz,
	char *err_buf,
	size_t err_sz);

/* Formats a compact manifest of enabled pack IDs for Multiplayer Asset Guard checks. */
int shared_forge_packs_format_active_summary(char *out, size_t cap);
int shared_forge_packs_has_pack_id(char const *pack_id);

#ifdef __cplusplus
}
#endif

#endif /* SHARED_FORGE_PACKS_H */
