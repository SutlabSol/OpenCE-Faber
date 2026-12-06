/*
 * FaberCE : Loose Blam & .ocetags Sync Engine with 3-Layer Asset Deduplication
 *
 * Layer 1: Faber_data/cached_tags/resource_maps.idx (bitmaps.map, sounds.map, loc.map)
 * Layer 2: Faber_data/cached_tags/shared_assets.bin + .idx (FNV-1a-64 + SHA-256 + GC)
 * Layer 3: Faber_data/cached_tags/loose_cache\*.floose + loose_manifest.txt ([C])
 *
 * Sync triggers (Option B): Startup when custom_tags/ has files + manual SYNC LOOSE TAGS.
 * Consume & prune (Option A): Only delete source files used exclusively by succeeded
 * root tags; preserve failed tags/deps and unreferenced files; prune empty subdirs.
 */

#include "cseries.h"
#include "halo_port_limits.h"
#include "math/real_math.h"
#include "tag_files/tag_groups.h"
#include "bitmaps/bitmap_group.h"
#include "sound/sound_definitions.h"
#include "models/model_definitions.h"
#include "tag_schema.h"
#include <xtl.h>
#include "zlib_prefixed.h"

#include <ctype.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <stdarg.h>

#include "forge_engine.h"
#include "forge_loose_tags.h"

#undef fopen
#undef fclose
#undef fread
#undef fwrite
#undef fseek
#undef ftell
#undef remove
#undef malloc
#undef calloc
#undef realloc
#undef free

#include "forge_loose_bswap_tables.inc"

/* =========================================================================
 * CONSTANTS & PATHS
 * ========================================================================= */

#ifdef FORGE_LOOSE_TEST_STANDALONE
#define forge_find_close(h) FindClose(h)
#else
#define forge_find_close(h) CloseHandle(h)
#endif

#define LOOSE_PATH_RES_IDX      "Faber_data/cached_tags/resource_maps.idx"
#define LOOSE_PATH_SHARED_BIN   "Faber_data/cached_tags/shared_assets.bin"
#define LOOSE_PATH_SHARED_IDX   "Faber_data/cached_tags/shared_assets.idx"
#define LOOSE_PATH_SHARED_TMP_B "Faber_data/cached_tags/shared_assets.bin.tmp"
#define LOOSE_PATH_SHARED_TMP_I "Faber_data/cached_tags/shared_assets.idx.tmp"
#define LOOSE_PATH_CACHE_DIR    "Faber_data/cached_tags/loose_cache"
#define LOOSE_PATH_MANIFEST     "Faber_data/cached_tags/loose_manifest.txt"
#define LOOSE_PATH_REPORT       "Faber_data/cached_tags/sync_report.log"
#define LOOSE_PATH_INBOX        "Faber_data/custom_tags"

#define RES_IDX_MAGIC    0x50414D52u /* 'RMAP' */
#define SHARED_IDX_MAGIC 0x52414853u /* 'SHAR' */

#define MAX_LOOSE_FILES      2048
#define MAX_LOOSE_PKG_TAGS   256
#define MAX_LOOSE_BITM_SLICES 64
#define MAX_LOOSE_SND_PERMS  256
#define MAX_LOOSE_MOD_PARTS  256

/* =========================================================================
 * HASHING (FNV-1a-64 + C89 SHA-256) & STRING/BUFFER HELPERS
 * ========================================================================= */

static uint64_t loose_fnv1a_64(uint8_t const *data, size_t len)
{
	uint64_t h = 14695981039346656037ULL;
	size_t i;
	for (i = 0; i < len; i++)
	{
		h ^= (uint64_t)data[i];
		h *= 1099511628211ULL;
	}
	return h;
}

static uint64_t loose_fnv1a_64_ci(char const *s)
{
	uint64_t h = 14695981039346656037ULL;
	if (!s)
		return h;
	while (*s)
	{
		unsigned char c = (unsigned char)*s++;
		if (c == '/')
			c = '\\';
		if (c >= 'A' && c <= 'Z')
			c = (unsigned char)(c - 'A' + 'a');
		h ^= (uint64_t)c;
		h *= 1099511628211ULL;
	}
	return h;
}

struct loose_sha256_ctx
{
	uint32_t state[8];
	uint64_t bitlen;
	uint8_t data[64];
	size_t datalen;
};

#define LSHA_ROTR(a,b) (((a) >> (b)) | ((a) << (32 - (b))))
static void loose_sha256_transform(struct loose_sha256_ctx *ctx, uint8_t const data[64])
{
	static uint32_t const k[64] = {
		0x428a2f98u,0x71374491u,0xb5c0fbcfu,0xe9b5dba5u,0x3956c25bu,0x59f111f1u,0x923f82a4u,0xab1c5ed5u,
		0xd807aa98u,0x12835b01u,0x243185beu,0x550c7dc3u,0x72be5d74u,0x80deb1feu,0x9bdc06a7u,0xc19bf174u,
		0xe49b69c1u,0xefbe4786u,0x0fc19dc6u,0x240ca1ccu,0x2de92c6fu,0x4a7484aau,0x5cb0a9dcu,0x76f988dau,
		0x983e5152u,0xa831c66du,0xb00327c8u,0xbf597fc7u,0xc6e00bf3u,0xd5a79147u,0x06ca6351u,0x14292967u,
		0x27b70a85u,0x2e1b2138u,0x4d2c6dfcu,0x53380d13u,0x650a7354u,0x766a0abbu,0x81c2c92eu,0x92722c85u,
		0xa2bfe8a1u,0xa81a664bu,0xc24b8b70u,0xc76c51a3u,0xd192e819u,0xd6990624u,0xf40e3585u,0x106aa070u,
		0x19a4c116u,0x1e376c08u,0x2748774cu,0x34b0bcb5u,0x391c0cb3u,0x4ed8aa4au,0x5b9cca4fu,0x682e6ff3u,
		0x748f82eeu,0x78a5636fu,0x84c87814u,0x8cc70208u,0x90befffau,0xa4506cebu,0xbef9a3f7u,0xc67178f2u
	};
	uint32_t m[64];
	uint32_t a, b, c, d, e, f, g, h, t1, t2;
	int i;

	for (i = 0; i < 16; i++)
	{
		m[i] = ((uint32_t)data[i * 4] << 24) |
		       ((uint32_t)data[i * 4 + 1] << 16) |
		       ((uint32_t)data[i * 4 + 2] << 8) |
		       (uint32_t)data[i * 4 + 3];
	}
	for (; i < 64; i++)
	{
		uint32_t s0 = LSHA_ROTR(m[i - 15], 7) ^ LSHA_ROTR(m[i - 15], 18) ^ (m[i - 15] >> 3);
		uint32_t s1 = LSHA_ROTR(m[i - 2], 17) ^ LSHA_ROTR(m[i - 2], 19) ^ (m[i - 2] >> 10);
		m[i] = m[i - 16] + s0 + m[i - 7] + s1;
	}
	a = ctx->state[0]; b = ctx->state[1]; c = ctx->state[2]; d = ctx->state[3];
	e = ctx->state[4]; f = ctx->state[5]; g = ctx->state[6]; h = ctx->state[7];
	for (i = 0; i < 64; i++)
	{
		uint32_t S1 = LSHA_ROTR(e, 6) ^ LSHA_ROTR(e, 11) ^ LSHA_ROTR(e, 25);
		uint32_t ch = (e & f) ^ ((~e) & g);
		uint32_t S0 = LSHA_ROTR(a, 2) ^ LSHA_ROTR(a, 13) ^ LSHA_ROTR(a, 22);
		uint32_t maj = (a & b) ^ (a & c) ^ (b & c);
		t1 = h + S1 + ch + k[i] + m[i];
		t2 = S0 + maj;
		h = g; g = f; f = e; e = d + t1;
		d = c; c = b; b = a; a = t1 + t2;
	}
	ctx->state[0] += a; ctx->state[1] += b; ctx->state[2] += c; ctx->state[3] += d;
	ctx->state[4] += e; ctx->state[5] += f; ctx->state[6] += g; ctx->state[7] += h;
}

static void loose_sha256_bytes(uint8_t const *in, size_t len, uint8_t out_hash[32], char out_hex[65])
{
	struct loose_sha256_ctx ctx;
	size_t i;
	static char const hex_chars[] = "0123456789abcdef";

	ctx.datalen = 0;
	ctx.bitlen = 0;
	ctx.state[0] = 0x6a09e667u; ctx.state[1] = 0xbb67ae85u;
	ctx.state[2] = 0x3c6ef372u; ctx.state[3] = 0xa54ff53au;
	ctx.state[4] = 0x510e527fu; ctx.state[5] = 0x9b05688cu;
	ctx.state[6] = 0x1f83d9abu; ctx.state[7] = 0x5be0cd19u;

	for (i = 0; i < len; i++)
	{
		ctx.data[ctx.datalen++] = in[i];
		if (ctx.datalen == 64u)
		{
			loose_sha256_transform(&ctx, ctx.data);
			ctx.bitlen += 512ULL;
			ctx.datalen = 0;
		}
	}
	i = ctx.datalen;
	if (ctx.datalen < 56u)
	{
		ctx.data[i++] = 0x80u;
		while (i < 56u) ctx.data[i++] = 0;
	}
	else
	{
		ctx.data[i++] = 0x80u;
		while (i < 64u) ctx.data[i++] = 0;
		loose_sha256_transform(&ctx, ctx.data);
		memset(ctx.data, 0, 56u);
	}
	ctx.bitlen += (uint64_t)ctx.datalen * 8ULL;
	for (i = 0; i < 8; i++)
		ctx.data[63 - i] = (uint8_t)((ctx.bitlen >> (i * 8)) & 0xFFu);
	loose_sha256_transform(&ctx, ctx.data);

	for (i = 0; i < 8; i++)
	{
		out_hash[i * 4 + 0] = (uint8_t)((ctx.state[i] >> 24) & 0xFFu);
		out_hash[i * 4 + 1] = (uint8_t)((ctx.state[i] >> 16) & 0xFFu);
		out_hash[i * 4 + 2] = (uint8_t)((ctx.state[i] >> 8) & 0xFFu);
		out_hash[i * 4 + 3] = (uint8_t)(ctx.state[i] & 0xFFu);
	}
	if (out_hex)
	{
		for (i = 0; i < 32; i++)
		{
			out_hex[i * 2 + 0] = hex_chars[(out_hash[i] >> 4) & 0xFu];
			out_hex[i * 2 + 1] = hex_chars[out_hash[i] & 0xFu];
		}
		out_hex[64] = '\0';
	}
}

static char *loose_base64_encode(uint8_t const *data, size_t len, size_t *out_len)
{
	static char const b64[] = "ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789+/";
	size_t enc_len = ((len + 2u) / 3u) * 4u;
	char *out = (char *)malloc(enc_len + 1u);
	size_t i = 0, o = 0;

	if (!out)
		return NULL;
	while (i < len)
	{
		uint32_t a = i < len ? data[i++] : 0;
		uint32_t b = i < len ? data[i++] : 0;
		uint32_t c = i < len ? data[i++] : 0;
		uint32_t triple = (a << 16) | (b << 8) | c;
		size_t rem = (i > len) ? 0u : 3u;
		(void)rem;
		out[o++] = b64[(triple >> 18) & 0x3Fu];
		out[o++] = b64[(triple >> 12) & 0x3Fu];
		out[o++] = b64[(triple >> 6) & 0x3Fu];
		out[o++] = b64[triple & 0x3Fu];
	}
	if (len % 3u == 1u)
	{
		out[enc_len - 1u] = '=';
		out[enc_len - 2u] = '=';
	}
	else if (len % 3u == 2u)
	{
		out[enc_len - 1u] = '=';
	}
	out[enc_len] = '\0';
	if (out_len)
		*out_len = enc_len;
	return out;
}

static void fourcc_to_str(uint32_t fourcc, char out[5])
{
	out[0] = (char)((fourcc >> 24) & 0xFFu);
	out[1] = (char)((fourcc >> 16) & 0xFFu);
	out[2] = (char)((fourcc >> 8) & 0xFFu);
	out[3] = (char)(fourcc & 0xFFu);
	out[4] = '\0';
}

static void normalize_halo_path_inplace(char *p)
{
	size_t i;
	if (!p)
		return;
	for (i = 0; p[i]; i++)
	{
		if (p[i] == '/')
			p[i] = '\\';
		else if (p[i] >= 'A' && p[i] <= 'Z')
			p[i] = (char)(p[i] - 'A' + 'a');
	}
}

struct loose_str_buf
{
	char *data;
	size_t len;
	size_t cap;
};

static int lsb_ensure(struct loose_str_buf *sb, size_t extra)
{
	size_t need = sb->len + extra + 1u;
	size_t new_cap;
	char *nb;
	if (need <= sb->cap)
		return 1;
	new_cap = (sb->cap == 0u) ? 4096u : sb->cap;
	while (new_cap < need)
		new_cap *= 2u;
	nb = (char *)realloc(sb->data, new_cap);
	if (!nb)
		return 0;
	sb->data = nb;
	sb->cap = new_cap;
	return 1;
}

static int lsb_append_n(struct loose_str_buf *sb, char const *s, size_t n)
{
	if (!lsb_ensure(sb, n))
		return 0;
	if (n > 0)
		memcpy(sb->data + sb->len, s, n);
	sb->len += n;
	sb->data[sb->len] = '\0';
	return 1;
}

static int lsb_append_str(struct loose_str_buf *sb, char const *s)
{
	return lsb_append_n(sb, s, strlen(s));
}

static int lsb_append_fmt(struct loose_str_buf *sb, char const *fmt, ...)
{
	char stack_buf[1024];
	va_list ap;
	int n;
	va_start(ap, fmt);
	n = vsnprintf(stack_buf, sizeof(stack_buf), fmt, ap);
	va_end(ap);
	if (n < 0)
		return 0;
	if ((size_t)n < sizeof(stack_buf))
		return lsb_append_n(sb, stack_buf, (size_t)n);
	{
		char *dyn = (char *)malloc((size_t)n + 1u);
		int ok;
		if (!dyn)
			return 0;
		va_start(ap, fmt);
		vsnprintf(dyn, (size_t)n + 1u, fmt, ap);
		va_end(ap);
		ok = lsb_append_n(sb, dyn, (size_t)n);
		free(dyn);
		return ok;
	}
}

static void lsb_append_json_escaped(struct loose_str_buf *sb, char const *s)
{
	lsb_append_n(sb, "\"", 1);
	while (s && *s)
	{
		unsigned char c = (unsigned char)*s++;
		if (c == '\\') lsb_append_n(sb, "\\\\", 2);
		else if (c == '"') lsb_append_n(sb, "\\\"", 2);
		else if (c == '\n') lsb_append_n(sb, "\\n", 2);
		else if (c == '\r') lsb_append_n(sb, "\\r", 2);
		else if (c == '\t') lsb_append_n(sb, "\\t", 2);
		else if (c >= 0x20u) lsb_append_n(sb, (char const *)&c, 1);
	}
	lsb_append_n(sb, "\"", 1);
}

static uint16_t be16(uint8_t const *p) { return (uint16_t)(((uint16_t)p[0] << 8) | p[1]); }
static uint32_t be32(uint8_t const *p) { return ((uint32_t)p[0] << 24) | ((uint32_t)p[1] << 16) | ((uint32_t)p[2] << 8) | p[3]; }
static uint16_t le16(uint8_t const *p) { return (uint16_t)((uint16_t)p[0] | ((uint16_t)p[1] << 8)); }
static uint32_t le32(uint8_t const *p) { return (uint32_t)p[0] | ((uint32_t)p[1] << 8) | ((uint32_t)p[2] << 16) | ((uint32_t)p[3] << 24); }
static void wr_le32(uint8_t *p, uint32_t v)
{
	p[0] = (uint8_t)(v & 0xFFu); p[1] = (uint8_t)((v >> 8) & 0xFFu);
	p[2] = (uint8_t)((v >> 16) & 0xFFu); p[3] = (uint8_t)((v >> 24) & 0xFFu);
}

/* =========================================================================
 * LAYER 1: CE RESOURCE MAP INDEX (bitmaps.map, sounds.map, loc.map)
 * ========================================================================= */

struct res_idx_stamp
{
	uint64_t size;
	uint64_t mtime;
};

struct res_idx_header
{
	uint32_t magic;
	uint32_t version;
	uint32_t entry_count;
	uint32_t string_bytes;
	struct res_idx_stamp stamps[3];
};

struct res_idx_entry
{
	uint64_t path_hash;
	uint32_t name_off;
	uint32_t data_off;
	uint32_t size;
	uint16_t map_type;   /* FORGE_RES_MAP_* */
	uint16_t is_payload; /* 1 for __pixels / __permutations */
	uint32_t item_index;
};

struct res_idx_mem
{
	int loaded;
	struct res_idx_entry *entries;
	uint32_t count;
	char *strings;
	uint32_t string_bytes;
};

static struct res_idx_mem g_res_idx = { 0, NULL, 0, NULL, 0 };

static int resolve_ce_resource_map_path(int map_type, char *out, size_t out_sz)
{
	static char const *const names[4] = { "", "bitmaps.map", "sounds.map", "loc.map" };
	static char const *const dirs[2] = { "custom_maps", "maps" };
	int d;
	if (map_type < 1 || map_type > 3)
		return 0;
	for (d = 0; d < 2; d++)
	{
		FILE *f;
		snprintf(out, out_sz, "%s/%s", dirs[d], names[map_type]);
		f = fopen(out, "rb");
		if (f)
		{
			fclose(f);
			return 1;
		}
	}
	return 0;
}

static void get_file_stamp(char const *path, struct res_idx_stamp *out)
{
#ifdef _WIN32
	WIN32_FILE_ATTRIBUTE_DATA fad;
	memset(out, 0, sizeof(*out));
	if (path && path[0] && GetFileAttributesExA(path, GetFileExInfoStandard, &fad))
	{
		out->size = ((uint64_t)fad.nFileSizeHigh << 32) | fad.nFileSizeLow;
		out->mtime = ((uint64_t)fad.ftLastWriteTime.dwHighDateTime << 32) | fad.ftLastWriteTime.dwLowDateTime;
	}
#else
	memset(out, 0, sizeof(*out));
	(void)path;
#endif
}

static void res_idx_free(void)
{
	free(g_res_idx.entries);
	free(g_res_idx.strings);
	memset(&g_res_idx, 0, sizeof(g_res_idx));
}

int forge_resource_map_build_index(int force_rebuild)
{
	struct res_idx_stamp cur_stamps[3];
	char map_paths[3][260];
	int mt;

	for (mt = 1; mt <= 3; mt++)
	{
		if (resolve_ce_resource_map_path(mt, map_paths[mt - 1], sizeof(map_paths[mt - 1])))
			get_file_stamp(map_paths[mt - 1], &cur_stamps[mt - 1]);
		else
		{
			map_paths[mt - 1][0] = '\0';
			memset(&cur_stamps[mt - 1], 0, sizeof(cur_stamps[mt - 1]));
		}
	}

	if (!force_rebuild)
	{
		FILE *rf = fopen(LOOSE_PATH_RES_IDX, "rb");
		if (rf)
		{
			struct res_idx_header hdr;
			if (fread(&hdr, 1, sizeof(hdr), rf) == sizeof(hdr) &&
			    hdr.magic == RES_IDX_MAGIC &&
			    hdr.version == 1u &&
			    memcmp(hdr.stamps, cur_stamps, sizeof(cur_stamps)) == 0 &&
			    hdr.entry_count < 200000u &&
			    hdr.string_bytes < 32u * 1024u * 1024u)
			{
				if (g_res_idx.loaded && g_res_idx.count == hdr.entry_count)
				{
					fclose(rf);
					return 1;
				}
				res_idx_free();
				g_res_idx.entries = (struct res_idx_entry *)malloc((size_t)(hdr.entry_count ? hdr.entry_count : 1u) * sizeof(struct res_idx_entry));
				g_res_idx.strings = (char *)malloc(hdr.string_bytes ? hdr.string_bytes : 1u);
				if (g_res_idx.entries && g_res_idx.strings &&
				    (hdr.entry_count == 0 || fread(g_res_idx.entries, sizeof(struct res_idx_entry), hdr.entry_count, rf) == hdr.entry_count) &&
				    (hdr.string_bytes == 0 || fread(g_res_idx.strings, 1, hdr.string_bytes, rf) == hdr.string_bytes))
				{
					g_res_idx.count = hdr.entry_count;
					g_res_idx.string_bytes = hdr.string_bytes;
					g_res_idx.loaded = 1;
					fclose(rf);
					return 1;
				}
				res_idx_free();
			}
			fclose(rf);
		}
	}

	/* Build fresh index from bitmaps.map, sounds.map, loc.map */
	{
		struct res_idx_entry *ents = NULL;
		uint32_t ent_cnt = 0, ent_cap = 4096u;
		struct loose_str_buf str_pool;
		memset(&str_pool, 0, sizeof(str_pool));
		ents = (struct res_idx_entry *)malloc(ent_cap * sizeof(struct res_idx_entry));
		if (!ents)
			return 0;

		for (mt = 1; mt <= 3; mt++)
		{
			FILE *mf;
			uint32_t hdr[4];
			uint32_t names_off, index_off, count, names_len, i;
			char *names_buf;
			uint8_t *idx_buf;

			if (!map_paths[mt - 1][0])
				continue;
			mf = fopen(map_paths[mt - 1], "rb");
			if (!mf)
				continue;
			if (fread(hdr, sizeof(uint32_t), 4, mf) != 4 || hdr[0] != (uint32_t)mt)
			{
				fclose(mf);
				continue;
			}
			names_off = hdr[1];
			index_off = hdr[2];
			count = hdr[3];
			if (index_off <= names_off || count == 0 || count > 100000u || index_off - names_off > 64u * 1024u * 1024u)
			{
				fclose(mf);
				continue;
			}
			names_len = index_off - names_off;
			names_buf = (char *)malloc(names_len + 1u);
			idx_buf = (uint8_t *)malloc((size_t)count * 12u);
			if (names_buf && idx_buf &&
			    fseek(mf, (long)names_off, SEEK_SET) == 0 && fread(names_buf, 1, names_len, mf) == names_len &&
			    fseek(mf, (long)index_off, SEEK_SET) == 0 && fread(idx_buf, 12u, count, mf) == count)
			{
				names_buf[names_len] = '\0';
				for (i = 0; i < count; i++)
				{
					uint32_t noff = le32(idx_buf + i * 12u + 0u);
					uint32_t sz = le32(idx_buf + i * 12u + 4u);
					uint32_t doff = le32(idx_buf + i * 12u + 8u);
					char norm[300];
					size_t nlen;
					int is_pay = 0;
					struct res_idx_entry *e;

					if (noff >= names_len)
						continue;
					snprintf(norm, sizeof(norm), "%s", names_buf + noff);
					normalize_halo_path_inplace(norm);
					nlen = strlen(norm);
					if ((nlen > 8 && strcmp(norm + nlen - 8, "__pixels") == 0) ||
					    (nlen > 14 && strcmp(norm + nlen - 14, "__permutations") == 0))
					{
						is_pay = 1;
					}
					if (ent_cnt >= ent_cap)
					{
						ent_cap *= 2u;
						ents = (struct res_idx_entry *)realloc(ents, ent_cap * sizeof(struct res_idx_entry));
						if (!ents)
							break;
					}
					e = &ents[ent_cnt++];
					e->path_hash = loose_fnv1a_64_ci(norm);
					e->name_off = (uint32_t)str_pool.len;
					e->data_off = doff;
					e->size = sz;
					e->map_type = (uint16_t)mt;
					e->is_payload = (uint16_t)is_pay;
					e->item_index = i;
					lsb_append_n(&str_pool, norm, nlen + 1u);
				}
			}
			free(names_buf);
			free(idx_buf);
			fclose(mf);
		}

		res_idx_free();
		g_res_idx.entries = ents;
		g_res_idx.count = ent_cnt;
		g_res_idx.strings = str_pool.data;
		g_res_idx.string_bytes = (uint32_t)str_pool.len;
		g_res_idx.loaded = 1;

		CreateDirectoryA("Faber_data", NULL);
		CreateDirectoryA("Faber_data/cached_tags", NULL);
		{
			FILE *wf = fopen(LOOSE_PATH_RES_IDX, "wb");
			if (wf)
			{
				struct res_idx_header whdr;
				whdr.magic = RES_IDX_MAGIC;
				whdr.version = 1u;
				whdr.entry_count = g_res_idx.count;
				whdr.string_bytes = g_res_idx.string_bytes;
				memcpy(whdr.stamps, cur_stamps, sizeof(cur_stamps));
				fwrite(&whdr, sizeof(whdr), 1, wf);
				if (g_res_idx.count > 0)
					fwrite(g_res_idx.entries, sizeof(struct res_idx_entry), g_res_idx.count, wf);
				if (g_res_idx.string_bytes > 0)
					fwrite(g_res_idx.strings, 1, g_res_idx.string_bytes, wf);
				fclose(wf);
			}
		}
	}
	return 1;
}

static int res_map_kind_for_group(uint32_t fourcc)
{
	if (fourcc == 'bitm') return FORGE_RES_MAP_BITMAPS;
	if (fourcc == 'snd!') return FORGE_RES_MAP_SOUNDS;
	if (fourcc == 'font' || fourcc == 'ustr' || fourcc == 'hmt ' || fourcc == 'str#')
		return FORGE_RES_MAP_LOC;
	return FORGE_RES_MAP_NONE;
}

int forge_resource_map_lookup(
	uint32_t fourcc,
	char const *tag_path,
	int want_payload,
	int *out_map_type,
	uint32_t *out_item_index,
	uint32_t *out_offset,
	uint32_t *out_size)
{
	int mt = res_map_kind_for_group(fourcc);
	char key[320];
	uint64_t h;
	uint32_t i;

	if (mt == FORGE_RES_MAP_NONE || !tag_path || !tag_path[0])
		return 0;
	if (!g_res_idx.loaded)
		forge_resource_map_build_index(0);

	if (want_payload && mt == FORGE_RES_MAP_BITMAPS)
		snprintf(key, sizeof(key), "%s__pixels", tag_path);
	else if (want_payload && mt == FORGE_RES_MAP_SOUNDS)
		snprintf(key, sizeof(key), "%s__permutations", tag_path);
	else
		snprintf(key, sizeof(key), "%s", tag_path);
	normalize_halo_path_inplace(key);
	h = loose_fnv1a_64_ci(key);

	for (i = 0; i < g_res_idx.count; i++)
	{
		struct res_idx_entry const *e = &g_res_idx.entries[i];
		if ((int)e->map_type == mt && e->path_hash == h && e->name_off < g_res_idx.string_bytes)
		{
			if (strcmp(g_res_idx.strings + e->name_off, key) == 0)
			{
				if (out_map_type) *out_map_type = mt;
				if (out_item_index) *out_item_index = e->item_index;
				if (out_offset) *out_offset = e->data_off;
				if (out_size) *out_size = e->size;
				return 1;
			}
		}
	}
	return 0;
}

int forge_resource_map_match_bytes(
	int map_type,
	char const *tag_path,
	uint8_t const *bytes,
	size_t len,
	uint32_t *out_item_index,
	uint32_t *out_offset,
	uint32_t *out_size)
{
	char map_path[260];
	FILE *mf;
	uint32_t item_idx = 0, item_off = 0, item_sz = 0;
	uint32_t fourcc = (map_type == FORGE_RES_MAP_BITMAPS) ? 'bitm' : ((map_type == FORGE_RES_MAP_SOUNDS) ? 'snd!' : 0u);

	if (map_type < 1 || map_type > 2 || !bytes || len == 0 || !tag_path)
		return 0;
	if (!resolve_ce_resource_map_path(map_type, map_path, sizeof(map_path)))
		return 0;
	if (!g_res_idx.loaded)
		forge_resource_map_build_index(0);

	/* 1. Fast check exact tag_path payload entry in resource_maps.idx (slice match inside multi-subimage container) */
	if (forge_resource_map_lookup(fourcc, tag_path, 1, NULL, &item_idx, &item_off, &item_sz) &&
	    item_sz >= (uint32_t)len && item_sz <= 32u * 1024u * 1024u)
	{
		mf = fopen(map_path, "rb");
		if (mf)
		{
			uint8_t *buf = (uint8_t *)malloc(item_sz);
			if (buf && fseek(mf, (long)item_off, SEEK_SET) == 0 && fread(buf, 1, item_sz, mf) == item_sz)
			{
				size_t p;
				size_t lim = (size_t)item_sz - len;
				for (p = 0; p <= lim; p += 4u)
				{
					if (memcmp(buf + p, bytes, len) == 0)
					{
						if (out_item_index) *out_item_index = item_idx;
						if (out_offset) *out_offset = item_off + (uint32_t)p;
						if (out_size) *out_size = (uint32_t)len;
						free(buf);
						fclose(mf);
						return 1;
					}
				}
				/* also check unaligned tail if len != multiple of 4 */
				for (p = 0; p <= lim; p++)
				{
					if (buf[p] == bytes[0] && memcmp(buf + p, bytes, len) == 0)
					{
						if (out_item_index) *out_item_index = item_idx;
						if (out_offset) *out_offset = item_off + (uint32_t)p;
						if (out_size) *out_size = (uint32_t)len;
						free(buf);
						fclose(mf);
						return 1;
					}
				}
			}
			free(buf);
			fclose(mf);
		}
	}

	/* 2. Content-exact fallback scan across items of exact equal size */
	{
		uint32_t i;
		mf = fopen(map_path, "rb");
		if (mf)
		{
			uint8_t *tmp = NULL;
			for (i = 0; i < g_res_idx.count; i++)
			{
				struct res_idx_entry const *e = &g_res_idx.entries[i];
				if ((int)e->map_type == map_type && e->is_payload && e->size == (uint32_t)len)
				{
					if (!tmp)
						tmp = (uint8_t *)malloc(len);
					if (tmp && fseek(mf, (long)e->data_off, SEEK_SET) == 0 && fread(tmp, 1, len, mf) == len)
					{
						if (memcmp(tmp, bytes, len) == 0)
						{
							if (out_item_index) *out_item_index = e->item_index;
							if (out_offset) *out_offset = e->data_off;
							if (out_size) *out_size = e->size;
							free(tmp);
							fclose(mf);
							return 1;
						}
					}
				}
			}
			free(tmp);
			fclose(mf);
		}
	}
	return 0;
}

int forge_resource_map_read_bytes(
	int map_type,
	uint32_t offset,
	uint32_t size,
	uint8_t **out_buf,
	size_t *out_len)
{
	char map_path[260];
	FILE *mf;
	uint8_t *buf;

	if (out_buf) *out_buf = NULL;
	if (out_len) *out_len = 0;
	if (map_type < 1 || map_type > 3 || size == 0 || size > 64u * 1024u * 1024u)
		return 0;
	if (!resolve_ce_resource_map_path(map_type, map_path, sizeof(map_path)))
		return 0;
	mf = fopen(map_path, "rb");
	if (!mf)
		return 0;
	buf = (uint8_t *)malloc(size);
	if (!buf)
	{
		fclose(mf);
		return 0;
	}
	if (fseek(mf, (long)offset, SEEK_SET) != 0 || fread(buf, 1, size, mf) != size)
	{
		free(buf);
		fclose(mf);
		return 0;
	}
	fclose(mf);
	if (out_buf) *out_buf = buf;
	else free(buf);
	if (out_len) *out_len = (size_t)size;
	return 1;
}

/* =========================================================================
 * LAYER 2: CONTENT-ADDRESSED SHARED ASSET STORE + GC
 * ========================================================================= */

struct shared_idx_header
{
	uint32_t magic;
	uint32_t version;
	uint32_t count;
	uint32_t reserved;
};

struct shared_idx_record
{
	uint64_t fnv1a_64;
	uint32_t size;
	uint32_t kind;
	uint8_t sha256[32];
	uint64_t offset;
	uint32_t refcount;
	uint32_t reserved;
};

static void sha256_bytes_to_hex(uint8_t const sha[32], char out_hex[65])
{
	static char const hex_chars[] = "0123456789abcdef";
	size_t i;
	for (i = 0; i < 32; i++)
	{
		out_hex[i * 2 + 0] = hex_chars[(sha[i] >> 4) & 0xFu];
		out_hex[i * 2 + 1] = hex_chars[sha[i] & 0xFu];
	}
	out_hex[64] = '\0';
}

static int hex_to_sha256_bytes(char const *hex, uint8_t out_sha[32])
{
	size_t i;
	if (!hex || strlen(hex) < 64)
		return 0;
	for (i = 0; i < 32; i++)
	{
		unsigned int v = 0;
		int j;
		for (j = 0; j < 2; j++)
		{
			char c = hex[i * 2 + j];
			unsigned int d;
			if (c >= '0' && c <= '9') d = (unsigned int)(c - '0');
			else if (c >= 'a' && c <= 'f') d = (unsigned int)(c - 'a' + 10);
			else if (c >= 'A' && c <= 'F') d = (unsigned int)(c - 'A' + 10);
			else return 0;
			v = (v << 4) | d;
		}
		out_sha[i] = (uint8_t)v;
	}
	return 1;
}

static int shared_idx_load(struct shared_idx_record **out_recs, uint32_t *out_cnt)
{
	FILE *f = fopen(LOOSE_PATH_SHARED_IDX, "rb");
	struct shared_idx_header hdr;
	struct shared_idx_record *recs;

	*out_recs = NULL;
	*out_cnt = 0;
	if (!f)
		return 1; /* empty valid store */
	if (fread(&hdr, 1, sizeof(hdr), f) != sizeof(hdr) || hdr.magic != SHARED_IDX_MAGIC || hdr.version != 1u || hdr.count > 500000u)
	{
		fclose(f);
		return 0;
	}
	if (hdr.count == 0)
	{
		fclose(f);
		return 1;
	}
	recs = (struct shared_idx_record *)malloc((size_t)hdr.count * sizeof(*recs));
	if (!recs || fread(recs, sizeof(*recs), hdr.count, f) != hdr.count)
	{
		free(recs);
		fclose(f);
		return 0;
	}
	fclose(f);
	*out_recs = recs;
	*out_cnt = hdr.count;
	return 1;
}

static int shared_idx_save(char const *path, struct shared_idx_record const *recs, uint32_t count)
{
	FILE *f;
	struct shared_idx_header hdr;
	CreateDirectoryA("Faber_data", NULL);
	CreateDirectoryA("Faber_data/cached_tags", NULL);
	f = fopen(path, "wb");
	if (!f)
		return 0;
	hdr.magic = SHARED_IDX_MAGIC;
	hdr.version = 1u;
	hdr.count = count;
	hdr.reserved = 0u;
	fwrite(&hdr, sizeof(hdr), 1, f);
	if (count > 0 && recs)
		fwrite(recs, sizeof(*recs), count, f);
	fclose(f);
	return 1;
}

int forge_shared_assets_put(
	uint32_t kind,
	uint8_t const *data,
	size_t size,
	char out_sha256_hex[65],
	uint64_t *out_offset,
	uint32_t *out_size,
	int *out_was_dedup)
{
	uint64_t fnv;
	uint8_t sha[32];
	char hex[65];
	struct shared_idx_record *recs = NULL;
	uint32_t cnt = 0, i;

	if (out_was_dedup) *out_was_dedup = 0;
	if (out_offset) *out_offset = 0;
	if (out_size) *out_size = 0;
	if (out_sha256_hex) out_sha256_hex[0] = '\0';
	if (!data || size == 0 || size > 64u * 1024u * 1024u)
		return 0;

	fnv = loose_fnv1a_64(data, size);
	loose_sha256_bytes(data, size, sha, hex);
	if (!shared_idx_load(&recs, &cnt))
	{
		free(recs);
		recs = NULL;
		cnt = 0;
	}

	for (i = 0; i < cnt; i++)
	{
		if (recs[i].fnv1a_64 == fnv && recs[i].size == (uint32_t)size &&
		    memcmp(recs[i].sha256, sha, 32u) == 0)
		{
			recs[i].refcount++;
			shared_idx_save(LOOSE_PATH_SHARED_IDX, recs, cnt);
			if (out_sha256_hex) memcpy(out_sha256_hex, hex, 65u);
			if (out_offset) *out_offset = recs[i].offset;
			if (out_size) *out_size = recs[i].size;
			if (out_was_dedup) *out_was_dedup = 1;
			free(recs);
			return 1;
		}
	}

	/* Append new unique asset to shared_assets.bin */
	CreateDirectoryA("Faber_data", NULL);
	CreateDirectoryA("Faber_data/cached_tags", NULL);
	{
		FILE *bf = fopen(LOOSE_PATH_SHARED_BIN, "ab+");
		uint64_t off = 0;
		struct shared_idx_record *nrecs;
		struct shared_idx_record *nr;
		if (!bf)
		{
			free(recs);
			return 0;
		}
		fseek(bf, 0, SEEK_END);
		off = (uint64_t)ftell(bf);
		if (fwrite(data, 1, size, bf) != size)
		{
			fclose(bf);
			free(recs);
			return 0;
		}
		fclose(bf);

		nrecs = (struct shared_idx_record *)realloc(recs, ((size_t)cnt + 1u) * sizeof(*nrecs));
		if (!nrecs)
		{
			free(recs);
			return 0;
		}
		nr = &nrecs[cnt];
		memset(nr, 0, sizeof(*nr));
		nr->fnv1a_64 = fnv;
		nr->size = (uint32_t)size;
		nr->kind = kind;
		memcpy(nr->sha256, sha, 32u);
		nr->offset = off;
		nr->refcount = 1u;
		shared_idx_save(LOOSE_PATH_SHARED_IDX, nrecs, cnt + 1u);
		if (out_sha256_hex) memcpy(out_sha256_hex, hex, 65u);
		if (out_offset) *out_offset = off;
		if (out_size) *out_size = (uint32_t)size;
		free(nrecs);
		return 1;
	}
}

int forge_shared_assets_get(
	char const *sha256_hex,
	uint64_t offset,
	uint32_t size,
	uint8_t **out_buf,
	size_t *out_len)
{
	uint8_t want_sha[32];
	struct shared_idx_record *recs = NULL;
	uint32_t cnt = 0, i;
	uint64_t use_off = offset;
	FILE *bf;
	uint8_t *buf;

	if (out_buf) *out_buf = NULL;
	if (out_len) *out_len = 0;
	if (size == 0 || size > 64u * 1024u * 1024u)
		return 0;

	if (sha256_hex && hex_to_sha256_bytes(sha256_hex, want_sha))
	{
		if (shared_idx_load(&recs, &cnt))
		{
			int matched = 0;
			for (i = 0; i < cnt; i++)
			{
				if (recs[i].size == size && memcmp(recs[i].sha256, want_sha, 32u) == 0)
				{
					use_off = recs[i].offset;
					matched = 1;
					break;
				}
			}
			free(recs);
			if (!matched && offset == 0u)
			{
				/* check offset 0 directly just in case; else fail */
			}
		}
	}

	bf = fopen(LOOSE_PATH_SHARED_BIN, "rb");
	if (!bf)
		return 0;
	buf = (uint8_t *)malloc(size);
	if (!buf)
	{
		fclose(bf);
		return 0;
	}
	if (fseek(bf, (long)use_off, SEEK_SET) != 0 || fread(buf, 1, size, bf) != size)
	{
		free(buf);
		fclose(bf);
		return 0;
	}
	fclose(bf);
	if (out_buf) *out_buf = buf;
	else free(buf);
	if (out_len) *out_len = (size_t)size;
	return 1;
}

int forge_shared_assets_gc(void)
{
#ifdef _WIN32
	struct shared_idx_record *recs = NULL;
	uint32_t cnt = 0, i;
	uint8_t *used;
	char **kept_shas = NULL;
	int kept_cnt = 0, kept_cap = 0;
	WIN32_FIND_DATAA fd;
	HANDLE h;
	char pat[260];
	FILE *old_bin, *new_bin;
	struct shared_idx_record *new_recs;
	uint32_t new_cnt = 0;

	if (!shared_idx_load(&recs, &cnt) || cnt == 0)
	{
		free(recs);
		return 1;
	}
	used = (uint8_t *)calloc(cnt, 1);
	if (!used)
	{
		free(recs);
		return 0;
	}

	/* Collect all referenced sha256 strings across remaining .floose files */
	snprintf(pat, sizeof(pat), "%s/*.floose", LOOSE_PATH_CACHE_DIR);
	h = FindFirstFileA(pat, &fd);
	if (h != INVALID_HANDLE_VALUE)
	{
		do
		{
			if (!(fd.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY))
			{
				char fpath[512];
				size_t ulen = 0;
				int wc = 0;
				uint8_t *ubuf;
				snprintf(fpath, sizeof(fpath), "%s/%s", LOOSE_PATH_CACHE_DIR, fd.cFileName);
				ubuf = forge_read_and_decompress_ocetags_file(fpath, &ulen, &wc);
				if (ubuf && ulen > 32u)
				{
					char const *txt = (char const *)ubuf;
					size_t p = 0;
					while (p + 70u < ulen)
					{
						char const *hit = strstr(txt + p, "\"sha256\"");
						if (!hit)
							break;
						p = (size_t)(hit - txt) + 8u;
						while (p < ulen && txt[p] != '"' && txt[p] != '}')
							p++;
						if (p < ulen && txt[p] == '"' && p + 65u < ulen)
						{
							char *hex = (char *)malloc(65u);
							if (hex)
							{
								memcpy(hex, txt + p + 1u, 64u);
								hex[64] = '\0';
								if (kept_cnt >= kept_cap)
								{
									kept_cap = kept_cap ? kept_cap * 2 : 128;
									kept_shas = (char **)realloc(kept_shas, (size_t)kept_cap * sizeof(char *));
								}
								if (kept_shas)
									kept_shas[kept_cnt++] = hex;
								else
									free(hex);
							}
							p += 65u;
						}
					}
				}
				free(ubuf);
			}
		} while (FindNextFileA(h, &fd));
		forge_find_close(h);
	}

	for (i = 0; i < cnt; i++)
	{
		char rhex[65];
		int k;
		sha256_bytes_to_hex(recs[i].sha256, rhex);
		for (k = 0; k < kept_cnt; k++)
		{
			if (strcmp(rhex, kept_shas[k]) == 0)
			{
				used[i] = 1;
				break;
			}
		}
	}
	for (i = 0; (int)i < kept_cnt; i++)
		free(kept_shas[i]);
	free(kept_shas);

	old_bin = fopen(LOOSE_PATH_SHARED_BIN, "rb");
	new_bin = fopen(LOOSE_PATH_SHARED_TMP_B, "wb");
	new_recs = (struct shared_idx_record *)calloc(cnt, sizeof(*new_recs));
	if (old_bin && new_bin && new_recs)
	{
		for (i = 0; i < cnt; i++)
		{
			uint8_t *blob;
			uint64_t noff;
			if (!used[i] || recs[i].size == 0)
				continue;
			blob = (uint8_t *)malloc(recs[i].size);
			if (!blob)
				continue;
			if (fseek(old_bin, (long)recs[i].offset, SEEK_SET) == 0 &&
			    fread(blob, 1, recs[i].size, old_bin) == recs[i].size)
			{
				noff = (uint64_t)ftell(new_bin);
				fwrite(blob, 1, recs[i].size, new_bin);
				new_recs[new_cnt] = recs[i];
				new_recs[new_cnt].offset = noff;
				new_cnt++;
			}
			free(blob);
		}
		fclose(old_bin);
		fclose(new_bin);
		shared_idx_save(LOOSE_PATH_SHARED_TMP_I, new_recs, new_cnt);
		remove(LOOSE_PATH_SHARED_BIN);
		remove(LOOSE_PATH_SHARED_IDX);
		if (new_cnt > 0)
		{
			rename(LOOSE_PATH_SHARED_TMP_B, LOOSE_PATH_SHARED_BIN);
			rename(LOOSE_PATH_SHARED_TMP_I, LOOSE_PATH_SHARED_IDX);
		}
		else
		{
			remove(LOOSE_PATH_SHARED_TMP_B);
			remove(LOOSE_PATH_SHARED_TMP_I);
		}
	}
	else
	{
		if (old_bin) fclose(old_bin);
		if (new_bin) fclose(new_bin);
		remove(LOOSE_PATH_SHARED_TMP_B);
	}
	free(new_recs);
	free(used);
	free(recs);
	return 1;
#else
	return 1;
#endif
}

/* =========================================================================
 * LAYER 3 JSON ASSET DECODER & MANIFEST HELPERS
 * ========================================================================= */

uint8_t *forge_decode_json_asset_blob(
	char const *json,
	size_t obj_start,
	size_t obj_end,
	char const *primary_key,
	char const *fallback_key,
	size_t *out_len,
	int *out_from_res_map)
{
	size_t rpos = 0, rend = 0;

	if (out_len) *out_len = 0;
	if (out_from_res_map) *out_from_res_map = 0;
	if (!json || obj_end <= obj_start)
		return NULL;

	/* 1. Layer 1 resourceMapRef inside object OR subkey (<primary_key>ResRef) */
	if (forge_ocetags_json_find_key_range(json, obj_start, obj_end, "resourceMapRef", &rpos) &&
	    forge_ocetags_json_skip_value(json, rpos, obj_end, &rend))
	{
		uint32_t mtype = 0, off = 0, sz = 0;
		if (forge_ocetags_json_get_u32(json, rpos, rend, "map", &mtype) &&
		    forge_ocetags_json_get_u32(json, rpos, rend, "offset", &off) &&
		    forge_ocetags_json_get_u32(json, rpos, rend, "size", &sz))
		{
			uint8_t *buf = NULL;
			if (forge_resource_map_read_bytes((int)mtype, off, sz, &buf, out_len))
			{
				if (out_from_res_map) *out_from_res_map = 1;
				return buf;
			}
		}
	}

	/* 2. Layer 2 sharedAssetRef (for "data" OR named subkey for gbxmodel vertices/triangles) */
	{
		char const *skey = "sharedAssetRef";
		if (primary_key && strncmp(primary_key, "vertex", 6) == 0)
			skey = "vertexSharedRef";
		else if (primary_key && strncmp(primary_key, "triangle", 8) == 0)
			skey = "triangleSharedRef";

		if (forge_ocetags_json_find_key_range(json, obj_start, obj_end, skey, &rpos) &&
		    forge_ocetags_json_skip_value(json, rpos, obj_end, &rend))
		{
			char sha[80];
			uint32_t off = 0, sz = 0;
			sha[0] = '\0';
			forge_ocetags_json_get_str(json, rpos, rend, "sha256", sha, sizeof(sha));
			forge_ocetags_json_get_u32(json, rpos, rend, "offset", &off);
			if (forge_ocetags_json_get_u32(json, rpos, rend, "size", &sz))
			{
				uint8_t *buf = NULL;
				if (forge_shared_assets_get(sha, (uint64_t)off, sz, &buf, out_len))
					return buf;
			}
		}
	}

	/* 3. Legacy base64 fallback */
	{
		uint8_t *raw = forge_ocetags_json_decode_base64_key(json, obj_start, obj_end, primary_key, out_len);
		if (!raw && fallback_key)
			raw = forge_ocetags_json_decode_base64_key(json, obj_start, obj_end, fallback_key, out_len);
		return raw;
	}
}

int forge_loose_find_floose_path(uint32_t group_tag, char const *tag_path, char *out_path, size_t out_sz)
{
	char safe_stem[128];
	FILE *f;
	if (!tag_path || !tag_path[0] || !out_path || out_sz == 0)
		return 0;
	forge_make_safe_ocetags_stem(group_tag, tag_path, safe_stem, sizeof(safe_stem));
	snprintf(out_path, out_sz, "%s/%s.floose", LOOSE_PATH_CACHE_DIR, safe_stem);
	f = fopen(out_path, "rb");
	if (f)
	{
		fclose(f);
		return 1;
	}
	return 0;
}

static void manifest_remove_entry(char const *manifest_path, uint32_t group_tag, char const *tag_path)
{
	FILE *rf = fopen(manifest_path, "r");
	struct loose_str_buf sb;
	char line[512];
	char gstr[5];
	FILE *wf;

	if (!rf)
		return;
	fourcc_to_str(group_tag, gstr);
	memset(&sb, 0, sizeof(sb));
	while (fgets(line, sizeof(line), rf))
	{
		char grp[16], tp[256];
		int c = 0, s = 0;
		tp[0] = '\0';
		if (sscanf(line, "%4s|%d|%d|%255[^\r\n|]", grp, &c, &s, tp) == 4)
		{
			if (_stricmp(grp, gstr) == 0 && _stricmp(tp, tag_path) == 0)
				continue;
		}
		lsb_append_str(&sb, line);
	}
	fclose(rf);
	wf = fopen(manifest_path, "wb");
	if (wf)
	{
		if (sb.data && sb.len > 0)
			fwrite(sb.data, 1, sb.len, wf);
		fclose(wf);
	}
	free(sb.data);
}

void forge_loose_remove_tag_from_cache(uint32_t group_tag, char const *tag_path)
{
	char fpath[512];
	if (forge_loose_find_floose_path(group_tag, tag_path, fpath, sizeof(fpath)))
		remove(fpath);
	manifest_remove_entry(LOOSE_PATH_MANIFEST, group_tag, tag_path);
	forge_shared_assets_gc();
}

/* =========================================================================
 * HEK / INVADER LOOSE BLAM FILE PARSER & EXTENSION MAP
 * ========================================================================= */

static uint32_t hek_ext_to_fourcc(char const *ext)
{
	static struct { char const *ext; uint32_t fourcc; } const tbl[] = {
		{ ".scenery", 'scen' },
		{ ".vehicle", 'vehi' },
		{ ".weapon", 'weap' },
		{ ".equipment", 'eqip' },
		{ ".biped", 'bipd' },
		{ ".actor_variant", 'actv' },
		{ ".actor", 'actr' },
		{ ".gbxmodel", 'mod2' },
		{ ".model", 'mode' },
		{ ".model_collision_geometry", 'coll' },
		{ ".collision_model", 'coll' },
		{ ".physics", 'phys' },
		{ ".model_animations", 'antr' },
		{ ".bitmap", 'bitm' },
		{ ".sound", 'snd!' },
		{ ".shader_model", 'soso' },
		{ ".shader_environment", 'senv' },
		{ ".shader_transparent_chicago", 'schi' },
		{ ".shader_transparent_chicago_extended", 'scex' },
		{ ".shader_transparent_generic", 'sotr' },
		{ ".shader_transparent_glass", 'sgla' },
		{ ".shader_transparent_meter", 'smet' },
		{ ".shader_transparent_plasma", 'spla' },
		{ ".shader_transparent_water", 'swat' },
		{ ".shader", 'shdr' },
		{ ".projectile", 'proj' },
		{ ".damage_effect", 'jpt!' },
		{ ".continuous_damage_effect", 'cdmg' },
		{ ".effect", 'effe' },
		{ ".particle", 'part' },
		{ ".particle_system", 'pctl' },
		{ ".light", 'ligh' },
		{ ".light_volume", 'mgs2' },
		{ ".lens_flare", 'lens' },
		{ ".device_machine", 'mach' },
		{ ".device_control", 'ctrl' },
		{ ".device_light_fixture", 'lifi' },
		{ ".device", 'devi' },
		{ ".sound_looping", 'lsnd' },
		{ ".sound_scenery", 'ssce' },
		{ ".sound_environment", 'snde' },
		{ ".weapon_hud_interface", 'wphi' },
		{ ".unit_hud_interface", 'unhi' },
		{ ".grenade_hud_interface", 'grhi' },
		{ ".unicode_string_list", 'ustr' },
		{ ".hud_message_text", 'hmt ' },
		{ ".point_physics", 'pphy' },
		{ ".contrail", 'cont' },
		{ ".decal", 'deca' },
		{ ".glow", 'glw!' },
		{ ".lightning", 'elec' },
		{ ".antenna", 'ant!' },
		{ ".flag", 'flag' },
		{ ".garbage", 'garb' },
		{ ".meter", 'metr' },
		{ ".material_effects", 'foot' },
		{ ".dialogue", 'udlg' },
		{ ".item_collection", 'itmc' }
	};
	size_t i;
	if (!ext || !ext[0])
		return 0u;
	for (i = 0; i < sizeof(tbl) / sizeof(tbl[0]); i++)
	{
		if (_stricmp(ext, tbl[i].ext) == 0)
			return tbl[i].fourcc;
	}
	return 0u;
}

static int is_placeable_root_fourcc(uint32_t fourcc)
{
	return (fourcc == 'scen' || fourcc == 'vehi' || fourcc == 'weap' ||
	        fourcc == 'eqip' || fourcc == 'bipd' || fourcc == 'actv' ||
	        fourcc == 'mach' || fourcc == 'ctrl' || fourcc == 'lifi' ||
	        fourcc == 'garb');
}

static int classify_forge_cat_for_group(uint32_t grp, char const *tag_path)
{
	char lower[256];
	snprintf(lower, sizeof(lower), "%s", tag_path ? tag_path : "");
	normalize_halo_path_inplace(lower);
	if (grp == 'weap') return _forge_cat_weapons;
	if (grp == 'eqip' || grp == 'garb') return _forge_cat_equipment;
	if (grp == 'vehi') return _forge_cat_vehicles;
	if (grp == 'bipd') return _forge_cat_bipeds;
	if (grp == 'actv') return _forge_cat_ai_squads;
	if (grp == 'lifi') return _forge_cat_lights;
	if (grp == 'mach' || grp == 'ctrl')
	{
		if (strstr(lower, "light") || strstr(lower, "lamp") || strstr(lower, "beacon"))
			return _forge_cat_lights;
		return _forge_cat_barriers_devices;
	}
	if (strstr(lower, "light") || strstr(lower, "lamp") || strstr(lower, "lantern") || strstr(lower, "beacon"))
		return _forge_cat_lights;
	return _forge_cat_scenery;
}

struct loose_file_rec
{
	char disk_path[512];
	char rel_path[320];  /* relative under custom_tags/ with backslashes, lowercase */
	char tag_path[256];  /* normalized Halo tag path without ext */
	uint32_t fourcc;
	int is_ocetags;
	int is_loose_blam;
	int used_by_succeeded;
	int used_by_failed;
};

struct loose_scan_ctx
{
	struct loose_file_rec *files;
	int count;
};

static void strip_pack_and_tags_prefix(char const *rel_with_no_ext, char *out_tag_path, size_t out_sz)
{
	static char const *const known_roots[] = {
		"scenery\\", "weapons\\", "vehicles\\", "characters\\", "effects\\",
		"sound\\", "levels\\", "ui\\", "globals\\", "powerups\\", "sky\\",
		"devices\\", "bitmaps\\", "shaders\\", "ai\\", "camera\\", "rasterizer\\"
	};
	char tmp[320];
	char const *tags_hit;
	size_t k;

	snprintf(tmp, sizeof(tmp), "%s", rel_with_no_ext);
	normalize_halo_path_inplace(tmp);

	/* 1. If path contains "\tags\" or starts with "tags\", strip up through "tags\" */
	if (_strnicmp(tmp, "tags\\", 5) == 0)
	{
		snprintf(out_tag_path, out_sz, "%s", tmp + 5);
		return;
	}
	tags_hit = strstr(tmp, "\\tags\\");
	if (tags_hit)
	{
		snprintf(out_tag_path, out_sz, "%s", tags_hit + 6);
		return;
	}

	/* 2. If user dropped a pack folder e.g. my_mod\weapons\br\br, strip before known root */
	for (k = 0; k < sizeof(known_roots) / sizeof(known_roots[0]); k++)
	{
		char const *hit;
		if (_strnicmp(tmp, known_roots[k], strlen(known_roots[k])) == 0)
		{
			snprintf(out_tag_path, out_sz, "%s", tmp);
			return;
		}
		hit = strstr(tmp, known_roots[k]);
		if (hit && hit > tmp && hit[-1] == '\\')
		{
			snprintf(out_tag_path, out_sz, "%s", hit);
			return;
		}
	}

	snprintf(out_tag_path, out_sz, "%s", tmp);
}

#ifdef _WIN32
static void scan_custom_tags_recursive(struct loose_scan_ctx *ctx, char const *disk_dir, char const *rel_prefix)
{
	char pat[512];
	WIN32_FIND_DATAA fd;
	HANDLE h;

	snprintf(pat, sizeof(pat), "%s\\*", disk_dir);
	h = FindFirstFileA(pat, &fd);
	if (h == INVALID_HANDLE_VALUE)
		return;
	do
	{
		char child_disk[512];
		char child_rel[320];
		if (strcmp(fd.cFileName, ".") == 0 || strcmp(fd.cFileName, "..") == 0)
			continue;
		snprintf(child_disk, sizeof(child_disk), "%s/%s", disk_dir, fd.cFileName);
		if (rel_prefix && rel_prefix[0])
			snprintf(child_rel, sizeof(child_rel), "%s\\%s", rel_prefix, fd.cFileName);
		else
			snprintf(child_rel, sizeof(child_rel), "%s", fd.cFileName);

		if (fd.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY)
		{
			scan_custom_tags_recursive(ctx, child_disk, child_rel);
		}
		else if (ctx->count < MAX_LOOSE_FILES)
		{
			struct loose_file_rec *rec = &ctx->files[ctx->count++];
			char *dot = strrchr(fd.cFileName, '.');
			memset(rec, 0, sizeof(*rec));
			snprintf(rec->disk_path, sizeof(rec->disk_path), "%s", child_disk);
			snprintf(rec->rel_path, sizeof(rec->rel_path), "%s", child_rel);
			normalize_halo_path_inplace(rec->rel_path);

			if (dot && _stricmp(dot, ".ocetags") == 0)
			{
				rec->is_ocetags = 1;
			}
			else if (dot)
			{
				uint32_t fcc = hek_ext_to_fourcc(dot);
				if (fcc != 0u)
				{
					char no_ext[320];
					char *rdot;
					snprintf(no_ext, sizeof(no_ext), "%s", rec->rel_path);
					rdot = strrchr(no_ext, '.');
					if (rdot) *rdot = '\0';
					strip_pack_and_tags_prefix(no_ext, rec->tag_path, sizeof(rec->tag_path));
					rec->fourcc = fcc;
					rec->is_loose_blam = 1;
				}
			}
		}
	} while (FindNextFileA(h, &fd));
	forge_find_close(h);
}

static int probe_pending_sources_recursive(char const *disk_dir)
{
	char pat[512];
	WIN32_FIND_DATAA fd;
	HANDLE h;
	int found = 0;

	snprintf(pat, sizeof(pat), "%s\\*", disk_dir);
	h = FindFirstFileA(pat, &fd);
	if (h == INVALID_HANDLE_VALUE)
		return 0;
	do
	{
		if (strcmp(fd.cFileName, ".") == 0 || strcmp(fd.cFileName, "..") == 0)
			continue;
		if (fd.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY)
		{
			char sub[512];
			snprintf(sub, sizeof(sub), "%s/%s", disk_dir, fd.cFileName);
			if (probe_pending_sources_recursive(sub))
			{
				found = 1;
				break;
			}
		}
		else
		{
			char const *dot = strrchr(fd.cFileName, '.');
			if (dot && (_stricmp(dot, ".ocetags") == 0 || hek_ext_to_fourcc(dot) != 0u))
			{
				found = 1;
				break;
			}
		}
	} while (FindNextFileA(h, &fd));
	forge_find_close(h);
	return found;
}
#endif

int forge_loose_tags_has_pending_sources(void)
{
#ifdef _WIN32
	return probe_pending_sources_recursive(LOOSE_PATH_INBOX);
#else
	return 0;
#endif
}

/* =========================================================================
 * BINARY STREAM READER & ENDIAN CONVERTER FOR HEK LOOSE TAGS
 * ========================================================================= */

static struct forge_loose_bswap_desc const *find_bswap_desc(char const *schema_name)
{
	size_t i;
	if (!schema_name)
		return NULL;
	for (i = 0; s_forge_loose_bswap_descs[i].schema_name != NULL; i++)
	{
		if (strcmp(s_forge_loose_bswap_descs[i].schema_name, schema_name) == 0)
			return &s_forge_loose_bswap_descs[i];
	}
	return NULL;
}

static void apply_bswap_desc(struct forge_loose_bswap_desc const *desc, uint8_t *buf, size_t struct_sz)
{
	struct forge_loose_bswap_op const *op;
	if (!desc || !desc->ops)
		return;
	for (op = desc->ops; op->width != 0u; op++)
	{
		uint16_t k;
		for (k = 0; k < op->count; k++)
		{
			size_t o = (size_t)op->offset + (size_t)k * (size_t)op->width;
			if (o + (size_t)op->width > struct_sz)
				break;
			if (op->width == 2u)
			{
				uint8_t tmp = buf[o];
				buf[o] = buf[o + 1];
				buf[o + 1] = tmp;
			}
			else if (op->width == 4u)
			{
				uint8_t t0 = buf[o], t1 = buf[o + 1];
				buf[o] = buf[o + 3]; buf[o + 1] = buf[o + 2];
				buf[o + 2] = t1; buf[o + 3] = t0;
			}
		}
	}
}

struct loose_parsed_ref
{
	uint32_t fourcc;
	char path[256];
};

struct loose_bitm_slice
{
	uint8_t *pixels;
	size_t size;
	uint32_t offset_field_off; /* relative to bitmap_group root +0x18 inside bitmap_data */
};

struct loose_snd_slice
{
	uint8_t *samples;
	size_t size;
	uint32_t perm_offset_field_off; /* relative to sound_definition root +0x40 inside perm */
};

struct loose_mod_part_asset
{
	uint16_t geom_idx;
	uint16_t part_idx;
	uint8_t *verts;
	size_t verts_bytes;
	uint8_t *tris;
	size_t tris_bytes;
};

struct loose_parsed_tag
{
	uint32_t fourcc;
	char path[256];
	uint32_t orig_index;
	int file_index;          /* index in scan_ctx, or -1 if externalStockRef stub */
	int external_stock_ref;
	uint8_t *raw;
	size_t raw_len;
	size_t raw_cap;

	struct loose_parsed_ref *deps;
	int dep_count;
	int dep_cap;

	struct loose_bitm_slice bitm_slices[MAX_LOOSE_BITM_SLICES];
	int bitm_slice_count;

	struct loose_snd_slice snd_slices[MAX_LOOSE_SND_PERMS];
	int snd_slice_count;

	struct loose_mod_part_asset mod_parts[MAX_LOOSE_MOD_PARTS];
	int mod_part_count;
};

static uint32_t loose_out_reserve(struct loose_parsed_tag *pt, size_t nbytes, size_t align)
{
	size_t start;
	if (!pt)
		return 0u;
	start = (pt->raw_len + (align - 1u)) & ~(align - 1u);
	if (start + nbytes > pt->raw_cap)
	{
		size_t ncap = pt->raw_cap ? pt->raw_cap : 4096u;
		uint8_t *nb;
		while (ncap < start + nbytes)
			ncap *= 2u;
		nb = (uint8_t *)realloc(pt->raw, ncap);
		if (!nb)
			return 0u;
		memset(nb + pt->raw_len, 0, ncap - pt->raw_len);
		pt->raw = nb;
		pt->raw_cap = ncap;
	}
	if (start > pt->raw_len)
		memset(pt->raw + pt->raw_len, 0, start - pt->raw_len);
	pt->raw_len = start + nbytes;
	return (uint32_t)start;
}

static void loose_record_dep(struct loose_parsed_tag *pt, uint32_t grp, char const *path)
{
	int i;
	if (!pt || !path || !path[0] || grp == 0u)
		return;
	for (i = 0; i < pt->dep_count; i++)
	{
		if (pt->deps[i].fourcc == grp && _stricmp(pt->deps[i].path, path) == 0)
			return;
	}
	if (pt->dep_count >= pt->dep_cap)
	{
		pt->dep_cap = pt->dep_cap ? pt->dep_cap * 2 : 16;
		pt->deps = (struct loose_parsed_ref *)realloc(pt->deps, (size_t)pt->dep_cap * sizeof(*pt->deps));
	}
	if (pt->deps)
	{
		pt->deps[pt->dep_count].fourcc = grp;
		snprintf(pt->deps[pt->dep_count].path, sizeof(pt->deps[pt->dep_count].path), "%s", path);
		normalize_halo_path_inplace(pt->deps[pt->dep_count].path);
		pt->dep_count++;
	}
}

/* Record parsed reference offset inside raw tag buffer so linker can patch orig_index later */
struct loose_ref_patch
{
	uint32_t ref_field_off; /* +0..+15 tag_reference in pt->raw */
	uint32_t fourcc;
	char path[256];
};

struct loose_walk_state
{
	uint8_t const *src;
	size_t src_len;
	size_t src_pos;
	struct loose_parsed_tag *pt;
	struct loose_ref_patch *patches;
	int patch_count;
	int patch_cap;
	uint8_t *bitm_pixel_pool;
	size_t bitm_pixel_pool_len;
	uint16_t cur_geom_idx;
	int error;
};

static void loose_add_ref_patch(struct loose_walk_state *ws, uint32_t off, uint32_t fcc, char const *path)
{
	if (ws->patch_count >= ws->patch_cap)
	{
		ws->patch_cap = ws->patch_cap ? ws->patch_cap * 2 : 32;
		ws->patches = (struct loose_ref_patch *)realloc(ws->patches, (size_t)ws->patch_cap * sizeof(*ws->patches));
	}
	if (ws->patches)
	{
		struct loose_ref_patch *rp = &ws->patches[ws->patch_count++];
		rp->ref_field_off = off;
		rp->fourcc = fcc;
		snprintf(rp->path, sizeof(rp->path), "%s", path);
		normalize_halo_path_inplace(rp->path);
	}
}

struct loose_sorted_field
{
	long offset;
	short type;
	short count;
	short size;
	void const *definition;
	int synthetic_kind; /* 0=schema, 1=bitm_import, 2=bitm_pixel_data, 3=snd_samples */
};

static int cmp_loose_sorted_field(void const *a, void const *b)
{
	struct loose_sorted_field const *fa = (struct loose_sorted_field const *)a;
	struct loose_sorted_field const *fb = (struct loose_sorted_field const *)b;
	if (fa->offset < fb->offset) return -1;
	if (fa->offset > fb->offset) return 1;
	return 0;
}

static void swap_uncompressed_verts_to_le(uint8_t *vbuf, int32_t vcnt)
{
	int32_t i;
	for (i = 0; i < vcnt; i++)
	{
		uint8_t *v = vbuf + (size_t)i * 68u;
		int k;
		/* 14 reals (56B) */
		for (k = 0; k < 14; k++)
		{
			size_t o = (size_t)k * 4u;
			uint8_t t0 = v[o], t1 = v[o + 1];
			v[o] = v[o + 3]; v[o + 1] = v[o + 2]; v[o + 2] = t1; v[o + 3] = t0;
		}
		/* 2 shorts (4B) */
		for (k = 0; k < 2; k++)
		{
			size_t o = 56u + (size_t)k * 2u;
			uint8_t t = v[o]; v[o] = v[o + 1]; v[o + 1] = t;
		}
		/* 2 reals (8B) */
		for (k = 0; k < 2; k++)
		{
			size_t o = 60u + (size_t)k * 4u;
			uint8_t t0 = v[o], t1 = v[o + 1];
			v[o] = v[o + 3]; v[o + 1] = v[o + 2]; v[o + 2] = t1; v[o + 3] = t0;
		}
	}
}

/* Convert triangle list (N x int16[3]) to even-parity degenerate triangle strip */
static uint8_t *build_strip_from_triangles(uint8_t const *tri_be, int32_t tri_cnt, size_t *out_bytes)
{
	uint16_t *strip;
	size_t cap, len = 0;
	int32_t t;

	*out_bytes = 0;
	if (tri_cnt <= 0)
		return NULL;
	cap = (size_t)tri_cnt * 7u + 4u;
	strip = (uint16_t *)malloc(cap * sizeof(uint16_t));
	if (!strip)
		return NULL;

	for (t = 0; t < tri_cnt; t++)
	{
		uint16_t i0 = be16(tri_be + (size_t)t * 6u + 0u);
		uint16_t i1 = be16(tri_be + (size_t)t * 6u + 2u);
		uint16_t i2 = be16(tri_be + (size_t)t * 6u + 4u);
		if (i0 == 0xFFFFu || i1 == 0xFFFFu || i2 == 0xFFFFu)
			continue;
		if (len == 0)
		{
			strip[len++] = i0;
			strip[len++] = i1;
			strip[len++] = i2;
		}
		else
		{
			uint16_t prev = strip[len - 1u];
			strip[len++] = prev;
			if ((len & 1u) != 0u)
			{
				/* Make start of i0 land on EVEN index after inserting bridge (prev, i0, i0)?
				   Trace: if len is odd, pushing prev made it even, pushing prev again makes it odd ->
				   then i0 is odd; wait: after prev (now len is even), push i0 -> len odd, push i0 -> len EVEN!
				   Wait: let's verify k of new triangle:
				   Suppose len_before = 3 (odd): S = [a,b,c].
				   Push prev=c (S[3]=c, len=4 even).
				   Push prev=c (S[4]=c, len=5 odd).
				   Push i0 (S[5]=i0, len=6 even). Wait: (S[3],S[4],S[5])=(c,c,i0) deg, (S[4],S[5],S[6])=(c,i0,i0) deg!
				   Push i0 (S[6]=i0, len=7 odd): so next slot is S[6]=i0 (EVEN) -> (S[6]=i0, S[7]=i1, S[8]=i2)!
				*/
				strip[len++] = prev;
			}
			strip[len++] = i0;
			strip[len++] = i0;
			strip[len++] = i1;
			strip[len++] = i2;
		}
	}
	if (len < 3u)
	{
		free(strip);
		return NULL;
	}
	*out_bytes = len * sizeof(uint16_t);
	return (uint8_t *)strip;
}

static int loose_parse_struct_array(
	struct loose_walk_state *ws,
	struct tag_schema_definition const *def,
	uint32_t array_off,
	int32_t count,
	int depth);

static int loose_parse_element_children(
	struct loose_walk_state *ws,
	struct tag_schema_definition const *def,
	uint32_t elem_off,
	int depth)
{
	struct loose_sorted_field fields[256];
	int fcount = 0, i;
	struct tag_schema_field const *sf;

	if (!def || !def->fields || depth > 28)
		return 1;

	for (sf = def->fields; sf->type != _tag_schema_terminator && fcount < 252; sf++)
	{
		if (sf->type == _tag_schema_block || sf->type == _tag_schema_data ||
		    sf->type == _tag_schema_file_data || sf->type == _tag_schema_reference ||
		    sf->type == _tag_schema_struct)
		{
			fields[fcount].offset = sf->offset;
			fields[fcount].type = sf->type;
			fields[fcount].count = (sf->count > 0) ? sf->count : 1;
			fields[fcount].size = sf->size;
			fields[fcount].definition = sf->definition;
			fields[fcount].synthetic_kind = (sf->type == _tag_schema_file_data) ? 3 : 0;
			fcount++;
		}
	}

	/* Inject bitmap_group import_bitmap (+0x24) and pixel_data (+0x38) omitted by map schema */
	if (def->name && strcmp(def->name, "bitmap_group") == 0)
	{
		fields[fcount].offset = 0x24; fields[fcount].type = _tag_schema_data;
		fields[fcount].count = 1; fields[fcount].size = 20; fields[fcount].definition = NULL;
		fields[fcount].synthetic_kind = 1; fcount++;
		fields[fcount].offset = 0x38; fields[fcount].type = _tag_schema_data;
		fields[fcount].count = 1; fields[fcount].size = 20; fields[fcount].definition = NULL;
		fields[fcount].synthetic_kind = 2; fcount++;
	}

	qsort(fields, (size_t)fcount, sizeof(fields[0]), cmp_loose_sorted_field);

	for (i = 0; i < fcount; i++)
	{
		struct loose_sorted_field const *f = &fields[i];
		int k;
		for (k = 0; k < (int)f->count; k++)
		{
			uint32_t foff = elem_off + (uint32_t)f->offset + (uint32_t)k * (uint32_t)f->size;
			if (f->type == _tag_schema_struct)
			{
				struct tag_schema_definition const *sub = (struct tag_schema_definition const *)f->definition;
				if (!loose_parse_element_children(ws, sub, foff, depth + 1))
					return 0;
			}
			else if (f->type == _tag_schema_reference)
			{
				uint32_t grp = le32(ws->pt->raw + foff + 0u);
				int32_t nlen = (int32_t)le32(ws->pt->raw + foff + 8u);
				memset(ws->pt->raw + foff + 4u, 0, 8u);
				wr_le32(ws->pt->raw + foff + 12u, 0xFFFFFFFFu);

				if (nlen > 0 && nlen < 512)
				{
					char ref_path[512];
					size_t consume = (size_t)nlen;
					if (ws->src_pos + consume > ws->src_len)
					{
						ws->error = 1;
						return 0;
					}
					memcpy(ref_path, ws->src + ws->src_pos, consume);
					ref_path[consume] = '\0';
					ws->src_pos += consume;
					if (ws->src_pos < ws->src_len && ws->src[ws->src_pos] == '\0')
						ws->src_pos++;
					normalize_halo_path_inplace(ref_path);
					if (ref_path[0])
					{
						loose_record_dep(ws->pt, grp, ref_path);
						loose_add_ref_patch(ws, foff, grp, ref_path);
						wr_le32(ws->pt->raw + foff + 0u, grp);
					}
					else
					{
						wr_le32(ws->pt->raw + foff + 0u, 0xFFFFFFFFu);
					}
				}
				else if (nlen == 0)
				{
					/* Check if tag_ref is empty (grp stays or cleared) */
					if (grp == 0u)
						wr_le32(ws->pt->raw + foff + 0u, 0xFFFFFFFFu);
				}
			}
			else if (f->type == _tag_schema_data || f->type == _tag_schema_file_data)
			{
				int32_t sz = (int32_t)le32(ws->pt->raw + foff + 0u);
				memset(ws->pt->raw + foff, 0, 20u);
				if (sz < 0 || (uint32_t)sz > 64u * 1024u * 1024u)
				{
					ws->error = 1;
					return 0;
				}
				if (sz > 0)
				{
					if (ws->src_pos + (size_t)sz > ws->src_len)
					{
						ws->error = 1;
						return 0;
					}
					if (f->synthetic_kind == 1)
					{
						/* import_bitmap: consume from stream, do not store */
						ws->src_pos += (size_t)sz;
					}
					else if (f->synthetic_kind == 2)
					{
						/* bitmap pixel_data: keep pool so bitmaps[i] can slice it */
						free(ws->bitm_pixel_pool);
						ws->bitm_pixel_pool = (uint8_t *)malloc((size_t)sz);
						if (!ws->bitm_pixel_pool)
						{
							ws->error = 1;
							return 0;
						}
						memcpy(ws->bitm_pixel_pool, ws->src + ws->src_pos, (size_t)sz);
						ws->bitm_pixel_pool_len = (size_t)sz;
						ws->src_pos += (size_t)sz;
					}
					else if (f->synthetic_kind == 3 && ws->pt->fourcc == 'snd!')
					{
						/* sound_permutation samples: extract into snd_slices */
						if (ws->pt->snd_slice_count < MAX_LOOSE_SND_PERMS)
						{
							struct loose_snd_slice *sl = &ws->pt->snd_slices[ws->pt->snd_slice_count++];
							int16_t comp = (int16_t)le16(ws->pt->raw + elem_off + 0x28u);
							sl->samples = (uint8_t *)malloc((size_t)sz);
							sl->size = (size_t)sz;
							sl->perm_offset_field_off = foff;
							if (sl->samples)
							{
								memcpy(sl->samples, ws->src + ws->src_pos, (size_t)sz);
								/* HEK uncompressed PCM (compression == 0) is big-endian 16-bit */
								if (comp == 0)
								{
									size_t bi;
									for (bi = 0; bi + 1u < sl->size; bi += 2u)
									{
										uint8_t t = sl->samples[bi];
										sl->samples[bi] = sl->samples[bi + 1u];
										sl->samples[bi + 1u] = t;
									}
								}
							}
						}
						ws->src_pos += (size_t)sz;
					}
					else
					{
						uint32_t data_rel = loose_out_reserve(ws->pt, (size_t)sz, 4u);
						memcpy(ws->pt->raw + data_rel, ws->src + ws->src_pos, (size_t)sz);
						wr_le32(ws->pt->raw + foff + 0u, (uint32_t)sz);
						wr_le32(ws->pt->raw + foff + 12u, data_rel);
						ws->src_pos += (size_t)sz;
					}
				}
			}
			else if (f->type == _tag_schema_block)
			{
				int32_t cnt = (int32_t)le32(ws->pt->raw + foff + 0u);
				struct tag_schema_definition const *cdef = (struct tag_schema_definition const *)f->definition;
				memset(ws->pt->raw + foff, 0, 12u);
				if (cnt < 0 || cnt > 1000000)
				{
					ws->error = 1;
					return 0;
				}
				if (cnt > 0 && cdef && cdef->size > 0)
				{
					/* Special case: gbxmodel geometry parts capture raw uncompressed vertices/triangles into mod_parts */
					if (def->name && strcmp(def->name, "gbxmodel_geometry_part") == 0 &&
					    cdef->name && (strcmp(cdef->name, "model_vertex_uncompressed") == 0 ||
					                   strcmp(cdef->name, "model_triangle") == 0 ||
					                   strcmp(cdef->name, "model_vertex_compressed") == 0))
					{
						size_t skip_bytes = (size_t)cnt * (size_t)cdef->size;
						if (ws->src_pos + skip_bytes > ws->src_len)
						{
							ws->error = 1;
							return 0;
						}
						/* Find matching mod_part slot or allocate for current part */
						if (ws->pt->mod_part_count > 0)
						{
							struct loose_mod_part_asset *mp = &ws->pt->mod_parts[ws->pt->mod_part_count - 1];
							if (strcmp(cdef->name, "model_vertex_uncompressed") == 0 && !mp->verts)
							{
								mp->verts = (uint8_t *)malloc(skip_bytes);
								if (mp->verts)
								{
									memcpy(mp->verts, ws->src + ws->src_pos, skip_bytes);
									swap_uncompressed_verts_to_le(mp->verts, cnt);
									mp->verts_bytes = skip_bytes;
								}
							}
							else if (strcmp(cdef->name, "model_triangle") == 0 && !mp->tris)
							{
								mp->tris = build_strip_from_triangles(ws->src + ws->src_pos, cnt, &mp->tris_bytes);
							}
						}
						ws->src_pos += skip_bytes;
					}
					else
					{
						uint32_t child_rel = loose_out_reserve(ws->pt, (size_t)cnt * (size_t)cdef->size, 4u);
						wr_le32(ws->pt->raw + foff + 0u, (uint32_t)cnt);
						wr_le32(ws->pt->raw + foff + 4u, child_rel);
						if (!loose_parse_struct_array(ws, cdef, child_rel, cnt, depth + 1))
							return 0;
					}
				}
			}
		}
	}
	return 1;
}

static int loose_parse_struct_array(
	struct loose_walk_state *ws,
	struct tag_schema_definition const *def,
	uint32_t array_off,
	int32_t count,
	int depth)
{
	struct forge_loose_bswap_desc const *bswap;
	size_t elem_sz;
	int32_t e;

	if (!def || count <= 0 || def->size <= 0)
		return 1;
	elem_sz = (size_t)def->size;
	if (ws->src_pos + (size_t)count * elem_sz > ws->src_len)
	{
		ws->error = 1;
		return 0;
	}
	bswap = find_bswap_desc(def->name);

	for (e = 0; e < count; e++)
	{
		uint32_t eoff = array_off + (uint32_t)e * (uint32_t)elem_sz;
		memcpy(ws->pt->raw + eoff, ws->src + ws->src_pos, elem_sz);
		ws->src_pos += elem_sz;
		apply_bswap_desc(bswap, ws->pt->raw + eoff, elem_sz);

		if (def->name && strcmp(def->name, "gbxmodel_geometry") == 0)
			ws->cur_geom_idx = (uint16_t)e;
	}

	for (e = 0; e < count; e++)
	{
		uint32_t eoff = array_off + (uint32_t)e * (uint32_t)elem_sz;
		if (def->name && strcmp(def->name, "gbxmodel_geometry_part") == 0)
		{
			if (ws->pt->mod_part_count < MAX_LOOSE_MOD_PARTS)
			{
				struct loose_mod_part_asset *mp = &ws->pt->mod_parts[ws->pt->mod_part_count++];
				memset(mp, 0, sizeof(*mp));
				mp->geom_idx = ws->cur_geom_idx;
				mp->part_idx = (uint16_t)e;
			}
		}
		if (!loose_parse_element_children(ws, def, eoff, depth))
			return 0;
		if (def->name && strcmp(def->name, "bitmap_data") == 0)
		{
			uint32_t po = le32(ws->pt->raw + eoff + 0x18u);
			uint32_t ps = le32(ws->pt->raw + eoff + 0x1Cu);
			if (ws->bitm_pixel_pool && ps > 0u &&
			    (uint64_t)po + (uint64_t)ps <= (uint64_t)ws->bitm_pixel_pool_len &&
			    ws->pt->bitm_slice_count < MAX_LOOSE_BITM_SLICES)
			{
				struct loose_bitm_slice *bs = &ws->pt->bitm_slices[ws->pt->bitm_slice_count++];
				bs->pixels = (uint8_t *)malloc(ps);
				if (bs->pixels)
				{
					memcpy(bs->pixels, ws->bitm_pixel_pool + po, ps);
					bs->size = ps;
					bs->offset_field_off = eoff + 0x18u;
				}
			}
		}
	}
	return 1;
}

static int parse_hek_loose_blam_file(
	char const *disk_path,
	uint32_t expected_fourcc,
	char const *tag_path,
	int file_index,
	uint32_t orig_index,
	struct loose_parsed_tag *out_pt,
	struct loose_ref_patch **out_patches,
	int *out_patch_count)
{
	FILE *f;
	long fsz;
	uint8_t *fbuf;
	uint32_t hdr_fourcc, hdr_sz;
	struct tag_schema_group const *sgrp;
	struct loose_walk_state ws;

	memset(out_pt, 0, sizeof(*out_pt));
	*out_patches = NULL;
	*out_patch_count = 0;

	f = fopen(disk_path, "rb");
	if (!f)
		return 0;
	fseek(f, 0, SEEK_END);
	fsz = ftell(f);
	fseek(f, 0, SEEK_SET);
	if (fsz < 64 || fsz > 128 * 1024 * 1024)
	{
		fclose(f);
		return 0;
	}
	fbuf = (uint8_t *)malloc((size_t)fsz);
	if (!fbuf || fread(fbuf, 1, (size_t)fsz, f) != (size_t)fsz)
	{
		free(fbuf);
		fclose(f);
		return 0;
	}
	fclose(f);

	hdr_fourcc = be32(fbuf + 0x24u);
	hdr_sz = be32(fbuf + 0x2Cu);
	if (memcmp(fbuf + 0x3Cu, "blam", 4) != 0 || hdr_sz != 64u ||
	    (expected_fourcc != 0u && hdr_fourcc != expected_fourcc))
	{
		free(fbuf);
		return 0;
	}

	sgrp = forge_runtime_schema_group_get(hdr_fourcc);
	if (!sgrp || !sgrp->definition || sgrp->definition->size <= 0)
	{
		free(fbuf);
		return 0;
	}

	out_pt->fourcc = hdr_fourcc;
	snprintf(out_pt->path, sizeof(out_pt->path), "%s", tag_path);
	normalize_halo_path_inplace(out_pt->path);
	out_pt->orig_index = orig_index;
	out_pt->file_index = file_index;
	out_pt->raw_cap = (size_t)fsz + 2048u;
	out_pt->raw = (uint8_t *)calloc(1, out_pt->raw_cap);
	if (!out_pt->raw)
	{
		free(fbuf);
		return 0;
	}

	memset(&ws, 0, sizeof(ws));
	ws.src = fbuf;
	ws.src_len = (size_t)fsz;
	ws.src_pos = 64u;
	ws.pt = out_pt;

	loose_out_reserve(out_pt, (size_t)sgrp->definition->size, 4u);
	if (!loose_parse_struct_array(&ws, sgrp->definition, 0u, 1, 0) || ws.error)
	{
		free(ws.bitm_pixel_pool);
		free(ws.patches);
		free(fbuf);
		return 0;
	}

	free(ws.bitm_pixel_pool);
	free(fbuf);
	*out_patches = ws.patches;
	*out_patch_count = ws.patch_count;
	return 1;
}

static void free_loose_parsed_tag(struct loose_parsed_tag *pt)
{
	int i;
	if (!pt)
		return;
	free(pt->raw);
	free(pt->deps);
	for (i = 0; i < pt->bitm_slice_count; i++)
		free(pt->bitm_slices[i].pixels);
	for (i = 0; i < pt->snd_slice_count; i++)
		free(pt->snd_slices[i].samples);
	for (i = 0; i < pt->mod_part_count; i++)
	{
		free(pt->mod_parts[i].verts);
		free(pt->mod_parts[i].tris);
	}
	memset(pt, 0, sizeof(*pt));
}

static int stock_xbox_catalog_has(uint32_t fourcc, char const *tag_path)
{
	FILE *f = fopen("Faber_data/cached_tags/xbox_catalog.txt", "r");
	char line[512];
	char gstr[5];
	if (!f)
		return 0;
	fourcc_to_str(fourcc, gstr);
	while (fgets(line, sizeof(line), f))
	{
		char gs[16], tp[256];
		int c = 0, s = 0;
		tp[0] = '\0';
		if (sscanf(line, "%4s|%d|%d|%255[^\r\n|]", gs, &c, &s, tp) == 4)
		{
			if (_stricmp(gs, gstr) == 0 && _stricmp(tp, tag_path) == 0)
			{
				fclose(f);
				return 1;
			}
		}
	}
	fclose(f);
	return 0;
}

static int resolve_loose_file_index(struct loose_scan_ctx const *ctx, uint32_t fourcc, char const *tag_path, char const *pack_prefix)
{
	int i;
	for (i = 0; i < ctx->count; i++)
	{
		if (!ctx->files[i].is_loose_blam)
			continue;
		if (ctx->files[i].fourcc == fourcc && _stricmp(ctx->files[i].tag_path, tag_path) == 0)
		{
			if (!pack_prefix || !pack_prefix[0] || _strnicmp(ctx->files[i].rel_path, pack_prefix, strlen(pack_prefix)) == 0)
				return i;
		}
	}
	for (i = 0; i < ctx->count; i++)
	{
		if (!ctx->files[i].is_loose_blam)
			continue;
		if (ctx->files[i].fourcc == fourcc && _stricmp(ctx->files[i].tag_path, tag_path) == 0)
			return i;
	}
	return -1;
}

struct loose_loose_stats
{
	int *res_hits;
	int *dedup_hits;
	uint64_t *bytes_saved;
};

static void append_asset_descriptor_json(
	struct loose_str_buf *sb,
	uint32_t kind,
	char const *tag_path,
	uint8_t const *blob,
	size_t len,
	struct loose_loose_stats stats)
{
	uint32_t res_item = 0, res_off = 0, res_sz = 0;
	int mt = (kind == FORGE_ASSET_KIND_BITMAP_PIXELS) ? FORGE_RES_MAP_BITMAPS :
	         ((kind == FORGE_ASSET_KIND_SOUND_SAMPLES) ? FORGE_RES_MAP_SOUNDS : FORGE_RES_MAP_NONE);
	char sha_hex[65];
	uint64_t sh_off = 0;
	uint32_t sh_sz = 0;
	int was_dedup = 0;

	if (mt != FORGE_RES_MAP_NONE &&
	    forge_resource_map_match_bytes(mt, tag_path, blob, len, &res_item, &res_off, &res_sz))
	{
		lsb_append_fmt(sb, "{\"resourceMapRef\":{\"map\":%d,\"itemIndex\":%u,\"offset\":%u,\"size\":%u}}",
		               mt, res_item, res_off, res_sz);
		if (stats.res_hits) (*stats.res_hits)++;
		if (stats.bytes_saved) (*stats.bytes_saved) += (uint64_t)len;
		return;
	}

	if (forge_shared_assets_put(kind, blob, len, sha_hex, &sh_off, &sh_sz, &was_dedup))
	{
		lsb_append_fmt(sb, "{\"sharedAssetRef\":{\"sha256\":\"%s\",\"offset\":%llu,\"size\":%u}}",
		               sha_hex, (unsigned long long)sh_off, sh_sz);
		if (was_dedup)
		{
			if (stats.dedup_hits) (*stats.dedup_hits)++;
			if (stats.bytes_saved) (*stats.bytes_saved) += (uint64_t)len;
		}
		return;
	}

	/* Fallback inline base64 if shared store write failed */
	{
		size_t b64len = 0;
		char *b64 = loose_base64_encode(blob, len, &b64len);
		lsb_append_str(sb, "{\"data\":");
		lsb_append_json_escaped(sb, b64 ? b64 : "");
		lsb_append_str(sb, "}");
		free(b64);
	}
}

static void upsert_loose_manifest_entry(uint32_t fourcc, int cat_id, char const *tag_path, char const *display_name)
{
	char gstr[5];
	fourcc_to_str(fourcc, gstr);
	manifest_remove_entry(LOOSE_PATH_MANIFEST, fourcc, tag_path);
	{
		FILE *wf = fopen(LOOSE_PATH_MANIFEST, "a");
		if (wf)
		{
			fprintf(wf, "%s|%d|2|%s|%s\n", gstr, cat_id, tag_path, display_name);
			fclose(wf);
		}
	}
}

static int serialize_parsed_bundle_to_floose(
	struct loose_parsed_tag *pkgs,
	int pkg_count,
	char const *display_name,
	int *res_hits,
	int *dedup_hits,
	uint64_t *bytes_saved)
{
	struct loose_str_buf sb;
	char safe_stem[128], out_path[512];
	int i;
	struct loose_loose_stats st;

	if (pkg_count <= 0)
		return 0;
	st.res_hits = res_hits;
	st.dedup_hits = dedup_hits;
	st.bytes_saved = bytes_saved;

	memset(&sb, 0, sizeof(sb));
	lsb_append_str(&sb, "{\n  \"formatVersion\": 5,\n  \"itemName\": ");
	lsb_append_json_escaped(&sb, display_name);
	lsb_append_str(&sb, ",\n  \"tags\": [\n");

	for (i = 0; i < pkg_count; i++)
	{
		struct loose_parsed_tag *pt = &pkgs[i];
		char gstr[5];
		size_t b64len = 0;
		char *b64 = NULL;

		fourcc_to_str(pt->fourcc, gstr);
		if (i > 0)
			lsb_append_str(&sb, ",\n");
		lsb_append_str(&sb, "    {\n      \"group\": ");
		lsb_append_json_escaped(&sb, gstr);
		lsb_append_str(&sb, ",\n      \"path\": ");
		lsb_append_json_escaped(&sb, pt->path);
		lsb_append_fmt(&sb, ",\n      \"originalIndex\": %u", pt->orig_index);

		if (pt->external_stock_ref || !pt->raw || pt->raw_len == 0)
		{
			lsb_append_str(&sb, ",\n      \"externalStockRef\": true\n    }");
			continue;
		}

		b64 = loose_base64_encode(pt->raw, pt->raw_len, &b64len);
		lsb_append_str(&sb, ",\n      \"data\": ");
		lsb_append_json_escaped(&sb, b64 ? b64 : "");
		free(b64);

		if (pt->bitm_slice_count > 0)
		{
			int bi;
			lsb_append_str(&sb, ",\n      \"embeddedRawDataAssets\": [");
			for (bi = 0; bi < pt->bitm_slice_count; bi++)
			{
				if (bi > 0) lsb_append_str(&sb, ",");
				append_asset_descriptor_json(&sb, FORGE_ASSET_KIND_BITMAP_PIXELS, pt->path,
					pt->bitm_slices[bi].pixels, pt->bitm_slices[bi].size, st);
			}
			lsb_append_str(&sb, "],\n      \"embeddedRawDataPatches\": [");
			for (bi = 0; bi < pt->bitm_slice_count; bi++)
			{
				if (bi > 0) lsb_append_str(&sb, ",");
				lsb_append_fmt(&sb, "{\"assetIndex\":%d,\"patchOffset\":%u}", bi, pt->bitm_slices[bi].offset_field_off);
			}
			lsb_append_str(&sb, "]");
		}
		else if (pt->snd_slice_count > 0)
		{
			int si;
			lsb_append_str(&sb, ",\n      \"embeddedRawDataAssets\": [");
			for (si = 0; si < pt->snd_slice_count; si++)
			{
				if (si > 0) lsb_append_str(&sb, ",");
				append_asset_descriptor_json(&sb, FORGE_ASSET_KIND_SOUND_SAMPLES, pt->path,
					pt->snd_slices[si].samples, pt->snd_slices[si].size, st);
			}
			lsb_append_str(&sb, "],\n      \"embeddedRawDataPatches\": [");
			for (si = 0; si < pt->snd_slice_count; si++)
			{
				if (si > 0) lsb_append_str(&sb, ",");
				lsb_append_fmt(&sb, "{\"assetIndex\":%d,\"patchOffset\":%u}", si, pt->snd_slices[si].perm_offset_field_off);
			}
			lsb_append_str(&sb, "]");
		}
		else if (pt->mod_part_count > 0)
		{
			int mi;
			lsb_append_str(&sb, ",\n      \"gbxmodelGeometryParts\": [");
			for (mi = 0; mi < pt->mod_part_count; mi++)
			{
				struct loose_mod_part_asset *mp = &pt->mod_parts[mi];
				char sha_v[65], sha_t[65];
				uint64_t ov = 0, ot = 0;
				uint32_t sv = 0, st2 = 0;
				int dv = 0, dt = 0;
				if (mi > 0) lsb_append_str(&sb, ",");
				lsb_append_fmt(&sb, "{\"geometryIndex\":%u,\"partIndex\":%u", mp->geom_idx, mp->part_idx);
				if (mp->verts && mp->verts_bytes > 0 &&
				    forge_shared_assets_put(FORGE_ASSET_KIND_MODEL_VERTS, mp->verts, mp->verts_bytes, sha_v, &ov, &sv, &dv))
				{
					lsb_append_fmt(&sb, ",\"vertexSharedRef\":{\"sha256\":\"%s\",\"offset\":%llu,\"size\":%u}",
					               sha_v, (unsigned long long)ov, sv);
					if (dv) { (*dedup_hits)++; (*bytes_saved) += mp->verts_bytes; }
				}
				if (mp->tris && mp->tris_bytes > 0 &&
				    forge_shared_assets_put(FORGE_ASSET_KIND_MODEL_TRIS, mp->tris, mp->tris_bytes, sha_t, &ot, &st2, &dt))
				{
					lsb_append_fmt(&sb, ",\"triangleSharedRef\":{\"sha256\":\"%s\",\"offset\":%llu,\"size\":%u}",
					               sha_t, (unsigned long long)ot, st2);
					if (dt) { (*dedup_hits)++; (*bytes_saved) += mp->tris_bytes; }
				}
				lsb_append_str(&sb, "}");
			}
			lsb_append_str(&sb, "]");
		}
		lsb_append_str(&sb, "\n    }");
	}
	lsb_append_str(&sb, "\n  ]\n}\n");

	CreateDirectoryA("Faber_data", NULL);
	CreateDirectoryA("Faber_data/cached_tags", NULL);
	CreateDirectoryA(LOOSE_PATH_CACHE_DIR, NULL);
	forge_make_safe_ocetags_stem(pkgs[0].fourcc, pkgs[0].path, safe_stem, sizeof(safe_stem));
	snprintf(out_path, sizeof(out_path), "%s/%s.floose", LOOSE_PATH_CACHE_DIR, safe_stem);
	{
		int ok = forge_compress_ocetags_buffer_to_file(out_path, (uint8_t const *)sb.data, sb.len);
		free(sb.data);
		if (ok)
		{
			int cat_id = classify_forge_cat_for_group(pkgs[0].fourcc, pkgs[0].path);
			upsert_loose_manifest_entry(pkgs[0].fourcc, cat_id, pkgs[0].path, display_name);
		}
		return ok;
	}
}

/* Re-encode an .ocetags JSON buffer with Layer 1/Layer 2 dedup into loose_cache\*.floose */
static int ingest_ocetags_file_to_floose(
	char const *ocetags_path,
	int *res_hits,
	int *dedup_hits,
	uint64_t *bytes_saved,
	char *err_buf,
	size_t err_sz)
{
	size_t jlen = 0;
	int was_c = 0;
	uint8_t *jraw = forge_read_and_decompress_ocetags_file(ocetags_path, &jlen, &was_c);
	char const *json = (char const *)jraw;
	size_t tags_pos = 0, tags_end = 0;
	char item_name[96], root_gstr[64], root_path[256];
	uint32_t root_fcc = 0;
	struct loose_str_buf out;
	struct loose_loose_stats st;
	size_t cur = 0;
	int ok;

	if (!jraw || jlen < 32u)
	{
		snprintf(err_buf, err_sz, "invalid or unreadable .ocetags file");
		free(jraw);
		return 0;
	}
	if (!forge_ocetags_json_find_key_range(json, 0, jlen, "tags", &tags_pos) ||
	    !forge_ocetags_json_skip_value(json, tags_pos, jlen, &tags_end))
	{
		snprintf(err_buf, err_sz, "missing tags[] array in .ocetags");
		free(jraw);
		return 0;
	}

	item_name[0] = '\0';
	forge_ocetags_json_get_str(json, 0, jlen, "itemName", item_name, sizeof(item_name));
	if (!item_name[0])
		forge_ocetags_json_get_str(json, 0, jlen, "displayName", item_name, sizeof(item_name));

	/* Inspect tags[0] */
	{
		size_t p = tags_pos + 1u, oe = 0;
		while (p < tags_end && json[p] != '{') p++;
		if (p >= tags_end || !forge_ocetags_json_skip_value(json, p, tags_end, &oe))
		{
			snprintf(err_buf, err_sz, "empty tags[] array");
			free(jraw);
			return 0;
		}
		root_gstr[0] = '\0'; root_path[0] = '\0';
		forge_ocetags_json_get_str(json, p, oe, "group", root_gstr, sizeof(root_gstr));
		forge_ocetags_json_get_str(json, p, oe, "path", root_path, sizeof(root_path));
		root_fcc = forge_ocetags_group_str_to_fourcc(root_gstr);
		if (root_fcc == 0u || !root_path[0])
		{
			snprintf(err_buf, err_sz, "invalid root group/path in .ocetags");
			free(jraw);
			return 0;
		}
		if (!item_name[0])
		{
			char const *sl = strrchr(root_path, '\\');
			snprintf(item_name, sizeof(item_name), "%s", sl ? sl + 1 : root_path);
		}
	}

	/* Rebuild JSON while replacing embeddedRawDataAssets[] base64 blobs with resourceMapRef/sharedAssetRef */
	st.res_hits = res_hits;
	st.dedup_hits = dedup_hits;
	st.bytes_saved = bytes_saved;
	memset(&out, 0, sizeof(out));

	cur = 0;
	while (cur < jlen)
	{
		size_t rem = jlen - cur;
		char const *hit = strstr(json + cur, "\"embeddedRawDataAssets\"");
		if (!hit)
		{
			lsb_append_n(&out, json + cur, rem);
			break;
		}
		{
			size_t key_off = (size_t)(hit - json);
			size_t arr_pos = 0, arr_end = 0;
			size_t p;
			int first_item = 1;
			char ctx_path[256];

			/* Find nearest preceding "path" near this tag object if any */
			snprintf(ctx_path, sizeof(ctx_path), "%s", root_path);
			{
				size_t search_from = (key_off > 4096u) ? (key_off - 4096u) : 0u;
				forge_ocetags_json_get_str(json, search_from, key_off, "path", ctx_path, sizeof(ctx_path));
			}

			if (!forge_ocetags_json_find_key_range(json, key_off, jlen, "embeddedRawDataAssets", &arr_pos) ||
			    arr_pos >= jlen || json[arr_pos] != '[' ||
			    !forge_ocetags_json_skip_value(json, arr_pos, jlen, &arr_end))
			{
				lsb_append_n(&out, json + cur, (key_off - cur) + 23u);
				cur = key_off + 23u;
				continue;
			}

			lsb_append_n(&out, json + cur, arr_pos - cur);
			lsb_append_str(&out, "[");
			p = arr_pos + 1u;
			while (p < arr_end)
			{
				size_t a_start, a_end;
				uint8_t *raw_blob = NULL;
				size_t raw_len = 0;
				while (p < arr_end && json[p] != '{' && json[p] != ']') p++;
				if (p >= arr_end || json[p] != '{') break;
				a_start = p;
				if (!forge_ocetags_json_skip_value(json, a_start, arr_end, &a_end)) break;
				if (!first_item) lsb_append_str(&out, ",");
				first_item = 0;

				raw_blob = forge_ocetags_json_decode_base64_key(json, a_start, a_end, "data", &raw_len);
				if (raw_blob && raw_len > 0)
				{
					/* Infer bitmap vs other */
					uint32_t kind = FORGE_ASSET_KIND_BITMAP_PIXELS;
					append_asset_descriptor_json(&out, kind, ctx_path, raw_blob, raw_len, st);
					free(raw_blob);
				}
				else
				{
					free(raw_blob);
					lsb_append_n(&out, json + a_start, a_end - a_start);
				}
				p = a_end;
			}
			lsb_append_str(&out, "]");
			cur = arr_end;
		}
	}

	free(jraw);
	CreateDirectoryA("Faber_data", NULL);
	CreateDirectoryA("Faber_data/cached_tags", NULL);
	CreateDirectoryA(LOOSE_PATH_CACHE_DIR, NULL);
	{
		char safe_stem[128], out_path[512];
		forge_make_safe_ocetags_stem(root_fcc, root_path, safe_stem, sizeof(safe_stem));
		snprintf(out_path, sizeof(out_path), "%s/%s.floose", LOOSE_PATH_CACHE_DIR, safe_stem);
		ok = forge_compress_ocetags_buffer_to_file(out_path, (uint8_t const *)out.data, out.len);
		free(out.data);
		if (ok)
		{
			int cat_id = classify_forge_cat_for_group(root_fcc, root_path);
			upsert_loose_manifest_entry(root_fcc, cat_id, root_path, item_name);
		}
		else
		{
			snprintf(err_buf, err_sz, "failed to write compressed .floose package");
		}
		return ok;
	}
}

#ifdef _WIN32
static int prune_empty_subdirs_recursive(char const *dir_path, int is_root)
{
	char pat[512];
	WIN32_FIND_DATAA fd;
	HANDLE h;
	int pruned = 0;
	int has_entries = 0;

	snprintf(pat, sizeof(pat), "%s\\*", dir_path);
	h = FindFirstFileA(pat, &fd);
	if (h == INVALID_HANDLE_VALUE)
		return 0;
	do
	{
		char sub[512];
		if (strcmp(fd.cFileName, ".") == 0 || strcmp(fd.cFileName, "..") == 0)
			continue;
		if (fd.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY)
		{
			snprintf(sub, sizeof(sub), "%s/%s", dir_path, fd.cFileName);
			pruned += prune_empty_subdirs_recursive(sub, 0);
			if (RemoveDirectoryA(sub))
				pruned++;
			else
				has_entries = 1;
		}
		else
		{
			has_entries = 1;
		}
	} while (FindNextFileA(h, &fd));
	forge_find_close(h);
	if (!is_root && !has_entries)
	{
		if (RemoveDirectoryA(dir_path))
			pruned++;
	}
	return pruned;
}
#endif

int forge_loose_tags_sync(int force_rebuild_res_idx, struct forge_loose_sync_summary *out_summary)
{
	struct forge_loose_sync_summary sum;
	struct loose_scan_ctx scan;
	struct loose_str_buf report;
	int i;

	memset(&sum, 0, sizeof(sum));
	snprintf(sum.report_path, sizeof(sum.report_path), "%s", LOOSE_PATH_REPORT);
	memset(&scan, 0, sizeof(scan));
	memset(&report, 0, sizeof(report));

#ifdef _WIN32
	CreateDirectoryA("Faber_data", NULL);
	CreateDirectoryA("Faber_data/custom_tags", NULL);
	CreateDirectoryA("Faber_data/cached_tags", NULL);
	CreateDirectoryA(LOOSE_PATH_CACHE_DIR, NULL);

	forge_resource_map_build_index(force_rebuild_res_idx);

	scan.files = (struct loose_file_rec *)calloc(MAX_LOOSE_FILES, sizeof(*scan.files));
	if (!scan.files)
		return 0;
	scan_custom_tags_recursive(&scan, LOOSE_PATH_INBOX, "");

	lsb_append_str(&report, "=== FaberCE Loose Tag & .ocetags Sync Report ===\n");

	/* 1. Sync .ocetags files first */
	for (i = 0; i < scan.count; i++)
	{
		char err[256];
		if (!scan.files[i].is_ocetags)
			continue;
		sum.roots_found++;
		err[0] = '\0';
		if (ingest_ocetags_file_to_floose(scan.files[i].disk_path,
				&sum.res_map_hits, &sum.shared_dedup_hits, &sum.bytes_saved, err, sizeof(err)))
		{
			sum.roots_succeeded++;
			scan.files[i].used_by_succeeded = 1;
			lsb_append_fmt(&report, "[OK]   .ocetags: %s\n", scan.files[i].rel_path);
		}
		else
		{
			sum.roots_failed++;
			scan.files[i].used_by_failed = 1;
			lsb_append_fmt(&report, "[FAIL] .ocetags: %s (%s)\n", scan.files[i].rel_path, err);
		}
	}

	/* 2. Sync loose Blam root tags (placeables & AI variants) + recursive dependency closures */
	for (i = 0; i < scan.count; i++)
	{
		struct loose_file_rec *root_rec = &scan.files[i];
		struct loose_parsed_tag *pkgs;
		struct loose_ref_patch *patches_per_tag[MAX_LOOSE_PKG_TAGS];
		int patch_counts[MAX_LOOSE_PKG_TAGS];
		int owned_files[MAX_LOOSE_PKG_TAGS];
		int owned_cnt = 0;
		int pkg_cnt = 0;
		int queue_idx = 0;
		int failed = 0;
		char fail_reason[256];
		char pack_prefix[128];
		char *slash;

		if (!root_rec->is_loose_blam || !is_placeable_root_fourcc(root_rec->fourcc))
			continue;

		sum.roots_found++;
		fail_reason[0] = '\0';
		pack_prefix[0] = '\0';
		slash = strstr(root_rec->rel_path, "\\tags\\");
		if (slash)
		{
			size_t plen = (size_t)(slash - root_rec->rel_path) + 6u;
			if (plen < sizeof(pack_prefix))
			{
				memcpy(pack_prefix, root_rec->rel_path, plen);
				pack_prefix[plen] = '\0';
			}
		}

		pkgs = (struct loose_parsed_tag *)calloc(MAX_LOOSE_PKG_TAGS, sizeof(*pkgs));
		memset(patches_per_tag, 0, sizeof(patches_per_tag));
		memset(patch_counts, 0, sizeof(patch_counts));
		if (!pkgs)
			continue;

		if (!parse_hek_loose_blam_file(root_rec->disk_path, root_rec->fourcc, root_rec->tag_path,
				i, 0xF0000001u, &pkgs[0], &patches_per_tag[0], &patch_counts[0]))
		{
			failed = 1;
			snprintf(fail_reason, sizeof(fail_reason), "failed to parse root Blam tag");
		}
		else
		{
			pkg_cnt = 1;
			owned_files[owned_cnt++] = i;
		}

		while (!failed && queue_idx < pkg_cnt)
		{
			struct loose_parsed_tag *cur = &pkgs[queue_idx];
			int d;
			for (d = 0; d < cur->dep_count && !failed; d++)
			{
				uint32_t dfcc = cur->deps[d].fourcc;
				char const *dpath = cur->deps[d].path;
				int already = -1;
				int m, lf;

				for (m = 0; m < pkg_cnt; m++)
				{
					if (pkgs[m].fourcc == dfcc && _stricmp(pkgs[m].path, dpath) == 0)
					{
						already = m;
						break;
					}
				}
				if (already >= 0)
					continue;
				if (pkg_cnt >= MAX_LOOSE_PKG_TAGS)
				{
					failed = 1;
					snprintf(fail_reason, sizeof(fail_reason), "dependency tree exceeded %d tags", MAX_LOOSE_PKG_TAGS);
					break;
				}

				lf = resolve_loose_file_index(&scan, dfcc, dpath, pack_prefix);
				if (lf >= 0)
				{
					uint32_t oidx = 0xF0000001u + (uint32_t)pkg_cnt;
					owned_files[owned_cnt++] = lf;
					if (!parse_hek_loose_blam_file(scan.files[lf].disk_path, dfcc, dpath,
							lf, oidx, &pkgs[pkg_cnt], &patches_per_tag[pkg_cnt], &patch_counts[pkg_cnt]))
					{
						failed = 1;
						snprintf(fail_reason, sizeof(fail_reason), "corrupt dependency: %s", scan.files[lf].rel_path);
						break;
					}
					pkg_cnt++;
				}
				else if (forge_resource_map_lookup(dfcc, dpath, 0, NULL, NULL, NULL, NULL) ||
				         stock_xbox_catalog_has(dfcc, dpath) ||
				         tag_loaded((long)dfcc, dpath) != NONE)
				{
					/* Resolvable stock/resource-map dependency */
					struct loose_parsed_tag *stub = &pkgs[pkg_cnt];
					memset(stub, 0, sizeof(*stub));
					stub->fourcc = dfcc;
					snprintf(stub->path, sizeof(stub->path), "%s", dpath);
					stub->orig_index = 0xF0000001u + (uint32_t)pkg_cnt;
					stub->file_index = -1;
					stub->external_stock_ref = 1;
					pkg_cnt++;
				}
				else
				{
					char gf[5];
					fourcc_to_str(dfcc, gf);
					failed = 1;
					snprintf(fail_reason, sizeof(fail_reason), "missing dependency (%s): %s", gf, dpath);
					break;
				}
			}
			queue_idx++;
		}

		/* Patch tag_reference orig_index values across pkgs[] */
		if (!failed)
		{
			int m, p;
			char const *sl;
			char disp[64];
			for (m = 0; m < pkg_cnt; m++)
			{
				for (p = 0; p < patch_counts[m]; p++)
				{
					struct loose_ref_patch const *rp = &patches_per_tag[m][p];
					int target_k;
					uint32_t match_orig = 0xFFFFFFFFu;
					for (target_k = 0; target_k < pkg_cnt; target_k++)
					{
						if (pkgs[target_k].fourcc == rp->fourcc &&
						    _stricmp(pkgs[target_k].path, rp->path) == 0)
						{
							match_orig = pkgs[target_k].orig_index;
							break;
						}
					}
					if (pkgs[m].raw && rp->ref_field_off + 16u <= pkgs[m].raw_len)
						wr_le32(pkgs[m].raw + rp->ref_field_off + 12u, match_orig);
				}
			}

			sl = strrchr(pkgs[0].path, '\\');
			snprintf(disp, sizeof(disp), "%s", sl ? sl + 1 : pkgs[0].path);
			if (!serialize_parsed_bundle_to_floose(pkgs, pkg_cnt, disp,
					&sum.res_map_hits, &sum.shared_dedup_hits, &sum.bytes_saved))
			{
				failed = 1;
				snprintf(fail_reason, sizeof(fail_reason), "failed writing .floose cache");
			}
		}

		{
			int ok_k;
			if (!failed)
			{
				sum.roots_succeeded++;
				for (ok_k = 0; ok_k < owned_cnt; ok_k++)
					scan.files[owned_files[ok_k]].used_by_succeeded = 1;
				lsb_append_fmt(&report, "[OK]   Blam tag: %s (%d tags in tree)\n", root_rec->rel_path, pkg_cnt);
			}
			else
			{
				sum.roots_failed++;
				scan.files[i].used_by_failed = 1;
				for (ok_k = 0; ok_k < owned_cnt; ok_k++)
					scan.files[owned_files[ok_k]].used_by_failed = 1;
				lsb_append_fmt(&report, "[FAIL] Blam tag: %s -> %s\n", root_rec->rel_path, fail_reason);
			}
		}

		for (queue_idx = 0; queue_idx < pkg_cnt; queue_idx++)
		{
			free(patches_per_tag[queue_idx]);
			free_loose_parsed_tag(&pkgs[queue_idx]);
		}
		free(pkgs);
	}

	/* 3. Option A selective consume-and-delete:
	 * Delete ONLY files owned by >=1 succeeded root AND 0 failed roots.
	 * Preserve failed files/deps AND unreferenced files (README.txt, .png, etc.)! */
	for (i = 0; i < scan.count; i++)
	{
		struct loose_file_rec *rec = &scan.files[i];
		if (rec->used_by_succeeded && !rec->used_by_failed)
		{
			/* Also remove legacy .txt sidecar if present for an .ocetags */
			if (rec->is_ocetags)
			{
				char txt_side[512];
				char *dot;
				snprintf(txt_side, sizeof(txt_side), "%s", rec->disk_path);
				dot = strrchr(txt_side, '.');
				if (dot)
				{
					strcpy(dot, ".txt");
					remove(txt_side);
				}
			}
			if (remove(rec->disk_path) == 0)
			{
				sum.files_deleted++;
				lsb_append_fmt(&report, "  consumed & deleted: %s\n", rec->rel_path);
			}
		}
		else
		{
			sum.files_preserved++;
		}
	}

	/* Prune empty subdirectories inside custom_tags/ */
	sum.dirs_pruned = prune_empty_subdirs_recursive(LOOSE_PATH_INBOX, 1);

	lsb_append_fmt(&report,
		"\nSummary: roots=%d ok=%d fail=%d deleted=%d preserved=%d res_hits=%d dedup_hits=%d saved=%llu B pruned_dirs=%d\n",
		sum.roots_found, sum.roots_succeeded, sum.roots_failed,
		sum.files_deleted, sum.files_preserved,
		sum.res_map_hits, sum.shared_dedup_hits,
		(unsigned long long)sum.bytes_saved, sum.dirs_pruned);

	{
		FILE *rf = fopen(LOOSE_PATH_REPORT, "wb");
		if (rf)
		{
			if (report.data && report.len > 0)
				fwrite(report.data, 1, report.len, rf);
			fclose(rf);
		}
	}

	free(scan.files);
#endif
	free(report.data);
	if (out_summary)
		*out_summary = sum;
	return 1;
}

int forge_reset_loose_tags_cache(void)
{
#ifdef _WIN32
	char pat[512];
	WIN32_FIND_DATAA fd;
	HANDLE h;

	snprintf(pat, sizeof(pat), "%s/*.floose", LOOSE_PATH_CACHE_DIR);
	h = FindFirstFileA(pat, &fd);
	if (h != INVALID_HANDLE_VALUE)
	{
		do
		{
			if (!(fd.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY))
			{
				char fp[512];
				snprintf(fp, sizeof(fp), "%s/%s", LOOSE_PATH_CACHE_DIR, fd.cFileName);
				remove(fp);
			}
		} while (FindNextFileA(h, &fd));
		forge_find_close(h);
	}
#endif
	remove(LOOSE_PATH_MANIFEST);
	remove(LOOSE_PATH_REPORT);
	remove(LOOSE_PATH_SHARED_BIN);
	remove(LOOSE_PATH_SHARED_IDX);
	remove(LOOSE_PATH_RES_IDX);
	res_idx_free();
	forge_runtime_reload_catalogs();
	forge_evict_negative_dynamic_tag_cache();
	return 1;
}
