/*
 * FABER_MIGRATOR.H
 * Non-destructive boot-time schema auto-migrator for standalone FaberCE.
 */

#ifndef FABER_MIGRATOR_H
#define FABER_MIGRATOR_H

#include <stddef.h>

#ifdef __cplusplus
extern "C" {
#endif

#define FABER_LAYOUT_VERSION 2

/* Non-destructively migrates legacy standalone FaberCE folder layouts
 * (e.g. OpenCE Forge/, root forge_maps/, Faber_data/cosmetics/packs/ (.ofpack))
 * into the canonical Faber_data/ v2 layout:
 * - Atomic MoveFileExA (cross-volume CopyFileA + size-verify + delete fallback)
 * - Identical duplicates deduplicated cleanly (DEDUP)
 * - Differing collisions preserved as <dst>.pre_v<N>.bak (never overwritten)
 * - Protected dirs (maps/, custom_maps/, mcc_maps/, saves/, config.toml,
 *   Faber_data/forge_maps/, Faber_data/custom_tags/) are never deleted
 * - Strictly skips HALO_DATA_ROOT / GAME MAPS/ when mounted externally.
 */
int faber_migrator_run(
	const char *app_dir,
	char *log_summary,
	size_t cap);

/* Resolves the running executable directory and invokes faber_migrator_run(). */
int faber_migrator_run_exe_dir(void);

#ifdef __cplusplus
}
#endif

#endif /* FABER_MIGRATOR_H */
