/*
UI_MAPS.C

Discovers custom Xbox (v5) and Halo Custom Edition (v609) main-menu UI maps,
resolves display.ui_map and display.ui_style, tracks active UI map & session
fallback state, and formats spinner choices & live help text (ui_maps.h).

Strict format & folder separation:
- Xbox (v5) UI maps (scenario_type == _scenario_type_main_menu) are scanned
  from d:\maps\ ONLY (flat directory).
- Custom Edition (v609) UI maps (scenario_type == _scenario_type_main_menu)
  are scanned from d:\custom_maps\ (+ 1-level subfolders) and h:\maps\ (+
  1-level subfolders) ONLY. OpenSauce-flag caches are refused by
  cache_file_identify().
- Halo PC Retail (v7) and MCC (v13) UI maps are ignored.

Independent of tools/windows_build.py's FORGE_OBJCOPY_REDEFINES on
custom_edition_cache.c / custom_edition_maps.c.
*/

/* ---------- headers */

#ifndef UI_MAPS_TEST
#include "cseries.h"
#include "errors.h"
#include "cache/cache_files.h"
#include "custom_edition_cache.h"
#include "cache_file_formats.h"
#include "halo_ui_theme.h"
#include "ui_maps.h"
#ifndef _scenario_type_main_menu
#define _scenario_type_main_menu 2
#endif

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <xtl.h>
#else
#include <stddef.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#ifdef _WIN32
#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#include <windows.h>
#else
#include <dirent.h>
#include <sys/stat.h>
#endif
typedef unsigned char boolean;
#ifndef TRUE
#define TRUE 1
#endif
#ifndef FALSE
#define FALSE 0
#endif
#ifndef NONE
#define NONE (-1)
#endif
#ifndef _scenario_type_main_menu
#define _scenario_type_main_menu 2
#endif
#ifndef CUSTOM_EDITION_MAP_DIRECTORY
#define CUSTOM_EDITION_MAP_DIRECTORY "d:\\custom_maps\\"
#endif
#ifndef CUSTOM_EDITION_INSTALL_MAP_DIRECTORY
#define CUSTOM_EDITION_INSTALL_MAP_DIRECTORY "h:\\maps\\"
#endif
#ifndef CUSTOM_EDITION_LEVEL_NAME_PREFIX
#define CUSTOM_EDITION_LEVEL_NAME_PREFIX "custom_maps\\"
#endif
#ifndef CUSTOM_EDITION_MAXIMUM_LEVEL_NAME_LENGTH
#define CUSTOM_EDITION_MAXIMUM_LEVEL_NAME_LENGTH 63
#endif
#include "cache_file_formats.h"
#include "ui_maps.h"
#endif

/* ---------- constants */

#define XBOX_MAPS_DIRECTORY "d:\\maps\\"
#define STOCK_UI_LEVEL_NAME "levels\\ui\\ui"
#define XBOX_UI_LEVEL_NAME_PREFIX "levels\\ui\\"
/* Matches MAIN_MENU_CACHE_FILE_MAXIMUM_SIZE in cache_files_windows.c */
#define XBOX_MAIN_MENU_CACHE_MAX_BYTES 0x08000000UL
/* Matches TAG_CACHE_SIZE in source/cache/cache_files.c */
#define XBOX_TAG_CACHE_MAX_BYTES 0x01600000UL
#define XBOX_CACHE_FILE_MAX_BYTES 0x11600000UL

#define UI_MAP_STEM_MAX 51
#define UI_MAP_ID_MAX 80
#define UI_MAP_PATH_MAX 300
#define UI_MAP_LABEL_MAX 24
#define UI_SPINNER_LABEL_MAX 18
#define UI_IDENTITY_CACHE_SIZE 1024

enum ui_map_kind
{
	_ui_map_kind_xbox,
	_ui_map_kind_custom_edition,
};

/* ---------- structures */

struct ui_map_entry
{
	enum ui_map_kind kind;
	boolean is_default;
	boolean oversized;
	uint32_t needed_resources;
	uint32_t missing_resources;
	uint32_t file_length;
	char stem[UI_MAP_STEM_MAX + 1];
	char id[UI_MAP_ID_MAX];
	char level_name[UI_MAP_ID_MAX];
	char display_path[UI_MAP_PATH_MAX];
	char full_path[UI_MAP_PATH_MAX];
	char label[UI_MAP_LABEL_MAX];
};

struct ui_map_identity_entry
{
	uint64_t key;
	uint64_t mtime;
	uint32_t size;
	enum cache_file_format format;
	enum cache_file_status status;
	int16_t scenario_type;
	uint32_t file_length;
	uint32_t tag_data_offset;
	uint32_t tag_data_size;
	uint32_t needed_resources;
	boolean used;
};

struct ui_maps_globals
{
	boolean scanned;
	long count;
	struct ui_map_entry entries[UI_MAPS_MAXIMUM];
	boolean active_custom;
	char active_level[UI_MAP_ID_MAX];
	boolean reload_requested;
	boolean failed_set;
	char failed_id[UI_MAP_ID_MAX];
	char fallback_reason[256];
};

/* ---------- externs */

int config_boolean(const char *name);
const char *config_string(const char *name);
#ifndef UI_MAPS_TEST
void platform_log(const char *format, ...);
#else
void platform_log(const char *format, ...);
#endif

/* ---------- globals */

static struct ui_maps_globals ui_maps_globals;
static struct ui_map_identity_entry ui_identity_cache[UI_IDENTITY_CACHE_SIZE];
static long ui_identity_cache_count;

#ifdef UI_MAPS_TEST
static char test_maps_dir[UI_MAP_PATH_MAX];
static char test_custom_maps_dir[UI_MAP_PATH_MAX];
static char test_ce_install_maps_dir[UI_MAP_PATH_MAX];
static char test_theme_ui_map[UI_MAP_PATH_MAX];
static char test_theme_ui_style[32];
#endif

/* ---------- private code */

static char ui_ascii_lower(char c)
{
	return (c >= 'A' && c <= 'Z') ? (char)(c - 'A' + 'a') : c;
}

static char ui_ascii_upper(char c)
{
	return (c >= 'a' && c <= 'z') ? (char)(c - 'a' + 'A') : c;
}

static int ui_stricmp(char const *a, char const *b)
{
	unsigned char ca, cb;

	if (!a)
		return b && *b ? -1 : 0;
	if (!b)
		return *a ? 1 : 0;
	while (*a || *b)
	{
		ca = (unsigned char)ui_ascii_lower(*a++);
		cb = (unsigned char)ui_ascii_lower(*b++);
		if (ca != cb)
			return (int)ca - (int)cb;
	}
	return 0;
}

static int ui_strnicmp(char const *a, char const *b, size_t n)
{
	unsigned char ca, cb;
	size_t i;

	if (!n)
		return 0;
	for (i = 0; i < n; i++)
	{
		ca = (unsigned char)ui_ascii_lower(a[i]);
		cb = (unsigned char)ui_ascii_lower(b[i]);
		if (ca != cb || !ca || !cb)
			return (int)ca - (int)cb;
	}
	return 0;
}

static void ui_strcpy_safe(char *dst, size_t dst_size, char const *src)
{
	size_t len;

	if (!dst || !dst_size)
		return;
	if (!src)
	{
		dst[0] = 0;
		return;
	}
	len = strlen(src);
	if (len >= dst_size)
		len = dst_size - 1;
	memcpy(dst, src, len);
	dst[len] = 0;
}

static uint64_t ui_path_hash(char const *path)
{
	uint64_t hash = 0xcbf29ce484222325ULL;
	char const *p;

	for (p = path; p && *p; p++)
	{
		hash ^= (unsigned char)ui_ascii_lower(*p);
		hash *= 0x100000001b3ULL;
	}
	return hash;
}

static char const *ui_maps_root_xbox(void)
{
#ifdef UI_MAPS_TEST
	return test_maps_dir[0] ? test_maps_dir : XBOX_MAPS_DIRECTORY;
#else
	return XBOX_MAPS_DIRECTORY;
#endif
}

static char const *ui_maps_root_ce(void)
{
#ifdef UI_MAPS_TEST
	return test_custom_maps_dir[0] ? test_custom_maps_dir : CUSTOM_EDITION_MAP_DIRECTORY;
#else
	return CUSTOM_EDITION_MAP_DIRECTORY;
#endif
}

static char const *ui_maps_root_ce_install(void)
{
#ifdef UI_MAPS_TEST
	return test_ce_install_maps_dir[0] ? test_ce_install_maps_dir : CUSTOM_EDITION_INSTALL_MAP_DIRECTORY;
#else
	return CUSTOM_EDITION_INSTALL_MAP_DIRECTORY;
#endif
}

static char ui_path_sep(char const *dir)
{
	if (dir && strchr(dir, '/') && !strchr(dir, '\\'))
		return '/';
	return '\\';
}

static boolean ui_join_path(char *out, size_t out_size, char const *dir, char const *child)
{
	size_t dlen = strlen(dir);
	size_t clen = strlen(child);
	char sep = ui_path_sep(dir);
	boolean has_sep = dlen > 0 && (dir[dlen - 1] == '\\' || dir[dlen - 1] == '/');

	if (dlen + (has_sep ? 0 : 1) + clen >= out_size)
		return FALSE;
	memcpy(out, dir, dlen);
	if (!has_sep)
		out[dlen++] = sep;
	memcpy(out + dlen, child, clen);
	out[dlen + clen] = 0;
	return TRUE;
}

static boolean ui_file_exists(char const *path)
{
	FILE *f = fopen(path, "rb");

	if (!f)
		return FALSE;
	fclose(f);
	return TRUE;
}

static int ui_stdio_read(void *context, uint64_t offset, uint32_t size, void *buffer)
{
	FILE *f = (FILE *)context;

	if (!f || offset > 0x7FFFFFFFUL || fseek(f, (long)offset, SEEK_SET) != 0)
		return 0;
	return fread(buffer, 1, size, f) == size;
}

static void ui_probe_file(
	char const *path,
	uint32_t size,
	uint64_t mtime,
	struct ui_map_identity_entry *out_info)
{
	uint64_t key = ui_path_hash(path);
	long slot = (long)(key % UI_IDENTITY_CACHE_SIZE);
	struct ui_map_identity_entry *entry;
	FILE *f;
	long fsize;
	struct cache_file_source source;
	struct cache_file_identity identity;
	enum cache_file_status status;

	for (;;)
	{
		entry = &ui_identity_cache[slot];
		if (!entry->used || entry->key == key)
			break;
		slot = (slot + 1) % UI_IDENTITY_CACHE_SIZE;
	}
	if (entry->used && entry->size == size && entry->mtime == mtime)
	{
		*out_info = *entry;
		return;
	}
	if (!entry->used)
	{
		if (ui_identity_cache_count >= UI_IDENTITY_CACHE_SIZE / 2)
		{
			memset(ui_identity_cache, 0, sizeof(ui_identity_cache));
			ui_identity_cache_count = 0;
			entry = &ui_identity_cache[key % UI_IDENTITY_CACHE_SIZE];
		}
		ui_identity_cache_count++;
	}
	memset(entry, 0, sizeof(*entry));
	entry->key = key;
	entry->size = size;
	entry->mtime = mtime;
	entry->used = TRUE;
	entry->scenario_type = NONE;
	entry->status = _cache_file_status_read_failed;
	entry->format = _cache_file_format_unrecognized;

	f = fopen(path, "rb");
	if (f)
	{
		if (fseek(f, 0, SEEK_END) == 0 && (fsize = ftell(f)) > 0 &&
			(unsigned long)fsize <= CUSTOM_EDITION_CACHE_FILE_MAXIMUM_BYTES)
		{
			source.context = f;
			source.read = ui_stdio_read;
			source.size = (uint32_t)fsize;
			status = cache_file_identify(&source, &identity);
			entry->status = status;
			entry->format = identity.format;
			entry->scenario_type = identity.scenario_type;
			entry->file_length = identity.file_length;
			entry->tag_data_offset = identity.tag_data_offset;
			entry->tag_data_size = identity.tag_data_size;
			if (status == _cache_file_status_ok &&
				identity.format == _cache_file_format_custom_edition_cache &&
				identity.scenario_type == _scenario_type_main_menu)
			{
				uint32_t needed = 0;

				if (cache_file_resource_maps_needed(&source, &needed) == _cache_file_status_ok)
					entry->needed_resources = needed;
				else
					entry->status = _cache_file_status_bad_tag_index_signature;
			}
		}
		fclose(f);
	}
	*out_info = *entry;
}

static boolean ui_xbox_header_valid(struct ui_map_identity_entry const *info)
{
	if (info->status != _cache_file_status_ok ||
		info->format != _cache_file_format_xbox_cache ||
		info->scenario_type != _scenario_type_main_menu)
	{
		return FALSE;
	}
	if (info->file_length < CACHE_FILE_HEADER_BYTES ||
		info->file_length > XBOX_CACHE_FILE_MAX_BYTES ||
		info->tag_data_size > XBOX_TAG_CACHE_MAX_BYTES ||
		info->tag_data_offset > info->file_length ||
		info->tag_data_size > info->file_length - info->tag_data_offset)
	{
		return FALSE;
	}
	return TRUE;
}

static void ui_format_spinner_label(char const *stem, char const *suffix, char *out, size_t out_size)
{
	char upper[UI_MAP_STEM_MAX + 1];
	size_t i;
	size_t slen = strlen(suffix);
	size_t max_base;

	for (i = 0; stem[i] && i < sizeof(upper) - 1; i++)
	{
		char c = stem[i];

		upper[i] = (c == '_') ? ' ' : ui_ascii_upper(c);
	}
	upper[i] = 0;

	max_base = (UI_SPINNER_LABEL_MAX > slen) ? (UI_SPINNER_LABEL_MAX - slen) : 0;
	if (i <= max_base)
	{
		snprintf(out, out_size, "%s%s", upper, suffix);
	}
	else if (max_base > 3)
	{
		snprintf(out, out_size, "%.*s...%s", (int)(max_base - 3), upper, suffix);
	}
	else
	{
		snprintf(out, out_size, "%s", suffix);
	}
}

static uint32_t ui_available_ce_resources(void)
{
	static char const *const names[NUMBER_OF_RESOURCE_MAP_TYPES] = {
		NULL, "bitmaps.map", "sounds.map", "loc.map"
	};
	char const *roots[2];
	uint32_t present = 0;
	int type, r;

	roots[0] = ui_maps_root_ce();
	roots[1] = ui_maps_root_ce_install();
	for (type = _resource_map_bitmaps; type < NUMBER_OF_RESOURCE_MAP_TYPES; type++)
	{
		char path[UI_MAP_PATH_MAX];

		for (r = 0; r < 2; r++)
		{
			if (!roots[r] || !roots[r][0])
				continue;
			if (ui_join_path(path, sizeof(path), roots[r], names[type]) && ui_file_exists(path))
			{
				present |= (1u << type);
				break;
			}
		}
	}
	return present;
}

static boolean ui_has_ce_stem(char const *stem)
{
	long i;

	for (i = 0; i < ui_maps_globals.count; i++)
	{
		if (ui_maps_globals.entries[i].kind == _ui_map_kind_custom_edition &&
			ui_stricmp(ui_maps_globals.entries[i].stem, stem) == 0)
		{
			return TRUE;
		}
	}
	return FALSE;
}

static boolean ui_has_xbox_stem(char const *stem)
{
	long i;

	for (i = 0; i < ui_maps_globals.count; i++)
	{
		if (ui_maps_globals.entries[i].kind == _ui_map_kind_xbox &&
			ui_stricmp(ui_maps_globals.entries[i].stem, stem) == 0)
		{
			return TRUE;
		}
	}
	return FALSE;
}

static void ui_consider_file(
	enum ui_map_kind expected_kind,
	char const *display_prefix,
	char const *subfolder,
	char const *full_path,
	char const *filename,
	uint32_t file_size,
	uint64_t file_mtime,
	uint32_t present_resources)
{
	char const *dot;
	size_t stem_len;
	char stem[UI_MAP_STEM_MAX + 1];
	struct ui_map_identity_entry info;
	struct ui_map_entry *entry;

	if (ui_maps_globals.count >= UI_MAPS_MAXIMUM)
		return;
	dot = strrchr(filename, '.');
	if (!dot || ui_stricmp(dot + 1, "map") != 0)
		return;
	stem_len = (size_t)(dot - filename);
	if (stem_len == 0 || stem_len > UI_MAP_STEM_MAX)
		return;
	memcpy(stem, filename, stem_len);
	stem[stem_len] = 0;

	/* Stock ui.map is always represented by the fixed index-0 DEFAULT (XBOX) slot. */
	if (expected_kind == _ui_map_kind_xbox && ui_stricmp(stem, "ui") == 0)
	{
		ui_strcpy_safe(ui_maps_globals.entries[0].full_path, sizeof(ui_maps_globals.entries[0].full_path), full_path);
		ui_probe_file(full_path, file_size, file_mtime, &info);
		if (ui_xbox_header_valid(&info))
		{
			ui_maps_globals.entries[0].file_length = info.file_length;
			ui_maps_globals.entries[0].oversized = (info.file_length >= XBOX_MAIN_MENU_CACHE_MAX_BYTES);
			if (ui_maps_globals.entries[0].oversized)
			{
				platform_log("ui_maps: default Xbox UI map 'maps/ui.map' (%.1f MB) exceeds the 128 MB main-menu cache limit.",
					(double)info.file_length / (1024.0 * 1024.0));
			}
		}
		else
		{
			platform_log("ui_maps: default Xbox UI map 'maps/ui.map' failed header validation (status=%d, len=0x%X, tag_data=0x%X).",
				(int)info.status, (unsigned)info.file_length, (unsigned)info.tag_data_size);
		}
		return;
	}

	if (expected_kind == _ui_map_kind_xbox && ui_has_xbox_stem(stem))
		return;
	if (expected_kind == _ui_map_kind_custom_edition && ui_has_ce_stem(stem))
		return;

	ui_probe_file(full_path, file_size, file_mtime, &info);
	if (expected_kind == _ui_map_kind_xbox)
	{
		if (!ui_xbox_header_valid(&info))
		{
			if (info.format == _cache_file_format_xbox_cache &&
				info.scenario_type == _scenario_type_main_menu)
			{
				platform_log("ui_maps: Xbox UI map '%s%s.map' failed header validation (status=%d, len=0x%X, tag_data=0x%X); falling back to stock if selected.",
					display_prefix, stem, (int)info.status, (unsigned)info.file_length, (unsigned)info.tag_data_size);
			}
			return;
		}
		entry = &ui_maps_globals.entries[ui_maps_globals.count++];
		memset(entry, 0, sizeof(*entry));
		entry->kind = _ui_map_kind_xbox;
		entry->file_length = info.file_length;
		entry->oversized = (info.file_length >= XBOX_MAIN_MENU_CACHE_MAX_BYTES);
		ui_strcpy_safe(entry->stem, sizeof(entry->stem), stem);
		snprintf(entry->id, sizeof(entry->id), "maps/%s", stem);
		snprintf(entry->level_name, sizeof(entry->level_name), "%s%s", XBOX_UI_LEVEL_NAME_PREFIX, stem);
		snprintf(entry->display_path, sizeof(entry->display_path), "%s%s.map", display_prefix, stem);
		ui_strcpy_safe(entry->full_path, sizeof(entry->full_path), full_path);
		ui_format_spinner_label(stem, " (XBOX)", entry->label, sizeof(entry->label));
	}
	else
	{
		if (info.status != _cache_file_status_ok ||
			info.format != _cache_file_format_custom_edition_cache ||
			info.scenario_type != _scenario_type_main_menu)
		{
			if (info.format == _cache_file_format_custom_edition_cache &&
				info.scenario_type == _scenario_type_main_menu &&
				info.status != _cache_file_status_ok)
			{
				platform_log("ui_maps: Custom Edition UI map '%s%s.map' failed validation (status=%d, len=0x%X).",
					display_prefix, stem, (int)info.status, (unsigned)info.file_length);
			}
			return;
		}
		entry = &ui_maps_globals.entries[ui_maps_globals.count++];
		memset(entry, 0, sizeof(*entry));
		entry->kind = _ui_map_kind_custom_edition;
		entry->file_length = info.file_length;
		entry->needed_resources = info.needed_resources;
		entry->missing_resources = info.needed_resources & ~present_resources;
		ui_strcpy_safe(entry->stem, sizeof(entry->stem), stem);
		snprintf(entry->id, sizeof(entry->id), "custom_maps/%s", stem);
		snprintf(entry->level_name, sizeof(entry->level_name), "%s%s", CUSTOM_EDITION_LEVEL_NAME_PREFIX, stem);
		if (subfolder && subfolder[0])
			snprintf(entry->display_path, sizeof(entry->display_path), "%s%s/%s.map", display_prefix, subfolder, stem);
		else
			snprintf(entry->display_path, sizeof(entry->display_path), "%s%s.map", display_prefix, stem);
		ui_strcpy_safe(entry->full_path, sizeof(entry->full_path), full_path);
		ui_format_spinner_label(stem, " (CE)", entry->label, sizeof(entry->label));
	}
}

#if !defined(UI_MAPS_TEST) || defined(_WIN32)
static void ui_scan_directory(
	enum ui_map_kind expected_kind,
	char const *dir,
	char const *display_prefix,
	char const *subfolder,
	boolean recurse_subfolders,
	uint32_t present_resources)
{
	char pattern[UI_MAP_PATH_MAX];
	WIN32_FIND_DATAA data;
	HANDLE find;

	if (!dir || !dir[0] || !ui_join_path(pattern, sizeof(pattern), dir, "*.*"))
		return;
	find = FindFirstFileA(pattern, &data);
	if (find == INVALID_HANDLE_VALUE)
		return;
	do
	{
		char name[sizeof(data.cFileName) + 1];
		char full_path[UI_MAP_PATH_MAX];
		uint64_t mtime;

		if (data.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY)
			continue;
		memcpy(name, data.cFileName, sizeof(data.cFileName));
		name[sizeof(data.cFileName)] = 0;
		if (!ui_join_path(full_path, sizeof(full_path), dir, name))
			continue;
		mtime = ((uint64_t)data.ftLastWriteTime.dwHighDateTime << 32) | data.ftLastWriteTime.dwLowDateTime;
		ui_consider_file(expected_kind, display_prefix, subfolder, full_path, name,
			(uint32_t)data.nFileSizeLow, mtime, present_resources);
	} while (FindNextFileA(find, &data));
	CloseHandle(find);

	if (recurse_subfolders)
	{
		find = FindFirstFileA(pattern, &data);
		if (find == INVALID_HANDLE_VALUE)
			return;
		do
		{
			char name[sizeof(data.cFileName) + 1];
			char sub_path[UI_MAP_PATH_MAX];

			if (!(data.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY))
				continue;
			memcpy(name, data.cFileName, sizeof(data.cFileName));
			name[sizeof(data.cFileName)] = 0;
			if (!strcmp(name, ".") || !strcmp(name, ".."))
				continue;
			if (!ui_join_path(sub_path, sizeof(sub_path), dir, name))
				continue;
			ui_scan_directory(expected_kind, sub_path, display_prefix, name, FALSE, present_resources);
		} while (FindNextFileA(find, &data));
		CloseHandle(find);
	}
}
#else
static void ui_scan_directory(
	enum ui_map_kind expected_kind,
	char const *dir,
	char const *display_prefix,
	char const *subfolder,
	boolean recurse_subfolders,
	uint32_t present_resources)
{
	DIR *dp;
	struct dirent *de;

	if (!dir || !dir[0])
		return;
	dp = opendir(dir);
	if (!dp)
		return;
	while ((de = readdir(dp)) != NULL)
	{
		char full_path[UI_MAP_PATH_MAX];
		struct stat st;

		if (!strcmp(de->d_name, ".") || !strcmp(de->d_name, ".."))
			continue;
		if (!ui_join_path(full_path, sizeof(full_path), dir, de->d_name))
			continue;
		if (stat(full_path, &st) != 0 || S_ISDIR(st.st_mode))
			continue;
		ui_consider_file(expected_kind, display_prefix, subfolder, full_path, de->d_name,
			(uint32_t)st.st_size, (uint64_t)st.st_mtime, present_resources);
	}
	closedir(dp);

	if (recurse_subfolders)
	{
		dp = opendir(dir);
		if (!dp)
			return;
		while ((de = readdir(dp)) != NULL)
		{
			char sub_path[UI_MAP_PATH_MAX];
			struct stat st;

			if (!strcmp(de->d_name, ".") || !strcmp(de->d_name, ".."))
				continue;
			if (!ui_join_path(sub_path, sizeof(sub_path), dir, de->d_name))
				continue;
			if (stat(sub_path, &st) != 0 || !S_ISDIR(st.st_mode))
				continue;
			ui_scan_directory(expected_kind, sub_path, display_prefix, de->d_name, FALSE, present_resources);
		}
		closedir(dp);
	}
}
#endif

static int ui_entry_compare(void const *a, void const *b)
{
	struct ui_map_entry const *ea = (struct ui_map_entry const *)a;
	struct ui_map_entry const *eb = (struct ui_map_entry const *)b;

	if (ea->is_default != eb->is_default)
		return ea->is_default ? -1 : 1;
	if (ea->kind != eb->kind)
		return ea->kind == _ui_map_kind_xbox ? -1 : 1;
	return ui_stricmp(ea->stem, eb->stem);
}

static void ui_maps_scan(void)
{
	struct ui_map_entry *def;
	uint32_t present_resources;

	ui_maps_globals.count = 0;
	def = &ui_maps_globals.entries[ui_maps_globals.count++];
	memset(def, 0, sizeof(*def));
	def->kind = _ui_map_kind_xbox;
	def->is_default = TRUE;
	ui_strcpy_safe(def->stem, sizeof(def->stem), "ui");
	ui_strcpy_safe(def->id, sizeof(def->id), "");
	ui_strcpy_safe(def->level_name, sizeof(def->level_name), STOCK_UI_LEVEL_NAME);
	ui_strcpy_safe(def->display_path, sizeof(def->display_path), "maps/ui.map");
	ui_strcpy_safe(def->label, sizeof(def->label), "DEFAULT (XBOX)");

	present_resources = ui_available_ce_resources();

	/* Xbox v5 UI maps: maps/ only (flat). */
	ui_scan_directory(_ui_map_kind_xbox, ui_maps_root_xbox(), "maps/", "", FALSE, present_resources);

	/* Custom Edition v609 UI maps: custom_maps/ (+1 subfolder) and h:\maps\ (+1 subfolder). */
	ui_scan_directory(_ui_map_kind_custom_edition, ui_maps_root_ce(), "custom_maps/", "", TRUE, present_resources);
	ui_scan_directory(_ui_map_kind_custom_edition, ui_maps_root_ce_install(), "h:/maps/", "", TRUE, present_resources);

	if (ui_maps_globals.count > 2)
		qsort(&ui_maps_globals.entries[1], (size_t)(ui_maps_globals.count - 1), sizeof(ui_maps_globals.entries[0]), ui_entry_compare);
	ui_maps_globals.scanned = TRUE;
}

/* Normalizes a user-configured display.ui_map string into canonical ID form:
"" | "maps/<stem>" | "custom_maps/<stem>" */
static void ui_normalize_id(char const *raw, char *out, size_t out_size)
{
	char buf[UI_MAP_PATH_MAX];
	size_t i, len;
	char const *p;

	if (!out || !out_size)
		return;
	if (!raw || !raw[0])
	{
		out[0] = 0;
		return;
	}
	ui_strcpy_safe(buf, sizeof(buf), raw);
	out[0] = 0;
	for (i = 0; buf[i]; i++)
	{
		if (buf[i] == '\\')
			buf[i] = '/';
	}
	p = buf;
	if (ui_strnicmp(p, "d:/", 3) == 0)
		p += 3;
	len = strlen(p);
	if (len > 4 && ui_stricmp(p + len - 4, ".map") == 0)
	{
		buf[(size_t)(p - buf) + len - 4] = 0;
	}
	if (ui_stricmp(p, "ui") == 0 || ui_stricmp(p, "maps/ui") == 0 || ui_stricmp(p, "levels/ui/ui") == 0)
	{
		out[0] = 0;
		return;
	}
	if (ui_strnicmp(p, "levels/ui/", 10) == 0)
		snprintf(out, out_size, "maps/%s", p + 10);
	else if (ui_strnicmp(p, "custom_maps/", 12) == 0)
	{
		char const *slash = strrchr(p + 12, '/');

		snprintf(out, out_size, "custom_maps/%s", slash ? slash + 1 : p + 12);
	}
	else
		ui_strcpy_safe(out, out_size, p);
}

static struct ui_map_entry const *ui_find_by_id(char const *id)
{
	long i;
	char norm[UI_MAP_PATH_MAX];

	if (!ui_maps_globals.scanned)
		ui_maps_scan();
	ui_normalize_id(id, norm, sizeof(norm));
	if (!norm[0])
		return &ui_maps_globals.entries[0];
	for (i = 1; i < ui_maps_globals.count; i++)
	{
		if (ui_stricmp(ui_maps_globals.entries[i].id, norm) == 0)
			return &ui_maps_globals.entries[i];
	}
	if (!strchr(norm, '/'))
	{
		for (i = 1; i < ui_maps_globals.count; i++)
		{
			if (ui_stricmp(ui_maps_globals.entries[i].stem, norm) == 0)
				return &ui_maps_globals.entries[i];
		}
	}
	return NULL;
}

static struct ui_map_entry const *ui_find_by_level_name(char const *level_name)
{
	long i;

	if (!ui_maps_globals.scanned)
		ui_maps_scan();
	if (!level_name || !level_name[0] || ui_stricmp(level_name, STOCK_UI_LEVEL_NAME) == 0)
		return &ui_maps_globals.entries[0];
	for (i = 1; i < ui_maps_globals.count; i++)
	{
		if (ui_stricmp(ui_maps_globals.entries[i].level_name, level_name) == 0)
			return &ui_maps_globals.entries[i];
	}
	return NULL;
}

static void ui_format_missing_resources(uint32_t missing, char *out, size_t out_size)
{
	char const *names[3];
	int count = 0;

	if (missing & (1u << _resource_map_bitmaps))
		names[count++] = "bitmaps.map";
	if (missing & (1u << _resource_map_sounds))
		names[count++] = "sounds.map";
	if (missing & (1u << _resource_map_locale))
		names[count++] = "loc.map";

	if (count == 0)
		out[0] = 0;
	else if (count == 1)
		snprintf(out, out_size, "%s", names[0]);
	else if (count == 2)
		snprintf(out, out_size, "%s, %s", names[0], names[1]);
	else
		snprintf(out, out_size, "%s, %s, %s", names[0], names[1], names[2]);
}

static boolean ui_entry_playable(struct ui_map_entry const *entry, char *reason, long reason_size)
{
	if (!entry)
	{
		if (reason && reason_size > 0)
			snprintf(reason, (size_t)reason_size, "The selected UI map was not found. Loaded default Xbox ui.map.");
		return FALSE;
	}
	if (entry->is_default)
		return TRUE;
	if (entry->kind == _ui_map_kind_xbox)
	{
		if (entry->oversized)
		{
			if (reason && reason_size > 0)
				snprintf(reason, (size_t)reason_size,
					"Xbox UI map '%s' (%.1f MB) exceeds the 128 MB main-menu cache limit. Loaded default Xbox ui.map.",
					entry->display_path, (double)entry->file_length / (1024.0 * 1024.0));
			return FALSE;
		}
		return TRUE;
	}
	if (!config_boolean("game.custom_edition"))
	{
		if (reason && reason_size > 0)
			snprintf(reason, (size_t)reason_size, "Custom Edition maps are disabled (game.custom_edition = false). Loaded default Xbox ui.map.");
		return FALSE;
	}
	if (entry->missing_resources)
	{
		char missing_list[64];

		ui_format_missing_resources(entry->missing_resources, missing_list, sizeof(missing_list));
		if (reason && reason_size > 0)
			snprintf(reason, (size_t)reason_size, "Custom Edition UI map '%s' is missing %s in custom_maps. Loaded default Xbox ui.map.", entry->display_path, missing_list);
		return FALSE;
	}
	return TRUE;
}

/* ---------- public code */

#ifndef UI_MAPS_TEST
static boolean ui_stage_theme_bundled_map(
	char const *bundled_path,
	char *out_id,
	size_t out_id_size)
{
	FILE *src = NULL;
	FILE *dst = NULL;
	long src_len;
	struct cache_file_source source;
	struct cache_file_identity identity;
	char const *leaf;
	char stem[UI_MAP_STEM_MAX + 1];
	char dst_path[UI_MAP_PATH_MAX];
	unsigned char buf[65536];
	size_t nread;
	size_t slen;
	boolean is_ce;
	long dst_len = -1;

	if (!bundled_path || !bundled_path[0] || !out_id || !out_id_size)
		return FALSE;
	out_id[0] = 0;
	src = fopen(bundled_path, "rb");
	if (!src)
		return FALSE;
	if (fseek(src, 0, SEEK_END) != 0 || (src_len = ftell(src)) <= 0 || fseek(src, 0, SEEK_SET) != 0)
	{
		fclose(src);
		return FALSE;
	}
	source.context = src;
	source.size = (uint64_t)src_len;
	source.read = ui_stdio_read;
	if (cache_file_identify(&source, &identity) != _cache_file_status_ok ||
		identity.scenario_type != _scenario_type_main_menu)
	{
		fclose(src);
		return FALSE;
	}
	is_ce = (identity.format == _cache_file_format_custom_edition_cache);
	if (!is_ce && identity.format != _cache_file_format_xbox_cache)
	{
		fclose(src);
		return FALSE;
	}
	leaf = strrchr(bundled_path, '/');
	if (!leaf)
		leaf = strrchr(bundled_path, '\\');
	leaf = leaf ? (leaf + 1) : bundled_path;
	ui_strcpy_safe(stem, sizeof(stem), leaf);
	slen = strlen(stem);
	if (slen > 4 && ui_stricmp(stem + slen - 4, ".map") == 0)
		stem[slen - 4] = 0;
	if (!stem[0])
	{
		fclose(src);
		return FALSE;
	}
	snprintf(dst_path, sizeof(dst_path), "%s%s.map",
		is_ce ? ui_maps_root_ce() : ui_maps_root_xbox(), stem);
	dst = fopen(dst_path, "rb");
	if (dst)
	{
		if (fseek(dst, 0, SEEK_END) == 0)
			dst_len = ftell(dst);
		fclose(dst);
	}
	if (dst_len != src_len)
	{
		if (fseek(src, 0, SEEK_SET) != 0)
		{
			fclose(src);
			return FALSE;
		}
		dst = fopen(dst_path, "wb");
		if (!dst)
		{
			fclose(src);
			return FALSE;
		}
		while ((nread = fread(buf, 1, sizeof(buf), src)) > 0)
		{
			if (fwrite(buf, 1, nread, dst) != nread)
			{
				fclose(dst);
				fclose(src);
				return FALSE;
			}
		}
		fclose(dst);
	}
	fclose(src);
	snprintf(out_id, out_id_size, "%s/%s", is_ce ? "custom_maps" : "maps", stem);
	ui_maps_globals.scanned = FALSE;
	ui_maps_scan();
	return TRUE;
}
#endif

char const *ui_maps_selected_level_name(void)
{
	char const *configured = config_string("display.ui_map");
	char theme_map[UI_MAP_PATH_MAX];
#ifndef UI_MAPS_TEST
	boolean from_theme = FALSE;
#endif
	char norm[UI_MAP_PATH_MAX];
	struct ui_map_entry const *entry;
	char reason[256];

	theme_map[0] = 0;
#ifndef UI_MAPS_TEST
	if (ui_theme_linked_ui_map(theme_map, (unsigned long)sizeof(theme_map)) && theme_map[0])
	{
		configured = theme_map;
		from_theme = TRUE;
	}
#else
	if (test_theme_ui_map[0])
	{
		ui_strcpy_safe(theme_map, sizeof(theme_map), test_theme_ui_map);
		configured = theme_map;
	}
#endif

	ui_maps_globals.fallback_reason[0] = 0;
	ui_normalize_id(configured, norm, sizeof(norm));
	if (!norm[0])
		return STOCK_UI_LEVEL_NAME;

	if (ui_maps_globals.failed_set && ui_stricmp(ui_maps_globals.failed_id, norm) == 0)
		return STOCK_UI_LEVEL_NAME;

	ui_maps_scan();
	entry = NULL;
#ifndef UI_MAPS_TEST
	if (from_theme)
	{
		char bundled_path[UI_MAP_PATH_MAX];
		char staged_id[UI_MAP_ID_MAX];

		if (ui_theme_resolve_ui_map_file(theme_map, bundled_path, (unsigned long)sizeof(bundled_path)) &&
			ui_stage_theme_bundled_map(bundled_path, staged_id, sizeof(staged_id)))
		{
			entry = ui_find_by_id(staged_id);
		}
	}
#endif
	if (!entry)
		entry = ui_find_by_id(norm);
	if (!entry)
	{
		snprintf(ui_maps_globals.fallback_reason, sizeof(ui_maps_globals.fallback_reason),
			"UI map '%.96s' was not found or is not a valid UI map. Loaded default Xbox ui.map.", norm);
		platform_log("ui_maps: %s", ui_maps_globals.fallback_reason);
		ui_strcpy_safe(ui_maps_globals.failed_id, sizeof(ui_maps_globals.failed_id), norm);
		ui_maps_globals.failed_set = TRUE;
		return STOCK_UI_LEVEL_NAME;
	}
	if (!ui_entry_playable(entry, reason, (long)sizeof(reason)))
	{
		ui_strcpy_safe(ui_maps_globals.fallback_reason, sizeof(ui_maps_globals.fallback_reason), reason);
		platform_log("ui_maps: %s", ui_maps_globals.fallback_reason);
		ui_strcpy_safe(ui_maps_globals.failed_id, sizeof(ui_maps_globals.failed_id), norm);
		ui_maps_globals.failed_set = TRUE;
		return STOCK_UI_LEVEL_NAME;
	}
	return entry->level_name;
}

char const *ui_maps_last_fallback_reason(void)
{
	static char copy[256];

	if (!ui_maps_globals.fallback_reason[0])
		return NULL;
	ui_strcpy_safe(copy, sizeof(copy), ui_maps_globals.fallback_reason);
	ui_maps_globals.fallback_reason[0] = 0;
	return copy;
}

boolean ui_maps_resolve_disk_path(
	char const *id,
	char *out_path,
	long out_size,
	boolean *out_is_default)
{
	char norm[UI_MAP_PATH_MAX];
	struct ui_map_entry const *entry;

	if (out_path && out_size > 0)
		out_path[0] = 0;
	if (out_is_default)
		*out_is_default = FALSE;
	ui_normalize_id(id, norm, sizeof(norm));
	if (!norm[0])
	{
		if (out_is_default)
			*out_is_default = TRUE;
		return FALSE;
	}
	ui_maps_scan();
	entry = ui_find_by_id(norm);
	if (!entry)
		return FALSE;
	if (out_is_default)
		*out_is_default = (entry->is_default || ui_stricmp(entry->stem, "ui") == 0) ? TRUE : FALSE;
	if (out_path && out_size > 0)
		ui_strcpy_safe(out_path, (size_t)out_size, entry->full_path);
	return entry->full_path[0] != 0 ? TRUE : FALSE;
}

boolean ui_maps_selected_playable(char const *level_name, char *reason, long reason_size)
{
	struct ui_map_entry const *entry;

	if (!level_name || !level_name[0] || ui_stricmp(level_name, STOCK_UI_LEVEL_NAME) == 0)
		return TRUE;
	ui_maps_scan();
	entry = ui_find_by_level_name(level_name);
	return ui_entry_playable(entry, reason, reason_size);
}

void ui_maps_note_active_load(char const *level_name, boolean fell_back)
{
	if (!level_name || !level_name[0])
		level_name = STOCK_UI_LEVEL_NAME;
	ui_strcpy_safe(ui_maps_globals.active_level, sizeof(ui_maps_globals.active_level), level_name);
	ui_maps_globals.active_custom = !fell_back && (ui_stricmp(level_name, STOCK_UI_LEVEL_NAME) != 0);
	if (!fell_back)
	{
		ui_maps_globals.failed_set = FALSE;
		ui_maps_globals.failed_id[0] = 0;
	}
}

void ui_maps_note_load_failed(char const *level_name)
{
	struct ui_map_entry const *entry = ui_find_by_level_name(level_name);
	char norm[UI_MAP_PATH_MAX];

	if (entry && entry->id[0])
	{
		ui_strcpy_safe(ui_maps_globals.failed_id, sizeof(ui_maps_globals.failed_id), entry->id);
		ui_maps_globals.failed_set = TRUE;
	}
	else
	{
		ui_normalize_id(config_string("display.ui_map"), norm, sizeof(norm));
		if (norm[0])
		{
			ui_strcpy_safe(ui_maps_globals.failed_id, sizeof(ui_maps_globals.failed_id), norm);
			ui_maps_globals.failed_set = TRUE;
		}
	}
	ui_maps_globals.active_custom = FALSE;
	ui_strcpy_safe(ui_maps_globals.active_level, sizeof(ui_maps_globals.active_level), STOCK_UI_LEVEL_NAME);
}

boolean ui_maps_active_is_custom(void)
{
	return ui_maps_globals.active_custom;
}

boolean ui_maps_use_map_style(void)
{
	char theme_style[32];
	char const *style = config_string("display.ui_style");

	theme_style[0] = 0;
#ifndef UI_MAPS_TEST
	if (ui_theme_linked_ui_style(theme_style, (unsigned long)sizeof(theme_style)) && theme_style[0])
		style = theme_style;
#else
	if (test_theme_ui_style[0])
	{
		ui_strcpy_safe(theme_style, sizeof(theme_style), test_theme_ui_style);
		style = theme_style;
	}
#endif
	if (style && ui_stricmp(style, "map") == 0)
		return TRUE;
	if (style && ui_stricmp(style, "opence") == 0)
		return FALSE;
	return ui_maps_globals.active_custom;
}

long ui_maps_spinner_populate(
	boolean values,
	char const **out,
	long max_count,
	char *(*alloc_fn)(long))
{
	long i, written = 0;

	if (!out || max_count <= 0 || !alloc_fn)
		return 0;
	ui_maps_scan();
	for (i = 0; i < ui_maps_globals.count && written < max_count; i++)
	{
		char const *text = values ? ui_maps_globals.entries[i].id : ui_maps_globals.entries[i].label;
		long len = (long)strlen(text);
		char *copy = alloc_fn(len + 1);

		if (!copy)
			break;
		memcpy(copy, text, (size_t)(len + 1));
		out[written++] = copy;
	}
	return written;
}

void ui_maps_help_text(char const *id, wchar_t *out, long out_chars)
{
	struct ui_map_entry const *entry;
	char ascii[256];
	char missing_list[64];
	long i;

	if (!out || out_chars <= 0)
		return;
	entry = ui_find_by_id(id);
	if (!entry)
	{
		snprintf(ascii, sizeof(ascii),
			"Selected UI map not found. OK will fall back to maps/ui.map.");
	}
	else if (entry->kind == _ui_map_kind_xbox)
	{
		if (entry->oversized)
		{
			snprintf(ascii, sizeof(ascii),
				"%s (Xbox v5)\r\nWarning: exceeds 128 MB main-menu cache limit.",
				entry->display_path);
		}
		else
		{
			snprintf(ascii, sizeof(ascii),
				"%s (Xbox v5)\r\nMain-menu 3D backdrop, music & scripts.",
				entry->display_path);
		}
	}
	else
	{
		if (entry->missing_resources)
		{
			ui_format_missing_resources(entry->missing_resources, missing_list, sizeof(missing_list));
			snprintf(ascii, sizeof(ascii),
				"%s (Custom Edition v609)\r\nWarning: missing %s in custom_maps.",
				entry->display_path, missing_list);
		}
		else if (!config_boolean("game.custom_edition"))
		{
			snprintf(ascii, sizeof(ascii),
				"%s (Custom Edition v609)\r\nWarning: game.custom_edition is disabled.",
				entry->display_path);
		}
		else
		{
			snprintf(ascii, sizeof(ascii),
				"%s (Custom Edition v609)\r\nMain-menu 3D backdrop, music & scripts.",
				entry->display_path);
		}
	}
	for (i = 0; ascii[i] && i < out_chars - 1; i++)
		out[i] = (wchar_t)(unsigned char)ascii[i];
	out[i] = 0;
}

void ui_maps_normalize_id(char const *raw, char *out, long out_size)
{
	if (out_size > 0)
		ui_normalize_id(raw, out, (size_t)out_size);
}

void ui_maps_request_reload(void)
{
	ui_maps_globals.failed_set = FALSE;
	ui_maps_globals.failed_id[0] = 0;
	ui_maps_globals.reload_requested = TRUE;
}

boolean ui_maps_consume_reload_requested(void)
{
	boolean pending = ui_maps_globals.reload_requested;

	ui_maps_globals.reload_requested = FALSE;
	return pending;
}

#ifdef UI_MAPS_TEST
void ui_maps_test_set_roots(
	char const *maps_dir,
	char const *custom_maps_dir,
	char const *ce_install_maps_dir)
{
	ui_strcpy_safe(test_maps_dir, sizeof(test_maps_dir), maps_dir ? maps_dir : "");
	ui_strcpy_safe(test_custom_maps_dir, sizeof(test_custom_maps_dir), custom_maps_dir ? custom_maps_dir : "");
	ui_strcpy_safe(test_ce_install_maps_dir, sizeof(test_ce_install_maps_dir), ce_install_maps_dir ? ce_install_maps_dir : "");
	test_theme_ui_map[0] = 0;
	test_theme_ui_style[0] = 0;
	memset(ui_identity_cache, 0, sizeof(ui_identity_cache));
	ui_identity_cache_count = 0;
	memset(&ui_maps_globals, 0, sizeof(ui_maps_globals));
}

void ui_maps_test_set_theme_link(
	char const *ui_map,
	char const *ui_style)
{
	ui_strcpy_safe(test_theme_ui_map, sizeof(test_theme_ui_map), ui_map ? ui_map : "");
	ui_strcpy_safe(test_theme_ui_style, sizeof(test_theme_ui_style), ui_style ? ui_style : "");
}
#endif
