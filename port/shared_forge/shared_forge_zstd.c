/*
 * SHARED_FORGE_ZSTD.C
 * Isolated Zstandard decompressor wrapper over vendored port/third_party/zstd
 * shared cleanly by FaberCE MP Forge and OpenForge Studio.
 */

#include <stddef.h>
#include <stdint.h>
#include <stdlib.h>
#include <string.h>

#ifndef SHARED_FORGE_EXTERNAL_ZSTD

#define DEBUGLEVEL 0
#define MEM_MODULE
#undef XXH_NAMESPACE
#define XXH_NAMESPACE SF_ZSTD_
#undef XXH_PRIVATE_API
#define XXH_PRIVATE_API
#undef XXH_INLINE_ALL
#define XXH_INLINE_ALL
#define ZSTD_LEGACY_SUPPORT 0
#define ZSTD_STRIP_ERROR_STRINGS
#define ZSTD_TRACE 0
#define ZSTD_DISABLE_ASM 1
#define ZSTD_DEPS_NEED_MALLOC
#define ZSTD_NO_INTRINSICS

#include "../third_party/zstd/lib/common/zstd_deps.h"
#include "../third_party/zstd/lib/common/debug.c"
#include "../third_party/zstd/lib/common/entropy_common.c"
#include "../third_party/zstd/lib/common/error_private.c"
#include "../third_party/zstd/lib/common/fse_decompress.c"
#include "../third_party/zstd/lib/common/zstd_common.c"
#include "../third_party/zstd/lib/decompress/huf_decompress.c"
#include "../third_party/zstd/lib/decompress/zstd_ddict.c"
#include "../third_party/zstd/lib/decompress/zstd_decompress.c"
#include "../third_party/zstd/lib/decompress/zstd_decompress_block.c"

#else

extern unsigned long long ocem_zstd_content_size(const unsigned char *src, unsigned long src_size);
extern unsigned long ocem_zstd_decompress_buffer(void *dst, unsigned long dst_cap, const void *src, unsigned long src_size);

#endif

uint64_t shared_forge_zstd_content_size(void const *src, size_t src_size)
{
#ifdef SHARED_FORGE_EXTERNAL_ZSTD
	unsigned long long sz;
	if (!src || src_size < 4 || src_size > 0xFFFFFFFFUL)
		return 0;
	sz = ocem_zstd_content_size((const unsigned char *)src, (unsigned long)src_size);
	if (sz == 0xFFFFFFFFFFFFFFFFULL)
		return 0;
	return (uint64_t)sz;
#else
	unsigned long long sz;
	if (!src || src_size < 4)
		return 0;
	sz = ZSTD_getFrameContentSize(src, src_size);
	if (sz == ZSTD_CONTENTSIZE_UNKNOWN || sz == ZSTD_CONTENTSIZE_ERROR)
		return 0;
	return (uint64_t)sz;
#endif
}

int shared_forge_zstd_decompress(
	void const *src,
	size_t src_size,
	void *dst,
	size_t dst_cap,
	size_t *out_size)
{
#ifdef SHARED_FORGE_EXTERNAL_ZSTD
	unsigned long res;
	if (out_size)
		*out_size = 0;
	if (!src || src_size == 0 || !dst || dst_cap == 0 ||
		src_size > 0xFFFFFFFFUL || dst_cap > 0xFFFFFFFFUL)
		return 0;
	res = ocem_zstd_decompress_buffer(dst, (unsigned long)dst_cap, src, (unsigned long)src_size);
	if (res == 0xFFFFFFFFUL)
		return 0;
	if (out_size)
		*out_size = (size_t)res;
	return 1;
#else
	size_t res;
	if (out_size)
		*out_size = 0;
	if (!src || src_size == 0 || !dst || dst_cap == 0)
		return 0;
	res = ZSTD_decompress(dst, dst_cap, src, src_size);
	if (ZSTD_isError(res))
		return 0;
	if (out_size)
		*out_size = res;
	return 1;
#endif
}
