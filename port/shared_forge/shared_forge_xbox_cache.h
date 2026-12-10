#ifndef SHARED_FORGE_XBOX_CACHE_H
#define SHARED_FORGE_XBOX_CACHE_H

#include <stddef.h>

#ifdef __cplusplus
extern "C" {
#endif

/* Finds an existing decompressed Xbox v5 cache map (<stem>.map) in
 * SharedForge/xbox_cache/, falling back to legacy Faber_data/cached_tags/xbox_cache/
 * or OpenForge/cached_tags/xbox_cache/. Returns 1 if found. */
int shared_forge_xbox_cache_find(char const *map_stem, char *out_path, size_t cap);

/* Returns the canonical writable destination path <SharedForge>/xbox_cache/<stem>.map
 * (creating SharedForge/xbox_cache/ if missing). */
int shared_forge_xbox_cache_target_path(char const *map_stem, char *out_path, size_t cap);

/* Finds stock_index_v1.bin across SharedForge/ and legacy locations; returns 1 if present. */
int shared_forge_find_stock_index(char *out_path, size_t cap);

#ifdef __cplusplus
}
#endif

#endif /* SHARED_FORGE_XBOX_CACHE_H */
