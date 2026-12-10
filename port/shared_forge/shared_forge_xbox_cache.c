/*
 * SHARED_FORGE_XBOX_CACHE.C
 * Shared decompressed Xbox v5 map cache & stock index path helpers used by both
 * FaberCE MP Forge and OpenForge Studio so multi-GB Xbox donor tag caches are
 * stored once inside SharedForge/xbox_cache/.
 */

#include "shared_forge_xbox_cache.h"
#include "shared_forge_paths.h"

#include <stdio.h>
#include <string.h>

static int sfx_file_exists(char const *path)
{
	FILE *f;
	if (!path || !path[0])
		return 0;
	f = fopen(path, "rb");
	if (!f)
		return 0;
	fclose(f);
	return 1;
}

int shared_forge_xbox_cache_find(char const *map_stem, char *out_path, size_t cap)
{
	char dir[512];
	char cand[600];

	if (!map_stem || !map_stem[0] || !out_path || cap == 0)
		return 0;
	out_path[0] = '\0';

	if (shared_forge_xbox_cache_dir(dir, sizeof(dir)))
	{
		snprintf(cand, sizeof(cand), "%s/%s.map", dir, map_stem);
		if (sfx_file_exists(cand))
		{
			snprintf(out_path, cap, "%s", cand);
			return 1;
		}
	}
	snprintf(cand, sizeof(cand), "Faber_data/cached_tags/xbox_cache/%s.map", map_stem);
	if (sfx_file_exists(cand))
	{
		snprintf(out_path, cap, "%s", cand);
		return 1;
	}
	snprintf(cand, sizeof(cand), "OpenForge/cached_tags/xbox_cache/%s.map", map_stem);
	if (sfx_file_exists(cand))
	{
		snprintf(out_path, cap, "%s", cand);
		return 1;
	}
	return 0;
}

int shared_forge_xbox_cache_target_path(char const *map_stem, char *out_path, size_t cap)
{
	char dir[512];

	if (!map_stem || !map_stem[0] || !out_path || cap == 0)
		return 0;
	shared_forge_ensure_dirs();
	if (!shared_forge_xbox_cache_dir(dir, sizeof(dir)))
		return 0;
	snprintf(out_path, cap, "%s/%s.map", dir, map_stem);
	return 1;
}

int shared_forge_find_stock_index(char *out_path, size_t cap)
{
	char cand[560];
	if (!out_path || cap == 0)
		return 0;
	out_path[0] = '\0';
	if (shared_forge_stock_index_path(cand, sizeof(cand)) && sfx_file_exists(cand))
	{
		snprintf(out_path, cap, "%s", cand);
		return 1;
	}
	if (sfx_file_exists("Faber_data/cached_tags/stock_index_v1.bin"))
	{
		snprintf(out_path, cap, "Faber_data/cached_tags/stock_index_v1.bin");
		return 1;
	}
	if (sfx_file_exists("OpenForge/cached_tags/stock_index_v1.bin"))
	{
		snprintf(out_path, cap, "OpenForge/cached_tags/stock_index_v1.bin");
		return 1;
	}
	return 0;
}
