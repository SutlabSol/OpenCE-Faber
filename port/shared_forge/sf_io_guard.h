/*
 * SF_IO_GUARD.H
 * Shared path-traversal, reparse-point, and decompression-bomb guards for
 * FaberCE (port/shared_forge) and mirrored in OpenForge (of_io_guard).
 * Strict C89 (gnu89), -Wall -Wextra clean.
 */

#ifndef SF_IO_GUARD_H
#define SF_IO_GUARD_H

#include <stddef.h>

#ifdef __cplusplus
extern "C" {
#endif

#define SF_IO_MAX_ENTRY_BYTES   (64u * 1024u * 1024u)
#define SF_IO_MAX_PACK_BYTES    (256u * 1024u * 1024u)
#define SF_IO_MAX_RATIO_DEFAULT 64u
#define SF_IO_MIN_RATIO_FLOOR   (128u * 1024u)

/* Returns 1 if rel is a safe relative path (no leading slash, drive letter,
 * colon, control chars, '.' or '..' segment, or trailing dot/space). */
int sf_path_is_safe_rel(const char *rel);

/* Returns 1 if candidate resolves strictly within root (or equals root) and
 * does not traverse a symlink / Windows reparse point. */
int sf_path_within_root(const char *root, const char *candidate);

/* Overflow-safe check that raw_size <= max_bytes and (when raw_size exceeds
 * SF_IO_MIN_RATIO_FLOOR) raw_size / max_ratio <= comp_size. */
int sf_check_decompress_ratio(
	size_t comp_size,
	size_t raw_size,
	size_t max_bytes,
	unsigned max_ratio);

/* Streaming zlib inflate capped at min(dst_cap, max_bytes) and max_ratio.
 * Returns 1 on complete Z_STREAM_END within bounds, 0 on error/bomb. */
int sf_zlib_decompress_bounded(
	const void *src,
	size_t src_size,
	void *dst,
	size_t dst_cap,
	size_t *out_size,
	size_t max_bytes,
	unsigned max_ratio);

/* Bounded zstd decompress validating frame content size (when known) and
 * enforcing max_bytes and max_ratio even when content size is unknown.
 * Returns 1 on success, 0 on error/bomb. */
int sf_zstd_decompress_bounded(
	const void *src,
	size_t src_size,
	void *dst,
	size_t dst_cap,
	size_t *out_size,
	size_t max_bytes,
	unsigned max_ratio);

#ifdef __cplusplus
}
#endif

#endif /* SF_IO_GUARD_H */
