/*
 * SHARED_FORGE_PATHS.C
 * Unified disk vault resolution (SharedForge/) shared between FaberCE MP Forge
 * and OpenForge Studio so xbox_cache/, packs/, dedup pool, and custom_tags/
 * never duplicate on disk.
 */

#include "shared_forge_paths.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#ifdef _WIN32
#include <direct.h>
#include <windows.h>
#define SF_MKDIR(p) _mkdir(p)
#define SF_SEP '\\'
#else
#include <sys/stat.h>
#include <unistd.h>
#define SF_MKDIR(p) mkdir((p), 0777)
#define SF_SEP '/'
#endif

static char s_sf_root[512] = "";
static int s_sf_external = 0;

static int sf_dir_exists(char const *path)
{
	if (!path || !path[0])
		return 0;
#ifdef _WIN32
	{
		DWORD attr = GetFileAttributesA(path);
		return (attr != INVALID_FILE_ATTRIBUTES && (attr & FILE_ATTRIBUTE_DIRECTORY)) ? 1 : 0;
	}
#else
	{
		struct stat st;
		return (stat(path, &st) == 0 && S_ISDIR(st.st_mode)) ? 1 : 0;
	}
#endif
}

static void sf_trim_trailing_seps(char *p)
{
	size_t n;
	if (!p)
		return;
	n = strlen(p);
	while (n > 1 && (p[n - 1] == '/' || p[n - 1] == '\\'))
	{
		if (n == 3 && p[1] == ':')
			break;
		p[--n] = '\0';
	}
}

static int sf_exe_dir(char *out, size_t cap)
{
	if (!out || cap == 0)
		return 0;
	out[0] = '\0';
#ifdef _WIN32
	{
		DWORD len = GetModuleFileNameA(NULL, out, (DWORD)cap);
		char *slash;
		if (len == 0 || len >= cap)
		{
			out[0] = '\0';
			return 0;
		}
		slash = strrchr(out, '\\');
		if (!slash)
			slash = strrchr(out, '/');
		if (!slash)
		{
			out[0] = '\0';
			return 0;
		}
		*slash = '\0';
		return 1;
	}
#else
	{
		ssize_t len = readlink("/proc/self/exe", out, cap - 1);
		char *slash;
		if (len <= 0)
		{
			out[0] = '\0';
			return 0;
		}
		out[len] = '\0';
		slash = strrchr(out, '/');
		if (!slash)
		{
			out[0] = '\0';
			return 0;
		}
		*slash = '\0';
		return 1;
	}
#endif
}

static int sf_parent_dir(char const *path, char *out, size_t cap)
{
	char const *s1;
	char const *s2;
	char const *sep;
	size_t n;

	if (!path || !path[0] || !out || cap == 0)
		return 0;
	s1 = strrchr(path, '/');
	s2 = strrchr(path, '\\');
	sep = (s1 && s2) ? (s1 > s2 ? s1 : s2) : (s1 ? s1 : s2);
	if (!sep || sep == path)
		return 0;
	n = (size_t)(sep - path);
	if (n >= cap)
		n = cap - 1;
	memcpy(out, path, n);
	out[n] = '\0';
	return 1;
}

char const *shared_forge_root(void)
{
	char const *env;
	char exe_dir[512];
	char parent[512];
	char grand[512];
	char cand[512];

	if (s_sf_root[0])
		return s_sf_root;

	env = getenv("HALO_FORGE_SHARED_ROOT");
	if (env && env[0])
	{
		s_sf_external = 1;
		snprintf(s_sf_root, sizeof(s_sf_root), "%s", env);
		sf_trim_trailing_seps(s_sf_root);
		return s_sf_root;
	}

	if (sf_exe_dir(exe_dir, sizeof(exe_dir)))
	{
		/* Running alongside an external SharedForge folder (e.g. ../SharedForge or ../../SharedForge) */
		if (sf_parent_dir(exe_dir, parent, sizeof(parent)))
		{
			snprintf(cand, sizeof(cand), "%s%cSharedForge", parent, SF_SEP);
			if (sf_dir_exists(cand))
			{
				s_sf_external = 1;
				snprintf(s_sf_root, sizeof(s_sf_root), "%s", cand);
				return s_sf_root;
			}
			if (sf_parent_dir(parent, grand, sizeof(grand)))
			{
				snprintf(cand, sizeof(cand), "%s%cSharedForge", grand, SF_SEP);
				if (sf_dir_exists(cand))
				{
					s_sf_external = 1;
					snprintf(s_sf_root, sizeof(s_sf_root), "%s", cand);
					return s_sf_root;
				}
			}
		}

		snprintf(cand, sizeof(cand), "%s%cSharedForge", exe_dir, SF_SEP);
		if (sf_dir_exists(cand))
		{
			s_sf_external = 1;
			snprintf(s_sf_root, sizeof(s_sf_root), "%s", cand);
			return s_sf_root;
		}
	}

	/* Standalone fallback: store packs & tag caches cleanly inside Faber_data/ */
	s_sf_external = 0;
	snprintf(s_sf_root, sizeof(s_sf_root), "Faber_data");
	return s_sf_root;
}

static int sf_join(char const *leaf, char *out, size_t cap)
{
	char const *root = shared_forge_root();
	if (!out || cap == 0)
		return 0;
	if (!leaf || !leaf[0])
		snprintf(out, cap, "%s", root);
	else
		snprintf(out, cap, "%s%c%s", root, SF_SEP, leaf);
	return 1;
}

int shared_forge_xbox_cache_dir(char *out, size_t cap)
{
	(void)shared_forge_root();
	return sf_join(s_sf_external ? "xbox_cache" : "cached_tags/xbox_cache", out, cap);
}

int shared_forge_packs_dir(char *out, size_t cap)
{
	return sf_join("packs", out, cap);
}

int shared_forge_dedup_cache_dir(char *out, size_t cap)
{
	(void)shared_forge_root();
	return sf_join(s_sf_external ? "cache" : "cached_tags", out, cap);
}

int shared_forge_custom_tags_dir(char *out, size_t cap)
{
	return sf_join("custom_tags", out, cap);
}

int shared_forge_stock_index_path(char *out, size_t cap)
{
	(void)shared_forge_root();
	return sf_join(s_sf_external ? "stock_index_v1.bin" : "cached_tags/stock_index_v1.bin", out, cap);
}

void shared_forge_ensure_dirs(void)
{
	char buf[512];
	SF_MKDIR(shared_forge_root());
	if (s_sf_external)
	{
		if (shared_forge_xbox_cache_dir(buf, sizeof(buf))) SF_MKDIR(buf);
	}
	if (shared_forge_packs_dir(buf, sizeof(buf))) SF_MKDIR(buf);
	if (shared_forge_dedup_cache_dir(buf, sizeof(buf))) SF_MKDIR(buf);
	if (shared_forge_custom_tags_dir(buf, sizeof(buf))) SF_MKDIR(buf);
}
