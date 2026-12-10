#ifndef SHARED_FORGE_PATHS_H
#define SHARED_FORGE_PATHS_H

#include <stddef.h>

#ifdef __cplusplus
extern "C" {
#endif

/* Resolves the unified SharedForge directory (HALO_FORGE_SHARED_ROOT env var,
 * else <exe_dir>/../../SharedForge when running inside Suite/<Title>/,
 * else <exe_dir>/SharedForge, else "SharedForge"). */
char const *shared_forge_root(void);

int shared_forge_xbox_cache_dir(char *out, size_t cap);
int shared_forge_packs_dir(char *out, size_t cap);
int shared_forge_dedup_cache_dir(char *out, size_t cap);
int shared_forge_custom_tags_dir(char *out, size_t cap);
int shared_forge_stock_index_path(char *out, size_t cap);

void shared_forge_ensure_dirs(void);

#ifdef __cplusplus
}
#endif

#endif /* SHARED_FORGE_PATHS_H */
