/*
 * SHARED_FORGE_PACKS.C
 * Unified Content-Addressed Zstd/Zlib Community Asset Pack (.ofpack) reader
 * and manager shared 1:1 between FaberCE MP Forge and OpenForge Studio.
 */

#include "shared_forge_packs.h"
#include "shared_forge_paths.h"
#include "sf_io_guard.h"
#include "../linux/src/sha256.h"
#include "zlib_prefixed.h"

#include <ctype.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#ifdef _WIN32
#include <direct.h>
#include <windows.h>
#else
#include <dirent.h>
#endif

extern int shared_forge_zstd_decompress(
	void const *src,
	size_t src_size,
	void *dst,
	size_t dst_cap,
	size_t *out_size);

static struct
{
	int initialized;
	struct shared_forge_pack_info packs[SF_PACK_MAX_PACKS];
	int pack_count;
	struct shared_forge_pack_entry *entries;
	int entry_count;
	char disabled_ids[SF_PACK_MAX_PACKS][64];
	int disabled_count;
} s_sfp;

static uint16_t sfp_r16(void const *p)
{
	uint8_t const *b = (uint8_t const *)p;
	return (uint16_t)(b[0] | ((uint16_t)b[1] << 8));
}

static uint32_t sfp_r32(void const *p)
{
	uint8_t const *b = (uint8_t const *)p;
	return (uint32_t)b[0] | ((uint32_t)b[1] << 8) |
	       ((uint32_t)b[2] << 16) | ((uint32_t)b[3] << 24);
}

static uint64_t sfp_r64(void const *p)
{
	uint8_t const *b = (uint8_t const *)p;
	return (uint64_t)sfp_r32(b) | ((uint64_t)sfp_r32(b + 4) << 32);
}

static float sfp_rf32(void const *p)
{
	uint32_t u = sfp_r32(p);
	float f;
	memcpy(&f, &u, sizeof(f));
	return f;
}

static int sfp_stricmp(char const *a, char const *b)
{
	unsigned char ca, cb;
	if (!a && !b) return 0;
	if (!a) return -1;
	if (!b) return 1;
	while (*a && *b)
	{
		ca = (unsigned char)tolower((unsigned char)*a++);
		cb = (unsigned char)tolower((unsigned char)*b++);
		if (ca != cb)
			return (int)ca - (int)cb;
	}
	return (int)(unsigned char)tolower((unsigned char)*a) -
	       (int)(unsigned char)tolower((unsigned char)*b);
}

static int sfp_ensure_alloc(void)
{
	if (!s_sfp.entries)
		s_sfp.entries = (struct shared_forge_pack_entry *)calloc(
			SF_PACK_MAX_ENTRIES, sizeof(*s_sfp.entries));
	return s_sfp.entries != NULL;
}

static void sfp_load_disabled_state(void)
{
	char dir[512];
	char path[560];
	FILE *f;
	char line[96];

	s_sfp.disabled_count = 0;
	if (!shared_forge_packs_dir(dir, sizeof(dir)))
		return;
	snprintf(path, sizeof(path), "%s/disabled_packs.txt", dir);
	f = fopen(path, "rb");
	if (!f)
		return;
	while (fgets(line, sizeof(line), f) && s_sfp.disabled_count < SF_PACK_MAX_PACKS)
	{
		size_t n = strlen(line);
		while (n > 0 && (line[n - 1] == '\r' || line[n - 1] == '\n' || line[n - 1] == ' '))
			line[--n] = '\0';
		if (line[0])
		{
			snprintf(s_sfp.disabled_ids[s_sfp.disabled_count], 64, "%s", line);
			s_sfp.disabled_count++;
		}
	}
	fclose(f);
}

static void sfp_save_disabled_state(void)
{
	char dir[512];
	char path[560];
	FILE *f;
	int i;

	shared_forge_ensure_dirs();
	if (!shared_forge_packs_dir(dir, sizeof(dir)))
		return;
	snprintf(path, sizeof(path), "%s/disabled_packs.txt", dir);
	f = fopen(path, "wb");
	if (!f)
		return;
	for (i = 0; i < s_sfp.pack_count; i++)
	{
		if (s_sfp.packs[i].active && !s_sfp.packs[i].enabled && s_sfp.packs[i].id[0])
			fprintf(f, "%s\n", s_sfp.packs[i].id);
	}
	fclose(f);
}

static int sfp_is_id_disabled(char const *id)
{
	int i;
	if (!id || !id[0])
		return 0;
	for (i = 0; i < s_sfp.disabled_count; i++)
	{
		if (sfp_stricmp(s_sfp.disabled_ids[i], id) == 0)
			return 1;
	}
	return 0;
}

static void sfp_parse_manifest_kv(char const *txt, uint32_t len, struct shared_forge_pack_info *pk)
{
	uint32_t pos = 0;
	while (pos < len)
	{
		uint32_t end = pos;
		char line[256];
		char *eq;
		size_t cp;

		while (end < len && txt[end] != '\n' && txt[end] != '\r')
			end++;
		cp = (size_t)(end - pos);
		if (cp >= sizeof(line))
			cp = sizeof(line) - 1u;
		memcpy(line, txt + pos, cp);
		line[cp] = '\0';
		eq = strchr(line, '=');
		if (eq)
		{
			char const *k = line;
			char const *v = eq + 1;
			*eq = '\0';
			if (strcmp(k, "id") == 0) snprintf(pk->id, sizeof(pk->id), "%s", v);
			else if (strcmp(k, "name") == 0) snprintf(pk->name, sizeof(pk->name), "%s", v);
			else if (strcmp(k, "version") == 0) snprintf(pk->version, sizeof(pk->version), "%s", v);
			else if (strcmp(k, "author") == 0) snprintf(pk->author, sizeof(pk->author), "%s", v);
			else if (strcmp(k, "license") == 0) snprintf(pk->license, sizeof(pk->license), "%s", v);
			else if (strcmp(k, "category") == 0) snprintf(pk->category, sizeof(pk->category), "%s", v);
			else if (strcmp(k, "description") == 0) snprintf(pk->description, sizeof(pk->description), "%s", v);
		}
		pos = end;
		while (pos < len && (txt[pos] == '\n' || txt[pos] == '\r'))
			pos++;
	}
}

static int sfp_read_file(char const *path, uint8_t **out_buf, uint32_t *out_sz)
{
	FILE *f;
	long sz;
	uint8_t *b;

	*out_buf = NULL;
	*out_sz = 0;
	if (!path || !path[0])
		return 0;
	f = fopen(path, "rb");
	if (!f)
		return 0;
	if (fseek(f, 0, SEEK_END) != 0 || (sz = ftell(f)) <= 0 || (unsigned long)sz > 256UL * 1024UL * 1024UL ||
		fseek(f, 0, SEEK_SET) != 0)
	{
		fclose(f);
		return 0;
	}
	b = (uint8_t *)malloc((size_t)sz);
	if (!b)
	{
		fclose(f);
		return 0;
	}
	if (fread(b, 1, (size_t)sz, f) != (size_t)sz)
	{
		free(b);
		fclose(f);
		return 0;
	}
	fclose(f);
	*out_buf = b;
	*out_sz = (uint32_t)sz;
	return 1;
}

static int sfp_load_pack_file(char const *path)
{
	uint8_t *raw = NULL;
	uint32_t sz = 0;
	uint32_t magic, ver, man_off, man_sz, chk_off, chk_cnt, ent_off, ent_cnt;
	struct sha256 sha;
	uint8_t digest[32];
	struct shared_forge_pack_info *pk;
	uint32_t i;
	int p_idx;
	static char const hex[] = "0123456789abcdef";

	if (s_sfp.pack_count >= SF_PACK_MAX_PACKS || !sfp_ensure_alloc())
		return 0;
	if (!sfp_read_file(path, &raw, &sz) || sz < SF_PACK_HEADER_BYTES)
	{
		free(raw);
		return 0;
	}
	magic = sfp_r32(raw + 0);
	ver = sfp_r32(raw + 4);
	man_off = sfp_r32(raw + 12);
	man_sz = sfp_r32(raw + 16);
	chk_off = sfp_r32(raw + 20);
	chk_cnt = sfp_r32(raw + 24);
	ent_off = sfp_r32(raw + 28);
	ent_cnt = sfp_r32(raw + 32);

	if (magic != SF_PACK_MAGIC || ver != SF_PACK_VERSION ||
		(uint64_t)man_off + (uint64_t)man_sz > (uint64_t)sz ||
		(uint64_t)chk_off + (uint64_t)chk_cnt * SF_PACK_CHUNK_DESC_BYTES > (uint64_t)sz ||
		(uint64_t)ent_off + (uint64_t)ent_cnt * SF_PACK_ENTRY_DESC_BYTES > (uint64_t)sz)
	{
		free(raw);
		return 0;
	}

	sha256_begin(&sha);
	sha256_add(&sha, raw + SF_PACK_HEADER_BYTES, (int)(sz - SF_PACK_HEADER_BYTES));
	sha256_end(&sha, digest);
	if (memcmp(digest, raw + 64u, 32u) != 0)
	{
		free(raw);
		return 0;
	}

	p_idx = s_sfp.pack_count;
	pk = &s_sfp.packs[p_idx];
	memset(pk, 0, sizeof(*pk));
	pk->active = 1;
	pk->sha256_valid = 1;
	for (i = 0; i < 32u; i++)
	{
		pk->sha256_hex[i * 2u] = hex[(digest[i] >> 4) & 0xFu];
		pk->sha256_hex[i * 2u + 1u] = hex[digest[i] & 0xFu];
	}
	pk->sha256_hex[64] = '\0';
	snprintf(pk->file_path, sizeof(pk->file_path), "%s", path);
	pk->chunk_count = chk_cnt;
	pk->entry_start = (uint32_t)s_sfp.entry_count;
	pk->total_raw_bytes = sfp_r64(raw + 36u);
	pk->total_stored_bytes = sfp_r64(raw + 44u);
	sfp_parse_manifest_kv((char const *)(raw + man_off), man_sz, pk);
	if (!pk->name[0])
		snprintf(pk->name, sizeof(pk->name), "%s", pk->id[0] ? pk->id : "Community Pack");
	if (!pk->version[0])
		snprintf(pk->version, sizeof(pk->version), "1.0.0");

	/* Avoid double-registering if mirrored in a fallback folder */
	for (i = 0; (int)i < p_idx; i++)
	{
		if (pk->id[0] && s_sfp.packs[i].id[0] && sfp_stricmp(pk->id, s_sfp.packs[i].id) == 0)
		{
			free(raw);
			return 0;
		}
	}

	pk->enabled = sfp_is_id_disabled(pk->id) ? 0 : 1;

	for (i = 0; i < ent_cnt && s_sfp.entry_count < SF_PACK_MAX_ENTRIES; i++)
	{
		uint8_t const *ed = raw + ent_off + i * SF_PACK_ENTRY_DESC_BYTES;
		struct shared_forge_pack_entry *e = &s_sfp.entries[s_sfp.entry_count++];
		memset(e, 0, sizeof(*e));
		e->active = 1;
		e->pack_index = p_idx;
		e->group_tag = sfp_r32(ed + 0x00u);
		e->flags = sfp_r32(ed + 0x04u);
		snprintf(e->tag_path, sizeof(e->tag_path), "%.255s", (char const *)(ed + 0x08u));
		snprintf(e->display_name, sizeof(e->display_name), "%.63s", (char const *)(ed + 0x108u));
		snprintf(e->source_map, sizeof(e->source_map), "%.63s", (char const *)(ed + 0x148u));
		snprintf(e->source_tag_path, sizeof(e->source_tag_path), "%.255s", (char const *)(ed + 0x188u));
		e->chunk_index = sfp_r32(ed + 0x288u);
		e->scale = sfp_rf32(ed + 0x28Cu);
		if (!(e->scale >= 0.05f && e->scale <= 10.0f)) e->scale = 1.0f;
		e->color_perm = sfp_r16(ed + 0x290u);
		e->physics_mode = sfp_r16(ed + 0x292u);
		e->health_mult = sfp_rf32(ed + 0x294u);
		if (!(e->health_mult > 0.0f && e->health_mult <= 100.0f)) e->health_mult = 1.0f;
		e->shield_mult = sfp_rf32(ed + 0x298u);
		if (!(e->shield_mult > 0.0f && e->shield_mult <= 100.0f)) e->shield_mult = 1.0f;
		e->speed_mult = sfp_rf32(ed + 0x29Cu);
		if (!(e->speed_mult > 0.0f && e->speed_mult <= 100.0f)) e->speed_mult = 1.0f;
	}
	pk->entry_count = (uint32_t)s_sfp.entry_count - pk->entry_start;
	s_sfp.pack_count++;
	free(raw);
	return 1;
}

static void sfp_scan_dir(char const *dir)
{
	if (!dir || !dir[0])
		return;
#ifdef _WIN32
	{
		char pat[560];
		WIN32_FIND_DATAA fd;
		HANDLE h;
		snprintf(pat, sizeof(pat), "%s\\*.ofpack", dir);
		h = FindFirstFileA(pat, &fd);
		if (h != INVALID_HANDLE_VALUE)
		{
			do
			{
				if (!(fd.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY))
				{
					char full[560];
					snprintf(full, sizeof(full), "%s\\%s", dir, fd.cFileName);
					sfp_load_pack_file(full);
				}
			} while (FindNextFileA(h, &fd));
			FindClose(h);
		}
	}
#else
	{
		DIR *d = opendir(dir);
		struct dirent *de;
		if (!d) return;
		while ((de = readdir(d)) != NULL)
		{
			size_t n = strlen(de->d_name);
			if (n > 7 && sfp_stricmp(de->d_name + n - 7, ".ofpack") == 0)
			{
				char full[560];
				snprintf(full, sizeof(full), "%s/%s", dir, de->d_name);
				sfp_load_pack_file(full);
			}
		}
		closedir(d);
	}
#endif
}

void shared_forge_packs_init(void)
{
	if (s_sfp.initialized)
		return;
	shared_forge_packs_scan(1);
}

void shared_forge_packs_scan(int force)
{
	char dir[512];

	if (!sfp_ensure_alloc())
		return;
	if (s_sfp.initialized && !force)
		return;
	s_sfp.initialized = 1;
	memset(s_sfp.packs, 0, sizeof(s_sfp.packs));
	s_sfp.pack_count = 0;
	memset(s_sfp.entries, 0, SF_PACK_MAX_ENTRIES * sizeof(*s_sfp.entries));
	s_sfp.entry_count = 0;

	shared_forge_ensure_dirs();
	sfp_load_disabled_state();

	if (shared_forge_packs_dir(dir, sizeof(dir)))
		sfp_scan_dir(dir);
	/* Standalone fallback so local Faber_data/packs remain visible alongside SharedForge */
	sfp_scan_dir("Faber_data/packs");
}

int shared_forge_packs_count(void)
{
	if (!s_sfp.initialized)
		shared_forge_packs_init();
	return s_sfp.pack_count;
}

struct shared_forge_pack_info const *shared_forge_packs_get(int index)
{
	if (!s_sfp.initialized)
		shared_forge_packs_init();
	if (index < 0 || index >= s_sfp.pack_count)
		return NULL;
	return &s_sfp.packs[index];
}

int shared_forge_packs_toggle_enabled(int index)
{
	if (!s_sfp.initialized)
		shared_forge_packs_init();
	if (index < 0 || index >= s_sfp.pack_count)
		return 0;
	s_sfp.packs[index].enabled = !s_sfp.packs[index].enabled;
	sfp_save_disabled_state();
	return 1;
}

int shared_forge_packs_install_copy(char const *src_ofpack_path, char *err_buf, size_t err_sz)
{
	uint8_t *raw = NULL;
	uint32_t sz = 0;
	char packs_dir[512];
	char dst[560];
	char const *slash;
	char const *leaf;
	FILE *f;

	if (err_buf && err_sz > 0)
		err_buf[0] = '\0';
	if (!src_ofpack_path || !src_ofpack_path[0])
		return 0;
	if (!sfp_read_file(src_ofpack_path, &raw, &sz) || sz < SF_PACK_HEADER_BYTES ||
		sfp_r32(raw) != SF_PACK_MAGIC || sfp_r32(raw + 4) != SF_PACK_VERSION)
	{
		free(raw);
		if (err_buf) snprintf(err_buf, err_sz, "Not a valid .ofpack v1 file");
		return 0;
	}
	shared_forge_ensure_dirs();
	if (!shared_forge_packs_dir(packs_dir, sizeof(packs_dir)))
	{
		free(raw);
		return 0;
	}
	slash = strrchr(src_ofpack_path, '\\');
	if (!slash) slash = strrchr(src_ofpack_path, '/');
	leaf = slash ? (slash + 1) : src_ofpack_path;
	snprintf(dst, sizeof(dst), "%s/%s", packs_dir, leaf);
	f = fopen(dst, "wb");
	if (!f || fwrite(raw, 1, sz, f) != sz)
	{
		if (f) fclose(f);
		free(raw);
		if (err_buf) snprintf(err_buf, err_sz, "Could not write pack into SharedForge/packs");
		return 0;
	}
	fclose(f);
	free(raw);
	shared_forge_packs_scan(1);
	return 1;
}

int shared_forge_packs_remove(int index)
{
	if (!s_sfp.initialized)
		shared_forge_packs_init();
	if (index < 0 || index >= s_sfp.pack_count)
		return 0;
	if (s_sfp.packs[index].file_path[0])
		remove(s_sfp.packs[index].file_path);
	shared_forge_packs_scan(1);
	return 1;
}

int shared_forge_packs_entry_count(void)
{
	if (!s_sfp.initialized)
		shared_forge_packs_init();
	return s_sfp.entry_count;
}

struct shared_forge_pack_entry const *shared_forge_packs_entry_get(int index)
{
	if (!s_sfp.initialized)
		shared_forge_packs_init();
	if (!s_sfp.entries || index < 0 || index >= s_sfp.entry_count)
		return NULL;
	return &s_sfp.entries[index];
}

struct shared_forge_pack_entry const *shared_forge_packs_find_entry(uint32_t group_tag, char const *tag_path)
{
	int i;
	if (!s_sfp.initialized)
		shared_forge_packs_init();
	if (!s_sfp.entries || !tag_path || !tag_path[0])
		return NULL;
	for (i = 0; i < s_sfp.entry_count; i++)
	{
		struct shared_forge_pack_entry const *e = &s_sfp.entries[i];
		if (!e->active)
			continue;
		if (e->pack_index < 0 || e->pack_index >= s_sfp.pack_count || !s_sfp.packs[e->pack_index].enabled)
			continue;
		if ((group_tag == 0 || e->group_tag == group_tag) && sfp_stricmp(e->tag_path, tag_path) == 0)
			return e;
	}
	return NULL;
}

int shared_forge_packs_read_entry_payload(
	struct shared_forge_pack_entry const *entry,
	uint8_t **out_buf,
	size_t *out_sz,
	char *err_buf,
	size_t err_sz)
{
	struct shared_forge_pack_info const *pk;
	FILE *f;
	uint8_t hdr[SF_PACK_HEADER_BYTES];
	uint32_t chk_off, chk_cnt;
	uint8_t cd[SF_PACK_CHUNK_DESC_BYTES];
	uint32_t raw_sz, comp_sz, codec;
	uint64_t doff;
	uint8_t *comp = NULL;
	uint8_t *raw = NULL;
	size_t got = 0;

	if (out_buf) *out_buf = NULL;
	if (out_sz) *out_sz = 0;
	if (err_buf && err_sz > 0) err_buf[0] = '\0';
	if (!entry || entry->pack_index < 0 || entry->pack_index >= s_sfp.pack_count)
		return 0;
	pk = &s_sfp.packs[entry->pack_index];
	if (!pk->file_path[0])
		return 0;

	f = fopen(pk->file_path, "rb");
	if (!f)
		return 0;
	if (fread(hdr, 1, sizeof(hdr), f) != sizeof(hdr) || sfp_r32(hdr) != SF_PACK_MAGIC)
	{
		fclose(f);
		return 0;
	}
	chk_off = sfp_r32(hdr + 20);
	chk_cnt = sfp_r32(hdr + 24);
	if (entry->chunk_index >= chk_cnt)
	{
		fclose(f);
		return 0;
	}
	if (fseek(f, (long)(chk_off + entry->chunk_index * SF_PACK_CHUNK_DESC_BYTES), SEEK_SET) != 0 ||
		fread(cd, 1, sizeof(cd), f) != sizeof(cd))
	{
		fclose(f);
		return 0;
	}
	raw_sz = sfp_r32(cd + 12);
	comp_sz = sfp_r32(cd + 16);
	codec = sfp_r32(cd + 20);
	doff = sfp_r64(cd + 24);
	if (raw_sz == 0 || raw_sz > SF_IO_MAX_ENTRY_BYTES || comp_sz > SF_IO_MAX_PACK_BYTES ||
		(codec != SF_PACK_CODEC_RAW && !sf_check_decompress_ratio(comp_sz, raw_sz, SF_IO_MAX_ENTRY_BYTES, SF_IO_MAX_RATIO_DEFAULT)))
	{
		fclose(f);
		return 0;
	}
	if (entry->tag_path[0] && !sf_path_is_safe_rel(entry->tag_path))
	{
		fclose(f);
		return 0;
	}
	comp = (uint8_t *)malloc(comp_sz ? comp_sz : 1u);
	raw = (uint8_t *)malloc(raw_sz + 1u);
	if (!comp || !raw)
	{
		free(comp); free(raw); fclose(f);
		return 0;
	}
	if (comp_sz > 0 && (fseek(f, (long)doff, SEEK_SET) != 0 || fread(comp, 1, comp_sz, f) != comp_sz))
	{
		free(comp); free(raw); fclose(f);
		return 0;
	}
	fclose(f);

	if (codec == SF_PACK_CODEC_RAW)
	{
		if (comp_sz != raw_sz)
		{
			free(comp); free(raw);
			return 0;
		}
		memcpy(raw, comp, raw_sz);
		got = raw_sz;
	}
	else if (codec == SF_PACK_CODEC_ZSTD)
	{
		if (!sf_zstd_decompress_bounded(comp, comp_sz, raw, raw_sz, &got, SF_IO_MAX_ENTRY_BYTES, SF_IO_MAX_RATIO_DEFAULT) || got != raw_sz)
		{
			free(comp); free(raw);
			if (err_buf) snprintf(err_buf, err_sz, "Zstd unpack failed");
			return 0;
		}
	}
	else if (codec == SF_PACK_CODEC_ZLIB)
	{
		if (!sf_zlib_decompress_bounded(comp, comp_sz, raw, raw_sz, &got, SF_IO_MAX_ENTRY_BYTES, SF_IO_MAX_RATIO_DEFAULT) || got != raw_sz)
		{
			free(comp); free(raw);
			if (err_buf) snprintf(err_buf, err_sz, "Zlib unpack failed");
			return 0;
		}
	}
	else
	{
		free(comp); free(raw);
		return 0;
	}
	free(comp);
	raw[got] = '\0';
	if (out_buf) *out_buf = raw;
	else free(raw);
	if (out_sz) *out_sz = got;
	return 1;
}

int shared_forge_packs_format_active_summary(char *out, size_t cap)
{
	size_t pos = 0;
	int i, count = 0;

	if (!out || cap == 0)
		return 0;
	out[0] = '\0';
	if (!s_sfp.initialized)
		shared_forge_packs_init();
	for (i = 0; i < s_sfp.pack_count; i++)
	{
		if (!s_sfp.packs[i].active || !s_sfp.packs[i].enabled)
			continue;
		if (pos + strlen(s_sfp.packs[i].id) + 4u < cap)
		{
			pos += (size_t)snprintf(out + pos, cap - pos, "%s%s", count ? "," : "", s_sfp.packs[i].id);
			count++;
		}
	}
	return count;
}

int shared_forge_packs_has_pack_id(char const *pack_id)
{
	int i;
	if (!pack_id || !pack_id[0])
		return 0;
	if (!s_sfp.initialized)
		shared_forge_packs_init();
	for (i = 0; i < s_sfp.pack_count; i++)
	{
		if (s_sfp.packs[i].active && s_sfp.packs[i].enabled &&
			sfp_stricmp(s_sfp.packs[i].id, pack_id) == 0)
		{
			return 1;
		}
	}
	return 0;
}
