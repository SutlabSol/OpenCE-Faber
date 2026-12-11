/*
 * OpenCE : Faber ("FaberCE.exe")
 * Deduplicated Indexed Binary Xbox Tag Pack (FXBP v1)
 *
 * Packs every Forge / Firefight / Armor root tag and its transitive dependency
 * closure across all Xbox v5 donor maps into:
 *   - Faber_data/cached_tags/xbox_pack.idx  (RAM-resident O(1) lookup index)
 *   - Faber_data/cached_tags/xbox_pack.bin  (zlib-1 mini-buffers + bitm blobs, raw ADPCM snd! blobs)
 *
 * Strictly C89 (-std=gnu89).
 */

#ifdef FORGE_XBOX_PACK_TEST_STANDALONE
#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#include <stddef.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <stdarg.h>
#include "zlib_prefixed.h"
#include "forge_xbox_pack.h"

#define forge_pack_find_close(h) FindClose(h)

enum tag_schema_field_type
{
	_tag_schema_block = 0,
	_tag_schema_data = 1,
	_tag_schema_file_data = 2,
	_tag_schema_reference = 3,
	_tag_schema_tag_index = 4,
	_tag_schema_block_index = 5,
	_tag_schema_enum = 6,
	_tag_schema_string = 7,
	_tag_schema_reset = 8,
	_tag_schema_struct = 9,
	_tag_schema_check = 10,
	_tag_schema_terminator = 11
};

struct tag_schema_field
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

struct tag_schema_definition
{
	char const *name;
	long size;
	struct tag_schema_field const *fields;
};

struct tag_schema_group
{
	unsigned long group_tag;
	unsigned long parent_group_tags[2];
	struct tag_schema_definition const *definition;
};

extern struct tag_schema_group const *forge_runtime_schema_group_get(uint32_t group_tag);
extern long rasterizer_xbox_bitmap_get_pixel_data_size(void const *bmp);
static void pack_log_msg(char const *fmt, ...)
{
	(void)fmt;
}

#ifndef _triangle_buffer_type_precompiled_strip
#define _triangle_buffer_type_precompiled_strip 1
#endif
#ifndef _rasterizer_vertex_type_model_uncompressed
#define _rasterizer_vertex_type_model_uncompressed 0
#endif
#ifndef MAXIMUM_SOUND_DATA_SIZE
#define MAXIMUM_SOUND_DATA_SIZE (8 * 1024 * 1024)
#endif
#ifndef NONE
#define NONE (-1)
#endif

#else /* Normal OpenCE / FaberCE build */

#include "cseries.h"
#include "tag_files/tag_groups.h"
#include "bitmaps/bitmaps.h"
#include "bitmaps/bitmap_group.h"
#include "sound/sound_definitions.h"
#include "rasterizer/rasterizer_geometry.h"
#include "rasterizer/rasterizer_model_types.h"
#include "tag_schema.h"
#include <xtl.h>
#include "rasterizer/xbox/rasterizer_xbox.h"
#include "zlib_prefixed.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <stdarg.h>

#include "forge_loose_tags.h"
#include "forge_xbox_pack.h"

#undef fopen
#undef fclose
#undef fread
#undef fwrite
#undef fseek
#undef ftell
#undef remove
#undef rename
#undef malloc
#undef calloc
#undef realloc
#undef free

#define forge_pack_find_close(h) CloseHandle(h)

extern void platform_log(char const *format, ...);
extern long rasterizer_xbox_bitmap_get_pixel_data_size(struct bitmap_data const *bitmap);

static void pack_log_msg(char const *fmt, ...)
{
	char buf[512];
	va_list ap;
	va_start(ap, fmt);
	vsnprintf(buf, sizeof(buf), fmt, ap);
	va_end(ap);
	platform_log("%s", buf);
}

#endif /* FORGE_XBOX_PACK_TEST_STANDALONE */

/* =========================================================================
 * PLATFORM 64-BIT SEEK / DIRECTORY / ZLIB HELPERS
 * ========================================================================= */

static int pack_zlib_compress_fast(
	uint8_t *dest,
	uint32_t *dest_len,
	uint8_t const *source,
	uint32_t source_len,
	int level)
{
	z_stream stream;
	int err;

	memset(&stream, 0, sizeof(stream));
	err = deflateInit(&stream, level);
	if (err != Z_OK)
		return err;
	stream.next_in = (Bytef *)source;
	stream.avail_in = (uInt)source_len;
	stream.next_out = (Bytef *)dest;
	stream.avail_out = (uInt)*dest_len;
	err = deflate(&stream, Z_FINISH);
	if (err != Z_STREAM_END)
	{
		deflateEnd(&stream);
		return (err == Z_OK) ? Z_BUF_ERROR : err;
	}
	*dest_len = (uint32_t)stream.total_out;
	return deflateEnd(&stream);
}

static uint32_t pack_compress_bound(uint32_t raw_size)
{
	return raw_size + (raw_size >> 8) + 128u;
}

static int pack_fseek64(FILE *fp, uint64_t off, int origin)
{
#ifdef _WIN32
	return _fseeki64(fp, (__int64)off, origin);
#else
	return fseek(fp, (long)off, origin);
#endif
}

static uint64_t pack_ftell64(FILE *fp)
{
#ifdef _WIN32
	__int64 pos = _ftelli64(fp);
	return (pos >= 0) ? (uint64_t)pos : 0ULL;
#else
	long pos = ftell(fp);
	return (pos >= 0) ? (uint64_t)pos : 0ULL;
#endif
}

static void pack_ensure_dirs(void)
{
#ifdef _WIN32
	CreateDirectoryA("Faber_data", NULL);
	CreateDirectoryA("Faber_data/cached_tags", NULL);
#endif
}

/* =========================================================================
 * HASHING (FNV-1a-64 + C89 SHA-256)
 * ========================================================================= */

static uint64_t pack_fnv1a_64(uint8_t const *data, size_t len)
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

static uint64_t pack_fnv1a_64_tag(uint32_t group_tag, char const *path)
{
	uint64_t h = 14695981039346656037ULL;
	size_t k;
	for (k = 0; k < 4u; k++)
	{
		h ^= (uint64_t)((group_tag >> (k * 8u)) & 0xFFu);
		h *= 1099511628211ULL;
	}
	if (path)
	{
		while (*path)
		{
			unsigned char c = (unsigned char)*path++;
			if (c == '/')
				c = '\\';
			if (c >= 'A' && c <= 'Z')
				c = (unsigned char)(c - 'A' + 'a');
			h ^= (uint64_t)c;
			h *= 1099511628211ULL;
		}
	}
	return h;
}

static int pack_path_eq_ci(char const *a, char const *b)
{
	if (!a || !b)
		return 0;
	while (*a && *b)
	{
		unsigned char ca = (unsigned char)*a++;
		unsigned char cb = (unsigned char)*b++;
		if (ca == '/') ca = '\\';
		if (cb == '/') cb = '\\';
		if (ca >= 'A' && ca <= 'Z') ca = (unsigned char)(ca - 'A' + 'a');
		if (cb >= 'A' && cb <= 'Z') cb = (unsigned char)(cb - 'A' + 'a');
		if (ca != cb)
			return 0;
	}
	return (*a == '\0' && *b == '\0') ? 1 : 0;
}

struct pack_sha256_ctx
{
	uint32_t state[8];
	uint64_t bitlen;
	uint8_t data[64];
	size_t datalen;
};

#define PSHA_ROTR(a,b) (((a) >> (b)) | ((a) << (32 - (b))))
static void pack_sha256_transform(struct pack_sha256_ctx *ctx, uint8_t const data[64])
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
		uint32_t s0 = PSHA_ROTR(m[i - 15], 7) ^ PSHA_ROTR(m[i - 15], 18) ^ (m[i - 15] >> 3);
		uint32_t s1 = PSHA_ROTR(m[i - 2], 17) ^ PSHA_ROTR(m[i - 2], 19) ^ (m[i - 2] >> 10);
		m[i] = m[i - 16] + s0 + m[i - 7] + s1;
	}
	a = ctx->state[0]; b = ctx->state[1]; c = ctx->state[2]; d = ctx->state[3];
	e = ctx->state[4]; f = ctx->state[5]; g = ctx->state[6]; h = ctx->state[7];
	for (i = 0; i < 64; i++)
	{
		uint32_t S1 = PSHA_ROTR(e, 6) ^ PSHA_ROTR(e, 11) ^ PSHA_ROTR(e, 25);
		uint32_t ch = (e & f) ^ ((~e) & g);
		uint32_t S0 = PSHA_ROTR(a, 2) ^ PSHA_ROTR(a, 13) ^ PSHA_ROTR(a, 22);
		uint32_t maj = (a & b) ^ (a & c) ^ (b & c);
		t1 = h + S1 + ch + k[i] + m[i];
		t2 = S0 + maj;
		h = g; g = f; f = e; e = d + t1;
		d = c; c = b; b = a; a = t1 + t2;
	}
	ctx->state[0] += a; ctx->state[1] += b; ctx->state[2] += c; ctx->state[3] += d;
	ctx->state[4] += e; ctx->state[5] += f; ctx->state[6] += g; ctx->state[7] += h;
}

static void pack_sha256_bytes(uint8_t const *in, size_t len, uint8_t out_hash[32])
{
	struct pack_sha256_ctx ctx;
	size_t i;

	ctx.datalen = 0;
	ctx.bitlen = 0;
	ctx.state[0] = 0x6a09e667u; ctx.state[1] = 0xbb67ae85u;
	ctx.state[2] = 0x3c6ef372u; ctx.state[3] = 0xa54ff53au;
	ctx.state[4] = 0x510e527fu; ctx.state[5] = 0x9b05688cu;
	ctx.state[6] = 0x1f83d9abu; ctx.state[7] = 0x5be0cd19u;

	for (i = 0; i < len; i++)
	{
		ctx.data[ctx.datalen++] = in[i];
		if (ctx.datalen == 64)
		{
			pack_sha256_transform(&ctx, ctx.data);
			ctx.bitlen += 512;
			ctx.datalen = 0;
		}
	}
	i = ctx.datalen;
	if (ctx.datalen < 56)
	{
		ctx.data[i++] = 0x80;
		while (i < 56)
			ctx.data[i++] = 0x00;
	}
	else
	{
		ctx.data[i++] = 0x80;
		while (i < 64)
			ctx.data[i++] = 0x00;
		pack_sha256_transform(&ctx, ctx.data);
		memset(ctx.data, 0, 56);
	}
	ctx.bitlen += (uint64_t)ctx.datalen * 8ULL;
	ctx.data[63] = (uint8_t)(ctx.bitlen);
	ctx.data[62] = (uint8_t)(ctx.bitlen >> 8);
	ctx.data[61] = (uint8_t)(ctx.bitlen >> 16);
	ctx.data[60] = (uint8_t)(ctx.bitlen >> 24);
	ctx.data[59] = (uint8_t)(ctx.bitlen >> 32);
	ctx.data[58] = (uint8_t)(ctx.bitlen >> 40);
	ctx.data[57] = (uint8_t)(ctx.bitlen >> 48);
	ctx.data[56] = (uint8_t)(ctx.bitlen >> 56);
	pack_sha256_transform(&ctx, ctx.data);

	for (i = 0; i < 4; i++)
	{
		int w;
		for (w = 0; w < 8; w++)
			out_hash[i + w * 4] = (uint8_t)((ctx.state[w] >> (24 - i * 8)) & 0xFFu);
	}
}

/* =========================================================================
 * GROWABLE MINI-BUFFER & BUILDER TABLES
 * ========================================================================= */

struct pack_mini_buf
{
	uint8_t *data;
	uint32_t size;
	uint32_t cap;
};

static int pack_mini_reserve(struct pack_mini_buf *m, uint32_t need)
{
	uint32_t new_cap;
	uint8_t *nb;
	if (need <= m->cap)
		return 1;
	new_cap = (m->cap > 0u) ? m->cap : 4096u;
	while (new_cap < need)
	{
		if (new_cap > 0x3FFFFFFFu)
		{
			new_cap = need;
			break;
		}
		new_cap *= 2u;
	}
	nb = (uint8_t *)realloc(m->data, (size_t)new_cap);
	if (!nb)
		return 0;
	m->data = nb;
	m->cap = new_cap;
	return 1;
}

static uint32_t pack_mini_append_zeroed(struct pack_mini_buf *m, uint32_t bytes, uint32_t align)
{
	uint32_t aligned_off = (align > 1u)
		? ((m->size + align - 1u) & ~(align - 1u))
		: m->size;
	if ((uint64_t)aligned_off + (uint64_t)bytes > 64ULL * 1024ULL * 1024ULL)
		return 0xFFFFFFFFu;
	if (!pack_mini_reserve(m, aligned_off + bytes))
		return 0xFFFFFFFFu;
	if (aligned_off > m->size)
		memset(m->data + m->size, 0, (size_t)(aligned_off - m->size));
	memset(m->data + aligned_off, 0, (size_t)bytes);
	m->size = aligned_off + bytes;
	return aligned_off;
}

static uint32_t pack_mini_append_bytes(struct pack_mini_buf *m, void const *src, uint32_t bytes, uint32_t align)
{
	uint32_t off = pack_mini_append_zeroed(m, bytes, align);
	if (off == 0xFFFFFFFFu)
		return 0xFFFFFFFFu;
	if (src && bytes > 0u)
		memcpy(m->data + off, src, (size_t)bytes);
	return off;
}

static int pack_mini_copy_cstr(struct pack_mini_buf *m, char const *s, uint32_t *out_off)
{
	uint32_t len;
	uint32_t off;
	if (!s)
		s = "";
	len = (uint32_t)strlen(s) + 1u;
	off = pack_mini_append_bytes(m, s, len, 1u);
	if (off == 0xFFFFFFFFu)
		return 0;
	*out_off = off;
	return 1;
}

struct forge_xbox_pack_builder
{
	FILE *bin_fp;
	uint64_t bin_written;

	struct forge_xbox_pack_tag_entry *tags;
	uint32_t tag_count;
	uint32_t tag_cap;

	struct forge_xbox_pack_blob_entry *blobs;
	uint8_t *blob_sha256; /* 32 bytes per blob */
	uint32_t blob_count;
	uint32_t blob_cap;

	uint32_t *deps;
	uint32_t dep_count;
	uint32_t dep_cap;

	char *strings;
	uint32_t str_size;
	uint32_t str_cap;

	/* Open-addressed hash tables storing 1-based IDs (0 = empty slot) */
	uint32_t *tag_hash_slots;
	uint32_t tag_hash_cap;

	uint32_t *blob_hash_slots;
	uint32_t blob_hash_cap;

	uint32_t source_map_count;
	uint64_t dedup_tag_hits;
	uint64_t dedup_blob_hits;
	uint64_t dedup_blob_bytes_saved;
};

static int builder_rehash_tags(struct forge_xbox_pack_builder *b, uint32_t new_cap)
{
	uint32_t *slots = (uint32_t *)calloc((size_t)new_cap, sizeof(uint32_t));
	uint32_t i;
	if (!slots)
		return 0;
	for (i = 0; i < b->tag_count; i++)
	{
		struct forge_xbox_pack_tag_entry const *e = &b->tags[i];
		char const *p = b->strings + e->path_offset;
		uint64_t h = pack_fnv1a_64_tag(e->group_tag, p);
		uint32_t mask = new_cap - 1u;
		uint32_t s = (uint32_t)(h & (uint64_t)mask);
		while (slots[s] != 0u)
			s = (s + 1u) & mask;
		slots[s] = i + 1u;
	}
	free(b->tag_hash_slots);
	b->tag_hash_slots = slots;
	b->tag_hash_cap = new_cap;
	return 1;
}

static uint32_t builder_find_tag_id(struct forge_xbox_pack_builder const *b, uint32_t group_tag, char const *path)
{
	uint64_t h;
	uint32_t mask, s;
	if (!b || !b->tag_hash_slots || b->tag_hash_cap == 0u || !path)
		return 0u;
	h = pack_fnv1a_64_tag(group_tag, path);
	mask = b->tag_hash_cap - 1u;
	s = (uint32_t)(h & (uint64_t)mask);
	while (b->tag_hash_slots[s] != 0u)
	{
		uint32_t id = b->tag_hash_slots[s];
		struct forge_xbox_pack_tag_entry const *e = &b->tags[id - 1u];
		if (e->group_tag == group_tag && pack_path_eq_ci(b->strings + e->path_offset, path))
			return id;
		s = (s + 1u) & mask;
	}
	return 0u;
}

static uint32_t builder_reserve_tag(
	struct forge_xbox_pack_builder *b,
	uint32_t group_tag,
	uint32_t p0,
	uint32_t p1,
	char const *path)
{
	uint32_t existing = builder_find_tag_id(b, group_tag, path);
	uint32_t plen;
	uint32_t str_off;
	uint32_t id;
	uint64_t h;
	uint32_t mask, s;

	if (existing != 0u)
		return existing;

	if ((b->tag_count + 1u) * 2u >= b->tag_hash_cap)
	{
		uint32_t ncap = (b->tag_hash_cap > 0u) ? (b->tag_hash_cap * 2u) : 4096u;
		if (!builder_rehash_tags(b, ncap))
			return 0u;
	}
	if (b->tag_count >= b->tag_cap)
	{
		uint32_t ncap = (b->tag_cap > 0u) ? (b->tag_cap * 2u) : 2048u;
		struct forge_xbox_pack_tag_entry *nt = (struct forge_xbox_pack_tag_entry *)realloc(
			b->tags, (size_t)ncap * sizeof(*nt));
		if (!nt)
			return 0u;
		b->tags = nt;
		b->tag_cap = ncap;
	}

	plen = (uint32_t)strlen(path);
	if (b->str_size + plen + 1u > b->str_cap)
	{
		uint32_t ncap = (b->str_cap > 0u) ? (b->str_cap * 2u) : 65536u;
		char *ns;
		while (ncap < b->str_size + plen + 1u)
			ncap *= 2u;
		ns = (char *)realloc(b->strings, (size_t)ncap);
		if (!ns)
			return 0u;
		b->strings = ns;
		b->str_cap = ncap;
	}

	str_off = b->str_size;
	memcpy(b->strings + str_off, path, (size_t)plen + 1u);
	b->str_size += plen + 1u;

	id = ++b->tag_count;
	memset(&b->tags[id - 1u], 0, sizeof(b->tags[id - 1u]));
	b->tags[id - 1u].group_tag = group_tag;
	b->tags[id - 1u].parent_group0 = p0;
	b->tags[id - 1u].parent_group1 = p1;
	b->tags[id - 1u].path_offset = str_off;
	b->tags[id - 1u].path_len = plen;

	h = pack_fnv1a_64_tag(group_tag, path);
	mask = b->tag_hash_cap - 1u;
	s = (uint32_t)(h & (uint64_t)mask);
	while (b->tag_hash_slots[s] != 0u)
		s = (s + 1u) & mask;
	b->tag_hash_slots[s] = id;
	return id;
}

static int builder_rehash_blobs(struct forge_xbox_pack_builder *b, uint32_t new_cap)
{
	uint32_t *slots = (uint32_t *)calloc((size_t)new_cap, sizeof(uint32_t));
	uint32_t i;
	if (!slots)
		return 0;
	for (i = 0; i < b->blob_count; i++)
	{
		uint32_t mask = new_cap - 1u;
		uint32_t s = (uint32_t)(b->blobs[i].fnv1a_64 & (uint64_t)mask);
		while (slots[s] != 0u)
			s = (s + 1u) & mask;
		slots[s] = i + 1u;
	}
	free(b->blob_hash_slots);
	b->blob_hash_slots = slots;
	b->blob_hash_cap = new_cap;
	return 1;
}

static uint32_t builder_add_blob(
	struct forge_xbox_pack_builder *b,
	uint8_t const *raw_data,
	uint32_t raw_size,
	uint32_t kind_flag)
{
	uint64_t fnv;
	uint8_t sha[32];
	uint32_t mask, s;
	uint32_t id;
	uint8_t const *write_ptr = raw_data;
	uint32_t write_sz = raw_size;
	uint32_t final_flags = kind_flag;
	uint8_t *comp_buf = NULL;
	uint64_t off;

	if (!b || !b->bin_fp || !raw_data || raw_size == 0u)
		return 0u;

	fnv = pack_fnv1a_64(raw_data, (size_t)raw_size);
	pack_sha256_bytes(raw_data, (size_t)raw_size, sha);

	if (b->blob_hash_slots && b->blob_hash_cap > 0u)
	{
		mask = b->blob_hash_cap - 1u;
		s = (uint32_t)(fnv & (uint64_t)mask);
		while (b->blob_hash_slots[s] != 0u)
		{
			uint32_t cand = b->blob_hash_slots[s];
			struct forge_xbox_pack_blob_entry const *be = &b->blobs[cand - 1u];
			if (be->fnv1a_64 == fnv &&
				be->raw_size == raw_size &&
				memcmp(b->blob_sha256 + (size_t)(cand - 1u) * 32u, sha, 32u) == 0)
			{
				b->dedup_blob_hits++;
				b->dedup_blob_bytes_saved += (uint64_t)be->stored_size;
				return cand;
			}
			s = (s + 1u) & mask;
		}
	}

	if ((b->blob_count + 1u) * 2u >= b->blob_hash_cap)
	{
		uint32_t ncap = (b->blob_hash_cap > 0u) ? (b->blob_hash_cap * 2u) : 8192u;
		if (!builder_rehash_blobs(b, ncap))
			return 0u;
	}
	if (b->blob_count >= b->blob_cap)
	{
		uint32_t ncap = (b->blob_cap > 0u) ? (b->blob_cap * 2u) : 4096u;
		struct forge_xbox_pack_blob_entry *nb = (struct forge_xbox_pack_blob_entry *)realloc(
			b->blobs, (size_t)ncap * sizeof(*nb));
		uint8_t *ns;
		if (!nb)
			return 0u;
		b->blobs = nb;
		ns = (uint8_t *)realloc(b->blob_sha256, (size_t)ncap * 32u);
		if (!ns)
			return 0u;
		b->blob_sha256 = ns;
		b->blob_cap = ncap;
	}

	/* Compress bitmaps with zlib level 1 (fast + ~45% savings); keep ADPCM sounds raw (zero CPU on spawn) */
	if (kind_flag == FORGE_XBOX_PACK_BLOB_BITM)
	{
		uint32_t ccap = pack_compress_bound(raw_size);
		comp_buf = (uint8_t *)malloc((size_t)ccap);
		if (comp_buf)
		{
			uint32_t clen = ccap;
			if (pack_zlib_compress_fast(comp_buf, &clen, raw_data, raw_size, 1) == Z_OK &&
				clen < raw_size)
			{
				write_ptr = comp_buf;
				write_sz = clen;
				final_flags |= FORGE_XBOX_PACK_BLOB_ZLIB;
			}
		}
	}

	off = b->bin_written;
	if (fwrite(write_ptr, 1, (size_t)write_sz, b->bin_fp) != (size_t)write_sz)
	{
		free(comp_buf);
		return 0u;
	}
	b->bin_written += (uint64_t)write_sz;
	free(comp_buf);

	id = ++b->blob_count;
	memset(&b->blobs[id - 1u], 0, sizeof(b->blobs[id - 1u]));
	b->blobs[id - 1u].data_offset = off;
	b->blobs[id - 1u].fnv1a_64 = fnv;
	b->blobs[id - 1u].stored_size = write_sz;
	b->blobs[id - 1u].raw_size = raw_size;
	b->blobs[id - 1u].kind_flags = final_flags;
	memcpy(b->blob_sha256 + (size_t)(id - 1u) * 32u, sha, 32u);

	mask = b->blob_hash_cap - 1u;
	s = (uint32_t)(fnv & (uint64_t)mask);
	while (b->blob_hash_slots[s] != 0u)
		s = (s + 1u) & mask;
	b->blob_hash_slots[s] = id;
	return id;
}

/* =========================================================================
 * MAP PASS 1 & PASS 2 HELPERS
 * ========================================================================= */

struct builder_map_ctx
{
	struct forge_xbox_pack_builder *b;
	FILE *map_fp;
	uint64_t map_file_size;
	uint8_t const *tag_buf;
	uint32_t tag_sz;
	uint32_t tag_base;
	uint32_t inst_off;
	int32_t tag_count;
	uint8_t *visited;
	int32_t *order;
	int32_t order_count;
	uint32_t *local_to_pack_id;
	uint8_t *local_is_new;
};

static int pack_is_forge_root_group(uint32_t grp)
{
	return (grp == 0x77656170u /* 'weap' */ ||
	        grp == 0x65716970u /* 'eqip' */ ||
	        grp == 0x76656869u /* 'vehi' */ ||
	        grp == 0x7363656Eu /* 'scen' */ ||
	        grp == 0x6D616368u /* 'mach' */ ||
	        grp == 0x6C696669u /* 'lifi' */ ||
	        grp == 0x6374726Cu /* 'ctrl' */ ||
	        grp == 0x62697064u /* 'bipd' */ ||
	        grp == 0x61637476u /* 'actv' */) ? 1 : 0;
}

static void builder_visit_map_tag(struct builder_map_ctx *mc, int32_t abs_idx);

static void builder_collect_schema_deps(
	struct builder_map_ctx *mc,
	struct tag_schema_definition const *def,
	uint32_t base_off,
	int32_t elem_count,
	int depth)
{
	int32_t elem_idx;
	struct tag_schema_field const *field;
	uint32_t elem_size;

	if (!def || !def->fields || elem_count <= 0 || def->size <= 0 || depth > 12)
		return;
	elem_size = (uint32_t)def->size;
	if ((uint64_t)base_off + (uint64_t)elem_count * elem_size > (uint64_t)mc->tag_sz)
		return;

	for (elem_idx = 0; elem_idx < elem_count; elem_idx++)
	{
		uint32_t elem_off = base_off + (uint32_t)elem_idx * elem_size;
		for (field = def->fields; field->type != _tag_schema_terminator; field++)
		{
			int16_t k;
			int16_t fcount = field->count > 0 ? field->count : 1;
			uint32_t fstride = field->size > 0 ? (uint32_t)field->size : 0u;

			for (k = 0; k < fcount; k++)
			{
				uint32_t f_off = elem_off + (uint32_t)field->offset + (uint32_t)k * fstride;
				if (field->type == _tag_schema_struct)
				{
					struct tag_schema_definition const *sub_def =
						(struct tag_schema_definition const *)field->definition;
					if (sub_def && f_off + (uint32_t)sub_def->size <= elem_off + elem_size)
						builder_collect_schema_deps(mc, sub_def, f_off, 1, depth + 1);
				}
				else if (field->type == _tag_schema_block)
				{
					struct tag_schema_definition const *child_def =
						(struct tag_schema_definition const *)field->definition;
					if (child_def && child_def->size > 0 && f_off + 12u <= elem_off + elem_size)
					{
						int32_t cnt = *(int32_t const *)(mc->tag_buf + f_off + 0u);
						uint32_t addr = *(uint32_t const *)(mc->tag_buf + f_off + 4u);
						int32_t max_cnt = (field->maximum > 0) ? (int32_t)field->maximum : 32768;
						if (cnt > 0 && cnt <= max_cnt && addr >= mc->tag_base &&
							(uint64_t)(addr - mc->tag_base) + (uint64_t)cnt * (uint32_t)child_def->size <= (uint64_t)mc->tag_sz)
						{
							builder_collect_schema_deps(mc, child_def, addr - mc->tag_base, cnt, depth + 1);
						}
					}
				}
				else if (field->type == _tag_schema_reference)
				{
					if (f_off + 16u <= elem_off + elem_size)
					{
						int32_t ref_idx = *(int32_t const *)(mc->tag_buf + f_off + 12u);
						if (ref_idx != -1 && (ref_idx & 0xFFFF) >= 0 && (ref_idx & 0xFFFF) < mc->tag_count)
							builder_visit_map_tag(mc, ref_idx & 0xFFFF);
					}
				}
				else if (field->type == _tag_schema_tag_index)
				{
					if (f_off + 4u <= elem_off + elem_size)
					{
						int32_t ref_idx = *(int32_t const *)(mc->tag_buf + f_off);
						int32_t lo = ref_idx & 0xFFFF;
						if (ref_idx != -1 && lo >= 0 && lo < mc->tag_count)
						{
							uint32_t tio = mc->inst_off + (uint32_t)lo * 32u;
							if (tio + 32u <= mc->tag_sz &&
								*(uint32_t const *)(mc->tag_buf + tio + 0x0Cu) == (uint32_t)ref_idx)
							{
								builder_visit_map_tag(mc, lo);
							}
						}
					}
				}
			}
		}
	}
}

static void builder_visit_map_tag(struct builder_map_ctx *mc, int32_t abs_idx)
{
	uint32_t io, grp, p0, p1, name_addr, data_addr;
	char const *tname;
	uint32_t existing_id;
	struct tag_schema_group const *schema;
	uint32_t new_id;

	if (abs_idx < 0 || abs_idx >= mc->tag_count)
		return;
	if (mc->visited[abs_idx])
		return;
	mc->visited[abs_idx] = 1u;

	io = mc->inst_off + (uint32_t)abs_idx * 32u;
	if (io + 32u > mc->tag_sz)
		return;
	grp = *(uint32_t const *)(mc->tag_buf + io + 0x00u);
	p0 = *(uint32_t const *)(mc->tag_buf + io + 0x04u);
	p1 = *(uint32_t const *)(mc->tag_buf + io + 0x08u);
	name_addr = *(uint32_t const *)(mc->tag_buf + io + 0x10u);
	data_addr = *(uint32_t const *)(mc->tag_buf + io + 0x14u);
	if (name_addr < mc->tag_base || (name_addr - mc->tag_base) >= mc->tag_sz)
		return;
	tname = (char const *)(mc->tag_buf + (name_addr - mc->tag_base));
	if (!tname[0])
		return;

	/* Never pull campaign/level dialog, BSP geometry, or scenario globals into the portable Forge pack */
	if (grp == 0x75646C67u /* 'udlg' */ ||
	    grp == 0x73627370u /* 'sbsp' */ ||
	    grp == 0x73636E72u /* 'scnr' */)
	{
		return;
	}

	existing_id = builder_find_tag_id(mc->b, grp, tname);
	if (existing_id != 0u)
	{
		mc->local_to_pack_id[abs_idx] = existing_id;
		mc->local_is_new[abs_idx] = 0u;
		mc->b->dedup_tag_hits++;
		return;
	}

	if (data_addr < mc->tag_base || (data_addr - mc->tag_base) >= mc->tag_sz)
		return;
	schema = forge_runtime_schema_group_get(grp);
	if (!schema || !schema->definition || schema->definition->size <= 0)
		return;
	if ((data_addr - mc->tag_base) + (uint32_t)schema->definition->size > mc->tag_sz)
		return;

	new_id = builder_reserve_tag(
		mc->b,
		grp,
		schema->parent_group_tags[0] ? (uint32_t)schema->parent_group_tags[0] : p0,
		schema->parent_group_tags[1] ? (uint32_t)schema->parent_group_tags[1] : p1,
		tname);
	if (new_id == 0u)
		return;

	mc->local_to_pack_id[abs_idx] = new_id;
	mc->local_is_new[abs_idx] = 1u;
	mc->order[mc->order_count++] = abs_idx;

	builder_collect_schema_deps(mc, schema->definition, data_addr - mc->tag_base, 1, 1);
}

struct pack_tag_dep_list
{
	uint32_t *ids;
	uint16_t count;
	uint16_t cap;
};

static void pack_dep_list_add(struct pack_tag_dep_list *dl, uint32_t dep_pack_id)
{
	uint16_t i;
	if (!dl || dep_pack_id == 0u)
		return;
	for (i = 0; i < dl->count; i++)
	{
		if (dl->ids[i] == dep_pack_id)
			return;
	}
	if (dl->count >= dl->cap)
	{
		uint16_t ncap = (dl->cap > 0u) ? (uint16_t)(dl->cap * 2u) : 16u;
		uint32_t *nids;
		if (ncap < dl->count + 1u)
			return;
		nids = (uint32_t *)realloc(dl->ids, (size_t)ncap * sizeof(uint32_t));
		if (!nids)
			return;
		dl->ids = nids;
		dl->cap = ncap;
	}
	dl->ids[dl->count++] = dep_pack_id;
}

static void pack_copy_schema_elements(
	struct builder_map_ctx const *mc,
	struct tag_schema_definition const *def,
	struct pack_mini_buf *mini,
	uint32_t dst_base_off,
	uint32_t src_base_off,
	int32_t elem_count,
	struct pack_tag_dep_list *deps,
	int depth)
{
	int32_t elem_idx;
	struct tag_schema_field const *field;
	uint32_t elem_size;

	if (!def || !def->fields || elem_count <= 0 || def->size <= 0 || depth > 12)
		return;
	elem_size = (uint32_t)def->size;

	for (elem_idx = 0; elem_idx < elem_count; elem_idx++)
	{
		uint32_t dst_elem_off = dst_base_off + (uint32_t)elem_idx * elem_size;
		uint32_t src_elem_off = src_base_off + (uint32_t)elem_idx * elem_size;

		for (field = def->fields; field->type != _tag_schema_terminator; field++)
		{
			int16_t k;
			int16_t fcount = field->count > 0 ? field->count : 1;
			uint32_t fstride = field->size > 0 ? (uint32_t)field->size : 0u;

			for (k = 0; k < fcount; k++)
			{
				uint32_t f_rel = (uint32_t)field->offset + (uint32_t)k * fstride;
				uint32_t dst_f_off = dst_elem_off + f_rel;
				uint32_t src_f_off = src_elem_off + f_rel;

				if (field->type == _tag_schema_struct)
				{
					struct tag_schema_definition const *sub_def =
						(struct tag_schema_definition const *)field->definition;
					if (sub_def && f_rel + (uint32_t)sub_def->size <= elem_size)
						pack_copy_schema_elements(mc, sub_def, mini, dst_f_off, src_f_off, 1, deps, depth + 1);
				}
				else if (field->type == _tag_schema_block)
				{
					struct tag_schema_definition const *child_def =
						(struct tag_schema_definition const *)field->definition;
					if (child_def && child_def->size > 0 && f_rel + 12u <= elem_size)
					{
						int32_t cnt = *(int32_t const *)(mc->tag_buf + src_f_off + 0u);
						uint32_t addr = *(uint32_t const *)(mc->tag_buf + src_f_off + 4u);
						uint32_t sub_elem_sz = (uint32_t)child_def->size;
						int32_t max_cnt = (field->maximum > 0) ? (int32_t)field->maximum : 32768;

						*(uint32_t *)(mini->data + dst_f_off + 8u) = 0u;
						if (cnt > 0 && cnt <= max_cnt && addr >= mc->tag_base &&
							(uint64_t)(addr - mc->tag_base) + (uint64_t)cnt * sub_elem_sz <= (uint64_t)mc->tag_sz)
						{
							uint32_t copy_bytes = (uint32_t)cnt * sub_elem_sz;
							uint32_t child_off = pack_mini_append_bytes(
								mini,
								mc->tag_buf + (addr - mc->tag_base),
								copy_bytes,
								4u);
							if (child_off != 0xFFFFFFFFu)
							{
								*(int32_t *)(mini->data + dst_f_off + 0u) = cnt;
								*(uint32_t *)(mini->data + dst_f_off + 4u) = FORGE_XBOX_PACK_MINI_BASE + child_off;
								pack_copy_schema_elements(
									mc,
									child_def,
									mini,
									child_off,
									addr - mc->tag_base,
									cnt,
									deps,
									depth + 1);
							}
							else
							{
								*(int32_t *)(mini->data + dst_f_off + 0u) = 0;
								*(uint32_t *)(mini->data + dst_f_off + 4u) = 0u;
							}
						}
						else
						{
							*(int32_t *)(mini->data + dst_f_off + 0u) = 0;
							*(uint32_t *)(mini->data + dst_f_off + 4u) = 0u;
						}
					}
				}
				else if (field->type == _tag_schema_data)
				{
					if (f_rel + 20u <= elem_size)
					{
						int32_t sz = *(int32_t const *)(mc->tag_buf + src_f_off + 0u);
						uint32_t addr = *(uint32_t const *)(mc->tag_buf + src_f_off + 12u);
						int32_t max_sz = (field->maximum > 0) ? (int32_t)field->maximum : (16 * 1024 * 1024);

						*(uint32_t *)(mini->data + dst_f_off + 16u) = 0u; /* definition = NULL */
						if (sz > 0 && sz <= max_sz && addr >= mc->tag_base &&
							(uint64_t)(addr - mc->tag_base) + (uint32_t)sz <= (uint64_t)mc->tag_sz)
						{
							uint32_t data_off = pack_mini_append_bytes(
								mini,
								mc->tag_buf + (addr - mc->tag_base),
								(uint32_t)sz,
								4u);
							if (data_off != 0xFFFFFFFFu)
							{
								*(int32_t *)(mini->data + dst_f_off + 0u) = sz;
								*(uint32_t *)(mini->data + dst_f_off + 12u) = FORGE_XBOX_PACK_MINI_BASE + data_off;
							}
							else
							{
								*(int32_t *)(mini->data + dst_f_off + 0u) = 0;
								*(uint32_t *)(mini->data + dst_f_off + 12u) = 0u;
							}
						}
						else
						{
							*(int32_t *)(mini->data + dst_f_off + 0u) = 0;
							*(uint32_t *)(mini->data + dst_f_off + 12u) = 0u;
						}
					}
				}
				else if (field->type == _tag_schema_reference)
				{
					if (f_rel + 16u <= elem_size)
					{
						uint32_t name_addr = *(uint32_t const *)(mc->tag_buf + src_f_off + 4u);
						int32_t ref_idx = *(int32_t const *)(mc->tag_buf + src_f_off + 12u);
						uint32_t packed_ref_id = 0u;

						*(uint32_t *)(mini->data + dst_f_off + 4u) = 0u;
						*(int32_t *)(mini->data + dst_f_off + 8u) = 0;

						if (name_addr >= mc->tag_base && (name_addr - mc->tag_base) < mc->tag_sz)
						{
							uint32_t name_off = 0u;
							char const *rname = (char const *)(mc->tag_buf + (name_addr - mc->tag_base));
							if (pack_mini_copy_cstr(mini, rname, &name_off))
								*(uint32_t *)(mini->data + dst_f_off + 4u) = FORGE_XBOX_PACK_MINI_BASE + name_off;
						}

						if (ref_idx != -1 && (ref_idx & 0xFFFF) >= 0 && (ref_idx & 0xFFFF) < mc->tag_count)
							packed_ref_id = mc->local_to_pack_id[ref_idx & 0xFFFF];
						if (packed_ref_id > 0u)
						{
							*(int32_t *)(mini->data + dst_f_off + 12u) = (int32_t)packed_ref_id;
							pack_dep_list_add(deps, packed_ref_id);
						}
						else
						{
							*(int32_t *)(mini->data + dst_f_off + 12u) = -1;
						}
					}
				}
				else if (field->type == _tag_schema_tag_index)
				{
					if (f_rel + 4u <= elem_size)
					{
						int32_t ref_idx = *(int32_t const *)(mc->tag_buf + src_f_off);
						int32_t lo = ref_idx & 0xFFFF;
						uint32_t packed_ref_id = 0u;
						if (ref_idx != -1 && lo >= 0 && lo < mc->tag_count)
						{
							uint32_t tio = mc->inst_off + (uint32_t)lo * 32u;
							if (tio + 32u <= mc->tag_sz &&
								*(uint32_t const *)(mc->tag_buf + tio + 0x0Cu) == (uint32_t)ref_idx)
							{
								packed_ref_id = mc->local_to_pack_id[lo];
							}
						}
						if (packed_ref_id > 0u)
						{
							*(int32_t *)(mini->data + dst_f_off) = (int32_t)packed_ref_id;
							pack_dep_list_add(deps, packed_ref_id);
						}
						else
						{
							*(int32_t *)(mini->data + dst_f_off) = -1;
						}
					}
				}
			}
		}
	}
}

static void pack_append_mode_buffers(
	struct builder_map_ctx const *mc,
	uint32_t src_mod_off,
	struct pack_mini_buf *mini)
{
	int32_t geom_cnt;
	uint32_t dst_geom_addr, src_geom_addr;
	int32_t g_idx;

	if (mini->size < 0xE8u)
		return;
	geom_cnt = *(int32_t const *)(mini->data + 0xD0u);
	dst_geom_addr = *(uint32_t const *)(mini->data + 0xD4u);
	src_geom_addr = *(uint32_t const *)(mc->tag_buf + src_mod_off + 0xD4u);
	if (geom_cnt <= 0 ||
		dst_geom_addr < FORGE_XBOX_PACK_MINI_BASE ||
		src_geom_addr < mc->tag_base ||
		(uint64_t)(src_geom_addr - mc->tag_base) + (uint64_t)geom_cnt * 48u > (uint64_t)mc->tag_sz)
		return;

	for (g_idx = 0; g_idx < geom_cnt; g_idx++)
	{
		uint32_t dst_g_off = (dst_geom_addr - FORGE_XBOX_PACK_MINI_BASE) + (uint32_t)g_idx * 48u;
		uint32_t src_g_off = (src_geom_addr - mc->tag_base) + (uint32_t)g_idx * 48u;
		int32_t part_cnt;
		uint32_t dst_part_addr, src_part_addr;
		int32_t p_idx;

		if (dst_g_off + 48u > mini->size)
			continue;
		part_cnt = *(int32_t const *)(mini->data + dst_g_off + 36u);
		dst_part_addr = *(uint32_t const *)(mini->data + dst_g_off + 40u);
		src_part_addr = *(uint32_t const *)(mc->tag_buf + src_g_off + 40u);
		if (part_cnt <= 0 ||
			dst_part_addr < FORGE_XBOX_PACK_MINI_BASE ||
			(uint64_t)(dst_part_addr - FORGE_XBOX_PACK_MINI_BASE) + (uint64_t)part_cnt * 104u > (uint64_t)mini->size ||
			src_part_addr < mc->tag_base ||
			(uint64_t)(src_part_addr - mc->tag_base) + (uint64_t)part_cnt * 104u > (uint64_t)mc->tag_sz)
			continue;

		for (p_idx = 0; p_idx < part_cnt; p_idx++)
		{
			uint32_t dst_p_off = (dst_part_addr - FORGE_XBOX_PACK_MINI_BASE) + (uint32_t)p_idx * 104u;
			uint32_t src_p_off = (src_part_addr - mc->tag_base) + (uint32_t)p_idx * 104u;
			int16_t tri_type = *(int16_t const *)(mc->tag_buf + src_p_off + 68u);
			int32_t tri_count = *(int32_t const *)(mc->tag_buf + src_p_off + 72u);
			uint32_t tri_addr = *(uint32_t const *)(mc->tag_buf + src_p_off + 76u);
			uint32_t tb_hw_addr = *(uint32_t const *)(mc->tag_buf + src_p_off + 80u);
			int16_t vtx_type = *(int16_t const *)(mc->tag_buf + src_p_off + 84u);
			int32_t vtx_count = *(int32_t const *)(mc->tag_buf + src_p_off + 88u);
			uint32_t vtx_addr = *(uint32_t const *)(mc->tag_buf + src_p_off + 96u);
			uint32_t vb_hw_addr = *(uint32_t const *)(mc->tag_buf + src_p_off + 100u);
			uint32_t ib_data_addr = 0u, vb_data_addr = 0u;
			uint32_t idx_sz, vtx_sz, new_idx_off = 0xFFFFFFFFu, new_vtx_off = 0xFFFFFFFFu;

			if (tb_hw_addr >= mc->tag_base && (tb_hw_addr - mc->tag_base) + 12u <= mc->tag_sz)
				ib_data_addr = *(uint32_t const *)(mc->tag_buf + (tb_hw_addr - mc->tag_base) + 4u);
			if ((ib_data_addr < mc->tag_base || ib_data_addr >= mc->tag_base + mc->tag_sz) &&
				tri_addr >= mc->tag_base && tri_addr < mc->tag_base + mc->tag_sz)
				ib_data_addr = tri_addr;

			if (vb_hw_addr >= mc->tag_base && (vb_hw_addr - mc->tag_base) + 12u <= mc->tag_sz)
				vb_data_addr = *(uint32_t const *)(mc->tag_buf + (vb_hw_addr - mc->tag_base) + 4u);
			if ((vb_data_addr < mc->tag_base || vb_data_addr >= mc->tag_base + mc->tag_sz) &&
				vtx_addr >= mc->tag_base && vtx_addr < mc->tag_base + mc->tag_sz)
				vb_data_addr = vtx_addr;

			idx_sz = (tri_type == _triangle_buffer_type_precompiled_strip)
				? ((uint32_t)tri_count + 2u) * 2u
				: (uint32_t)tri_count * 6u;
			vtx_sz = (vtx_type == _rasterizer_vertex_type_model_uncompressed)
				? (uint32_t)vtx_count * 68u
				: (uint32_t)vtx_count * 32u;

			if (tri_count > 0 && vtx_count > 0 &&
				ib_data_addr >= mc->tag_base &&
				vb_data_addr >= mc->tag_base &&
				(uint64_t)(ib_data_addr - mc->tag_base) + (uint64_t)idx_sz <= (uint64_t)mc->tag_sz &&
				(uint64_t)(vb_data_addr - mc->tag_base) + (uint64_t)vtx_sz <= (uint64_t)mc->tag_sz)
			{
				new_idx_off = pack_mini_append_bytes(
					mini, mc->tag_buf + (ib_data_addr - mc->tag_base), idx_sz, 4u);
				new_vtx_off = pack_mini_append_bytes(
					mini, mc->tag_buf + (vb_data_addr - mc->tag_base), vtx_sz, 4u);
			}

			memset(mini->data + dst_p_off + 68u, 0, 36u);
			if (new_idx_off != 0xFFFFFFFFu && new_vtx_off != 0xFFFFFFFFu)
			{
				*(int16_t *)(mini->data + dst_p_off + 68u) = tri_type;
				*(int32_t *)(mini->data + dst_p_off + 72u) = tri_count;
				*(uint32_t *)(mini->data + dst_p_off + 76u) = FORGE_XBOX_PACK_MINI_BASE + new_idx_off;
				*(uint32_t *)(mini->data + dst_p_off + 80u) = 0u;
				*(int16_t *)(mini->data + dst_p_off + 84u) = vtx_type;
				*(int32_t *)(mini->data + dst_p_off + 88u) = vtx_count;
				*(uint32_t *)(mini->data + dst_p_off + 92u) = 0u;
				*(uint32_t *)(mini->data + dst_p_off + 96u) = FORGE_XBOX_PACK_MINI_BASE + new_vtx_off;
				*(uint32_t *)(mini->data + dst_p_off + 100u) = 0u;
			}
		}
	}
}

static void pack_dedup_bitm_blobs(
	struct builder_map_ctx *mc,
	struct pack_mini_buf *mini)
{
	int32_t b_cnt, b_idx;
	uint32_t b_addr;

	if (mini->size < 0x6Cu)
		return;
	b_cnt = *(int32_t const *)(mini->data + 0x60u);
	b_addr = *(uint32_t const *)(mini->data + 0x64u);
	if (b_cnt <= 0 || b_addr < FORGE_XBOX_PACK_MINI_BASE ||
		(uint64_t)(b_addr - FORGE_XBOX_PACK_MINI_BASE) + (uint64_t)b_cnt * 48u > (uint64_t)mini->size)
		return;

	for (b_idx = 0; b_idx < b_cnt; b_idx++)
	{
		uint32_t bmp_off = (b_addr - FORGE_XBOX_PACK_MINI_BASE) + (uint32_t)b_idx * 48u;
		uint8_t *bmp = mini->data + bmp_off;
		int16_t w = *(int16_t const *)(bmp + 0x04u);
		int16_t h = *(int16_t const *)(bmp + 0x06u);
		int16_t depth = *(int16_t const *)(bmp + 0x08u);
		int32_t pix_off = *(int32_t const *)(bmp + 0x18u);
		int32_t pix_sz = *(int32_t const *)(bmp + 0x1Cu);
		long req_bytes;
		uint32_t read_bytes;
		uint8_t *pix_buf;
		uint32_t blob_id = 0u;

		*(int32_t *)(bmp + 0x18u) = 0; /* pixels_offset = 0 unless valid */
		if (w <= 0 || h <= 0 || depth <= 0 || pix_off < 2048)
			continue;
		req_bytes = rasterizer_xbox_bitmap_get_pixel_data_size((void const *)bmp);
		if (req_bytes <= 0)
			continue;
		read_bytes = (pix_sz > 0 && pix_sz < req_bytes) ? (uint32_t)pix_sz : (uint32_t)req_bytes;
		if ((uint64_t)(uint32_t)pix_off + (uint64_t)read_bytes > mc->map_file_size)
			continue;

		pix_buf = (uint8_t *)malloc((size_t)read_bytes);
		if (!pix_buf)
			continue;
		if (pack_fseek64(mc->map_fp, (uint64_t)(uint32_t)pix_off, SEEK_SET) == 0 &&
			fread(pix_buf, 1, (size_t)read_bytes, mc->map_fp) == (size_t)read_bytes)
		{
			blob_id = builder_add_blob(mc->b, pix_buf, read_bytes, FORGE_XBOX_PACK_BLOB_BITM);
		}
		free(pix_buf);
		*(int32_t *)(bmp + 0x18u) = (int32_t)blob_id;
	}
}

static void pack_dedup_snd_blobs(
	struct builder_map_ctx *mc,
	struct pack_mini_buf *mini)
{
	/*
	 * struct sound_definition (0xA4):
	 *   +0x98 pitch_ranges.count (int32), +0x9C pitch_ranges.address (uint32)
	 * struct sound_pitch_range (72B):
	 *   +0x3C permutations.count (int32), +0x40 permutations.address (uint32)
	 * struct sound_permutation (124B):
	 *   +0x40 samples.size (int32), +0x48 samples.file_offset (int32)
	 */
#ifndef FORGE_XBOX_PACK_TEST_STANDALONE
	typedef char snd_def_sz_chk[sizeof(struct sound_definition) == 0xA4u ? 1 : -1];
	typedef char snd_pr_sz_chk[sizeof(struct sound_pitch_range) == 72u ? 1 : -1];
	typedef char snd_pm_sz_chk[sizeof(struct sound_permutation) == 124u ? 1 : -1];
	typedef char snd_pm_smp_off_chk[offsetof(struct sound_permutation, samples) == 0x40u ? 1 : -1];
	(void)sizeof(snd_def_sz_chk);
	(void)sizeof(snd_pr_sz_chk);
	(void)sizeof(snd_pm_sz_chk);
	(void)sizeof(snd_pm_smp_off_chk);
#endif
	int32_t pr_cnt, pr_i;
	uint32_t pr_addr;

	if (mini->size < 0xA4u)
		return;
	pr_cnt = *(int32_t const *)(mini->data + 0x98u);
	pr_addr = *(uint32_t const *)(mini->data + 0x9Cu);
	if (pr_cnt <= 0 || pr_addr < FORGE_XBOX_PACK_MINI_BASE ||
		(uint64_t)(pr_addr - FORGE_XBOX_PACK_MINI_BASE) + (uint64_t)pr_cnt * 72u > (uint64_t)mini->size)
		return;

	for (pr_i = 0; pr_i < pr_cnt; pr_i++)
	{
		uint32_t pr_off = (pr_addr - FORGE_XBOX_PACK_MINI_BASE) + (uint32_t)pr_i * 72u;
		int32_t pm_cnt = *(int32_t const *)(mini->data + pr_off + 0x3Cu);
		uint32_t pm_addr = *(uint32_t const *)(mini->data + pr_off + 0x40u);
		int32_t pm_i;

		if (pm_cnt <= 0 || pm_addr < FORGE_XBOX_PACK_MINI_BASE ||
			(uint64_t)(pm_addr - FORGE_XBOX_PACK_MINI_BASE) + (uint64_t)pm_cnt * 124u > (uint64_t)mini->size)
			continue;

		for (pm_i = 0; pm_i < pm_cnt; pm_i++)
		{
			uint32_t pm_off = (pm_addr - FORGE_XBOX_PACK_MINI_BASE) + (uint32_t)pm_i * 124u;
			uint8_t *perm = mini->data + pm_off;
			int32_t smp_sz = *(int32_t const *)(perm + 0x40u);
			int32_t smp_off = *(int32_t const *)(perm + 0x48u);
			uint32_t blob_id = 0u;
			uint8_t *sbuf;

			*(int32_t *)(perm + 0x48u) = 0;
			if (smp_sz <= 0 || smp_sz > MAXIMUM_SOUND_DATA_SIZE || smp_off < 2048 ||
				(uint64_t)(uint32_t)smp_off + (uint64_t)(uint32_t)smp_sz > mc->map_file_size)
			{
				*(int32_t *)(perm + 0x40u) = 0;
				continue;
			}
			sbuf = (uint8_t *)malloc((size_t)smp_sz);
			if (sbuf)
			{
				if (pack_fseek64(mc->map_fp, (uint64_t)(uint32_t)smp_off, SEEK_SET) == 0 &&
					fread(sbuf, 1, (size_t)smp_sz, mc->map_fp) == (size_t)smp_sz)
				{
					blob_id = builder_add_blob(mc->b, sbuf, (uint32_t)smp_sz, FORGE_XBOX_PACK_BLOB_SND);
				}
				free(sbuf);
			}
			if (blob_id > 0u)
			{
				*(int32_t *)(perm + 0x48u) = (int32_t)blob_id;
			}
			else
			{
				*(int32_t *)(perm + 0x40u) = 0;
				*(int32_t *)(perm + 0x48u) = 0;
			}
		}
	}
}

/* =========================================================================
 * PUBLIC BUILDER API
 * ========================================================================= */

struct forge_xbox_pack_builder *forge_xbox_pack_builder_begin(void)
{
	struct forge_xbox_pack_builder *b;

	pack_ensure_dirs();
	b = (struct forge_xbox_pack_builder *)calloc(1, sizeof(*b));
	if (!b)
		return NULL;
	b->bin_fp = fopen(FORGE_XBOX_PACK_BIN_TMP, "wb");
	if (!b->bin_fp)
	{
		free(b);
		return NULL;
	}
	return b;
}

int forge_xbox_pack_builder_add_map(
	struct forge_xbox_pack_builder *b,
	char const *decompressed_map_path,
	uint8_t const *tag_buf,
	uint32_t tag_sz,
	forge_xbox_pack_progress_fn progress_cb,
	void *progress_user)
{
	struct builder_map_ctx mc;
	uint32_t inst_addr;
	int32_t tag_count, i;
	uint32_t total_new = 0u, done_new = 0u;

	if (!b || !b->bin_fp || !decompressed_map_path || !decompressed_map_path[0] || !tag_buf || tag_sz < 64u)
		return 0;

	inst_addr = *(uint32_t const *)(tag_buf + 0x00u);
	tag_count = *(int32_t const *)(tag_buf + 0x0Cu);
	if (inst_addr < 0x24u || tag_count <= 0 || tag_count > 32768 ||
		0x24u + (uint32_t)tag_count * 32u > tag_sz)
		return 0;

	memset(&mc, 0, sizeof(mc));
	mc.b = b;
	mc.map_fp = fopen(decompressed_map_path, "rb");
	if (!mc.map_fp)
		return 0;
	pack_fseek64(mc.map_fp, 0ULL, SEEK_END);
	mc.map_file_size = pack_ftell64(mc.map_fp);
	pack_fseek64(mc.map_fp, 0ULL, SEEK_SET);

	mc.tag_buf = tag_buf;
	mc.tag_sz = tag_sz;
	mc.tag_base = inst_addr - 0x24u;
	mc.inst_off = 0x24u;
	mc.tag_count = tag_count;
	mc.visited = (uint8_t *)calloc((size_t)tag_count, 1u);
	mc.order = (int32_t *)calloc((size_t)tag_count, sizeof(int32_t));
	mc.local_to_pack_id = (uint32_t *)calloc((size_t)tag_count, sizeof(uint32_t));
	mc.local_is_new = (uint8_t *)calloc((size_t)tag_count, 1u);
	if (!mc.visited || !mc.order || !mc.local_to_pack_id || !mc.local_is_new)
	{
		free(mc.visited);
		free(mc.order);
		free(mc.local_to_pack_id);
		free(mc.local_is_new);
		fclose(mc.map_fp);
		return 0;
	}

	/* Pass 1: traverse every Forge/Firefight/Armor root tag and reserve global IDs */
	for (i = 0; i < tag_count; i++)
	{
		uint32_t io = mc.inst_off + (uint32_t)i * 32u;
		uint32_t grp = *(uint32_t const *)(tag_buf + io + 0x00u);
		if (pack_is_forge_root_group(grp))
			builder_visit_map_tag(&mc, i);
	}
	total_new = (uint32_t)mc.order_count;

	/* Pass 2: serialize each newly discovered tag into self-contained mini-buffer */
	for (i = 0; i < mc.order_count; i++)
	{
		int32_t abs_idx = mc.order[i];
		uint32_t pack_id = mc.local_to_pack_id[abs_idx];
		uint32_t io = mc.inst_off + (uint32_t)abs_idx * 32u;
		uint32_t grp = *(uint32_t const *)(tag_buf + io + 0x00u);
		uint32_t data_addr = *(uint32_t const *)(tag_buf + io + 0x14u);
		struct tag_schema_group const *schema = forge_runtime_schema_group_get(grp);
		struct pack_mini_buf mini;
		struct pack_tag_dep_list deps;
		uint32_t root_off;
		uint8_t const *write_ptr;
		uint32_t write_sz;
		uint16_t tflags = 0u;
		uint8_t *comp_buf = NULL;
		struct forge_xbox_pack_tag_entry *te;

		if (progress_cb && ((done_new & 15u) == 0u || done_new + 1u == total_new) && total_new > 0u)
			progress_cb((float)done_new / (float)total_new, progress_user);
		done_new++;

		if (!mc.local_is_new[abs_idx] || pack_id == 0u || !schema || !schema->definition || schema->definition->size <= 0)
			continue;

		memset(&mini, 0, sizeof(mini));
		memset(&deps, 0, sizeof(deps));

		root_off = pack_mini_append_bytes(
			&mini,
			tag_buf + (data_addr - mc.tag_base),
			(uint32_t)schema->definition->size,
			4u);
		if (root_off != 0u)
		{
			free(mini.data);
			continue;
		}

		pack_copy_schema_elements(
			&mc,
			schema->definition,
			&mini,
			0u,
			data_addr - mc.tag_base,
			1,
			&deps,
			1);

		if (grp == 0x6D6F6465u /* 'mode' */)
			pack_append_mode_buffers(&mc, data_addr - mc.tag_base, &mini);
		else if (grp == 0x6269746Du /* 'bitm' */)
			pack_dedup_bitm_blobs(&mc, &mini);
		else if (grp == 0x736E6421u /* 'snd!' */)
			pack_dedup_snd_blobs(&mc, &mini);

		write_ptr = mini.data;
		write_sz = mini.size;
		{
			uint32_t ccap = pack_compress_bound(mini.size);
			comp_buf = (uint8_t *)malloc((size_t)ccap);
			if (comp_buf)
			{
				uint32_t clen = ccap;
				if (pack_zlib_compress_fast(comp_buf, &clen, mini.data, mini.size, 1) == Z_OK &&
					clen < mini.size)
				{
					write_ptr = comp_buf;
					write_sz = clen;
					tflags |= FORGE_XBOX_PACK_FLAG_ZLIB;
				}
			}
		}

		te = &b->tags[pack_id - 1u];
		te->data_offset = b->bin_written;
		te->stored_size = write_sz;
		te->raw_size = mini.size;
		te->flags = tflags;
		te->dep_start = b->dep_count;
		te->dep_count = deps.count;

		if (write_sz > 0u)
		{
			if (fwrite(write_ptr, 1, (size_t)write_sz, b->bin_fp) != (size_t)write_sz)
			{
				free(comp_buf);
				free(deps.ids);
				free(mini.data);
				free(mc.visited);
				free(mc.order);
				free(mc.local_to_pack_id);
				free(mc.local_is_new);
				fclose(mc.map_fp);
				return 0;
			}
			b->bin_written += (uint64_t)write_sz;
		}

		if (deps.count > 0u)
		{
			if (b->dep_count + (uint32_t)deps.count > b->dep_cap)
			{
				uint32_t ncap = (b->dep_cap > 0u) ? (b->dep_cap * 2u) : 4096u;
				uint32_t *nd;
				while (ncap < b->dep_count + (uint32_t)deps.count)
					ncap *= 2u;
				nd = (uint32_t *)realloc(b->deps, (size_t)ncap * sizeof(uint32_t));
				if (nd)
				{
					b->deps = nd;
					b->dep_cap = ncap;
				}
			}
			if (b->dep_count + (uint32_t)deps.count <= b->dep_cap)
			{
				memcpy(b->deps + b->dep_count, deps.ids, (size_t)deps.count * sizeof(uint32_t));
				b->dep_count += (uint32_t)deps.count;
			}
			else
			{
				te->dep_count = 0u;
			}
		}

		free(comp_buf);
		free(deps.ids);
		free(mini.data);
	}

	if (progress_cb)
		progress_cb(1.0f, progress_user);

	b->source_map_count++;
	free(mc.visited);
	free(mc.order);
	free(mc.local_to_pack_id);
	free(mc.local_is_new);
	fclose(mc.map_fp);
	return 1;
}

static void builder_free_mem(struct forge_xbox_pack_builder *b)
{
	if (!b)
		return;
	if (b->bin_fp)
	{
		fclose(b->bin_fp);
		b->bin_fp = NULL;
	}
	free(b->tags);
	free(b->blobs);
	free(b->blob_sha256);
	free(b->deps);
	free(b->strings);
	free(b->tag_hash_slots);
	free(b->blob_hash_slots);
	free(b);
}

void forge_xbox_pack_builder_abort(struct forge_xbox_pack_builder *b)
{
	if (!b)
		return;
	if (b->bin_fp)
	{
		fclose(b->bin_fp);
		b->bin_fp = NULL;
	}
	remove(FORGE_XBOX_PACK_BIN_TMP);
	remove(FORGE_XBOX_PACK_IDX_TMP);
	builder_free_mem(b);
}

int forge_xbox_pack_builder_finish_and_commit(struct forge_xbox_pack_builder *b)
{
	struct forge_xbox_pack_idx_header hdr;
	FILE *idx_fp;
	uint64_t final_bin_size;

	if (!b || !b->bin_fp || b->tag_count == 0u)
	{
		forge_xbox_pack_builder_abort(b);
		return 0;
	}

	fflush(b->bin_fp);
	final_bin_size = b->bin_written;
	fclose(b->bin_fp);
	b->bin_fp = NULL;

	memset(&hdr, 0, sizeof(hdr));
	hdr.magic = FORGE_XBOX_PACK_MAGIC;
	hdr.version = FORGE_XBOX_PACK_VERSION;
	hdr.tag_count = b->tag_count;
	hdr.blob_count = b->blob_count;
	hdr.dep_total_count = b->dep_count;
	hdr.string_table_bytes = b->str_size;
	hdr.source_map_count = b->source_map_count;
	hdr.flags = FORGE_XBOX_PACK_FLAG_ZLIB;
	hdr.bin_file_size = final_bin_size;

	idx_fp = fopen(FORGE_XBOX_PACK_IDX_TMP, "wb");
	if (!idx_fp)
	{
		forge_xbox_pack_builder_abort(b);
		return 0;
	}
	if (fwrite(&hdr, sizeof(hdr), 1u, idx_fp) != 1u ||
		(hdr.tag_count > 0u && fwrite(b->tags, sizeof(*b->tags), (size_t)hdr.tag_count, idx_fp) != (size_t)hdr.tag_count) ||
		(hdr.blob_count > 0u && fwrite(b->blobs, sizeof(*b->blobs), (size_t)hdr.blob_count, idx_fp) != (size_t)hdr.blob_count) ||
		(hdr.dep_total_count > 0u && fwrite(b->deps, sizeof(*b->deps), (size_t)hdr.dep_total_count, idx_fp) != (size_t)hdr.dep_total_count) ||
		(hdr.string_table_bytes > 0u && fwrite(b->strings, 1u, (size_t)hdr.string_table_bytes, idx_fp) != (size_t)hdr.string_table_bytes))
	{
		fclose(idx_fp);
		forge_xbox_pack_builder_abort(b);
		return 0;
	}
	fflush(idx_fp);
	fclose(idx_fp);

	forge_xbox_pack_close();
	remove(FORGE_XBOX_PACK_BIN_PATH);
	if (rename(FORGE_XBOX_PACK_BIN_TMP, FORGE_XBOX_PACK_BIN_PATH) != 0)
	{
		forge_xbox_pack_builder_abort(b);
		return 0;
	}
	remove(FORGE_XBOX_PACK_IDX_PATH);
	if (rename(FORGE_XBOX_PACK_IDX_TMP, FORGE_XBOX_PACK_IDX_PATH) != 0)
	{
		remove(FORGE_XBOX_PACK_BIN_PATH);
		forge_xbox_pack_builder_abort(b);
		return 0;
	}

	pack_log_msg(
		"forge_xbox_pack: built %u tags (%llu dedup skips), %u blobs (%llu dedup skips, %.1f MB dedup saved), xbox_pack.bin=%.1f MB from %u maps",
		(unsigned)hdr.tag_count,
		(unsigned long long)b->dedup_tag_hits,
		(unsigned)hdr.blob_count,
		(unsigned long long)b->dedup_blob_hits,
		(double)b->dedup_blob_bytes_saved / (1024.0 * 1024.0),
		(double)final_bin_size / (1024.0 * 1024.0),
		(unsigned)hdr.source_map_count);

	builder_free_mem(b);
	return 1;
}

/* =========================================================================
 * READER IMPLEMENTATION (RAM HASH INDEX + PERSISTENT BINARY STREAM)
 * ========================================================================= */

static struct
{
	int open;
	struct forge_xbox_pack_idx_header hdr;
	struct forge_xbox_pack_tag_entry *tags;
	struct forge_xbox_pack_blob_entry *blobs;
	uint32_t *deps;
	char *strings;
	uint32_t *tag_hash_slots;
	uint32_t tag_hash_cap;
	FILE *bin_fp;
} s_pack;

static int reader_build_hash(void)
{
	uint32_t cap = 4096u;
	uint32_t i;
	while (cap < s_pack.hdr.tag_count * 2u)
		cap *= 2u;
	s_pack.tag_hash_slots = (uint32_t *)calloc((size_t)cap, sizeof(uint32_t));
	if (!s_pack.tag_hash_slots)
		return 0;
	s_pack.tag_hash_cap = cap;
	for (i = 0; i < s_pack.hdr.tag_count; i++)
	{
		struct forge_xbox_pack_tag_entry const *te = &s_pack.tags[i];
		char const *p = s_pack.strings + te->path_offset;
		uint64_t h = pack_fnv1a_64_tag(te->group_tag, p);
		uint32_t mask = cap - 1u;
		uint32_t s = (uint32_t)(h & (uint64_t)mask);
		while (s_pack.tag_hash_slots[s] != 0u)
			s = (s + 1u) & mask;
		s_pack.tag_hash_slots[s] = i + 1u;
	}
	return 1;
}

static int pack_expected_idx_size(struct forge_xbox_pack_idx_header const *hdr, uint64_t *out_sz)
{
	uint64_t sz = (uint64_t)sizeof(*hdr);
	sz += (uint64_t)hdr->tag_count * (uint64_t)sizeof(struct forge_xbox_pack_tag_entry);
	sz += (uint64_t)hdr->blob_count * (uint64_t)sizeof(struct forge_xbox_pack_blob_entry);
	sz += (uint64_t)hdr->dep_total_count * (uint64_t)sizeof(uint32_t);
	sz += (uint64_t)hdr->string_table_bytes;
	if (hdr->tag_count == 0u || hdr->tag_count > 262144u || hdr->blob_count > 524288u ||
		hdr->dep_total_count > 2097152u || hdr->string_table_bytes > 64u * 1024u * 1024u)
		return 0;
	*out_sz = sz;
	return 1;
}

int forge_xbox_pack_is_valid(void)
{
	FILE *idx_fp, *bin_fp;
	struct forge_xbox_pack_idx_header hdr;
	uint64_t expected_idx_sz = 0ULL, actual_idx_sz = 0ULL, actual_bin_sz = 0ULL;

	if (s_pack.open && s_pack.bin_fp && s_pack.hdr.tag_count > 0u)
		return 1;

	idx_fp = fopen(FORGE_XBOX_PACK_IDX_PATH, "rb");
	bin_fp = fopen(FORGE_XBOX_PACK_BIN_PATH, "rb");
	if (!idx_fp || !bin_fp)
	{
		if (idx_fp) fclose(idx_fp);
		if (bin_fp) fclose(bin_fp);
		return 0;
	}

	if (fread(&hdr, sizeof(hdr), 1u, idx_fp) != 1u ||
		hdr.magic != FORGE_XBOX_PACK_MAGIC ||
		hdr.version != FORGE_XBOX_PACK_VERSION ||
		(hdr.flags & FORGE_XBOX_PACK_FLAG_ZLIB) == 0u ||
		!pack_expected_idx_size(&hdr, &expected_idx_sz))
	{
		fclose(idx_fp);
		fclose(bin_fp);
		return 0;
	}

	pack_fseek64(idx_fp, 0ULL, SEEK_END);
	actual_idx_sz = pack_ftell64(idx_fp);
	pack_fseek64(bin_fp, 0ULL, SEEK_END);
	actual_bin_sz = pack_ftell64(bin_fp);
	fclose(idx_fp);
	fclose(bin_fp);

	if (actual_idx_sz != expected_idx_sz || actual_bin_sz != hdr.bin_file_size || hdr.bin_file_size == 0ULL)
		return 0;
	return 1;
}

void forge_xbox_pack_close(void)
{
	if (s_pack.bin_fp)
	{
		fclose(s_pack.bin_fp);
		s_pack.bin_fp = NULL;
	}
	free(s_pack.tags);
	free(s_pack.blobs);
	free(s_pack.deps);
	free(s_pack.strings);
	free(s_pack.tag_hash_slots);
	memset(&s_pack, 0, sizeof(s_pack));
}

int forge_xbox_pack_ensure_open(void)
{
	FILE *idx_fp;
	uint64_t expected_idx_sz = 0ULL, actual_idx_sz = 0ULL, actual_bin_sz = 0ULL;
	uint32_t i;

	if (s_pack.open && s_pack.bin_fp)
		return 1;

	forge_xbox_pack_close();

	idx_fp = fopen(FORGE_XBOX_PACK_IDX_PATH, "rb");
	s_pack.bin_fp = fopen(FORGE_XBOX_PACK_BIN_PATH, "rb");
	if (!idx_fp || !s_pack.bin_fp)
	{
		if (idx_fp) fclose(idx_fp);
		forge_xbox_pack_close();
		return 0;
	}

	if (fread(&s_pack.hdr, sizeof(s_pack.hdr), 1u, idx_fp) != 1u ||
		s_pack.hdr.magic != FORGE_XBOX_PACK_MAGIC ||
		s_pack.hdr.version != FORGE_XBOX_PACK_VERSION ||
		!pack_expected_idx_size(&s_pack.hdr, &expected_idx_sz))
	{
		fclose(idx_fp);
		forge_xbox_pack_close();
		return 0;
	}

	pack_fseek64(idx_fp, 0ULL, SEEK_END);
	actual_idx_sz = pack_ftell64(idx_fp);
	pack_fseek64(s_pack.bin_fp, 0ULL, SEEK_END);
	actual_bin_sz = pack_ftell64(s_pack.bin_fp);
	if (actual_idx_sz != expected_idx_sz || actual_bin_sz != s_pack.hdr.bin_file_size)
	{
		fclose(idx_fp);
		forge_xbox_pack_close();
		return 0;
	}
	pack_fseek64(idx_fp, (uint64_t)sizeof(s_pack.hdr), SEEK_SET);

	s_pack.tags = (struct forge_xbox_pack_tag_entry *)malloc(
		(size_t)s_pack.hdr.tag_count * sizeof(*s_pack.tags));
	if (s_pack.hdr.blob_count > 0u)
		s_pack.blobs = (struct forge_xbox_pack_blob_entry *)malloc(
			(size_t)s_pack.hdr.blob_count * sizeof(*s_pack.blobs));
	if (s_pack.hdr.dep_total_count > 0u)
		s_pack.deps = (uint32_t *)malloc(
			(size_t)s_pack.hdr.dep_total_count * sizeof(uint32_t));
	s_pack.strings = (char *)malloc((size_t)s_pack.hdr.string_table_bytes + 1u);

	if (!s_pack.tags || !s_pack.strings ||
		(s_pack.hdr.blob_count > 0u && !s_pack.blobs) ||
		(s_pack.hdr.dep_total_count > 0u && !s_pack.deps))
	{
		fclose(idx_fp);
		forge_xbox_pack_close();
		return 0;
	}

	if (fread(s_pack.tags, sizeof(*s_pack.tags), (size_t)s_pack.hdr.tag_count, idx_fp) != (size_t)s_pack.hdr.tag_count ||
		(s_pack.hdr.blob_count > 0u && fread(s_pack.blobs, sizeof(*s_pack.blobs), (size_t)s_pack.hdr.blob_count, idx_fp) != (size_t)s_pack.hdr.blob_count) ||
		(s_pack.hdr.dep_total_count > 0u && fread(s_pack.deps, sizeof(uint32_t), (size_t)s_pack.hdr.dep_total_count, idx_fp) != (size_t)s_pack.hdr.dep_total_count) ||
		fread(s_pack.strings, 1u, (size_t)s_pack.hdr.string_table_bytes, idx_fp) != (size_t)s_pack.hdr.string_table_bytes)
	{
		fclose(idx_fp);
		forge_xbox_pack_close();
		return 0;
	}
	s_pack.strings[s_pack.hdr.string_table_bytes] = '\0';
	fclose(idx_fp);

	/* Sanity check tag string & dep slices */
	for (i = 0; i < s_pack.hdr.tag_count; i++)
	{
		struct forge_xbox_pack_tag_entry const *te = &s_pack.tags[i];
		if ((uint64_t)te->path_offset + (uint64_t)te->path_len >= (uint64_t)s_pack.hdr.string_table_bytes ||
			(uint64_t)te->dep_start + (uint64_t)te->dep_count > (uint64_t)s_pack.hdr.dep_total_count ||
			te->data_offset + (uint64_t)te->stored_size > s_pack.hdr.bin_file_size)
		{
			forge_xbox_pack_close();
			return 0;
		}
	}

	if (!reader_build_hash())
	{
		forge_xbox_pack_close();
		return 0;
	}

	s_pack.open = 1;
	return 1;
}

uint32_t forge_xbox_pack_tag_count(void)
{
	if (!forge_xbox_pack_ensure_open())
		return 0u;
	return s_pack.hdr.tag_count;
}

static uint32_t reader_find_exact(uint32_t group_tag, char const *tag_path)
{
	uint64_t h = pack_fnv1a_64_tag(group_tag, tag_path);
	uint32_t mask = s_pack.tag_hash_cap - 1u;
	uint32_t s = (uint32_t)(h & (uint64_t)mask);

	while (s_pack.tag_hash_slots[s] != 0u)
	{
		uint32_t id = s_pack.tag_hash_slots[s];
		struct forge_xbox_pack_tag_entry const *te = &s_pack.tags[id - 1u];
		if (te->group_tag == group_tag &&
			pack_path_eq_ci(s_pack.strings + te->path_offset, tag_path))
		{
			return id;
		}
		s = (s + 1u) & mask;
	}
	return 0u;
}

uint32_t forge_xbox_pack_find_tag(uint32_t group_tag, char const *tag_path)
{
	uint32_t id;
	if (!tag_path || !tag_path[0] || !forge_xbox_pack_ensure_open())
		return 0u;
	id = reader_find_exact(group_tag, tag_path);
	if (id == 0u && group_tag == 0x6D6F6432u /* 'mod2' */)
		id = reader_find_exact(0x6D6F6465u /* 'mode' */, tag_path);
	return id;
}

int forge_xbox_pack_get_tag_info(
	uint32_t pack_tag_id,
	struct forge_xbox_pack_tag_entry *out_entry,
	char const **out_path)
{
	if (!forge_xbox_pack_ensure_open() || pack_tag_id == 0u || pack_tag_id > s_pack.hdr.tag_count)
		return 0;
	if (out_entry)
		*out_entry = s_pack.tags[pack_tag_id - 1u];
	if (out_path)
		*out_path = s_pack.strings + s_pack.tags[pack_tag_id - 1u].path_offset;
	return 1;
}

uint32_t const *forge_xbox_pack_get_tag_deps(uint32_t pack_tag_id, uint32_t *out_count)
{
	struct forge_xbox_pack_tag_entry const *te;
	if (out_count)
		*out_count = 0u;
	if (!forge_xbox_pack_ensure_open() || pack_tag_id == 0u || pack_tag_id > s_pack.hdr.tag_count)
		return NULL;
	te = &s_pack.tags[pack_tag_id - 1u];
	if (out_count)
		*out_count = (uint32_t)te->dep_count;
	return (te->dep_count > 0u) ? (s_pack.deps + te->dep_start) : NULL;
}

int forge_xbox_pack_read_tag_buf(uint32_t pack_tag_id, uint8_t **out_buf, uint32_t *out_raw_size)
{
	struct forge_xbox_pack_tag_entry const *te;
	uint8_t *out;

	if (out_buf) *out_buf = NULL;
	if (out_raw_size) *out_raw_size = 0u;
	if (!out_buf || !forge_xbox_pack_ensure_open() || pack_tag_id == 0u || pack_tag_id > s_pack.hdr.tag_count)
		return 0;

	te = &s_pack.tags[pack_tag_id - 1u];
	if (te->raw_size == 0u || te->stored_size == 0u ||
		te->data_offset + (uint64_t)te->stored_size > s_pack.hdr.bin_file_size)
		return 0;

	out = (uint8_t *)malloc((size_t)te->raw_size);
	if (!out)
		return 0;

	if (te->flags & FORGE_XBOX_PACK_FLAG_ZLIB)
	{
		uint8_t *cbuf = (uint8_t *)malloc((size_t)te->stored_size);
		uLongf dst_len = (uLongf)te->raw_size;
		int zret;
		if (!cbuf)
		{
			free(out);
			return 0;
		}
		if (pack_fseek64(s_pack.bin_fp, te->data_offset, SEEK_SET) != 0 ||
			fread(cbuf, 1u, (size_t)te->stored_size, s_pack.bin_fp) != (size_t)te->stored_size)
		{
			free(cbuf);
			free(out);
			return 0;
		}
		zret = uncompress(out, &dst_len, cbuf, (uLong)te->stored_size);
		free(cbuf);
		if (zret != Z_OK || (uint32_t)dst_len != te->raw_size)
		{
			free(out);
			return 0;
		}
	}
	else
	{
		if (te->stored_size != te->raw_size ||
			pack_fseek64(s_pack.bin_fp, te->data_offset, SEEK_SET) != 0 ||
			fread(out, 1u, (size_t)te->raw_size, s_pack.bin_fp) != (size_t)te->raw_size)
		{
			free(out);
			return 0;
		}
	}

	*out_buf = out;
	if (out_raw_size)
		*out_raw_size = te->raw_size;
	return 1;
}

int forge_xbox_pack_read_blob_into(uint32_t blob_id, uint8_t *dst, uint32_t dst_cap, uint32_t *out_raw_size)
{
	struct forge_xbox_pack_blob_entry const *be;

	if (out_raw_size) *out_raw_size = 0u;
	if (!dst || !forge_xbox_pack_ensure_open() || blob_id == 0u || blob_id > s_pack.hdr.blob_count)
		return 0;

	be = &s_pack.blobs[blob_id - 1u];
	if (be->raw_size == 0u || be->stored_size == 0u || dst_cap < be->raw_size ||
		be->data_offset + (uint64_t)be->stored_size > s_pack.hdr.bin_file_size)
		return 0;

	if (be->kind_flags & FORGE_XBOX_PACK_BLOB_ZLIB)
	{
		uint8_t *cbuf = (uint8_t *)malloc((size_t)be->stored_size);
		uLongf dst_len = (uLongf)dst_cap;
		int zret;
		if (!cbuf)
			return 0;
		if (pack_fseek64(s_pack.bin_fp, be->data_offset, SEEK_SET) != 0 ||
			fread(cbuf, 1u, (size_t)be->stored_size, s_pack.bin_fp) != (size_t)be->stored_size)
		{
			free(cbuf);
			return 0;
		}
		zret = uncompress(dst, &dst_len, cbuf, (uLong)be->stored_size);
		free(cbuf);
		if (zret != Z_OK || (uint32_t)dst_len != be->raw_size)
			return 0;
	}
	else
	{
		if (be->stored_size != be->raw_size ||
			pack_fseek64(s_pack.bin_fp, be->data_offset, SEEK_SET) != 0 ||
			fread(dst, 1u, (size_t)be->raw_size, s_pack.bin_fp) != (size_t)be->raw_size)
		{
			return 0;
		}
	}

	if (out_raw_size)
		*out_raw_size = be->raw_size;
	return 1;
}

int forge_xbox_pack_read_blob(uint32_t blob_id, uint8_t **out_buf, uint32_t *out_raw_size)
{
	struct forge_xbox_pack_blob_entry const *be;
	uint8_t *buf;

	if (out_buf) *out_buf = NULL;
	if (out_raw_size) *out_raw_size = 0u;
	if (!out_buf || !forge_xbox_pack_ensure_open() || blob_id == 0u || blob_id > s_pack.hdr.blob_count)
		return 0;

	be = &s_pack.blobs[blob_id - 1u];
	if (be->raw_size == 0u)
		return 0;
	buf = (uint8_t *)malloc((size_t)be->raw_size);
	if (!buf)
		return 0;
	if (!forge_xbox_pack_read_blob_into(blob_id, buf, be->raw_size, out_raw_size))
	{
		free(buf);
		return 0;
	}
	*out_buf = buf;
	return 1;
}

/* =========================================================================
 * MAINTENANCE & LEGACY XBOX_CACHE CLEANUP
 * ========================================================================= */

void forge_xbox_pack_delete_files(void)
{
	forge_xbox_pack_close();
	remove(FORGE_XBOX_PACK_IDX_PATH);
	remove(FORGE_XBOX_PACK_BIN_PATH);
	remove(FORGE_XBOX_PACK_IDX_TMP);
	remove(FORGE_XBOX_PACK_BIN_TMP);
}

int forge_xbox_pack_cleanup_legacy_xbox_cache(void)
{
	int deleted = 0;
#ifdef _WIN32
	WIN32_FIND_DATAA fd;
	HANDLE h = FindFirstFileA("Faber_data\\cached_tags\\xbox_cache\\*.map", &fd);
	if (h != INVALID_HANDLE_VALUE)
	{
		do
		{
			if (!(fd.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY))
			{
				char full[512];
				snprintf(full, sizeof(full), "Faber_data/cached_tags/xbox_cache/%s", fd.cFileName);
				if (remove(full) == 0)
					deleted++;
			}
		} while (FindNextFileA(h, &fd));
		forge_pack_find_close(h);
	}
	RemoveDirectoryA("Faber_data/cached_tags/xbox_cache");
#endif
	return deleted;
}
