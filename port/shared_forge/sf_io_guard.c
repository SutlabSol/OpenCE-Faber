/*
 * SF_IO_GUARD.C
 * Shared path-traversal, reparse-point, and decompression-bomb guards.
 * Strict C89 (gnu89), -Wall -Wextra clean.
 */

#include "sf_io_guard.h"

#include <stdint.h>
#include <stdlib.h>
#include <string.h>

#ifndef SF_IO_GUARD_NO_ZLIB
#ifdef SF_IO_GUARD_USE_PLAIN_ZLIB
#include <zlib.h>
#else
#include "zlib_prefixed.h"
#endif
#endif

#ifdef _WIN32
#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#include <windows.h>
#else
#include <limits.h>
#include <sys/stat.h>
#include <unistd.h>
#endif

#ifndef SF_IO_GUARD_NO_ZSTD
extern uint64_t shared_forge_zstd_content_size(void const *src, size_t src_size);
extern int shared_forge_zstd_decompress(
	void const *src,
	size_t src_size,
	void *dst,
	size_t dst_cap,
	size_t *out_size);
#ifdef SHARED_FORGE_EXTERNAL_ZSTD
extern int ocem_zstd_decompress_stream_cb(
	int (*read_cb)(void *ctx, void *buf, unsigned long cap, unsigned long *out_read),
	int (*write_cb)(void *ctx, const void *buf, unsigned long len),
	void *ctx);
#endif
#endif

static int sf_is_sep(char c)
{
	return c == '/' || c == '\\';
}

static int sf_char_eq_ci(char a, char b)
{
	if (a == '\\') a = '/';
	if (b == '\\') b = '/';
#ifdef _WIN32
	if (a >= 'A' && a <= 'Z') a = (char)(a - 'A' + 'a');
	if (b >= 'A' && b <= 'Z') b = (char)(b - 'A' + 'a');
#endif
	return a == b;
}

static int sf_is_dos_device(const char *seg, size_t seg_len)
{
	size_t base_len = 0;
	char upper[8];
	size_t i;

	while (base_len < seg_len && seg[base_len] != '.')
		base_len++;
	if (base_len < 3u || base_len > 4u)
		return 0;
	for (i = 0; i < base_len; i++)
	{
		unsigned char c = (unsigned char)seg[i];
		if (c >= 'a' && c <= 'z') c = (unsigned char)(c - 'a' + 'A');
		upper[i] = (char)c;
	}
	upper[base_len] = 0;
	if (base_len == 3u)
	{
		return strcmp(upper, "CON") == 0 || strcmp(upper, "PRN") == 0 ||
			strcmp(upper, "AUX") == 0 || strcmp(upper, "NUL") == 0;
	}
	if ((strncmp(upper, "COM", 3u) == 0 || strncmp(upper, "LPT", 3u) == 0) &&
		upper[3] >= '1' && upper[3] <= '9')
		return 1;
	return 0;
}

int sf_path_is_safe_rel(const char *rel)
{
	size_t len;
	size_t i;
	size_t seg_start;

	if (!rel || !rel[0])
		return 0;
	len = strlen(rel);
	if (len >= 512u)
		return 0;
	if (sf_is_sep(rel[0]))
		return 0;
	if (len >= 2u && ((rel[0] >= 'A' && rel[0] <= 'Z') || (rel[0] >= 'a' && rel[0] <= 'z')) && rel[1] == ':')
		return 0;

	seg_start = 0;
	for (i = 0; i <= len; i++)
	{
		unsigned char ch = (unsigned char)rel[i];
		if (ch != 0 && (ch < 0x20u || ch == 0x7Fu || ch == ':' || ch == '*' || ch == '?' || ch == '"' || ch == '<' || ch == '>' || ch == '|'))
			return 0;
		if (ch == 0 || sf_is_sep((char)ch))
		{
			size_t seg_len = i - seg_start;
			if (seg_len == 0)
				return 0;
			if (seg_len == 1u && rel[seg_start] == '.')
				return 0;
			if (seg_len == 2u && rel[seg_start] == '.' && rel[seg_start + 1u] == '.')
				return 0;
			if (sf_is_dos_device(rel + seg_start, seg_len))
				return 0;
#ifdef _WIN32
			if (rel[i - 1u] == '.' || rel[i - 1u] == ' ')
				return 0;
#endif
			seg_start = i + 1u;
		}
	}
	return 1;
}

static int sf_prefix_matches(const char *root, const char *cand)
{
	size_t rlen = strlen(root);
	size_t clen = strlen(cand);
	size_t i;

	while (rlen > 0 && sf_is_sep(root[rlen - 1u]))
		rlen--;
	if (rlen == 0 || clen < rlen)
		return 0;
	for (i = 0; i < rlen; i++)
	{
		if (!sf_char_eq_ci(root[i], cand[i]))
			return 0;
	}
	if (clen == rlen)
		return 1;
	return sf_is_sep(cand[rlen]);
}

int sf_path_within_root(const char *root, const char *candidate)
{
#ifdef _WIN32
	char full_root[MAX_PATH * 2];
	char full_cand[MAX_PATH * 2];
	DWORD attrs;
	DWORD rlen;
	DWORD clen;
	size_t i;
	size_t root_len;

	if (!root || !root[0] || !candidate || !candidate[0])
		return 0;
	rlen = GetFullPathNameA(root, (DWORD)sizeof(full_root), full_root, NULL);
	clen = GetFullPathNameA(candidate, (DWORD)sizeof(full_cand), full_cand, NULL);
	if (rlen == 0 || rlen >= sizeof(full_root) || clen == 0 || clen >= sizeof(full_cand))
		return 0;
	if (!sf_prefix_matches(full_root, full_cand))
		return 0;

	/* Reject reparse points (symlinks / junctions) along candidate relative to root */
	root_len = strlen(full_root);
	while (root_len > 0 && sf_is_sep(full_root[root_len - 1u]))
		root_len--;
	{
		size_t cand_len = strlen(full_cand);
		for (i = root_len; i <= cand_len; i++)
		{
			if (full_cand[i] == 0 || sf_is_sep(full_cand[i]))
			{
				char saved = full_cand[i];
				if (i == root_len && saved != 0)
					continue;
				full_cand[i] = 0;
				attrs = GetFileAttributesA(full_cand);
				full_cand[i] = saved;
				if (attrs != INVALID_FILE_ATTRIBUTES && (attrs & FILE_ATTRIBUTE_REPARSE_POINT))
					return 0;
			}
		}
	}
	return 1;
#else
	char real_root[PATH_MAX];
	char real_cand[PATH_MAX];
	struct stat st;

	if (!root || !root[0] || !candidate || !candidate[0])
		return 0;
	if (!realpath(root, real_root))
		return 0;
	if (lstat(candidate, &st) == 0 && S_ISLNK(st.st_mode))
		return 0;
	if (!realpath(candidate, real_cand))
		return 0;
	return sf_prefix_matches(real_root, real_cand);
#endif
}

int sf_check_decompress_ratio(
	size_t comp_size,
	size_t raw_size,
	size_t max_bytes,
	unsigned max_ratio)
{
	if (max_bytes > 0 && raw_size > max_bytes)
		return 0;
	if (max_ratio > 0 && raw_size > SF_IO_MIN_RATIO_FLOOR)
	{
		if (comp_size == 0)
			return 0;
		if ((raw_size / (size_t)max_ratio) > comp_size)
			return 0;
	}
	return 1;
}

int sf_zlib_decompress_bounded(
	const void *src,
	size_t src_size,
	void *dst,
	size_t dst_cap,
	size_t *out_size,
	size_t max_bytes,
	unsigned max_ratio)
{
#ifdef SF_IO_GUARD_NO_ZLIB
	(void)src;
	(void)src_size;
	(void)dst;
	(void)dst_cap;
	(void)max_bytes;
	(void)max_ratio;
	if (out_size) *out_size = 0;
	return 0;
#else
	z_stream z;
	size_t limit;
	size_t total = 0;
	int zrc;
	unsigned char chunk[16384];

	if (out_size) *out_size = 0;
	if (!src || src_size == 0 || !dst || dst_cap == 0)
		return 0;
	limit = (max_bytes > 0 && max_bytes < dst_cap) ? max_bytes : dst_cap;
	if (src_size > (size_t)0xFFFFFFFFUL)
		return 0;

	memset(&z, 0, sizeof(z));
	z.next_in = (Bytef *)src;
	z.avail_in = (uInt)src_size;
	if (inflateInit(&z) != Z_OK)
		return 0;

	for (;;)
	{
		size_t got;
		z.next_out = chunk;
		z.avail_out = (uInt)sizeof(chunk);
		zrc = inflate(&z, Z_NO_FLUSH);
		got = sizeof(chunk) - (size_t)z.avail_out;
		if (got > 0)
		{
			if (got > limit - total || !sf_check_decompress_ratio(src_size, total + got, limit, max_ratio))
			{
				inflateEnd(&z);
				return 0;
			}
			memcpy((unsigned char *)dst + total, chunk, got);
			total += got;
		}
		if (zrc == Z_STREAM_END)
			break;
		if (zrc != Z_OK)
		{
			inflateEnd(&z);
			return 0;
		}
		if (z.avail_in == 0 && got == 0)
		{
			inflateEnd(&z);
			return 0;
		}
	}

	inflateEnd(&z);
	if (out_size) *out_size = total;
	return 1;
#endif
}

#if !defined(SF_IO_GUARD_NO_ZSTD) && defined(SHARED_FORGE_EXTERNAL_ZSTD)
struct sf_zstd_stream_ctx
{
	const unsigned char *src;
	size_t src_size;
	size_t src_pos;
	unsigned char *dst;
	size_t dst_limit;
	size_t dst_used;
	unsigned max_ratio;
};

static int sf_zstd_read_cb(void *vctx, void *buf, unsigned long cap, unsigned long *out_read)
{
	struct sf_zstd_stream_ctx *ctx = (struct sf_zstd_stream_ctx *)vctx;
	size_t rem;
	size_t take;

	if (!ctx || !out_read)
		return 0;
	rem = ctx->src_size - ctx->src_pos;
	take = (rem < (size_t)cap) ? rem : (size_t)cap;
	if (take > 0)
	{
		memcpy(buf, ctx->src + ctx->src_pos, take);
		ctx->src_pos += take;
	}
	*out_read = (unsigned long)take;
	return 1;
}

static int sf_zstd_write_cb(void *vctx, const void *buf, unsigned long len)
{
	struct sf_zstd_stream_ctx *ctx = (struct sf_zstd_stream_ctx *)vctx;

	if (!ctx)
		return 0;
	if ((size_t)len > ctx->dst_limit - ctx->dst_used)
		return 0;
	if (!sf_check_decompress_ratio(ctx->src_size, ctx->dst_used + (size_t)len, ctx->dst_limit, ctx->max_ratio))
		return 0;
	if (len > 0)
	{
		memcpy(ctx->dst + ctx->dst_used, buf, (size_t)len);
		ctx->dst_used += (size_t)len;
	}
	return 1;
}
#endif

int sf_zstd_decompress_bounded(
	const void *src,
	size_t src_size,
	void *dst,
	size_t dst_cap,
	size_t *out_size,
	size_t max_bytes,
	unsigned max_ratio)
{
#ifdef SF_IO_GUARD_NO_ZSTD
	(void)src;
	(void)src_size;
	(void)dst;
	(void)dst_cap;
	(void)max_bytes;
	(void)max_ratio;
	if (out_size) *out_size = 0;
	return 0;
#else
	size_t limit;
	uint64_t fcs;
	size_t got = 0;

	if (out_size) *out_size = 0;
	if (!src || src_size < 4u || !dst || dst_cap == 0)
		return 0;
	limit = (max_bytes > 0 && max_bytes < dst_cap) ? max_bytes : dst_cap;
	fcs = shared_forge_zstd_content_size(src, src_size);
	if (fcs > 0)
	{
		if (fcs > (uint64_t)limit)
			return 0;
		if (!sf_check_decompress_ratio(src_size, (size_t)fcs, limit, max_ratio))
			return 0;
		if (!shared_forge_zstd_decompress(src, src_size, dst, limit, &got))
			return 0;
		if (got != (size_t)fcs || !sf_check_decompress_ratio(src_size, got, limit, max_ratio))
			return 0;
		if (out_size) *out_size = got;
		return 1;
	}

#ifdef SHARED_FORGE_EXTERNAL_ZSTD
	{
		struct sf_zstd_stream_ctx sctx;
		sctx.src = (const unsigned char *)src;
		sctx.src_size = src_size;
		sctx.src_pos = 0;
		sctx.dst = (unsigned char *)dst;
		sctx.dst_limit = limit;
		sctx.dst_used = 0;
		sctx.max_ratio = max_ratio;
		if (!ocem_zstd_decompress_stream_cb(sf_zstd_read_cb, sf_zstd_write_cb, &sctx))
			return 0;
		if (out_size) *out_size = sctx.dst_used;
		return 1;
	}
#else
	if (!shared_forge_zstd_decompress(src, src_size, dst, limit, &got))
		return 0;
	if (!sf_check_decompress_ratio(src_size, got, limit, max_ratio))
		return 0;
	if (out_size) *out_size = got;
	return 1;
#endif
#endif
}
