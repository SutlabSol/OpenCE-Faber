/*
UI_THEME.C

Theme pack discovery, layered file resolution, color overrides, starter pack
export, hot-reload trigger polling, and XML layout overrides for HUD,
overlays, and menus (halo_ui_theme.h).
*/

#include "halo_ui_theme.h"
#include "hud_hires.h"
#include "menu_files.h"
#include "text_hires.h"
#include "platform.h"
#include "port_config.h"
#include "posix.h"
#include "expat.h"
#include "tomlc17.h"

#if !defined(HALO_ANDROID) && !defined(HALO_WEB) && !defined(HALO_GLES)
extern const unsigned int platform_menu_cursor[];
extern const unsigned long platform_menu_cursor_size;
#endif

#include <ctype.h>
#include <stdarg.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#ifdef HALO_WINDOWS
#define UI_THEME_STRCASECMP _stricmp
#define UI_THEME_STRNCASECMP _strnicmp
#else
#include <strings.h>
#define UI_THEME_STRCASECMP strcasecmp
#define UI_THEME_STRNCASECMP strncasecmp
#endif

struct ui_theme_asset_entry
{
	char key[160];
	char path[192];
};

struct ui_theme_asset_map
{
	struct ui_theme_asset_entry *entries;
	long count;
	long capacity;
};

struct ui_theme_info
{
	char id[UI_THEME_ID_MAX];
	char name[128];
	char author[128];
	char version[32];
	char description[256];
	char inherits[UI_THEME_ID_MAX];
	char ui_map[128];
	char ui_style[32];
	int has_colors[UI_THEME_COLOR_SLOT_COUNT];
	unsigned long colors[UI_THEME_COLOR_SLOT_COUNT];
	struct ui_theme_asset_map asset_maps[UI_THEME_SECTION_COUNT];
	int menu_layouts[UI_THEME_LAYOUT_SLOT_COUNT];
	int map_selection_layout;
	int map_thumbnail_style;
};

struct ui_theme_hud_tex_override
{
	char tag[128];
	long bitmap;
	char png[128];
	int match_stock_only;
};

static struct ui_theme_info s_themes[UI_THEME_MAX_THEMES];
static long s_theme_count = 0;
static int s_initialized = 0;
static int s_reload_requested = 0;
static unsigned long s_generation = 1;

static struct ui_theme_hud_override s_hud_overrides[UI_THEME_MAX_HUD_OVERRIDES];
static long s_hud_override_count = 0;
static struct ui_theme_hud_tex_override s_hud_tex_overrides[UI_THEME_MAX_HUD_TEXTURES];
static long s_hud_tex_override_count = 0;

static struct ui_theme_overlay_override s_overlay_overrides[UI_THEME_MAX_OVERLAY_OVERRIDES];
static long s_overlay_override_count = 0;

static struct ui_theme_menu_widget_edit s_menu_edits[UI_THEME_MAX_MENU_OVERRIDES];
static long s_menu_edit_count = 0;

static struct ui_theme_map_card_override s_map_cards[UI_THEME_MAX_MAP_CARDS];
static long s_map_card_count = 0;

static unsigned long s_trigger_last_poll_ms = 0;
static unsigned long s_trigger_last_mtime_sec = 0;
static unsigned long s_trigger_last_mtime_nsec = 0;
static int s_trigger_seen = 0;

static int s_live_menu_layouts[UI_THEME_LAYOUT_SLOT_COUNT];
static int s_live_map_strip = UI_THEME_MAP_STRIP_INHERIT;
static int s_live_map_thumb = UI_THEME_MAP_THUMB_INHERIT;
static int s_live_layouts_loaded = 0;

static char const *const k_menu_layout_keys[UI_THEME_LAYOUT_SLOT_COUNT] = {
	"server_browser", "lobby", "map_vote", "map_selection", "video_settings"
};

static char const *const k_menu_layout_labels[UI_THEME_LAYOUT_SLOT_COUNT] = {
	"SERVER BROWSER", "LOBBY", "MAP VOTE", "MAP SELECTION", "VIDEO SETTINGS"
};

static int parse_layout_mode_str(char const *s)
{
	if (!s || !*s)
		return UI_THEME_LAYOUT_MODE_INHERIT;
	if (!UI_THEME_STRCASECMP(s, "classic"))
		return UI_THEME_LAYOUT_MODE_CLASSIC;
	if (!UI_THEME_STRCASECMP(s, "modern"))
		return UI_THEME_LAYOUT_MODE_MODERN;
	return UI_THEME_LAYOUT_MODE_INHERIT;
}

static char const *layout_mode_to_str(int mode)
{
	switch (mode)
	{
	case UI_THEME_LAYOUT_MODE_CLASSIC: return "classic";
	case UI_THEME_LAYOUT_MODE_MODERN: return "modern";
	default: return "inherit";
	}
}

static int parse_map_strip_str(char const *s)
{
	if (!s || !*s)
		return UI_THEME_MAP_STRIP_INHERIT;
	if (!UI_THEME_STRCASECMP(s, "original"))
		return UI_THEME_MAP_STRIP_ORIGINAL;
	if (!UI_THEME_STRCASECMP(s, "filmstrip"))
		return UI_THEME_MAP_STRIP_FILMSTRIP;
	return UI_THEME_MAP_STRIP_INHERIT;
}

static char const *map_strip_to_str(int mode)
{
	switch (mode)
	{
	case UI_THEME_MAP_STRIP_ORIGINAL: return "original";
	case UI_THEME_MAP_STRIP_FILMSTRIP: return "filmstrip";
	default: return "inherit";
	}
}

static int parse_map_thumb_str(char const *s)
{
	if (!s || !*s)
		return UI_THEME_MAP_THUMB_INHERIT;
	if (!UI_THEME_STRCASECMP(s, "default"))
		return UI_THEME_MAP_THUMB_DEFAULT;
	if (!UI_THEME_STRCASECMP(s, "original"))
		return UI_THEME_MAP_THUMB_ORIGINAL;
	return UI_THEME_MAP_THUMB_INHERIT;
}

static char const *map_thumb_to_str(int mode)
{
	switch (mode)
	{
	case UI_THEME_MAP_THUMB_DEFAULT: return "default";
	case UI_THEME_MAP_THUMB_ORIGINAL: return "original";
	default: return "inherit";
	}
}

/* ---------- path & string helpers */

static void copy_str(char *dst, unsigned long size, char const *src)
{
	if (!dst || !size)
		return;
	snprintf(dst, (size_t)size, "%s", src ? src : "");
}

static int path_safe_relative(char const *rel)
{
	char const *c = rel;

	if (!rel || !*rel || *rel == '/' || *rel == '\\' || strchr(rel, ':'))
		return 0;
	while (*c)
	{
		size_t len = strcspn(c, "/\\");

		if (len && strspn(c, ". ") == len && !(len == 1 && *c == '.'))
			return 0;
		c += len;
		c += strspn(c, "/\\");
	}
	return 1;
}

static void themes_root_dir(char *out, unsigned long out_size, int create_dirs)
{
	char base[1024];
	char const *root = platform_data_root();

	if (!root || !*root)
	{
		config_folder(base, sizeof(base));
		if (base[0] && (base[strlen(base) - 1] == '/' || base[strlen(base) - 1] == '\\'))
			base[strlen(base) - 1] = 0;
		root = base[0] ? base : ".";
	}
	if (create_dirs)
	{
		char dir[1024];

		snprintf(dir, sizeof(dir), "%s/Faber_data", root);
		posix_make_directory(dir);
		snprintf(dir, sizeof(dir), "%s/Faber_data/themes", root);
		posix_make_directory(dir);
	}
	snprintf(out, (size_t)out_size, "%s/Faber_data/themes", root);
}

static void make_parent_dirs(char const *file_path)
{
	char buf[1200];
	char *p;

	copy_str(buf, sizeof(buf), file_path);
	for (p = buf + 1; *p; p++)
	{
		if (*p == '/' || *p == '\\')
		{
			char saved = *p;
			*p = 0;
			if (buf[0] && !(strlen(buf) == 2 && buf[1] == ':'))
				posix_make_directory(buf);
			*p = saved;
		}
	}
}

static unsigned char *read_disk_file(char const *path, unsigned long *out_size)
{
	FILE *f;
	long len;
	unsigned char *buf;

	if (out_size)
		*out_size = 0;
	f = fopen(path, "rb");
	if (!f)
		return NULL;
	if (fseek(f, 0, SEEK_END) != 0 || (len = ftell(f)) < 0 || fseek(f, 0, SEEK_SET) != 0)
	{
		fclose(f);
		return NULL;
	}
	buf = (unsigned char *)malloc((size_t)len + 1);
	if (!buf)
	{
		fclose(f);
		return NULL;
	}
	if (len > 0 && fread(buf, 1, (size_t)len, f) != (size_t)len)
	{
		free(buf);
		fclose(f);
		return NULL;
	}
	buf[len] = 0;
	fclose(f);
	if (out_size)
		*out_size = (unsigned long)len;
	return buf;
}

static int parse_argb_hex(char const *text, unsigned long *out_argb)
{
	char const *p = text;
	size_t len;
	unsigned long val;
	char *end = NULL;

	if (!p || !*p)
		return 0;
	if (*p == '#')
		p++;
	else if (p[0] == '0' && (p[1] == 'x' || p[1] == 'X'))
		p += 2;
	len = strlen(p);
	if (len != 6 && len != 8)
		return 0;
	val = strtoul(p, &end, 16);
	if (!end || *end)
		return 0;
	if (len == 6)
		val |= 0xFF000000UL;
	*out_argb = val;
	return 1;
}

static int parse_anchor_str(char const *s)
{
	if (!s || !*s)
		return UI_THEME_ANCHOR_UNCHANGED;
	if (!UI_THEME_STRCASECMP(s, "top_left") || !UI_THEME_STRCASECMP(s, "tl"))
		return UI_THEME_ANCHOR_TOP_LEFT;
	if (!UI_THEME_STRCASECMP(s, "top_right") || !UI_THEME_STRCASECMP(s, "tr"))
		return UI_THEME_ANCHOR_TOP_RIGHT;
	if (!UI_THEME_STRCASECMP(s, "bottom_left") || !UI_THEME_STRCASECMP(s, "bl"))
		return UI_THEME_ANCHOR_BOTTOM_LEFT;
	if (!UI_THEME_STRCASECMP(s, "bottom_right") || !UI_THEME_STRCASECMP(s, "br"))
		return UI_THEME_ANCHOR_BOTTOM_RIGHT;
	if (!UI_THEME_STRCASECMP(s, "center") || !UI_THEME_STRCASECMP(s, "c"))
		return UI_THEME_ANCHOR_CENTER;
	return UI_THEME_ANCHOR_UNCHANGED;
}

static char const *anchor_to_str(int anchor)
{
	switch (anchor)
	{
	case UI_THEME_ANCHOR_TOP_LEFT: return "top_left";
	case UI_THEME_ANCHOR_TOP_RIGHT: return "top_right";
	case UI_THEME_ANCHOR_BOTTOM_LEFT: return "bottom_left";
	case UI_THEME_ANCHOR_BOTTOM_RIGHT: return "bottom_right";
	case UI_THEME_ANCHOR_CENTER: return "center";
	default: return "";
	}
}

static long theme_find_by_id(char const *id)
{
	long i;

	if (!id || !*id)
		return 0;
	for (i = 0; i < s_theme_count; i++)
	{
		if (!UI_THEME_STRCASECMP(s_themes[i].id, id))
			return i;
	}
	return -1;
}

static char const *const k_asset_section_names[UI_THEME_SECTION_COUNT] = {
	"bitmaps", "hud", "titles", "social", "forge", "fonts", "cursor"
};

static void normalize_slashes(char *s)
{
	while (s && *s)
	{
		if (*s == '\\')
			*s = '/';
		s++;
	}
}

static void theme_asset_map_add(struct ui_theme_asset_map *map, char const *key, char const *path)
{
	long i;
	struct ui_theme_asset_entry *e;
	char clean_path[192];

	if (!map || !key || !*key || !path || !*path)
		return;
	copy_str(clean_path, sizeof(clean_path), path);
	normalize_slashes(clean_path);
	if (!path_safe_relative(clean_path))
		return;
	for (i = 0; i < map->count; i++)
	{
		if (!UI_THEME_STRCASECMP(map->entries[i].key, key))
		{
			copy_str(map->entries[i].path, sizeof(map->entries[i].path), clean_path);
			return;
		}
	}
	if (map->count >= map->capacity)
	{
		long next_cap = map->capacity ? (map->capacity * 2) : 16;
		struct ui_theme_asset_entry *grown = (struct ui_theme_asset_entry *)realloc(
			map->entries, (size_t)next_cap * sizeof(*grown));
		if (!grown)
			return;
		map->entries = grown;
		map->capacity = next_cap;
	}
	e = &map->entries[map->count++];
	copy_str(e->key, sizeof(e->key), key);
	copy_str(e->path, sizeof(e->path), clean_path);
}

static void theme_free_all_asset_maps(void)
{
	long i;
	int sec;

	for (i = 0; i < s_theme_count; i++)
	{
		for (sec = 0; sec < UI_THEME_SECTION_COUNT; sec++)
		{
			free(s_themes[i].asset_maps[sec].entries);
			s_themes[i].asset_maps[sec].entries = NULL;
			s_themes[i].asset_maps[sec].count = 0;
			s_themes[i].asset_maps[sec].capacity = 0;
		}
	}
}

static void theme_parse_toml(struct ui_theme_info *info, char const *folder_path)
{
	char toml_path[1200];
	unsigned long sz = 0;
	unsigned char *raw;
	toml_result_t res;
	toml_datum_t d;
	toml_datum_t colors;
	static char const *const slot_keys[UI_THEME_COLOR_SLOT_COUNT] = {
		"accent", "panel_fill", "panel_bottom", "text", "selected", "border"
	};
	int s;

	snprintf(toml_path, sizeof(toml_path), "%s/theme.toml", folder_path);
	raw = read_disk_file(toml_path, &sz);
	if (!raw)
		return;
	res = toml_parse((char const *)raw, (int)sz);
	free(raw);
	if (!res.ok)
	{
		platform_log("ui_theme: %s: %s", toml_path, res.errmsg);
		toml_free(res);
		return;
	}
	d = toml_get(res.toptab, "name");
	if (d.type == TOML_STRING && d.u.s[0])
		copy_str(info->name, sizeof(info->name), d.u.s);
	d = toml_get(res.toptab, "author");
	if (d.type == TOML_STRING && d.u.s[0])
		copy_str(info->author, sizeof(info->author), d.u.s);
	d = toml_get(res.toptab, "version");
	if (d.type == TOML_STRING && d.u.s[0])
		copy_str(info->version, sizeof(info->version), d.u.s);
	d = toml_get(res.toptab, "description");
	if (d.type == TOML_STRING && d.u.s[0])
		copy_str(info->description, sizeof(info->description), d.u.s);
	d = toml_get(res.toptab, "inherits");
	if (d.type == TOML_STRING && d.u.s[0])
		copy_str(info->inherits, sizeof(info->inherits), d.u.s);
	d = toml_get(res.toptab, "ui_map");
	if (d.type == TOML_STRING && d.u.s[0])
		copy_str(info->ui_map, sizeof(info->ui_map), d.u.s);
	d = toml_get(res.toptab, "ui_style");
	if (d.type == TOML_STRING && d.u.s[0])
		copy_str(info->ui_style, sizeof(info->ui_style), d.u.s);
	colors = toml_get(res.toptab, "colors");
	if (colors.type == TOML_TABLE)
	{
		for (s = 0; s < UI_THEME_COLOR_SLOT_COUNT; s++)
		{
			toml_datum_t c = toml_get(colors, slot_keys[s]);

			if (c.type == TOML_STRING && parse_argb_hex(c.u.s, &info->colors[s]))
				info->has_colors[s] = 1;
		}
	}
	for (s = 0; s < UI_THEME_SECTION_COUNT; s++)
	{
		toml_datum_t tbl = toml_get(res.toptab, k_asset_section_names[s]);
		int32_t i;

		if (tbl.type != TOML_TABLE)
			continue;
		for (i = 0; i < tbl.u.tab.size; i++)
		{
			char const *k = tbl.u.tab.key[i];
			toml_datum_t val = tbl.u.tab.value[i];

			if (k && *k && val.type == TOML_STRING && val.u.s && val.u.s[0])
				theme_asset_map_add(&info->asset_maps[s], k, val.u.s);
		}
	}
	{
		toml_datum_t ml = toml_get(res.toptab, "menu_layouts");

		if (ml.type == TOML_TABLE)
		{
			toml_datum_t v;

			for (s = 0; s < UI_THEME_LAYOUT_SLOT_COUNT; s++)
			{
				v = toml_get(ml, k_menu_layout_keys[s]);
				if (v.type == TOML_STRING && v.u.s[0])
					info->menu_layouts[s] = parse_layout_mode_str(v.u.s);
			}
			v = toml_get(ml, "map_selection_layout");
			if (v.type == TOML_STRING && v.u.s[0])
				info->map_selection_layout = parse_map_strip_str(v.u.s);
			v = toml_get(ml, "map_thumbnail_style");
			if (v.type == TOML_STRING && v.u.s[0])
				info->map_thumbnail_style = parse_map_thumb_str(v.u.s);
		}
	}
	toml_free(res);
}

/* ---------- discovery */

void ui_theme_scan(void)
{
	char root[1024];
	void *dir;
	char entry[256];

	theme_free_all_asset_maps();
	s_theme_count = 0;
	memset(s_themes, 0, sizeof(s_themes));

	/* Entry 0 is always built-in default */
	copy_str(s_themes[0].id, sizeof(s_themes[0].id), "default");
	copy_str(s_themes[0].name, sizeof(s_themes[0].name), "DEFAULT (FABERCE)");
	copy_str(s_themes[0].author, sizeof(s_themes[0].author), "FaberCE");
	copy_str(s_themes[0].version, sizeof(s_themes[0].version), "1.0");
	copy_str(s_themes[0].description, sizeof(s_themes[0].description),
		"Built-in FaberCE PC menus, high-res HUD redraws, and Overpass fonts.");
	s_theme_count = 1;

	themes_root_dir(root, sizeof(root), 0);
	dir = posix_directory_open(root);
	if (!dir)
		return;
	while (s_theme_count < UI_THEME_MAX_THEMES && posix_directory_next(dir, entry, sizeof(entry)))
	{
		char folder_path[1200];
		struct posix_file_information info;
		struct ui_theme_info *t;

		if (entry[0] == '.')
			continue;
		if (!UI_THEME_STRCASECMP(entry, "default"))
			continue;
		if (strlen(entry) >= UI_THEME_ID_MAX)
			continue;
		snprintf(folder_path, sizeof(folder_path), "%s/%s", root, entry);
		if (posix_stat(folder_path, &info) != 0 || !(info.flags & _posix_file_is_directory))
			continue;
		t = &s_themes[s_theme_count++];
		copy_str(t->id, sizeof(t->id), entry);
		copy_str(t->name, sizeof(t->name), entry);
		copy_str(t->author, sizeof(t->author), "User");
		copy_str(t->version, sizeof(t->version), "1.0");
		copy_str(t->description, sizeof(t->description), "Custom UI/HUD theme folder.");
		copy_str(t->inherits, sizeof(t->inherits), "default");
		theme_parse_toml(t, folder_path);
	}
	posix_directory_close(dir);
}

static void trigger_snapshot_mtime(void)
{
	char root[1024];
	char trig[1200];
	struct posix_file_information info;

	themes_root_dir(root, sizeof(root), 0);
	snprintf(trig, sizeof(trig), "%s/.reload_trigger", root);
	s_trigger_seen = 1;
	if (posix_stat(trig, &info) == 0)
	{
		s_trigger_last_mtime_sec = info.modification_seconds;
		s_trigger_last_mtime_nsec = info.modification_nanoseconds;
	}
	else
	{
		s_trigger_last_mtime_sec = 0;
		s_trigger_last_mtime_nsec = 0;
	}
}

void ui_theme_init(void)
{
	if (s_initialized)
		return;
	s_initialized = 1;
	ui_theme_scan();
	ui_theme_hud_reload();
	ui_theme_overlays_reload();
	ui_theme_menu_edits_reload();
	ui_theme_map_cards_reload();
	ui_theme_menu_layouts_reload();
	trigger_snapshot_mtime();
}

long ui_theme_count(void)
{
	if (!s_initialized)
		ui_theme_init();
	return s_theme_count;
}

char const *ui_theme_id(long index)
{
	if (!s_initialized)
		ui_theme_init();
	return (index >= 0 && index < s_theme_count) ? s_themes[index].id : "default";
}

char const *ui_theme_name(long index)
{
	if (!s_initialized)
		ui_theme_init();
	return (index >= 0 && index < s_theme_count) ? s_themes[index].name : "DEFAULT";
}

char const *ui_theme_author(long index)
{
	if (!s_initialized)
		ui_theme_init();
	return (index >= 0 && index < s_theme_count) ? s_themes[index].author : "";
}

char const *ui_theme_version(long index)
{
	if (!s_initialized)
		ui_theme_init();
	return (index >= 0 && index < s_theme_count) ? s_themes[index].version : "";
}

char const *ui_theme_description(long index)
{
	if (!s_initialized)
		ui_theme_init();
	return (index >= 0 && index < s_theme_count) ? s_themes[index].description : "";
}

char const *ui_theme_inherits(long index)
{
	if (!s_initialized)
		ui_theme_init();
	return (index >= 0 && index < s_theme_count) ? s_themes[index].inherits : "";
}

char const *ui_theme_active_id(void)
{
	char const *cfg;

	if (!s_initialized)
		ui_theme_init();
	cfg = config_string("display.ui_theme");
	if (!cfg || !*cfg || !UI_THEME_STRCASECMP(cfg, "default"))
		return "default";
	return cfg;
}

int ui_theme_is_default_active(void)
{
	return UI_THEME_STRCASECMP(ui_theme_active_id(), "default") == 0;
}

/* ---------- layered file resolution */

int ui_theme_resolve_file(char const *rel_path, char *out_path, unsigned long out_size)
{
	char root[1024];
	char cur_id[UI_THEME_ID_MAX];
	int hop;

	if (!s_initialized)
		ui_theme_init();
	if (!path_safe_relative(rel_path) || !out_path || !out_size)
		return 0;
	copy_str(cur_id, sizeof(cur_id), ui_theme_active_id());
	if (!UI_THEME_STRCASECMP(cur_id, "default"))
		return 0;
	themes_root_dir(root, sizeof(root), 0);
	for (hop = 0; hop < 4 && cur_id[0] && UI_THEME_STRCASECMP(cur_id, "default"); hop++)
	{
		char candidate[1200];
		struct posix_file_information info;
		long idx;

		snprintf(candidate, sizeof(candidate), "%s/%s/%s", root, cur_id, rel_path);
		if (posix_stat(candidate, &info) == 0 && !(info.flags & _posix_file_is_directory))
		{
			copy_str(out_path, out_size, candidate);
			return 1;
		}
		idx = theme_find_by_id(cur_id);
		if (idx < 0 || !s_themes[idx].inherits[0] || !UI_THEME_STRCASECMP(s_themes[idx].inherits, cur_id))
			break;
		copy_str(cur_id, sizeof(cur_id), s_themes[idx].inherits);
	}
	return 0;
}

unsigned char *ui_theme_read_file(char const *rel_path, unsigned long *out_size)
{
	char path[1200];

	if (out_size)
		*out_size = 0;
	if (!ui_theme_resolve_file(rel_path, path, sizeof(path)))
		return NULL;
	return read_disk_file(path, out_size);
}

int ui_theme_write_file(char const *rel_path, void const *data, unsigned long size)
{
	char root[1024];
	char full[1200];
	char id[UI_THEME_ID_MAX];
	FILE *f;

	if (!path_safe_relative(rel_path))
		return 0;
	if (!ui_theme_ensure_editable_active(id, sizeof(id)))
		return 0;
	themes_root_dir(root, sizeof(root), 1);
	snprintf(full, sizeof(full), "%s/%s/%s", root, id, rel_path);
	make_parent_dirs(full);
	f = fopen(full, "wb");
	if (!f)
		return 0;
	if (size > 0 && fwrite(data, 1, (size_t)size, f) != (size_t)size)
	{
		fclose(f);
		return 0;
	}
	fclose(f);
	return 1;
}

int ui_theme_ensure_editable_active(char *out_id, unsigned long out_size)
{
	char const *cur = ui_theme_active_id();
	char root[1024];
	char dir[1200];
	char toml_path[1200];
	FILE *f;

	if (UI_THEME_STRCASECMP(cur, "default") != 0)
	{
		themes_root_dir(root, sizeof(root), 1);
		snprintf(dir, sizeof(dir), "%s/%s", root, cur);
		posix_make_directory(dir);
		if (out_id && out_size)
			copy_str(out_id, out_size, cur);
		return 1;
	}
	themes_root_dir(root, sizeof(root), 1);
	snprintf(dir, sizeof(dir), "%s/custom_ui", root);
	posix_make_directory(dir);
	snprintf(toml_path, sizeof(toml_path), "%s/theme.toml", dir);
	f = fopen(toml_path, "rb");
	if (f)
	{
		fclose(f);
	}
	else
	{
		f = fopen(toml_path, "wb");
		if (f)
		{
			fprintf(f,
				"name = \"Custom UI\"\n"
				"id = \"custom_ui\"\n"
				"author = \"Player\"\n"
				"version = \"1.0\"\n"
				"inherits = \"default\"\n"
				"description = \"Customized UI & HUD layout\"\n");
			fclose(f);
		}
	}
	config_write("display.ui_theme", "custom_ui");
	ui_theme_scan();
	if (out_id && out_size)
		copy_str(out_id, out_size, "custom_ui");
	return 1;
}

int ui_theme_color_override(int slot, unsigned long *out_argb)
{
	char cur_id[UI_THEME_ID_MAX];
	int hop;

	if (!s_initialized)
		ui_theme_init();
	if (slot < 0 || slot >= UI_THEME_COLOR_SLOT_COUNT || !out_argb)
		return 0;
	copy_str(cur_id, sizeof(cur_id), ui_theme_active_id());
	if (!UI_THEME_STRCASECMP(cur_id, "default"))
		return 0;
	for (hop = 0; hop < 4 && cur_id[0] && UI_THEME_STRCASECMP(cur_id, "default"); hop++)
	{
		long idx = theme_find_by_id(cur_id);

		if (idx < 0)
			break;
		if (s_themes[idx].has_colors[slot])
		{
			*out_argb = s_themes[idx].colors[slot];
			return 1;
		}
		if (!s_themes[idx].inherits[0] || !UI_THEME_STRCASECMP(s_themes[idx].inherits, cur_id))
			break;
		copy_str(cur_id, sizeof(cur_id), s_themes[idx].inherits);
	}
	return 0;
}

int ui_theme_asset_map_lookup(int section, char const *key, char *out_rel_path, unsigned long out_size)
{
	char cur_id[UI_THEME_ID_MAX];
	int hop;

	if (!s_initialized)
		ui_theme_init();
	if (section < 0 || section >= UI_THEME_SECTION_COUNT || !key || !*key || !out_rel_path || !out_size)
		return 0;
	copy_str(cur_id, sizeof(cur_id), ui_theme_active_id());
	if (!UI_THEME_STRCASECMP(cur_id, "default"))
		return 0;
	for (hop = 0; hop < 4 && cur_id[0] && UI_THEME_STRCASECMP(cur_id, "default"); hop++)
	{
		long idx = theme_find_by_id(cur_id);
		long i;

		if (idx < 0)
			break;
		for (i = 0; i < s_themes[idx].asset_maps[section].count; i++)
		{
			if (!UI_THEME_STRCASECMP(s_themes[idx].asset_maps[section].entries[i].key, key))
			{
				copy_str(out_rel_path, out_size, s_themes[idx].asset_maps[section].entries[i].path);
				return 1;
			}
		}
		if (!s_themes[idx].inherits[0] || !UI_THEME_STRCASECMP(s_themes[idx].inherits, cur_id))
			break;
		copy_str(cur_id, sizeof(cur_id), s_themes[idx].inherits);
	}
	return 0;
}

long ui_theme_asset_map_count(int section)
{
	long idx;

	if (!s_initialized)
		ui_theme_init();
	if (section < 0 || section >= UI_THEME_SECTION_COUNT)
		return 0;
	idx = theme_find_by_id(ui_theme_active_id());
	if (idx <= 0)
		return 0;
	return s_themes[idx].asset_maps[section].count;
}

int ui_theme_asset_map_get(int section, long index, char *out_key, unsigned long key_size,
	char *out_rel_path, unsigned long path_size)
{
	long idx;

	if (!s_initialized)
		ui_theme_init();
	if (section < 0 || section >= UI_THEME_SECTION_COUNT || index < 0)
		return 0;
	idx = theme_find_by_id(ui_theme_active_id());
	if (idx <= 0 || index >= s_themes[idx].asset_maps[section].count)
		return 0;
	if (out_key && key_size)
		copy_str(out_key, key_size, s_themes[idx].asset_maps[section].entries[index].key);
	if (out_rel_path && path_size)
		copy_str(out_rel_path, path_size, s_themes[idx].asset_maps[section].entries[index].path);
	return 1;
}

static int write_text_file(char const *path, char const *text)
{
	FILE *f;

	make_parent_dirs(path);
	f = fopen(path, "wb");
	if (!f)
		return 0;
	fwrite(text, 1, strlen(text), f);
	fclose(f);
	return 1;
}

static int write_binary_file(char const *path, void const *data, unsigned long size)
{
	FILE *f;
	size_t written;

	if (!path || !data || !size)
		return 0;
	make_parent_dirs(path);
	f = fopen(path, "wb");
	if (!f)
		return 0;
	written = fwrite(data, 1, (size_t)size, f);
	fclose(f);
	return written == (size_t)size;
}

static int copy_disk_file_to(char const *src_path, char const *dst_path)
{
	unsigned long sz = 0;
	unsigned char *raw = read_disk_file(src_path, &sz);
	int ok = 0;

	if (raw && sz > 0)
		ok = write_binary_file(dst_path, raw, sz);
	free(raw);
	return ok;
}

struct ui_strbuf
{
	char *data;
	size_t len;
	size_t cap;
};

static void sb_append_raw(struct ui_strbuf *sb, char const *s, size_t add_len)
{
	if (!sb || !s || !add_len)
		return;
	if (sb->len + add_len + 1 > sb->cap)
	{
		size_t next_cap = sb->cap ? sb->cap * 2 : 16384;
		char *grown;

		while (next_cap < sb->len + add_len + 1)
			next_cap *= 2;
		grown = (char *)realloc(sb->data, next_cap);
		if (!grown)
			return;
		sb->data = grown;
		sb->cap = next_cap;
	}
	memcpy(sb->data + sb->len, s, add_len);
	sb->len += add_len;
	sb->data[sb->len] = '\0';
}

static void sb_appendf(struct ui_strbuf *sb, char const *fmt, ...)
{
	char tmp[1024];
	va_list ap;
	int n;

	va_start(ap, fmt);
	n = vsnprintf(tmp, sizeof(tmp), fmt, ap);
	va_end(ap);
	if (n > 0)
	{
		size_t add = (size_t)n < sizeof(tmp) ? (size_t)n : sizeof(tmp) - 1;
		sb_append_raw(sb, tmp, add);
	}
}

static int contains_ci(char const *haystack, char const *needle)
{
	size_t hlen, nlen, i;

	if (!haystack || !needle || !*needle)
		return 0;
	hlen = strlen(haystack);
	nlen = strlen(needle);
	if (nlen > hlen)
		return 0;
	for (i = 0; i <= hlen - nlen; i++)
	{
		size_t k;
		for (k = 0; k < nlen; k++)
		{
			if (tolower((unsigned char)haystack[i + k]) != tolower((unsigned char)needle[k]))
				break;
		}
		if (k == nlen)
			return 1;
	}
	return 0;
}

struct ui_skull_export_meta
{
	char const *key;
	char const *title;
	char const *category;
};

static struct ui_skull_export_meta const k_skull_export_meta[40] = {
	{ "anger",                "ANGER",                "Gold / Difficulty" },
	{ "armistice",            "ARMISTICE",            "Silver / Mechanics" },
	{ "assassins",            "ASSASSINS",            "Gold / Difficulty" },
	{ "bandanna",             "BANDANNA",             "Silver / Fun" },
	{ "black_eye",            "BLACK EYE",            "Gold / Difficulty" },
	{ "blind",                "BLIND",                "Gold / Difficulty" },
	{ "boom",                 "BOOM",                 "Silver / Fun" },
	{ "catch",                "CATCH",                "Gold / Difficulty" },
	{ "confetti_party",       "CONFETTI PARTY",       "Silver / Fun" },
	{ "efficient",            "EFFICIENT",            "Silver / Mechanics" },
	{ "envy",                 "ENVY",                 "Silver / Mechanics" },
	{ "eye_patch",            "EYE PATCH",            "Gold / Difficulty" },
	{ "famine",               "FAMINE",               "Gold / Difficulty" },
	{ "floor_is_lava",        "FLOOR IS LAVA",        "Silver / Fun" },
	{ "fog",                  "FOG",                  "Gold / Difficulty" },
	{ "foreign",              "FOREIGN",              "Gold / Difficulty" },
	{ "ghost",                "GHOST",                "Gold / Difficulty" },
	{ "give_and_take",        "GIVE AND TAKE",        "Silver / Mechanics" },
	{ "grunt_birthday_party", "GRUNT BIRTHDAY PARTY", "Silver / Fun" },
	{ "grunt_funeral",        "GRUNT FUNERAL",        "Silver / Fun" },
	{ "iron",                 "IRON",                 "Gold / Difficulty" },
	{ "johnny_ammo",          "JOHNNY AMMO",          "Silver / Mechanics" },
	{ "leadhead",             "LEADHEAD",             "Silver / Fun" },
	{ "m_rating",             "M RATING",             "Silver / Fun" },
	{ "malfunction",          "MALFUNCTION",          "Gold / Difficulty" },
	{ "mythic",               "MYTHIC",               "Gold / Difficulty" },
	{ "need_glasses",         "NEED GLASSES",         "Gold / Difficulty" },
	{ "outbreak",             "OUTBREAK",             "Gold / Flood" },
	{ "pinata",               "PINATA",               "Silver / Fun" },
	{ "protected",            "PROTECTED",            "Gold / Difficulty" },
	{ "recession",            "RECESSION",            "Gold / Difficulty" },
	{ "rip_and_tear",         "RIP AND TEAR",         "Silver / Mechanics" },
	{ "scarab",               "SCARAB",               "Silver / Fun" },
	{ "sputnik",              "SPUTNIK",              "Silver / Fun" },
	{ "streaking",            "STREAKING",            "Silver / Mechanics" },
	{ "swarm",                "SWARM",                "Silver / Mechanics" },
	{ "thats_just_wrong",     "THATS JUST WRONG",     "Gold / Difficulty" },
	{ "thunderstorm",         "THUNDERSTORM",         "Gold / Difficulty" },
	{ "tough_luck",           "TOUGH LUCK",           "Gold / Difficulty" },
	{ "woe_is_me",            "WOE IS ME",            "Gold / Difficulty" },
};

static int parse_skull_variant_path(char const *emb_path, char *out_rel, size_t out_cap)
{
	char const *prefix = "ce/port/skulls/";
	char const *rest;
	char const *sub = NULL;
	char const *suffix = "";
	long idx = -1;

	if (!emb_path || strncmp(emb_path, prefix, strlen(prefix)) != 0)
		return 0;
	rest = emb_path + strlen(prefix);
	if (sscanf(rest, "icons_on__%ld.png", &idx) == 1 && idx >= 0 && idx < 40)
	{
		sub = "icons_on";
		suffix = "_on";
	}
	else if (sscanf(rest, "large_on__%ld.png", &idx) == 1 && idx >= 0 && idx < 40)
	{
		sub = "large_on";
		suffix = "_large_on";
	}
	else if (sscanf(rest, "large__%ld.png", &idx) == 1 && idx >= 0 && idx < 40)
	{
		sub = "large_off";
		suffix = "_large";
	}
	else if (sscanf(rest, "icons__%ld.png", &idx) == 1)
	{
		if (idx >= 0 && idx < 40)
		{
			sub = "icons_off";
			suffix = "";
		}
		else if (idx >= 40 && idx <= 42)
		{
			static char const *const k_hud_ov[3] = {
				"40_hud_frame_unlocked.png",
				"41_hud_frame_locked.png",
				"42_hud_active_ring.png"
			};
			snprintf(out_rel, out_cap, "04_medals_skulls_and_icons/skulls/hud_overlays/%s", k_hud_ov[idx - 40]);
			return 1;
		}
	}
	if (!sub || idx < 0 || idx >= 40)
		return 0;
	snprintf(out_rel, out_cap, "04_medals_skulls_and_icons/skulls/%s/%02ld_%s%s.png",
		sub, idx, k_skull_export_meta[idx].key, suffix);
	return 1;
}

static void ui_theme_ensure_skull_dirs_and_guide(char const *theme_dir, int overwrite_guide)
{
	static char const *const k_skull_dirs[6] = {
		"04_medals_skulls_and_icons/skulls",
		"04_medals_skulls_and_icons/skulls/icons_off",
		"04_medals_skulls_and_icons/skulls/icons_on",
		"04_medals_skulls_and_icons/skulls/large_off",
		"04_medals_skulls_and_icons/skulls/large_on",
		"04_medals_skulls_and_icons/skulls/hud_overlays"
	};
	char path[1200];
	struct posix_file_information st;
	struct ui_strbuf sb = { NULL, 0, 0 };
	int i;

	for (i = 0; i < 6; i++)
	{
		snprintf(path, sizeof(path), "%s/%s", theme_dir, k_skull_dirs[i]);
		posix_make_directory(path);
	}
	snprintf(path, sizeof(path), "%s/04_medals_skulls_and_icons/skulls/SKULL_LIST.txt", theme_dir);
	if (!overwrite_guide && posix_stat(path, &st) == 0)
		return;

	sb_appendf(&sb,
		"FaberCE Skull Reference List (40 Skulls + 3 HUD Overlays)\n"
		"==========================================================\n"
		"Folders inside 04_medals_skulls_and_icons/skulls/:\n"
		"  icons_off/     96x96 RGBA grid & HUD base icons (unlit/OFF)\n"
		"  icons_on/      96x96 RGBA active skull icons (lit eyes/ON)\n"
		"  large_off/     256x256 RGBA showcase art (OFF)\n"
		"  large_on/      256x256 RGBA showcase art (ON)\n"
		"  hud_overlays/  96x96 HUD frame & active-ring badges (40..42)\n\n"
		"Index | Key                   | Title                 | Category\n"
		"------+-----------------------+-----------------------+--------------------\n");
	for (i = 0; i < 40; i++)
	{
		sb_appendf(&sb, "%02d    | %-21s | %-21s | %s\n",
			i, k_skull_export_meta[i].key, k_skull_export_meta[i].title, k_skull_export_meta[i].category);
	}
	if (sb.data)
		write_text_file(path, sb.data);
	free(sb.data);
}

static void menu_png_category_rel(char const *emb_path, char *out_rel, size_t out_cap)
{
	char const *cat = "03_menu_screens_and_maps";
	char const *trimmed = emb_path;
	char flat[220];
	size_t i = 0;

	if (parse_skull_variant_path(emb_path, out_rel, out_cap))
		return;

	if (contains_ci(emb_path, "halo_logo") || contains_ci(emb_path, "header_") ||
		contains_ci(emb_path, "title") || contains_ci(emb_path, "faber"))
	{
		cat = "01_logos_and_headers";
	}
	else if (!strncmp(emb_path, "ce/shell/bitmaps/", 17) ||
		!strncmp(emb_path, "ce/port/bitmaps/", 16) ||
		!strncmp(emb_path, "ce/port/pause/", 14))
	{
		cat = "02_buttons_and_panels";
	}
	else if (!strncmp(emb_path, "ce/port/medals/", 15) ||
		!strncmp(emb_path, "ce/port/skulls/", 15) ||
		!strncmp(emb_path, "ce/port/mods/", 13) ||
		!strncmp(emb_path, "ce/port/hints/", 14) ||
		!strncmp(emb_path, "ce/port/voice/", 14) ||
		!strncmp(emb_path, "ce/port/records/", 16) ||
		contains_ci(emb_path, "blank__0.png"))
	{
		cat = "04_medals_skulls_and_icons";
	}

	if (!strncmp(trimmed, "ce/shell/", 9))
		trimmed += 9;
	else if (!strncmp(trimmed, "ce/port/", 8))
		trimmed += 8;
	while (*trimmed && i + 1 < sizeof(flat))
	{
		char ch = *trimmed++;
		flat[i++] = (ch == '/' || ch == '\\') ? '_' : ch;
	}
	flat[i] = '\0';
	snprintf(out_rel, out_cap, "%s/%s", cat, flat);
}

static int is_editable_menu_title_asset(struct hud_hires_embedded const *e)
{
	if (!e || !e->title || e->sprites || e->contexts || !e->png || !e->png_size || !e->name)
		return 0;
	if (contains_ci(e->name, "butn") || contains_ci(e->name, "button") ||
		contains_ci(e->name, "controller") || contains_ci(e->name, "xbox_") ||
		contains_ci(e->name, "ps_") || contains_ci(e->name, "switch_") ||
		contains_ci(e->name, "key_") || contains_ci(e->name, "dpad") ||
		contains_ci(e->name, "stick"))
		return 0;
	return 1;
}

static void export_forge_dir_rec(struct ui_strbuf *toml_forge, char const *src_base,
	char const *dst_base, char const *sub_rel, int depth, long *exported)
{
	char src_dir[1200];
	void *dir;
	char entry[256];

	if (depth > 3)
		return;
	if (sub_rel && sub_rel[0])
		snprintf(src_dir, sizeof(src_dir), "%s/%s", src_base, sub_rel);
	else
		snprintf(src_dir, sizeof(src_dir), "%s", src_base);
	dir = posix_directory_open(src_dir);
	if (!dir)
		return;
	while (posix_directory_next(dir, entry, sizeof(entry)))
	{
		char rel[512];
		char src_item[1200];
		char dst_item[1200];
		struct posix_file_information info;
		size_t len;

		if (entry[0] == '.')
			continue;
		if (sub_rel && sub_rel[0])
			snprintf(rel, sizeof(rel), "%s/%s", sub_rel, entry);
		else
			snprintf(rel, sizeof(rel), "%s", entry);
		if (!UI_THEME_STRCASECMP(rel, "social") || !strncmp(rel, "social/", 7))
			continue;
		snprintf(src_item, sizeof(src_item), "%s/%s", src_base, rel);
		if (posix_stat(src_item, &info) != 0)
			continue;
		if (info.flags & _posix_file_is_directory)
		{
			export_forge_dir_rec(toml_forge, src_base, dst_base, rel, depth + 1, exported);
			continue;
		}
		len = strlen(entry);
		if (len > 4 && (!UI_THEME_STRCASECMP(entry + len - 4, ".png") ||
			!UI_THEME_STRCASECMP(entry + len - 4, ".xml")))
		{
			snprintf(dst_item, sizeof(dst_item), "%s/07_forge_ui/%s", dst_base, rel);
			if (copy_disk_file_to(src_item, dst_item))
			{
				sb_appendf(toml_forge, "\"%s\" = \"07_forge_ui/%s\"\n", rel, rel);
				(*exported)++;
			}
		}
	}
	posix_directory_close(dir);
}

static long ui_theme_populate_full_pack(char const *theme_dir, char const *theme_id,
	char const *display_name, char const *description)
{
	char path[1200];
	char faber_ui_root[1200];
	char const *data_root = platform_data_root();
	struct ui_strbuf toml = { NULL, 0, 0 };
	struct ui_strbuf forge_sec = { NULL, 0, 0 };
	unsigned int i;
	long exported = 0;
	static char const *const social_slots[9] = {
		"panel_header", "panel_plain", "drawer_right",
		"side_tab_normal", "side_tab_focus",
		"pill_normal", "pill_active",
		"btn_normal", "btn_focus"
	};

	posix_make_directory(theme_dir);
	for (i = 0; i < 9; i++)
	{
		static char const *const dirs[9] = {
			"01_logos_and_headers", "02_buttons_and_panels", "03_menu_screens_and_maps",
			"04_medals_skulls_and_icons", "05_hud", "06_social_drawer",
			"07_forge_ui", "07_forge_ui/radial", "08_fonts_and_cursor"
		};
		snprintf(path, sizeof(path), "%s/%s", theme_dir, dirs[i]);
		posix_make_directory(path);
	}
	ui_theme_ensure_skull_dirs_and_guide(theme_dir, 1);

	sb_appendf(&toml,
		"# FaberCE Theme Pack Manifest (Update-Proof Asset Map)\n"
		"# -----------------------------------------------------\n"
		"# Quick Guide:\n"
		"#   1. Edit any PNG inside the numbered folders 01_ through 08_ directly (no .map editing needed),\n"
		"#      OR change any \"path\" below to point to your own custom PNG / TTF file in this theme folder.\n"
		"#   2. Comment out (#) or delete a line to fall back cleanly to FaberCE's default asset.\n"
		"#   3. Press [F8] in-game to hot-reload your changes immediately, or [F7] to move/resize/align widgets.\n"
		"#   4. Menu buttons (CAMPAIGN, MULTIPLAYER, SETTINGS, etc.) are PNG bitmaps in 02_buttons_and_panels/;\n"
		"#      [fonts] affects settings rows, help descriptions, titles rendered as text, chat, and HUD text.\n\n"
		"name = \"%s\"\n"
		"id = \"%s\"\n"
		"author = \"Player\"\n"
		"version = \"1.0\"\n"
		"inherits = \"default\"\n"
		"description = \"%s\"\n"
		"# Optional: link a custom main-menu UI map to auto-load with this theme\n"
		"# (reference a map in custom_maps/ or maps/, or drop a .map file inside this theme folder):\n"
		"# ui_map = \"custom_maps/my_ui\"\n"
		"# ui_style = \"opence\"  # auto | opence | map\n\n"
		"[colors]\n"
		"# Uncomment and edit hex #AARRGGBB values to customize UI chrome colors:\n"
		"# accent = \"#FF2896FF\"\n"
		"# panel_fill = \"#BF0A2649\"\n"
		"# panel_bottom = \"#BF050D1C\"\n"
		"# text = \"#FF2896FF\"\n"
		"# selected = \"#FFFFFFFF\"\n"
		"# border = \"#FF2896FF\"\n\n"
		"[menu_layouts]\n"
		"# Per-menu overrides: \"inherit\" (use global display.ui_layout), \"classic\", or \"modern\":\n"
		"# server_browser = \"inherit\"\n"
		"# lobby = \"inherit\"\n"
		"# map_vote = \"inherit\"\n"
		"# map_selection = \"inherit\"\n"
		"# video_settings = \"inherit\"\n"
		"# map_selection_layout = \"inherit\"  # inherit | original | filmstrip\n"
		"# map_thumbnail_style = \"inherit\"   # inherit | default | original\n\n",
		display_name, theme_id, description);

	/* [cursor] */
	sb_appendf(&toml, "[cursor]\n");
#if !defined(HALO_ANDROID) && !defined(HALO_WEB) && !defined(HALO_GLES)
	if (platform_menu_cursor_size > 0)
	{
		snprintf(path, sizeof(path), "%s/08_fonts_and_cursor/menu_cursor.png", theme_dir);
		if (write_binary_file(path, platform_menu_cursor, (unsigned long)platform_menu_cursor_size))
		{
			sb_appendf(&toml, "menu_cursor = \"08_fonts_and_cursor/menu_cursor.png\"\n");
			exported++;
		}
	}
#endif

	/* [fonts] */
	sb_appendf(&toml,
		"\n[fonts]\n"
		"# Assign any .ttf file inside 08_fonts_and_cursor/ to Halo UI font slots:\n");
	{
		char const *exported_fonts[16];
		long exported_font_count = 0;

		for (i = 0; i < text_hires_embedded_count; i++)
		{
			struct text_hires_embedded const *fe = &text_hires_embedded[i];
			long k;
			int already = 0;

			if (!fe->file || !fe->data || !fe->size)
				continue;
			for (k = 0; k < exported_font_count; k++)
			{
				if (!UI_THEME_STRCASECMP(exported_fonts[k], fe->file))
				{
					already = 1;
					break;
				}
			}
			if (!already && exported_font_count < 16)
			{
				exported_fonts[exported_font_count++] = fe->file;
				snprintf(path, sizeof(path), "%s/08_fonts_and_cursor/%s", theme_dir, fe->file);
				if (write_binary_file(path, fe->data, (unsigned long)fe->size))
					exported++;
			}
			if (fe->tag && fe->file)
			{
				if (!UI_THEME_STRCASECMP(fe->tag, "ui\\large_ui"))
					sb_appendf(&toml, "large_ui = \"08_fonts_and_cursor/%s\"\n", fe->file);
				else if (!UI_THEME_STRCASECMP(fe->tag, "ui\\small_ui"))
					sb_appendf(&toml, "small_ui = \"08_fonts_and_cursor/%s\"\n", fe->file);
				else if (!UI_THEME_STRCASECMP(fe->tag, "ui\\interstate"))
					sb_appendf(&toml, "interstate = \"08_fonts_and_cursor/%s\"\n", fe->file);
				else if (!UI_THEME_STRCASECMP(fe->tag, "ui\\terminal"))
					sb_appendf(&toml, "terminal = \"08_fonts_and_cursor/%s\"\n", fe->file);
				else if (!UI_THEME_STRCASECMP(fe->tag, "ui\\gamespy"))
					sb_appendf(&toml, "gamespy = \"08_fonts_and_cursor/%s\"\n", fe->file);
			}
		}
	}
	snprintf(path, sizeof(path), "%s/08_fonts_and_cursor/fonts.json", theme_dir);
	write_text_file(path,
		"{\n"
		"  \"fonts\": [\n"
		"    { \"tag\": \"ui\\\\large_ui\", \"file\": \"Overpass-900.ttf\" },\n"
		"    { \"tag\": \"ui\\\\interstate\", \"file\": \"Overpass-900.ttf\" },\n"
		"    { \"tag\": \"ui\\\\small_ui\", \"file\": \"Overpass-750.ttf\" }\n"
		"  ]\n"
		"}\n");
	exported++;

	/* [bitmaps] — all embedded menu PNGs categorized into 01_..04_, NEVER raw XMLs */
	sb_appendf(&toml,
		"\n[bitmaps]\n"
		"# All menu PNGs mapped by internal menu asset key -> category file.\n");
	for (i = 0; i < menu_files_embedded_count; i++)
	{
		const struct menu_file_embedded *emb = &menu_files_embedded[i];
		size_t plen;
		char rel_cat[256];

		if (!emb->path || !emb->data || !emb->size)
			continue;
		plen = strlen(emb->path);
		if (plen <= 4 || UI_THEME_STRCASECMP(emb->path + plen - 4, ".png") != 0)
			continue;
		menu_png_category_rel(emb->path, rel_cat, sizeof(rel_cat));
		snprintf(path, sizeof(path), "%s/%s", theme_dir, rel_cat);
		if (write_binary_file(path, emb->data, (unsigned long)emb->size))
		{
			sb_appendf(&toml, "\"%s\" = \"%s\"\n", emb->path, rel_cat);
			exported++;
		}
	}

	/* [titles] — high-res menu header/title bitmap redraws */
	sb_appendf(&toml,
		"\n[titles]\n"
		"# High-res title/header bitmap redraws in 01_logos_and_headers/.\n");
	{
		char const **seen_names = (char const **)calloc(hud_hires_embedded_count + 1, sizeof(char const *));
		long seen_count = 0;

		for (i = 0; i < hud_hires_embedded_count; i++)
		{
			struct hud_hires_embedded const *he = &hud_hires_embedded[i];
			long k;
			int dup = 0;

			if (!is_editable_menu_title_asset(he))
				continue;
			for (k = 0; k < seen_count; k++)
			{
				if (!UI_THEME_STRCASECMP(seen_names[k], he->name))
				{
					dup = 1;
					break;
				}
			}
			if (dup)
				continue;
			if (seen_names)
				seen_names[seen_count++] = he->name;
			snprintf(path, sizeof(path), "%s/01_logos_and_headers/title_%s.png", theme_dir, he->name);
			if (write_binary_file(path, he->png, (unsigned long)he->png_size))
			{
				sb_appendf(&toml, "\"%s\" = \"01_logos_and_headers/title_%s.png\"\n", he->name, he->name);
				exported++;
			}
		}
		free((void *)seen_names);
	}

	/* [hud] — high-res HUD redraws (meters, reticles, scopes, radar, blips) */
	sb_appendf(&toml,
		"\n[hud]\n"
		"# High-res in-game HUD sheets (reticles, scopes, shields, health, motion sensor) in 05_hud/.\n");
	{
		char const **seen_names = (char const **)calloc(hud_hires_embedded_count + 1, sizeof(char const *));
		long seen_count = 0;

		for (i = 0; i < hud_hires_embedded_count; i++)
		{
			struct hud_hires_embedded const *he = &hud_hires_embedded[i];
			long k;
			int dup = 0;

			if (he->title || !he->name || !he->name[0] || !he->png || !he->png_size)
				continue;
			for (k = 0; k < seen_count; k++)
			{
				if (!UI_THEME_STRCASECMP(seen_names[k], he->name))
				{
					dup = 1;
					break;
				}
			}
			if (dup)
				continue;
			if (seen_names)
				seen_names[seen_count++] = he->name;
			snprintf(path, sizeof(path), "%s/05_hud/%s.png", theme_dir, he->name);
			if (write_binary_file(path, he->png, (unsigned long)he->png_size))
			{
				sb_appendf(&toml, "\"%s\" = \"05_hud/%s.png\"\n", he->name, he->name);
				exported++;
			}
		}
		free((void *)seen_names);
	}

	/* Resolve root for Faber_data/ui */
	if (data_root && *data_root)
	{
		snprintf(faber_ui_root, sizeof(faber_ui_root), "%s/Faber_data/ui", data_root);
	}
	else
	{
		char base_dir[1024];
		config_folder(base_dir, sizeof(base_dir));
		if (base_dir[0] && (base_dir[strlen(base_dir) - 1] == '/' || base_dir[strlen(base_dir) - 1] == '\\'))
			base_dir[strlen(base_dir) - 1] = '\0';
		snprintf(faber_ui_root, sizeof(faber_ui_root), "%s/Faber_data/ui", base_dir[0] ? base_dir : ".");
	}

	/* [social] — copy social drawer slices from Faber_data/ui/social */
	sb_appendf(&toml,
		"\n[social]\n"
		"# [F10] Social Drawer & Halo CE panel UI slices in 06_social_drawer/.\n");
	for (i = 0; i < 9; i++)
	{
		char src_soc[1200];

		snprintf(src_soc, sizeof(src_soc), "%s/social/%s.png", faber_ui_root, social_slots[i]);
		snprintf(path, sizeof(path), "%s/06_social_drawer/%s.png", theme_dir, social_slots[i]);
		if (copy_disk_file_to(src_soc, path))
		{
			sb_appendf(&toml, "%s = \"06_social_drawer/%s.png\"\n", social_slots[i], social_slots[i]);
			exported++;
		}
		else
		{
			sb_appendf(&toml, "# %s = \"06_social_drawer/%s.png\"\n", social_slots[i], social_slots[i]);
		}
	}

	/* [forge] — copy Forge UI PNGs + radial wheel + forge_ui.xml from Faber_data/ui */
	export_forge_dir_rec(&forge_sec, faber_ui_root, theme_dir, "", 0, &exported);
	sb_appendf(&toml,
		"\n[forge]\n"
		"# Forge Mode HUD/menus & radial wheel icons in 07_forge_ui/.\n");
	if (forge_sec.data && forge_sec.len > 0)
		sb_append_raw(&toml, forge_sec.data, forge_sec.len);
	free(forge_sec.data);

	snprintf(path, sizeof(path), "%s/theme.toml", theme_dir);
	write_text_file(path, toml.data ? toml.data : "");
	free(toml.data);

	snprintf(path, sizeof(path), "%s/menus/overrides.xml", theme_dir);
	write_text_file(path,
		"<?xml version=\"1.0\" encoding=\"UTF-8\"?>\n"
		"<!-- Update-proof menu overrides: written automatically by [F7] UI Forge Mode. -->\n"
		"<menus>\n"
		"  <!-- Example: <override widget=\"main_menu/faber_logo\" x=\"364\" y=\"100\"/> -->\n"
		"</menus>\n");

	snprintf(path, sizeof(path), "%s/05_hud/hud_layout.xml", theme_dir);
	write_text_file(path,
		"<?xml version=\"1.0\" encoding=\"UTF-8\"?>\n"
		"<!-- Customize HUD element anchors, offsets, scales, and tints (edited via [F7] in-game). -->\n"
		"<hud_layout>\n"
		"  <!-- Anchors: top_left, top_right, bottom_left, bottom_right, center -->\n"
		"</hud_layout>\n");

	snprintf(path, sizeof(path), "%s/overlays/overlays.xml", theme_dir);
	write_text_file(path,
		"<?xml version=\"1.0\" encoding=\"UTF-8\"?>\n"
		"<!-- Customize Social, Firefight, Medals, Armor Showcase, and Quick Overlay panels. -->\n"
		"<overlays>\n"
		"</overlays>\n");

	snprintf(path, sizeof(path), "%s/map_cards.toml", theme_dir);
	write_text_file(path,
		"# FaberCE Per-Map Card Overrides (canonical map stem -> name, description, image)\n"
		"# Example:\n"
		"# [map.a10]\n"
		"# name = \"Pillar of Autumn (Custom)\"\n"
		"# description = \"Custom briefing line 1\\nLine 2\"\n"
		"# image = \"03_menu_screens_and_maps/map_cards/a10.png\"\n");

	snprintf(path, sizeof(path), "%s/THEMING_GUIDE.md", theme_dir);
	write_text_file(path,
		"# FaberCE UI & HUD Modder Guide\n\n"
		"## Categorized Folders\n"
		"- `01_logos_and_headers/` — Title headers & high-res title PNGs\n"
		"- `02_buttons_and_panels/` — Menu backdrops, borders, highlight bars & arrows\n"
		"- `03_menu_screens_and_maps/` — Screen backgrounds & `map_cards/<map_id>.png` custom map previews\n"
		"- `04_medals_skulls_and_icons/` — Arena medals, skull icons & status badges\n"
		"- `05_hud/` — Shield/health bars, reticles, scopes, radar & `hud_layout.xml`\n"
		"- `06_social_drawer/` — Social drawer chrome & buttons\n"
		"- `07_forge_ui/` — In-game Forge panels, modals & radial wheel\n"
		"- `08_fonts_and_cursor/` — `.ttf` fonts, `fonts.json`, `menu_cursor.png`\n\n"
		"## Bitmaps vs. Dynamic Text\n"
		"- Main menu rows (`CAMPAIGN`, `MULTIPLAYER`, `SETTINGS`, `PROFILE`, `QUIT`) are **PNG bitmaps** (`02_buttons_and_panels/`). Edit their PNG files directly or re-map in `theme.toml`.\n"
		"- Dynamic lists (map names, descriptions, scoreboard, settings labels, chat) render with your custom fonts in `08_fonts_and_cursor/`.\n"
		"- Per-map card edits (`name`, `description`, `image`) are stored in `map_cards.toml` keyed permanently by canonical map filename stem (e.g. `[map.a10]`, `[map.bloodgulch]`), so reordering or custom maps never mismatch.\n\n"
		"## Editing & 1-Click Recovery\n"
		"- Press **`[F7]`** in any menu or in-game HUD to drag, resize, align, import/export PNGs, or edit the active Map Card live.\n"
		"- Press **`[F8]`** anytime to hot-reload disk edits.\n"
		"- Launch **`tools/ui_theme_studio/Launch_UI_Studio.bat`** for batch editing & the visual Maps & Cards studio.\n"
		"- Before every Save, FaberCE snapshots previous layouts into `backup_last_good/`. Click **`REVERT`** in `[F7]` or **`DEFAULT UI`** anytime to recover in 1 click.\n");

	snprintf(path, sizeof(path), "%s/README.txt", theme_dir);
	write_text_file(path,
		"FaberCE Categorized UI & HUD Theme Pack (Update-Proof)\n"
		"=====================================================\n\n"
		"Folder Layout:\n"
		"  01_logos_and_headers/       - Halo logo, screen headers, high-res menu title PNGs\n"
		"  02_buttons_and_panels/      - Menu backdrops, borders, gradients, buttons, arrows, pause icons\n"
		"  03_menu_screens_and_maps/   - Main menu artwork, map/gamemode previews, controller diagrams\n"
		"  04_medals_skulls_and_icons/ - Career medals, skulls, mod/voice/hint icons\n"
		"  05_hud/                     - Shield/health bars, reticles, scopes, radar, hud_layout.xml\n"
		"  06_social_drawer/           - [F10] Social Drawer, side tab, panels, buttons, pills\n"
		"  07_forge_ui/                - Forge mode top/bottom bars, modals, radial wheel & icons\n"
		"  08_fonts_and_cursor/        - .ttf fonts, fonts.json, and menu_cursor.png\n"
		"  menus/overrides.xml         - Positions, sizes, colors, & alignment saved by [F7] mode\n"
		"  overlays/overlays.xml       - Positions/tints for HUD & menu overlays\n"
		"  theme.toml                  - Master map assigning every slot above to its PNG / TTF file\n\n"
		"Important Notes:\n"
		"  - Edit any PNG directly OR point a key in theme.toml to your own custom image.\n"
		"  - Unedited starter PNGs stay stock until you modify them or re-map them in theme.toml.\n"
		"  - Main menu items (CAMPAIGN, MULTIPLAYER, SETTINGS...) are PNG bitmaps in 02_buttons_and_panels/;\n"
		"    custom fonts apply to Settings labels, descriptions, chat, scoreboard, and HUD text.\n"
		"  - Press [F7] in-game/menus to drag, resize, recolor, ALIGN, SNAP, UNDO (Ctrl+Z), and SAVE.\n"
		"  - Press [F8] anytime to hot-reload edits without restarting FaberCE.\n"
		"  - Delete or comment out (#) any line in theme.toml to revert that item to default.\n");

	return exported;
}

static void sanitize_theme_id(char const *raw_id, char *out, unsigned long out_size)
{
	unsigned long i = 0;
	char const *p = (raw_id && *raw_id) ? raw_id : "my_custom_theme";

	while (*p && i + 1 < out_size)
	{
		unsigned char ch = (unsigned char)*p++;

		if ((ch >= 'a' && ch <= 'z') || (ch >= 'A' && ch <= 'Z') ||
			(ch >= '0' && ch <= '9') || ch == '_' || ch == '-')
			out[i++] = (char)ch;
		else
			out[i++] = '_';
	}
	out[i] = 0;
	if (!out[0] || !UI_THEME_STRCASECMP(out, "default"))
		copy_str(out, out_size, "my_custom_theme");
}

int ui_theme_export_starter(char const *theme_id, char *status_out, unsigned long status_size)
{
	char root[1024];
	char clean_id[UI_THEME_ID_MAX];
	char theme_dir[1200];
	long exported;

	if (!s_initialized)
		ui_theme_init();
	sanitize_theme_id(theme_id, clean_id, sizeof(clean_id));
	themes_root_dir(root, sizeof(root), 1);
	snprintf(theme_dir, sizeof(theme_dir), "%s/%s", root, clean_id);
	exported = ui_theme_populate_full_pack(theme_dir, clean_id, clean_id,
		"Full categorized UI & HUD starter pack (editable PNGs, fonts, cursor, and theme.toml map).");

	ui_theme_scan();
	if (status_out && status_size)
	{
		snprintf(status_out, (size_t)status_size, "Exported %ld files to Faber_data/themes/%s/",
			exported, clean_id);
	}
	platform_log("ui_theme: exported full categorized starter pack (%ld files) to %s", exported, theme_dir);
	return 1;
}

int ui_theme_reset_to_default(char *status_out, unsigned long status_size)
{
	if (!s_initialized)
		ui_theme_init();
	config_write("display.ui_theme", "default");
	ui_theme_menu_edits_clear();
	ui_theme_reload_all_configs();
	ui_theme_request_reload();
	platform_log("ui_theme: reverted active UI theme to default (FaberCE)");
	if (status_out && status_size)
		copy_str(status_out, status_size, "Reverted to DEFAULT (FaberCE) UI theme");
	return 1;
}

int ui_theme_create_new(char const *base_id, char *out_id, unsigned long out_size,
	char *status_out, unsigned long status_size)
{
	char root[1024];
	char clean_base[UI_THEME_ID_MAX];
	char chosen_id[UI_THEME_ID_MAX];
	char theme_dir[1200];
	struct posix_file_information info;
	int n;
	long exported;

	if (!s_initialized)
		ui_theme_init();
	sanitize_theme_id((base_id && *base_id) ? base_id : "custom_theme", clean_base, sizeof(clean_base));
	themes_root_dir(root, sizeof(root), 1);

	chosen_id[0] = 0;
	for (n = 1; n <= 999; n++)
	{
		snprintf(chosen_id, sizeof(chosen_id), "%s_%d", clean_base, n);
		snprintf(theme_dir, sizeof(theme_dir), "%s/%s", root, chosen_id);
		if (posix_stat(theme_dir, &info) != 0)
			break;
	}
	if (!chosen_id[0])
		snprintf(chosen_id, sizeof(chosen_id), "%s_new", clean_base);
	snprintf(theme_dir, sizeof(theme_dir), "%s/%s", root, chosen_id);

	exported = ui_theme_populate_full_pack(theme_dir, chosen_id, chosen_id,
		"Custom categorized UI & HUD theme (editable PNGs, fonts, cursor, and theme.toml map).");

	config_write("display.ui_theme", chosen_id);
	ui_theme_menu_edits_clear();
	ui_theme_reload_all_configs();
	ui_theme_request_reload();
	platform_log("ui_theme: created and activated full theme %s (%ld files)", chosen_id, exported);
	if (out_id && out_size)
		copy_str(out_id, out_size, chosen_id);
	if (status_out && status_size)
		snprintf(status_out, (size_t)status_size, "Created & activated %s (%ld files)", chosen_id, exported);
	return 1;
}

/* ---------- reload & external trigger */

void ui_theme_request_reload(void)
{
	s_reload_requested = 1;
	s_generation++;
}

int ui_theme_consume_reload_requested(void)
{
	int r = s_reload_requested;

	s_reload_requested = 0;
	return r;
}

unsigned long ui_theme_generation(void)
{
	return s_generation;
}

void ui_theme_reload_all_configs(void)
{
	ui_theme_scan();
	ui_theme_hud_reload();
	ui_theme_overlays_reload();
	ui_theme_menu_edits_reload();
	ui_theme_map_cards_reload();
	ui_theme_menu_layouts_reload();
	trigger_snapshot_mtime();
}

void ui_theme_poll_external_trigger(void)
{
	extern unsigned long system_milliseconds(void);
	unsigned long now = system_milliseconds();
	char root[1024];
	char trig[1200];
	struct posix_file_information info;

	if (!s_initialized)
		ui_theme_init();
	if (now - s_trigger_last_poll_ms < 500UL)
		return;
	s_trigger_last_poll_ms = now;
	themes_root_dir(root, sizeof(root), 0);
	snprintf(trig, sizeof(trig), "%s/.reload_trigger", root);
	if (posix_stat(trig, &info) != 0)
		return;
	if (!s_trigger_seen)
	{
		s_trigger_seen = 1;
		s_trigger_last_mtime_sec = info.modification_seconds;
		s_trigger_last_mtime_nsec = info.modification_nanoseconds;
		return;
	}
	if (info.modification_seconds != s_trigger_last_mtime_sec ||
		info.modification_nanoseconds != s_trigger_last_mtime_nsec)
	{
		s_trigger_last_mtime_sec = info.modification_seconds;
		s_trigger_last_mtime_nsec = info.modification_nanoseconds;
		platform_log("ui_theme: detected external reload trigger");
		ui_theme_request_reload();
	}
}

/* ---------- XML parsing: hud_layout.xml */

static void XMLCALL hud_xml_start(void *userdata, const XML_Char *name, const XML_Char **attrs)
{
	int i;
	(void)userdata;

	if (!strcmp(name, "element") && s_hud_override_count < UI_THEME_MAX_HUD_OVERRIDES)
	{
		char const *id = NULL;
		struct ui_theme_hud_override item;
		long existing = -1;

		memset(&item, 0, sizeof(item));
		item.anchor = UI_THEME_ANCHOR_UNCHANGED;
		item.scale_x = 1.0f;
		item.scale_y = 1.0f;
		item.match_stock_only = -1;

		for (i = 0; attrs[i]; i += 2)
		{
			if (!strcmp(attrs[i], "id"))
				id = attrs[i + 1];
		}
		if (!id || !*id)
			return;
		for (i = 0; i < s_hud_override_count; i++)
		{
			if (!UI_THEME_STRCASECMP(s_hud_overrides[i].id, id))
			{
				existing = i;
				item = s_hud_overrides[i];
				break;
			}
		}
		copy_str(item.id, sizeof(item.id), id);
		for (i = 0; attrs[i]; i += 2)
		{
			char const *k = attrs[i];
			char const *v = attrs[i + 1];

			if (!strcmp(k, "anchor"))
				item.anchor = parse_anchor_str(v);
			else if (!strcmp(k, "offset_x") || !strcmp(k, "x"))
			{
				item.has_offset_x = 1;
				item.offset_x = (short)strtol(v, NULL, 10);
			}
			else if (!strcmp(k, "offset_y") || !strcmp(k, "y"))
			{
				item.has_offset_y = 1;
				item.offset_y = (short)strtol(v, NULL, 10);
			}
			else if (!strcmp(k, "scale"))
			{
				float sc = (float)atof(v);
				if (sc >= 0.25f && sc <= 4.0f)
				{
					item.has_scale = 1;
					item.scale_x = sc;
					item.scale_y = sc;
				}
			}
			else if (!strcmp(k, "scale_x"))
			{
				float sc = (float)atof(v);
				if (sc >= 0.25f && sc <= 4.0f)
				{
					item.has_scale = 1;
					item.scale_x = sc;
				}
			}
			else if (!strcmp(k, "scale_y"))
			{
				float sc = (float)atof(v);
				if (sc >= 0.25f && sc <= 4.0f)
				{
					item.has_scale = 1;
					item.scale_y = sc;
				}
			}
			else if (!strcmp(k, "tint") || !strcmp(k, "color"))
			{
				if (parse_argb_hex(v, &item.tint_argb))
					item.has_tint = 1;
			}
			else if (!strcmp(k, "visible"))
			{
				item.hidden = (!UI_THEME_STRCASECMP(v, "false") || !strcmp(v, "0")) ? 1 : 0;
			}
			else if (!strcmp(k, "hidden"))
			{
				item.hidden = (!UI_THEME_STRCASECMP(v, "true") || !strcmp(v, "1")) ? 1 : 0;
			}
			else if (!strcmp(k, "match_stock_only"))
			{
				item.match_stock_only = (!UI_THEME_STRCASECMP(v, "true") || !strcmp(v, "1")) ? 1 : 0;
			}
			else if (!strcmp(k, "png"))
			{
				copy_str(item.png_override, sizeof(item.png_override), v);
			}
		}
		if (existing >= 0)
			s_hud_overrides[existing] = item;
		else
			s_hud_overrides[s_hud_override_count++] = item;
	}
	else if (!strcmp(name, "texture") && s_hud_tex_override_count < UI_THEME_MAX_HUD_TEXTURES)
	{
		struct ui_theme_hud_tex_override tex;

		memset(&tex, 0, sizeof(tex));
		tex.match_stock_only = 0;
		for (i = 0; attrs[i]; i += 2)
		{
			if (!strcmp(attrs[i], "tag"))
				copy_str(tex.tag, sizeof(tex.tag), attrs[i + 1]);
			else if (!strcmp(attrs[i], "bitmap"))
				tex.bitmap = strtol(attrs[i + 1], NULL, 10);
			else if (!strcmp(attrs[i], "png"))
				copy_str(tex.png, sizeof(tex.png), attrs[i + 1]);
			else if (!strcmp(attrs[i], "match_stock_only"))
				tex.match_stock_only = (!UI_THEME_STRCASECMP(attrs[i + 1], "true") || !strcmp(attrs[i + 1], "1")) ? 1 : 0;
		}
		if (tex.tag[0] && tex.png[0])
			s_hud_tex_overrides[s_hud_tex_override_count++] = tex;
	}
}

void ui_theme_hud_reload(void)
{
	unsigned long sz = 0;
	unsigned char *raw;
	XML_Parser parser;

	s_hud_override_count = 0;
	s_hud_tex_override_count = 0;
	raw = ui_theme_read_file("05_hud/hud_layout.xml", &sz);
	if (!raw)
		raw = ui_theme_read_file("hud/hud_layout.xml", &sz);
	if (!raw)
		return;
	parser = XML_ParserCreate("UTF-8");
	if (parser)
	{
		XML_SetElementHandler(parser, hud_xml_start, NULL);
		if (XML_Parse(parser, (char const *)raw, (int)sz, XML_TRUE) == XML_STATUS_ERROR)
		{
			platform_log("ui_theme: hud_layout.xml:%lu: %s",
				(unsigned long)XML_GetCurrentLineNumber(parser),
				XML_ErrorString(XML_GetErrorCode(parser)));
		}
		XML_ParserFree(parser);
	}
	free(raw);
}

struct ui_theme_hud_override const *ui_theme_hud_get(char const *id)
{
	long i;

	if (!id || !*id)
		return NULL;
	for (i = 0; i < s_hud_override_count; i++)
	{
		if (!UI_THEME_STRCASECMP(s_hud_overrides[i].id, id))
			return &s_hud_overrides[i];
	}
	return NULL;
}

struct ui_theme_hud_override *ui_theme_hud_get_mut(char const *id)
{
	long i;
	struct ui_theme_hud_override *slot;

	if (!id || !*id)
		return NULL;
	for (i = 0; i < s_hud_override_count; i++)
	{
		if (!UI_THEME_STRCASECMP(s_hud_overrides[i].id, id))
			return &s_hud_overrides[i];
	}
	if (s_hud_override_count >= UI_THEME_MAX_HUD_OVERRIDES)
		return NULL;
	slot = &s_hud_overrides[s_hud_override_count++];
	memset(slot, 0, sizeof(*slot));
	copy_str(slot->id, sizeof(slot->id), id);
	slot->anchor = UI_THEME_ANCHOR_UNCHANGED;
	slot->scale_x = 1.0f;
	slot->scale_y = 1.0f;
	slot->match_stock_only = -1;
	return slot;
}

void ui_theme_hud_restore(char const *id, int had_entry, struct ui_theme_hud_override const *snapshot)
{
	long i;
	long idx = -1;

	if (!id || !*id)
		return;
	for (i = 0; i < s_hud_override_count; i++)
	{
		if (!UI_THEME_STRCASECMP(s_hud_overrides[i].id, id))
		{
			idx = i;
			break;
		}
	}
	if (!had_entry)
	{
		if (idx >= 0)
		{
			for (i = idx; i + 1 < s_hud_override_count; i++)
				s_hud_overrides[i] = s_hud_overrides[i + 1];
			s_hud_override_count--;
		}
		return;
	}
	if (!snapshot)
		return;
	if (idx >= 0)
		s_hud_overrides[idx] = *snapshot;
	else if (s_hud_override_count < UI_THEME_MAX_HUD_OVERRIDES)
		s_hud_overrides[s_hud_override_count++] = *snapshot;
}

int ui_theme_hud_save_xml(void)
{
	char buf[16384];
	char dir_check[1200];
	char root[1024];
	struct posix_file_information info;
	char const *target_rel = "hud/hud_layout.xml";
	size_t off = 0;
	long i;

	if (!ui_theme_is_default_active())
	{
		themes_root_dir(root, sizeof(root), 0);
		snprintf(dir_check, sizeof(dir_check), "%s/%s/05_hud", root, ui_theme_active_id());
		if (posix_stat(dir_check, &info) == 0 && (info.flags & _posix_file_is_directory))
			target_rel = "05_hud/hud_layout.xml";
	}

	off += (size_t)snprintf(buf + off, sizeof(buf) - off,
		"<?xml version=\"1.0\" encoding=\"UTF-8\"?>\n<hud_layout>\n");
	for (i = 0; i < s_hud_override_count && off + 256 < sizeof(buf); i++)
	{
		struct ui_theme_hud_override const *e = &s_hud_overrides[i];

		off += (size_t)snprintf(buf + off, sizeof(buf) - off, "  <element id=\"%s\"", e->id);
		if (e->anchor >= 0)
			off += (size_t)snprintf(buf + off, sizeof(buf) - off, " anchor=\"%s\"", anchor_to_str(e->anchor));
		if (e->has_offset_x)
			off += (size_t)snprintf(buf + off, sizeof(buf) - off, " offset_x=\"%d\"", (int)e->offset_x);
		if (e->has_offset_y)
			off += (size_t)snprintf(buf + off, sizeof(buf) - off, " offset_y=\"%d\"", (int)e->offset_y);
		if (e->has_scale)
			off += (size_t)snprintf(buf + off, sizeof(buf) - off, " scale=\"%.2f\"", (double)e->scale_x);
		if (e->has_tint)
			off += (size_t)snprintf(buf + off, sizeof(buf) - off, " tint=\"#%08lX\"", e->tint_argb);
		if (e->hidden)
			off += (size_t)snprintf(buf + off, sizeof(buf) - off, " visible=\"false\"");
		if (e->match_stock_only >= 0)
			off += (size_t)snprintf(buf + off, sizeof(buf) - off, " match_stock_only=\"%s\"",
				e->match_stock_only ? "true" : "false");
		if (e->png_override[0])
			off += (size_t)snprintf(buf + off, sizeof(buf) - off, " png=\"%s\"", e->png_override);
		off += (size_t)snprintf(buf + off, sizeof(buf) - off, "/>\n");
	}
	for (i = 0; i < s_hud_tex_override_count && off + 256 < sizeof(buf); i++)
	{
		struct ui_theme_hud_tex_override const *t = &s_hud_tex_overrides[i];

		off += (size_t)snprintf(buf + off, sizeof(buf) - off,
			"  <texture tag=\"%s\" bitmap=\"%ld\" png=\"%s\" match_stock_only=\"%s\"/>\n",
			t->tag, t->bitmap, t->png, t->match_stock_only ? "true" : "false");
	}
	off += (size_t)snprintf(buf + off, sizeof(buf) - off, "</hud_layout>\n");
	return ui_theme_write_file(target_rel, buf, (unsigned long)off);
}

int ui_theme_hud_texture_for(char const *tag, long bitmap, char *out_png, unsigned long out_size,
	int *out_match_stock_only)
{
	long i;

	if (!tag || !*tag || !out_png || !out_size)
		return 0;
	for (i = 0; i < s_hud_tex_override_count; i++)
	{
		if (s_hud_tex_overrides[i].bitmap == bitmap && !UI_THEME_STRCASECMP(s_hud_tex_overrides[i].tag, tag))
		{
			copy_str(out_png, out_size, s_hud_tex_overrides[i].png);
			if (out_match_stock_only)
				*out_match_stock_only = s_hud_tex_overrides[i].match_stock_only;
			return 1;
		}
	}
	return 0;
}

/* ---------- XML parsing: overlays/overlays.xml */

static void XMLCALL overlays_xml_start(void *userdata, const XML_Char *name, const XML_Char **attrs)
{
	int i;
	(void)userdata;

	if ((!strcmp(name, "element") || !strcmp(name, "overlay")) &&
		s_overlay_override_count < UI_THEME_MAX_OVERLAY_OVERRIDES)
	{
		char const *id = NULL;
		struct ui_theme_overlay_override item;
		long existing = -1;

		memset(&item, 0, sizeof(item));
		item.anchor = UI_THEME_ANCHOR_UNCHANGED;
		item.scale = 1.0f;

		for (i = 0; attrs[i]; i += 2)
		{
			if (!strcmp(attrs[i], "id"))
				id = attrs[i + 1];
		}
		if (!id || !*id)
			return;
		for (i = 0; i < s_overlay_override_count; i++)
		{
			if (!UI_THEME_STRCASECMP(s_overlay_overrides[i].id, id))
			{
				existing = i;
				item = s_overlay_overrides[i];
				break;
			}
		}
		copy_str(item.id, sizeof(item.id), id);
		for (i = 0; attrs[i]; i += 2)
		{
			char const *k = attrs[i];
			char const *v = attrs[i + 1];

			if (!strcmp(k, "anchor"))
				item.anchor = parse_anchor_str(v);
			else if (!strcmp(k, "x") || !strcmp(k, "offset_x"))
			{
				item.has_x = 1;
				item.x = (short)strtol(v, NULL, 10);
			}
			else if (!strcmp(k, "y") || !strcmp(k, "offset_y"))
			{
				item.has_y = 1;
				item.y = (short)strtol(v, NULL, 10);
			}
			else if (!strcmp(k, "width") || !strcmp(k, "w"))
			{
				item.has_w = 1;
				item.w = (short)strtol(v, NULL, 10);
			}
			else if (!strcmp(k, "height") || !strcmp(k, "h"))
			{
				item.has_h = 1;
				item.h = (short)strtol(v, NULL, 10);
			}
			else if (!strcmp(k, "scale"))
			{
				float sc = (float)atof(v);
				if (sc >= 0.25f && sc <= 4.0f)
				{
					item.has_scale = 1;
					item.scale = sc;
				}
			}
			else if (!strcmp(k, "bg_color"))
			{
				if (parse_argb_hex(v, &item.bg_argb))
					item.has_bg = 1;
			}
			else if (!strcmp(k, "border_color"))
			{
				if (parse_argb_hex(v, &item.border_argb))
					item.has_border = 1;
			}
			else if (!strcmp(k, "text_color") || !strcmp(k, "tint"))
			{
				if (parse_argb_hex(v, &item.text_argb))
					item.has_text = 1;
			}
			else if (!strcmp(k, "visible"))
				item.hidden = (!UI_THEME_STRCASECMP(v, "false") || !strcmp(v, "0")) ? 1 : 0;
			else if (!strcmp(k, "hidden"))
				item.hidden = (!UI_THEME_STRCASECMP(v, "true") || !strcmp(v, "1")) ? 1 : 0;
			else if (!strcmp(k, "side"))
			{
				if (!UI_THEME_STRCASECMP(v, "left")) item.side = 1;
				else if (!UI_THEME_STRCASECMP(v, "right")) item.side = 2;
				else item.side = 0;
			}
			else if (!strcmp(k, "png"))
				copy_str(item.png, sizeof(item.png), v);
		}
		if (existing >= 0)
			s_overlay_overrides[existing] = item;
		else
			s_overlay_overrides[s_overlay_override_count++] = item;
	}
}

void ui_theme_overlays_reload(void)
{
	unsigned long sz = 0;
	unsigned char *raw;
	XML_Parser parser;

	s_overlay_override_count = 0;
	raw = ui_theme_read_file("overlays/overlays.xml", &sz);
	if (!raw)
		return;
	parser = XML_ParserCreate("UTF-8");
	if (parser)
	{
		XML_SetElementHandler(parser, overlays_xml_start, NULL);
		if (XML_Parse(parser, (char const *)raw, (int)sz, XML_TRUE) == XML_STATUS_ERROR)
		{
			platform_log("ui_theme: overlays.xml:%lu: %s",
				(unsigned long)XML_GetCurrentLineNumber(parser),
				XML_ErrorString(XML_GetErrorCode(parser)));
		}
		XML_ParserFree(parser);
	}
	free(raw);
}

struct ui_theme_overlay_override const *ui_theme_overlay_get(char const *id)
{
	long i;

	if (!id || !*id)
		return NULL;
	for (i = 0; i < s_overlay_override_count; i++)
	{
		if (!UI_THEME_STRCASECMP(s_overlay_overrides[i].id, id))
			return &s_overlay_overrides[i];
	}
	return NULL;
}

struct ui_theme_overlay_override *ui_theme_overlay_get_mut(char const *id)
{
	long i;
	struct ui_theme_overlay_override *slot;

	if (!id || !*id)
		return NULL;
	for (i = 0; i < s_overlay_override_count; i++)
	{
		if (!UI_THEME_STRCASECMP(s_overlay_overrides[i].id, id))
			return &s_overlay_overrides[i];
	}
	if (s_overlay_override_count >= UI_THEME_MAX_OVERLAY_OVERRIDES)
		return NULL;
	slot = &s_overlay_overrides[s_overlay_override_count++];
	memset(slot, 0, sizeof(*slot));
	copy_str(slot->id, sizeof(slot->id), id);
	slot->anchor = UI_THEME_ANCHOR_UNCHANGED;
	slot->scale = 1.0f;
	return slot;
}

void ui_theme_overlay_restore(char const *id, int had_entry, struct ui_theme_overlay_override const *snapshot)
{
	long i;
	long idx = -1;

	if (!id || !*id)
		return;
	for (i = 0; i < s_overlay_override_count; i++)
	{
		if (!UI_THEME_STRCASECMP(s_overlay_overrides[i].id, id))
		{
			idx = i;
			break;
		}
	}
	if (!had_entry)
	{
		if (idx >= 0)
		{
			for (i = idx; i + 1 < s_overlay_override_count; i++)
				s_overlay_overrides[i] = s_overlay_overrides[i + 1];
			s_overlay_override_count--;
		}
		return;
	}
	if (!snapshot)
		return;
	if (idx >= 0)
		s_overlay_overrides[idx] = *snapshot;
	else if (s_overlay_override_count < UI_THEME_MAX_OVERLAY_OVERRIDES)
		s_overlay_overrides[s_overlay_override_count++] = *snapshot;
}

int ui_theme_overlays_save_xml(void)
{
	char buf[16384];
	size_t off = 0;
	long i;

	off += (size_t)snprintf(buf + off, sizeof(buf) - off,
		"<?xml version=\"1.0\" encoding=\"UTF-8\"?>\n<overlays>\n");
	for (i = 0; i < s_overlay_override_count && off + 256 < sizeof(buf); i++)
	{
		struct ui_theme_overlay_override const *e = &s_overlay_overrides[i];

		off += (size_t)snprintf(buf + off, sizeof(buf) - off, "  <element id=\"%s\"", e->id);
		if (e->anchor >= 0)
			off += (size_t)snprintf(buf + off, sizeof(buf) - off, " anchor=\"%s\"", anchor_to_str(e->anchor));
		if (e->has_x)
			off += (size_t)snprintf(buf + off, sizeof(buf) - off, " x=\"%d\"", (int)e->x);
		if (e->has_y)
			off += (size_t)snprintf(buf + off, sizeof(buf) - off, " y=\"%d\"", (int)e->y);
		if (e->has_w)
			off += (size_t)snprintf(buf + off, sizeof(buf) - off, " width=\"%d\"", (int)e->w);
		if (e->has_h)
			off += (size_t)snprintf(buf + off, sizeof(buf) - off, " height=\"%d\"", (int)e->h);
		if (e->has_scale)
			off += (size_t)snprintf(buf + off, sizeof(buf) - off, " scale=\"%.2f\"", (double)e->scale);
		if (e->has_bg)
			off += (size_t)snprintf(buf + off, sizeof(buf) - off, " bg_color=\"#%08lX\"", e->bg_argb);
		if (e->has_border)
			off += (size_t)snprintf(buf + off, sizeof(buf) - off, " border_color=\"#%08lX\"", e->border_argb);
		if (e->has_text)
			off += (size_t)snprintf(buf + off, sizeof(buf) - off, " text_color=\"#%08lX\"", e->text_argb);
		if (e->side == 1)
			off += (size_t)snprintf(buf + off, sizeof(buf) - off, " side=\"left\"");
		else if (e->side == 2)
			off += (size_t)snprintf(buf + off, sizeof(buf) - off, " side=\"right\"");
		if (e->hidden)
			off += (size_t)snprintf(buf + off, sizeof(buf) - off, " visible=\"false\"");
		if (e->png[0])
			off += (size_t)snprintf(buf + off, sizeof(buf) - off, " png=\"%s\"", e->png);
		off += (size_t)snprintf(buf + off, sizeof(buf) - off, "/>\n");
	}
	off += (size_t)snprintf(buf + off, sizeof(buf) - off, "</overlays>\n");
	return ui_theme_write_file("overlays/overlays.xml", buf, (unsigned long)off);
}

/* ---------- menu widget edits persistence (menus/overrides.xml) */

void ui_theme_menu_edits_clear(void)
{
	s_menu_edit_count = 0;
}

static void XMLCALL menu_edits_xml_start(void *userdata, const XML_Char *name, const XML_Char **attrs)
{
	int i;
	char const *widget = NULL;
	char const *parent = NULL;
	char const *child = NULL;
	char const *bitmap = NULL;
	long frame = 0;
	int has_frame = 0;
	struct ui_theme_menu_widget_edit *slot = NULL;
	(void)userdata;

	if (strcmp(name, "override") != 0)
		return;
	for (i = 0; attrs[i]; i += 2)
	{
		if (!strcmp(attrs[i], "widget")) widget = attrs[i + 1];
		else if (!strcmp(attrs[i], "parent")) parent = attrs[i + 1];
		else if (!strcmp(attrs[i], "child")) child = attrs[i + 1];
		else if (!strcmp(attrs[i], "bitmap")) bitmap = attrs[i + 1];
		else if (!strcmp(attrs[i], "frame")) { has_frame = 1; frame = strtol(attrs[i + 1], NULL, 10); }
	}
	if (widget && *widget)
	{
		slot = ui_theme_menu_edit_get_mut(widget);
	}
	else if (bitmap && *bitmap)
	{
		long j;
		for (j = 0; j < s_menu_edit_count; j++)
		{
			if (!s_menu_edits[j].widget[0] && !s_menu_edits[j].parent[0] &&
				!strcmp(s_menu_edits[j].bitmap, bitmap) &&
				((!has_frame && !s_menu_edits[j].has_frame) ||
					(has_frame && s_menu_edits[j].has_frame && s_menu_edits[j].frame == frame)))
			{
				slot = &s_menu_edits[j];
				break;
			}
		}
		if (!slot && s_menu_edit_count < UI_THEME_MAX_MENU_OVERRIDES)
		{
			slot = &s_menu_edits[s_menu_edit_count++];
			memset(slot, 0, sizeof(*slot));
			slot->has_bitmap = 1;
			copy_str(slot->bitmap, sizeof(slot->bitmap), bitmap);
			if (has_frame) { slot->has_frame = 1; slot->frame = frame; }
		}
	}
	else if (parent && *parent && child && *child)
	{
		long j;
		for (j = 0; j < s_menu_edit_count; j++)
		{
			if (!s_menu_edits[j].widget[0] &&
				!strcmp(s_menu_edits[j].parent, parent) &&
				!strcmp(s_menu_edits[j].child, child))
			{
				slot = &s_menu_edits[j];
				break;
			}
		}
		if (!slot && s_menu_edit_count < UI_THEME_MAX_MENU_OVERRIDES)
		{
			slot = &s_menu_edits[s_menu_edit_count++];
			memset(slot, 0, sizeof(*slot));
			copy_str(slot->parent, sizeof(slot->parent), parent);
			copy_str(slot->child, sizeof(slot->child), child);
		}
	}
	if (!slot)
		return;
	for (i = 0; attrs[i]; i += 2)
	{
		char const *k = attrs[i];
		char const *v = attrs[i + 1];

		if (!strcmp(k, "x")) { slot->has_x = 1; slot->x = strtol(v, NULL, 10); }
		else if (!strcmp(k, "y")) { slot->has_y = 1; slot->y = strtol(v, NULL, 10); }
		else if (!strcmp(k, "left")) { slot->has_left = 1; slot->left = strtol(v, NULL, 10); }
		else if (!strcmp(k, "top")) { slot->has_top = 1; slot->top = strtol(v, NULL, 10); }
		else if (!strcmp(k, "width")) { slot->has_width = 1; slot->width = strtol(v, NULL, 10); }
		else if (!strcmp(k, "height")) { slot->has_height = 1; slot->height = strtol(v, NULL, 10); }
		else if (!strcmp(k, "color")) { slot->has_color = 1; copy_str(slot->color, sizeof(slot->color), v); }
		else if (!strcmp(k, "bitmap")) { slot->has_bitmap = 1; copy_str(slot->bitmap, sizeof(slot->bitmap), v); }
		else if (!strcmp(k, "frame")) { slot->has_frame = 1; slot->frame = strtol(v, NULL, 10); }
		else if (!strcmp(k, "png")) { slot->has_png = 1; copy_str(slot->png, sizeof(slot->png), v); }
		else if (!strcmp(k, "hidden"))
		{
			slot->has_hidden = 1;
			slot->hidden = (!UI_THEME_STRCASECMP(v, "true") || !strcmp(v, "1")) ? 1 : 0;
		}
		else if (!strcmp(k, "visible"))
		{
			slot->has_hidden = 1;
			slot->hidden = (!UI_THEME_STRCASECMP(v, "false") || !strcmp(v, "0")) ? 1 : 0;
		}
		else if (!strcmp(k, "align"))
		{
			slot->has_align = 1;
			copy_str(slot->align, sizeof(slot->align), v);
		}
	}
}

void ui_theme_menu_edits_reload(void)
{
	unsigned long sz = 0;
	unsigned char *raw;
	XML_Parser parser;

	s_menu_edit_count = 0;
	raw = ui_theme_read_file("menus/overrides.xml", &sz);
	if (!raw)
		return;
	parser = XML_ParserCreate("UTF-8");
	if (parser)
	{
		XML_SetElementHandler(parser, menu_edits_xml_start, NULL);
		if (XML_Parse(parser, (char const *)raw, (int)sz, XML_TRUE) == XML_STATUS_ERROR)
		{
			platform_log("ui_theme: menus/overrides.xml:%lu: %s",
				(unsigned long)XML_GetCurrentLineNumber(parser),
				XML_ErrorString(XML_GetErrorCode(parser)));
		}
		XML_ParserFree(parser);
	}
	free(raw);
}

struct ui_theme_menu_widget_edit const *ui_theme_menu_edit_find_const(char const *widget_name)
{
	long i;

	if (!widget_name || !*widget_name)
		return NULL;
	for (i = 0; i < s_menu_edit_count; i++)
	{
		if (!strcmp(s_menu_edits[i].widget, widget_name))
			return &s_menu_edits[i];
	}
	return NULL;
}

struct ui_theme_menu_widget_edit *ui_theme_menu_edit_get_mut(char const *widget_name)
{
	long i;
	struct ui_theme_menu_widget_edit *slot;

	if (!widget_name || !*widget_name)
		return NULL;
	for (i = 0; i < s_menu_edit_count; i++)
	{
		if (!strcmp(s_menu_edits[i].widget, widget_name))
			return &s_menu_edits[i];
	}
	if (s_menu_edit_count >= UI_THEME_MAX_MENU_OVERRIDES)
		return NULL;
	slot = &s_menu_edits[s_menu_edit_count++];
	memset(slot, 0, sizeof(*slot));
	copy_str(slot->widget, sizeof(slot->widget), widget_name);
	return slot;
}

void ui_theme_menu_edit_restore(char const *widget_name, int had_entry, struct ui_theme_menu_widget_edit const *snapshot)
{
	long i;
	long idx = -1;

	if (!widget_name || !*widget_name)
		return;
	for (i = 0; i < s_menu_edit_count; i++)
	{
		if (!strcmp(s_menu_edits[i].widget, widget_name))
		{
			idx = i;
			break;
		}
	}
	if (!had_entry)
	{
		if (idx >= 0)
		{
			for (i = idx; i + 1 < s_menu_edit_count; i++)
				s_menu_edits[i] = s_menu_edits[i + 1];
			s_menu_edit_count--;
		}
		return;
	}
	if (!snapshot)
		return;
	if (idx >= 0)
		s_menu_edits[idx] = *snapshot;
	else if (s_menu_edit_count < UI_THEME_MAX_MENU_OVERRIDES)
		s_menu_edits[s_menu_edit_count++] = *snapshot;
}

struct ui_theme_menu_widget_edit const *ui_theme_menu_bitmap_edit_find_const(char const *bitmap_name, long frame)
{
	long i;

	if (!bitmap_name || !*bitmap_name)
		return NULL;
	for (i = 0; i < s_menu_edit_count; i++)
	{
		long f = s_menu_edits[i].has_frame ? s_menu_edits[i].frame : 0;

		if (!s_menu_edits[i].widget[0] &&
			!strcmp(s_menu_edits[i].bitmap, bitmap_name) &&
			f == frame)
		{
			return &s_menu_edits[i];
		}
	}
	return NULL;
}

struct ui_theme_menu_widget_edit *ui_theme_menu_bitmap_edit_get_mut(char const *bitmap_name, long frame)
{
	long i;
	struct ui_theme_menu_widget_edit *slot;

	if (!bitmap_name || !*bitmap_name)
		return NULL;
	for (i = 0; i < s_menu_edit_count; i++)
	{
		long f = s_menu_edits[i].has_frame ? s_menu_edits[i].frame : 0;

		if (!s_menu_edits[i].widget[0] &&
			!strcmp(s_menu_edits[i].bitmap, bitmap_name) &&
			f == frame)
		{
			return &s_menu_edits[i];
		}
	}
	if (s_menu_edit_count >= UI_THEME_MAX_MENU_OVERRIDES)
		return NULL;
	slot = &s_menu_edits[s_menu_edit_count++];
	memset(slot, 0, sizeof(*slot));
	slot->widget[0] = '\0';
	slot->has_bitmap = 1;
	copy_str(slot->bitmap, sizeof(slot->bitmap), bitmap_name);
	slot->has_frame = 1;
	slot->frame = frame;
	return slot;
}

void ui_theme_menu_bitmap_edit_restore(
	char const *bitmap_name,
	long frame,
	int had_entry,
	struct ui_theme_menu_widget_edit const *snapshot)
{
	long i;
	long idx = -1;

	if (!bitmap_name || !*bitmap_name)
		return;
	for (i = 0; i < s_menu_edit_count; i++)
	{
		long f = s_menu_edits[i].has_frame ? s_menu_edits[i].frame : 0;

		if (!s_menu_edits[i].widget[0] &&
			!strcmp(s_menu_edits[i].bitmap, bitmap_name) &&
			f == frame)
		{
			idx = i;
			break;
		}
	}
	if (!had_entry)
	{
		if (idx >= 0)
		{
			for (i = idx; i + 1 < s_menu_edit_count; i++)
				s_menu_edits[i] = s_menu_edits[i + 1];
			s_menu_edit_count--;
		}
		return;
	}
	if (!snapshot)
		return;
	if (idx >= 0)
		s_menu_edits[idx] = *snapshot;
	else if (s_menu_edit_count < UI_THEME_MAX_MENU_OVERRIDES)
		s_menu_edits[s_menu_edit_count++] = *snapshot;
}

static void theme_snapshot_backup_file(char const *theme_dir, char const *rel_src, char const *backup_name)
{
	char src[1200], dst[1200];
	unsigned long sz = 0;
	unsigned char *raw;

	if (!theme_dir || !*theme_dir || !rel_src || !backup_name)
		return;
	snprintf(src, sizeof(src), "%s/%s", theme_dir, rel_src);
	raw = read_disk_file(src, &sz);
	if (!raw)
		return;
	snprintf(dst, sizeof(dst), "%s/backup_last_good/%s", theme_dir, backup_name);
	make_parent_dirs(dst);
	{
		FILE *f = fopen(dst, "wb");
		if (f)
		{
			if (sz > 0)
				fwrite(raw, 1, (size_t)sz, f);
			fclose(f);
		}
	}
	free(raw);
}

static void theme_backup_active_files(void)
{
	char const *id = ui_theme_active_id();
	char root[1024], dir[1200];

	if (!id || !UI_THEME_STRCASECMP(id, "default"))
		return;
	themes_root_dir(root, sizeof(root), 1);
	snprintf(dir, sizeof(dir), "%s/%s", root, id);
	theme_snapshot_backup_file(dir, "menus/overrides.xml", "menus_overrides.xml");
	theme_snapshot_backup_file(dir, "05_hud/hud_layout.xml", "hud_layout.xml");
	theme_snapshot_backup_file(dir, "overlays/overlays.xml", "overlays.xml");
	theme_snapshot_backup_file(dir, "map_cards.toml", "map_cards.toml");
	theme_snapshot_backup_file(dir, "theme.toml", "theme.toml");
}

static void theme_snapshot_active_file(char const *rel_src, char const *backup_name)
{
	char const *id = ui_theme_active_id();
	char root[1024], dir[1200];

	if (!id || !UI_THEME_STRCASECMP(id, "default"))
		return;
	themes_root_dir(root, sizeof(root), 1);
	snprintf(dir, sizeof(dir), "%s/%s", root, id);
	theme_snapshot_backup_file(dir, rel_src, backup_name);
}

static void xml_buf_appendf(char *buf, size_t cap, size_t *off, char const *fmt, ...)
{
	va_list ap;
	int w;

	if (!buf || !off || *off + 1 >= cap)
		return;
	va_start(ap, fmt);
	w = vsnprintf(buf + *off, cap - *off, fmt, ap);
	va_end(ap);
	if (w <= 0)
		return;
	if ((size_t)w < cap - *off)
		*off += (size_t)w;
	else
		*off = cap - 1;
}

static void xml_buf_append_escaped(char *buf, size_t cap, size_t *off, char const *s)
{
	if (!buf || !off || !s)
		return;
	while (*s && *off + 8 < cap)
	{
		unsigned char ch = (unsigned char)*s++;
		if (ch == '&')
			xml_buf_appendf(buf, cap, off, "&amp;");
		else if (ch == '"')
			xml_buf_appendf(buf, cap, off, "&quot;");
		else if (ch == '<')
			xml_buf_appendf(buf, cap, off, "&lt;");
		else if (ch == '>')
			xml_buf_appendf(buf, cap, off, "&gt;");
		else if (ch >= 0x20 || ch == '\t' || ch == '\n')
			buf[(*off)++] = (char)ch;
	}
	if (*off < cap)
		buf[*off] = '\0';
}

static void xml_buf_append_attr_escaped(char *buf, size_t cap, size_t *off, char const *name, char const *val)
{
	if (!name || !val)
		return;
	xml_buf_appendf(buf, cap, off, " %s=\"", name);
	xml_buf_append_escaped(buf, cap, off, val);
	xml_buf_appendf(buf, cap, off, "\"");
}

int ui_theme_menu_edits_save_xml(void)
{
	char *buf;
	size_t cap = 65536;
	size_t off = 0;
	long i;
	int ok;

	theme_backup_active_files();
	buf = (char *)malloc(cap);
	if (!buf)
		return 0;
	xml_buf_appendf(buf, cap, &off,
		"<?xml version=\"1.0\" encoding=\"UTF-8\"?>\n"
		"<!-- Generated by FaberCE UI Edit Mode [F7] -->\n<menus>\n");
	for (i = 0; i < s_menu_edit_count && off + 512 < cap; i++)
	{
		struct ui_theme_menu_widget_edit const *e = &s_menu_edits[i];

		if (e->widget[0])
		{
			xml_buf_appendf(buf, cap, &off, "  <override");
			xml_buf_append_attr_escaped(buf, cap, &off, "widget", e->widget);
		}
		else if (e->parent[0] && e->child[0])
		{
			xml_buf_appendf(buf, cap, &off, "  <override");
			xml_buf_append_attr_escaped(buf, cap, &off, "parent", e->parent);
			xml_buf_append_attr_escaped(buf, cap, &off, "child", e->child);
		}
		else if (e->bitmap[0])
		{
			xml_buf_appendf(buf, cap, &off, "  <override");
			xml_buf_append_attr_escaped(buf, cap, &off, "bitmap", e->bitmap);
		}
		else
			continue;
		if (e->has_frame)
			xml_buf_appendf(buf, cap, &off, " frame=\"%ld\"", e->frame);
		if (e->has_x)
			xml_buf_appendf(buf, cap, &off, " x=\"%ld\"", e->x);
		if (e->has_y)
			xml_buf_appendf(buf, cap, &off, " y=\"%ld\"", e->y);
		if (e->has_left)
			xml_buf_appendf(buf, cap, &off, " left=\"%ld\"", e->left);
		if (e->has_top)
			xml_buf_appendf(buf, cap, &off, " top=\"%ld\"", e->top);
		if (e->has_width)
			xml_buf_appendf(buf, cap, &off, " width=\"%ld\"", e->width);
		if (e->has_height)
			xml_buf_appendf(buf, cap, &off, " height=\"%ld\"", e->height);
		if (e->has_color)
			xml_buf_append_attr_escaped(buf, cap, &off, "color", e->color);
		if (e->has_align && e->align[0])
			xml_buf_append_attr_escaped(buf, cap, &off, "align", e->align);
		if (e->has_bitmap && e->widget[0])
			xml_buf_append_attr_escaped(buf, cap, &off, "bitmap", e->bitmap);
		if (e->has_png)
			xml_buf_append_attr_escaped(buf, cap, &off, "png", e->png);
		if (e->has_hidden)
			xml_buf_appendf(buf, cap, &off, " hidden=\"%s\"", e->hidden ? "true" : "false");
		xml_buf_appendf(buf, cap, &off, "/>\n");
	}
	xml_buf_appendf(buf, cap, &off, "</menus>\n");
	ok = ui_theme_write_file("menus/overrides.xml", buf, (unsigned long)off);
	free(buf);
	return ok;
}

int ui_theme_menu_edits_clear_hidden(void)
{
	long i;
	int cleared = 0;

	for (i = 0; i < s_menu_edit_count; i++)
	{
		if (s_menu_edits[i].has_hidden || s_menu_edits[i].hidden)
		{
			s_menu_edits[i].has_hidden = 0;
			s_menu_edits[i].hidden = 0;
			cleared++;
		}
	}
	for (i = 0; i < s_overlay_override_count; i++)
	{
		if (s_overlay_overrides[i].hidden)
		{
			s_overlay_overrides[i].hidden = 0;
			cleared++;
		}
	}
	ui_theme_menu_edits_save_xml();
	ui_theme_overlays_save_xml();
	return cleared;
}

long ui_theme_menu_edit_count(void)
{
	return s_menu_edit_count;
}

struct ui_theme_menu_widget_edit const *ui_theme_menu_edit_at(long index)
{
	if (index < 0 || index >= s_menu_edit_count)
		return NULL;
	return &s_menu_edits[index];
}

/* ---------- Canonical Map Stem Resolvers & Per-Map Card Overrides (map_cards.toml) */

char const *ui_theme_campaign_map_id(short level_index)
{
	static char const *const k_sp_ids[10] = {
		"a10", "a30", "a50", "b30", "b40",
		"c10", "c20", "c40", "d20", "d40"
	};
	if (level_index < 0 || level_index >= 10)
		return NULL;
	return k_sp_ids[level_index];
}

char const *ui_theme_stock_mp_map_id(short mp_index)
{
	static char const *const k_mp_ids[19] = {
		"beavercreek", "sidewinder", "damnation", "ratrace", "prisoner", "hangemhigh",
		"chillout", "carousel", "boardingaction", "bloodgulch", "wizard", "putput",
		"longest", "icefields", "deathisland", "dangercanyon", "infinity", "timberland",
		"gephyrophobia"
	};
	if (mp_index < 0 || mp_index >= 19)
		return NULL;
	return k_mp_ids[mp_index];
}

void ui_theme_canonical_map_id(char const *raw_name_or_path, char *out_id, unsigned long out_size)
{
	char const *leaf;
	unsigned long i = 0;

	if (!out_id || !out_size)
		return;
	out_id[0] = 0;
	if (!raw_name_or_path || !*raw_name_or_path)
		return;
	leaf = strrchr(raw_name_or_path, '\\');
	{
		char const *fslash = strrchr(raw_name_or_path, '/');
		if (fslash && (!leaf || fslash > leaf))
			leaf = fslash;
	}
	leaf = leaf ? (leaf + 1) : raw_name_or_path;
	while (*leaf && i + 1 < out_size)
	{
		unsigned char ch = (unsigned char)*leaf++;
		if (ch == '.' && (!UI_THEME_STRCASECMP(leaf - 1, ".map") || !UI_THEME_STRCASECMP(leaf - 1, ".fmp")))
			break;
		if ((ch >= 'A' && ch <= 'Z'))
			out_id[i++] = (char)(ch - 'A' + 'a');
		else if ((ch >= 'a' && ch <= 'z') || (ch >= '0' && ch <= '9') || ch == '_' || ch == '-')
			out_id[i++] = (char)ch;
		else
			out_id[i++] = '_';
	}
	out_id[i] = 0;
}

void ui_theme_map_cards_clear(void)
{
	s_map_card_count = 0;
}

struct ui_theme_map_card_override const *ui_theme_map_card_get(char const *map_id)
{
	long i;

	if (!map_id || !*map_id)
		return NULL;
	for (i = 0; i < s_map_card_count; i++)
	{
		if (!UI_THEME_STRCASECMP(s_map_cards[i].map_id, map_id))
			return &s_map_cards[i];
	}
	return NULL;
}

struct ui_theme_map_card_override *ui_theme_map_card_get_mut(char const *map_id)
{
	long i;
	struct ui_theme_map_card_override *slot;
	char clean[64];

	ui_theme_canonical_map_id(map_id, clean, sizeof(clean));
	if (!clean[0])
		return NULL;
	for (i = 0; i < s_map_card_count; i++)
	{
		if (!UI_THEME_STRCASECMP(s_map_cards[i].map_id, clean))
			return &s_map_cards[i];
	}
	if (s_map_card_count >= UI_THEME_MAX_MAP_CARDS)
		return NULL;
	slot = &s_map_cards[s_map_card_count++];
	memset(slot, 0, sizeof(*slot));
	copy_str(slot->map_id, sizeof(slot->map_id), clean);
	return slot;
}

void ui_theme_map_card_restore(char const *map_id, int had_entry, struct ui_theme_map_card_override const *snapshot)
{
	long i, idx = -1;
	char clean[64];

	ui_theme_canonical_map_id(map_id, clean, sizeof(clean));
	if (!clean[0])
		return;
	for (i = 0; i < s_map_card_count; i++)
	{
		if (!UI_THEME_STRCASECMP(s_map_cards[i].map_id, clean))
		{
			idx = i;
			break;
		}
	}
	if (!had_entry)
	{
		if (idx >= 0)
		{
			for (i = idx; i + 1 < s_map_card_count; i++)
				s_map_cards[i] = s_map_cards[i + 1];
			s_map_card_count--;
		}
		return;
	}
	if (!snapshot)
		return;
	if (idx >= 0)
		s_map_cards[idx] = *snapshot;
	else if (s_map_card_count < UI_THEME_MAX_MAP_CARDS)
		s_map_cards[s_map_card_count++] = *snapshot;
}

int ui_theme_map_card_remove(char const *map_id)
{
	struct ui_theme_map_card_override const *existing = ui_theme_map_card_get(map_id);
	if (!existing)
		return 0;
	ui_theme_map_card_restore(map_id, 0, NULL);
	return 1;
}

long ui_theme_map_card_count(void)
{
	return s_map_card_count;
}

struct ui_theme_map_card_override const *ui_theme_map_card_at(long index)
{
	if (index < 0 || index >= s_map_card_count)
		return NULL;
	return &s_map_cards[index];
}

static void parse_map_cards_into_state(char const *theme_dir)
{
	char path[1200];
	unsigned long sz = 0;
	unsigned char *raw;
	toml_result_t parsed;
	toml_datum_t map_tbl;
	int i;

	if (!theme_dir || !*theme_dir)
		return;
	snprintf(path, sizeof(path), "%s/map_cards.toml", theme_dir);
	raw = read_disk_file(path, &sz);
	if (!raw)
		return;
	parsed = toml_parse((char const *)raw, (int)sz);
	free(raw);
	if (!parsed.ok)
	{
		platform_log("ui_theme: %s: %s", path, parsed.errmsg);
		toml_free(parsed);
		return;
	}
	map_tbl = toml_get(parsed.toptab, "map");
	if (map_tbl.type == TOML_TABLE)
	{
		for (i = 0; i < map_tbl.u.tab.size; i++)
		{
			char const *k = map_tbl.u.tab.key[i];
			toml_datum_t entry = map_tbl.u.tab.value[i];
			toml_datum_t v;
			struct ui_theme_map_card_override *card;

			if (!k || entry.type != TOML_TABLE)
				continue;
			card = ui_theme_map_card_get_mut(k);
			if (!card)
				continue;
			v = toml_get(entry, "name");
			if (v.type == TOML_STRING && v.u.s)
			{
				card->has_name = v.u.s[0] ? 1 : 0;
				copy_str(card->display_name, sizeof(card->display_name), v.u.s);
			}
			v = toml_get(entry, "description");
			if (v.type == TOML_STRING && v.u.s)
			{
				card->has_description = v.u.s[0] ? 1 : 0;
				copy_str(card->description, sizeof(card->description), v.u.s);
			}
			v = toml_get(entry, "image");
			if (v.type == TOML_STRING && v.u.s && path_safe_relative(v.u.s))
			{
				card->has_image = v.u.s[0] ? 1 : 0;
				copy_str(card->image_rel, sizeof(card->image_rel), v.u.s);
			}
		}
	}
	toml_free(parsed);
}

void ui_theme_map_cards_reload(void)
{
	char root[1024], dir[1200];
	char const *chain[8];
	int depth = 0, i;
	struct ui_theme_info const *t;

	s_map_card_count = 0;
	if (!s_initialized)
		return;
	if (ui_theme_is_default_active())
		return;
	{
		long idx = theme_find_by_id(ui_theme_active_id());
		t = (idx >= 0 && idx < s_theme_count) ? &s_themes[idx] : NULL;
	}
	while (t && depth < 8)
	{
		chain[depth++] = t->id;
		if (!t->inherits[0] || !UI_THEME_STRCASECMP(t->inherits, "default"))
			break;
		{
			long pidx = theme_find_by_id(t->inherits);
			struct ui_theme_info const *parent = (pidx >= 0 && pidx < s_theme_count) ? &s_themes[pidx] : NULL;
			int k, loop = 0;
			if (!parent)
				break;
			for (k = 0; k < depth; k++)
			{
				if (!UI_THEME_STRCASECMP(chain[k], parent->id))
					loop = 1;
			}
			if (loop)
				break;
			t = parent;
		}
	}
	themes_root_dir(root, sizeof(root), 0);
	/* Apply inherited parent first, then active theme overrides */
	for (i = depth - 1; i >= 0; i--)
	{
		snprintf(dir, sizeof(dir), "%s/%s", root, chain[i]);
		parse_map_cards_into_state(dir);
	}
}

static void sb_append_toml_escaped(struct ui_strbuf *sb, char const *s)
{
	sb_appendf(sb, "\"");
	while (s && *s)
	{
		unsigned char ch = (unsigned char)*s++;
		if (ch == '\\') sb_appendf(sb, "\\\\");
		else if (ch == '"') sb_appendf(sb, "\\\"");
		else if (ch == '\n') sb_appendf(sb, "\\n");
		else if (ch == '\t') sb_appendf(sb, "\\t");
		else if (ch == '\r') {}
		else if (ch < 0x20 || ch == 0x7F) sb_appendf(sb, "\\u%04X", (unsigned int)ch);
		else sb_appendf(sb, "%c", (char)ch);
	}
	sb_appendf(sb, "\"");
}

int ui_theme_map_cards_save_toml(void)
{
	struct ui_strbuf sb;
	long i;
	int ok;

	theme_snapshot_active_file("map_cards.toml", "map_cards.toml");
	memset(&sb, 0, sizeof(sb));
	sb_appendf(&sb,
		"# FaberCE Per-Map Card Overrides (bound by canonical map stem)\n"
		"# Generated by FaberCE UI Forge Mode [F7] / Theme Studio\n\n");
	for (i = 0; i < s_map_card_count; i++)
	{
		struct ui_theme_map_card_override const *c = &s_map_cards[i];
		if (!c->has_name && !c->has_description && !c->has_image)
			continue;
		sb_appendf(&sb, "[map.\"%s\"]\n", c->map_id);
		if (c->has_name)
		{
			sb_appendf(&sb, "name = ");
			sb_append_toml_escaped(&sb, c->display_name);
			sb_appendf(&sb, "\n");
		}
		if (c->has_description)
		{
			sb_appendf(&sb, "description = ");
			sb_append_toml_escaped(&sb, c->description);
			sb_appendf(&sb, "\n");
		}
		if (c->has_image && c->image_rel[0])
		{
			sb_appendf(&sb, "image = ");
			sb_append_toml_escaped(&sb, c->image_rel);
			sb_appendf(&sb, "\n");
		}
		sb_appendf(&sb, "\n");
	}
	ok = ui_theme_write_file("map_cards.toml", sb.data ? sb.data : "", (unsigned long)sb.len);
	free(sb.data);
	return ok;
}

int ui_theme_restore_last_backup(char *status_out, unsigned long status_size)
{
	char const *id = ui_theme_active_id();
	char root[1024], dir[1200];
	static char const *const pairs[5][2] = {
		{ "menus_overrides.xml", "menus/overrides.xml" },
		{ "hud_layout.xml", "05_hud/hud_layout.xml" },
		{ "overlays.xml", "overlays/overlays.xml" },
		{ "map_cards.toml", "map_cards.toml" },
		{ "theme.toml", "theme.toml" },
	};
	int restored = 0, i;

	if (!s_initialized)
		ui_theme_init();
	if (!id || !UI_THEME_STRCASECMP(id, "default"))
	{
		if (status_out && status_size)
			copy_str(status_out, status_size, "DEFAULT UI IS ALREADY ACTIVE");
		return 0;
	}
	themes_root_dir(root, sizeof(root), 0);
	snprintf(dir, sizeof(dir), "%s/%s", root, id);
	for (i = 0; i < 5; i++)
	{
		char src[1200], dst[1200];
		snprintf(src, sizeof(src), "%s/backup_last_good/%s", dir, pairs[i][0]);
		snprintf(dst, sizeof(dst), "%s/%s", dir, pairs[i][1]);
		if (copy_disk_file_to(src, dst))
			restored++;
	}
	if (!restored)
	{
		if (status_out && status_size)
			copy_str(status_out, status_size, "NO BACKUP SNAPSHOT YET (USE DEFAULT UI TO RESET)");
		return 0;
	}
	ui_theme_reload_all_configs();
	ui_theme_request_reload();
	if (status_out && status_size)
		snprintf(status_out, (size_t)status_size, "RESTORED LAST GOOD SNAPSHOT (%d FILES)", restored);
	return 1;
}

static long clamp_theme_coord_val(long v)
{
	if (v < -1200) return -1200;
	if (v > 1800) return 1800;
	return v;
}

static int is_shared_list_item_widget(char const *name)
{
	if (!name || !name[0])
		return 0;
	if (contains_ci(name, "list_item") || contains_ci(name, "common_button"))
		return 1;
	{
		size_t n = strlen(name);
		if (n >= 5 && !UI_THEME_STRCASECMP(name + n - 5, "/item"))
			return 1;
	}
	return 0;
}

static char *find_toml_section_header(char *text, char const *header)
{
	char *line = text;
	size_t hlen;

	if (!text || !header)
		return NULL;
	hlen = strlen(header);
	while (line && *line)
	{
		char *p = line;
		while (*p == ' ' || *p == '\t')
			p++;
		if (strncmp(p, header, hlen) == 0)
		{
			char next = p[hlen];
			if (next == '\0' || next == '\r' || next == '\n' ||
				next == ' ' || next == '\t' || next == '#')
				return p;
		}
		line = strchr(line, '\n');
		if (!line)
			break;
		line++;
	}
	return NULL;
}

static int menu_widget_edit_has_payload(struct ui_theme_menu_widget_edit const *e)
{
	if (!e)
		return 0;
	if (e->has_x || e->has_y || e->has_left || e->has_top || e->has_width || e->has_height ||
		e->has_color || e->has_png || e->has_hidden)
		return 1;
	if (e->has_align && e->align[0])
		return 1;
	if (e->has_bitmap && e->widget[0] && e->bitmap[0])
		return 1;
	if (!e->widget[0] && e->bitmap[0] && (e->has_frame || e->has_png || e->has_hidden))
		return 1;
	return 0;
}

int ui_theme_sync_repair_active(char *status_out, unsigned long status_size)
{
	char const *id;
	char root[1024], theme_dir[1200], toml_path[1200];
	unsigned int i;
	long added_assets = 0;
	long repaired_edits = 0;
	struct ui_strbuf missing_toml = { NULL, 0, 0 };
	static char const *const base_dirs[9] = {
		"01_logos_and_headers", "02_buttons_and_panels", "03_menu_screens_and_maps",
		"04_medals_skulls_and_icons", "05_hud", "06_social_drawer",
		"07_forge_ui", "07_forge_ui/radial", "08_fonts_and_cursor"
	};

	if (!s_initialized)
		ui_theme_init();
	id = ui_theme_active_id();
	if (!id || !UI_THEME_STRCASECMP(id, "default"))
	{
		if (status_out && status_size)
			copy_str(status_out, status_size, "DEFAULT THEME IS ALREADY UP TO DATE");
		return 1;
	}

	themes_root_dir(root, sizeof(root), 1);
	snprintf(theme_dir, sizeof(theme_dir), "%s/%s", root, id);
	posix_make_directory(theme_dir);
	for (i = 0; i < 9; i++)
	{
		char dpath[1200];
		snprintf(dpath, sizeof(dpath), "%s/%s", theme_dir, base_dirs[i]);
		posix_make_directory(dpath);
	}
	ui_theme_ensure_skull_dirs_and_guide(theme_dir, 0);
	theme_backup_active_files();

	/* 1. Copy missing built-in PNGs (without overwriting user edits) & queue missing [bitmaps] mappings. */
	for (i = 0; i < menu_files_embedded_count; i++)
	{
		const struct menu_file_embedded *emb = &menu_files_embedded[i];
		size_t plen;
		char rel_cat[256];
		char dst_path[1200];
		char existing_rel[256];
		struct posix_file_information st;

		if (!emb->path || !emb->data || !emb->size)
			continue;
		plen = strlen(emb->path);
		if (plen <= 4 || UI_THEME_STRCASECMP(emb->path + plen - 4, ".png") != 0)
			continue;
		menu_png_category_rel(emb->path, rel_cat, sizeof(rel_cat));
		snprintf(dst_path, sizeof(dst_path), "%s/%s", theme_dir, rel_cat);
		if (posix_stat(dst_path, &st) != 0)
		{
			make_parent_dirs(dst_path);
			if (write_binary_file(dst_path, emb->data, (unsigned long)emb->size))
				added_assets++;
		}
		if (!ui_theme_asset_map_lookup(UI_THEME_SECTION_BITMAPS, emb->path, existing_rel, sizeof(existing_rel)))
		{
			sb_appendf(&missing_toml, "\"%s\" = \"%s\"\n", emb->path, rel_cat);
		}
	}

	if (missing_toml.data && missing_toml.len > 0)
	{
		unsigned long tsz = 0;
		unsigned char *traw;

		snprintf(toml_path, sizeof(toml_path), "%s/theme.toml", theme_dir);
		traw = read_disk_file(toml_path, &tsz);
		if (traw)
		{
			char *tstr = (char *)malloc((size_t)tsz + 1);
			if (tstr)
			{
				char *bsec;
				struct ui_strbuf merged = { NULL, 0, 0 };

				memcpy(tstr, traw, (size_t)tsz);
				tstr[tsz] = '\0';
				bsec = find_toml_section_header(tstr, "[bitmaps]");
				if (bsec)
				{
					char *eol = strchr(bsec, '\n');
					size_t split = eol ? (size_t)((eol - tstr) + 1) : (size_t)tsz;
					sb_append_raw(&merged, tstr, split);
					if (!eol)
						sb_append_raw(&merged, "\n", 1);
					sb_append_raw(&merged, missing_toml.data, missing_toml.len);
					if (split < (size_t)tsz)
						sb_append_raw(&merged, tstr + split, (size_t)tsz - split);
				}
				else
				{
					sb_append_raw(&merged, tstr, (size_t)tsz);
					sb_appendf(&merged, "\n[bitmaps]\n");
					sb_append_raw(&merged, missing_toml.data, missing_toml.len);
				}
				if (merged.data)
					write_text_file(toml_path, merged.data);
				free(merged.data);
				free(tstr);
			}
			free(traw);
		}
		else
		{
			struct ui_strbuf fresh = { NULL, 0, 0 };
			sb_appendf(&fresh,
				"name = \"%s\"\n"
				"id = \"%s\"\n"
				"inherits = \"default\"\n\n"
				"[bitmaps]\n", id, id);
			sb_append_raw(&fresh, missing_toml.data, missing_toml.len);
			if (fresh.data)
				write_text_file(toml_path, fresh.data);
			free(fresh.data);
		}
	}
	free(missing_toml.data);

	/* 2. Repair malformed bounds/coords and shared list-item accidental hiding in menus/overrides.xml. */
	ui_theme_menu_edits_reload();
	for (i = 0; i < (unsigned int)s_menu_edit_count; i++)
	{
		struct ui_theme_menu_widget_edit *e = &s_menu_edits[i];
		if (e->has_x)
		{
			long cx = clamp_theme_coord_val(e->x);
			if (cx != e->x) { e->x = cx; repaired_edits++; }
		}
		if (e->has_y)
		{
			long cy = clamp_theme_coord_val(e->y);
			if (cy != e->y) { e->y = cy; repaired_edits++; }
		}
		if (e->has_left)
		{
			long cl = clamp_theme_coord_val(e->left);
			if (cl != e->left) { e->left = cl; repaired_edits++; }
		}
		if (e->has_top)
		{
			long ct = clamp_theme_coord_val(e->top);
			if (ct != e->top) { e->top = ct; repaired_edits++; }
		}
		if (e->has_width && (e->width <= 0 || e->width > 2048))
		{
			e->has_width = 0;
			repaired_edits++;
		}
		if (e->has_height && (e->height <= 0 || e->height > 2048))
		{
			e->has_height = 0;
			repaired_edits++;
		}
		if (e->has_hidden && e->hidden && is_shared_list_item_widget(e->widget))
		{
			e->has_hidden = 0;
			e->hidden = 0;
			repaired_edits++;
		}
	}
	{
		long write_idx = 0;
		for (i = 0; i < (unsigned int)s_menu_edit_count; i++)
		{
			if (menu_widget_edit_has_payload(&s_menu_edits[i]))
			{
				if (write_idx != (long)i)
					s_menu_edits[write_idx] = s_menu_edits[i];
				write_idx++;
			}
		}
		s_menu_edit_count = write_idx;
	}
	ui_theme_menu_edits_save_xml();
	ui_theme_scan();
	ui_theme_reload_all_configs();
	ui_theme_request_reload();

	platform_log("ui_theme: synced active theme '%s' (+%ld assets, %ld overrides repaired)",
		id, added_assets, repaired_edits);
	if (status_out && status_size)
	{
		snprintf(status_out, (size_t)status_size,
			"SYNCED THEME: +%ld ASSETS, %ld REPAIRED", added_assets, repaired_edits);
	}
	return 1;
}

/* ---------- Per-Menu Classic/Modern Layout Overrides ([menu_layouts]) */

static int theme_resolve_inherited_layout(int slot)
{
	char cur_id[UI_THEME_ID_MAX];
	int hop;

	copy_str(cur_id, sizeof(cur_id), ui_theme_active_id());
	if (!UI_THEME_STRCASECMP(cur_id, "default"))
		return UI_THEME_LAYOUT_MODE_INHERIT;
	for (hop = 0; hop < 4 && cur_id[0] && UI_THEME_STRCASECMP(cur_id, "default"); hop++)
	{
		long idx = theme_find_by_id(cur_id);
		if (idx < 0)
			break;
		if (slot >= 0 && slot < UI_THEME_LAYOUT_SLOT_COUNT &&
			s_themes[idx].menu_layouts[slot] != UI_THEME_LAYOUT_MODE_INHERIT)
			return s_themes[idx].menu_layouts[slot];
		if (!s_themes[idx].inherits[0] || !UI_THEME_STRCASECMP(s_themes[idx].inherits, cur_id))
			break;
		copy_str(cur_id, sizeof(cur_id), s_themes[idx].inherits);
	}
	return UI_THEME_LAYOUT_MODE_INHERIT;
}

static int theme_resolve_inherited_map_strip(void)
{
	char cur_id[UI_THEME_ID_MAX];
	int hop;

	copy_str(cur_id, sizeof(cur_id), ui_theme_active_id());
	if (!UI_THEME_STRCASECMP(cur_id, "default"))
		return UI_THEME_MAP_STRIP_INHERIT;
	for (hop = 0; hop < 4 && cur_id[0] && UI_THEME_STRCASECMP(cur_id, "default"); hop++)
	{
		long idx = theme_find_by_id(cur_id);
		if (idx < 0)
			break;
		if (s_themes[idx].map_selection_layout != UI_THEME_MAP_STRIP_INHERIT)
			return s_themes[idx].map_selection_layout;
		if (!s_themes[idx].inherits[0] || !UI_THEME_STRCASECMP(s_themes[idx].inherits, cur_id))
			break;
		copy_str(cur_id, sizeof(cur_id), s_themes[idx].inherits);
	}
	return UI_THEME_MAP_STRIP_INHERIT;
}

static int theme_resolve_inherited_map_thumb(void)
{
	char cur_id[UI_THEME_ID_MAX];
	int hop;

	copy_str(cur_id, sizeof(cur_id), ui_theme_active_id());
	if (!UI_THEME_STRCASECMP(cur_id, "default"))
		return UI_THEME_MAP_THUMB_INHERIT;
	for (hop = 0; hop < 4 && cur_id[0] && UI_THEME_STRCASECMP(cur_id, "default"); hop++)
	{
		long idx = theme_find_by_id(cur_id);
		if (idx < 0)
			break;
		if (s_themes[idx].map_thumbnail_style != UI_THEME_MAP_THUMB_INHERIT)
			return s_themes[idx].map_thumbnail_style;
		if (!s_themes[idx].inherits[0] || !UI_THEME_STRCASECMP(s_themes[idx].inherits, cur_id))
			break;
		copy_str(cur_id, sizeof(cur_id), s_themes[idx].inherits);
	}
	return UI_THEME_MAP_THUMB_INHERIT;
}

void ui_theme_menu_layouts_reload(void)
{
	int s;
	long idx;

	memset(s_live_menu_layouts, 0, sizeof(s_live_menu_layouts));
	s_live_map_strip = UI_THEME_MAP_STRIP_INHERIT;
	s_live_map_thumb = UI_THEME_MAP_THUMB_INHERIT;
	s_live_layouts_loaded = 1;

	if (!s_initialized)
		return;
	if (ui_theme_is_default_active())
		return;
	idx = theme_find_by_id(ui_theme_active_id());
	if (idx <= 0 || idx >= s_theme_count)
		return;
	for (s = 0; s < UI_THEME_LAYOUT_SLOT_COUNT; s++)
		s_live_menu_layouts[s] = s_themes[idx].menu_layouts[s];
	s_live_map_strip = s_themes[idx].map_selection_layout;
	s_live_map_thumb = s_themes[idx].map_thumbnail_style;
}

int ui_theme_menu_layout_get_override(int slot)
{
	if (!s_initialized)
		ui_theme_init();
	if (!s_live_layouts_loaded)
		ui_theme_menu_layouts_reload();
	if (slot < 0 || slot >= UI_THEME_LAYOUT_SLOT_COUNT)
		return UI_THEME_LAYOUT_MODE_INHERIT;
	return s_live_menu_layouts[slot];
}

void ui_theme_menu_layout_set_override(int slot, int mode)
{
	if (!s_initialized)
		ui_theme_init();
	if (!s_live_layouts_loaded)
		ui_theme_menu_layouts_reload();
	if (slot < 0 || slot >= UI_THEME_LAYOUT_SLOT_COUNT)
		return;
	if (mode < UI_THEME_LAYOUT_MODE_INHERIT || mode > UI_THEME_LAYOUT_MODE_MODERN)
		mode = UI_THEME_LAYOUT_MODE_INHERIT;
	s_live_menu_layouts[slot] = mode;
}

int ui_theme_menu_uses_modern(int slot)
{
	int mode;
	char const *global_cfg;

	if (!s_initialized)
		ui_theme_init();
	if (!s_live_layouts_loaded)
		ui_theme_menu_layouts_reload();
	if (slot >= 0 && slot < UI_THEME_LAYOUT_SLOT_COUNT)
	{
		mode = s_live_menu_layouts[slot];
		if (mode == UI_THEME_LAYOUT_MODE_CLASSIC)
			return 0;
		if (mode == UI_THEME_LAYOUT_MODE_MODERN)
			return 1;
		mode = theme_resolve_inherited_layout(slot);
		if (mode == UI_THEME_LAYOUT_MODE_CLASSIC)
			return 0;
		if (mode == UI_THEME_LAYOUT_MODE_MODERN)
			return 1;
	}
	global_cfg = config_string("display.ui_layout");
	return (global_cfg && !UI_THEME_STRCASECMP(global_cfg, "modern")) ? 1 : 0;
}

char const *ui_theme_menu_layout_slot_key(int slot)
{
	if (slot < 0 || slot >= UI_THEME_LAYOUT_SLOT_COUNT)
		return "";
	return k_menu_layout_keys[slot];
}

char const *ui_theme_menu_layout_slot_label(int slot)
{
	if (slot < 0 || slot >= UI_THEME_LAYOUT_SLOT_COUNT)
		return "";
	return k_menu_layout_labels[slot];
}

int ui_theme_map_strip_get_override(void)
{
	if (!s_initialized)
		ui_theme_init();
	if (!s_live_layouts_loaded)
		ui_theme_menu_layouts_reload();
	return s_live_map_strip;
}

void ui_theme_map_strip_set_override(int mode)
{
	if (!s_initialized)
		ui_theme_init();
	if (!s_live_layouts_loaded)
		ui_theme_menu_layouts_reload();
	if (mode < UI_THEME_MAP_STRIP_INHERIT || mode > UI_THEME_MAP_STRIP_FILMSTRIP)
		mode = UI_THEME_MAP_STRIP_INHERIT;
	s_live_map_strip = mode;
}

int ui_theme_map_selection_uses_filmstrip(void)
{
	int mode;
	char const *cfg;

	if (!s_initialized)
		ui_theme_init();
	if (!s_live_layouts_loaded)
		ui_theme_menu_layouts_reload();
	mode = s_live_map_strip;
	if (mode == UI_THEME_MAP_STRIP_ORIGINAL)
		return 0;
	if (mode == UI_THEME_MAP_STRIP_FILMSTRIP)
		return 1;
	mode = theme_resolve_inherited_map_strip();
	if (mode == UI_THEME_MAP_STRIP_ORIGINAL)
		return 0;
	if (mode == UI_THEME_MAP_STRIP_FILMSTRIP)
		return 1;
	cfg = config_string("display.map_selection_layout");
	return (cfg && !UI_THEME_STRCASECMP(cfg, "filmstrip")) ? 1 : 0;
}

int ui_theme_map_thumb_get_override(void)
{
	if (!s_initialized)
		ui_theme_init();
	if (!s_live_layouts_loaded)
		ui_theme_menu_layouts_reload();
	return s_live_map_thumb;
}

void ui_theme_map_thumb_set_override(int mode)
{
	if (!s_initialized)
		ui_theme_init();
	if (!s_live_layouts_loaded)
		ui_theme_menu_layouts_reload();
	if (mode < UI_THEME_MAP_THUMB_INHERIT || mode > UI_THEME_MAP_THUMB_ORIGINAL)
		mode = UI_THEME_MAP_THUMB_INHERIT;
	s_live_map_thumb = mode;
}

int ui_theme_map_thumbnails_use_original(void)
{
	int mode;
	char const *cfg;

	if (!s_initialized)
		ui_theme_init();
	if (!s_live_layouts_loaded)
		ui_theme_menu_layouts_reload();
	mode = s_live_map_thumb;
	if (mode == UI_THEME_MAP_THUMB_DEFAULT)
		return 0;
	if (mode == UI_THEME_MAP_THUMB_ORIGINAL)
		return 1;
	mode = theme_resolve_inherited_map_thumb();
	if (mode == UI_THEME_MAP_THUMB_DEFAULT)
		return 0;
	if (mode == UI_THEME_MAP_THUMB_ORIGINAL)
		return 1;
	cfg = config_string("display.map_thumbnail_style");
	return (cfg && !UI_THEME_STRCASECMP(cfg, "original")) ? 1 : 0;
}

int ui_theme_menu_layouts_save_toml(void)
{
	char active_id[UI_THEME_ID_MAX];
	char root[1024], toml_path[1200];
	unsigned long sz = 0;
	unsigned char *raw;
	struct ui_strbuf sec = { NULL, 0, 0 };
	struct ui_strbuf out = { NULL, 0, 0 };
	int s, ok = 0;
	long idx;

	if (!s_initialized)
		ui_theme_init();
	if (!ui_theme_ensure_editable_active(active_id, sizeof(active_id)))
		return 0;
	theme_snapshot_active_file("theme.toml", "theme.toml");
	themes_root_dir(root, sizeof(root), 1);
	snprintf(toml_path, sizeof(toml_path), "%s/%s/theme.toml", root, active_id);

	sb_appendf(&sec, "[menu_layouts]\n");
	for (s = 0; s < UI_THEME_LAYOUT_SLOT_COUNT; s++)
		sb_appendf(&sec, "%s = \"%s\"\n", k_menu_layout_keys[s], layout_mode_to_str(s_live_menu_layouts[s]));
	sb_appendf(&sec, "map_selection_layout = \"%s\"\n", map_strip_to_str(s_live_map_strip));
	sb_appendf(&sec, "map_thumbnail_style = \"%s\"\n", map_thumb_to_str(s_live_map_thumb));

	raw = read_disk_file(toml_path, &sz);
	if (raw)
	{
		char *tstr = (char *)malloc((size_t)sz + 1);
		if (tstr)
		{
			char *msec;

			memcpy(tstr, raw, (size_t)sz);
			tstr[sz] = '\0';
			msec = find_toml_section_header(tstr, "[menu_layouts]");
			if (msec)
			{
				size_t prefix_len = (size_t)(msec - tstr);
				char *p = strchr(msec, '\n');
				char *next_sec = NULL;

				while (p)
				{
					char *ls = p + 1;
					char *ws = ls;
					while (*ws == ' ' || *ws == '\t')
						ws++;
					if (*ws == '[')
					{
						next_sec = ls;
						break;
					}
					p = strchr(ls, '\n');
				}
				if (prefix_len > 0)
					sb_append_raw(&out, tstr, prefix_len);
				sb_append_raw(&out, sec.data, sec.len);
				if (next_sec)
				{
					sb_appendf(&out, "\n");
					sb_append_raw(&out, next_sec, strlen(next_sec));
				}
			}
			else
			{
				sb_append_raw(&out, tstr, (size_t)sz);
				if (sz > 0 && tstr[sz - 1] != '\n')
					sb_appendf(&out, "\n");
				sb_appendf(&out, "\n");
				sb_append_raw(&out, sec.data, sec.len);
			}
			if (out.data)
				ok = write_text_file(toml_path, out.data);
			free(tstr);
		}
		free(raw);
	}
	else
	{
		sb_appendf(&out,
			"name = \"%s\"\n"
			"id = \"%s\"\n"
			"author = \"Player\"\n"
			"version = \"1.0\"\n"
			"inherits = \"default\"\n"
			"description = \"Customized UI & HUD layout\"\n\n",
			active_id, active_id);
		sb_append_raw(&out, sec.data, sec.len);
		if (out.data)
			ok = write_text_file(toml_path, out.data);
	}
	free(sec.data);
	free(out.data);

	ui_theme_scan();
	idx = theme_find_by_id(active_id);
	if (idx > 0 && idx < s_theme_count)
	{
		for (s = 0; s < UI_THEME_LAYOUT_SLOT_COUNT; s++)
			s_themes[idx].menu_layouts[s] = s_live_menu_layouts[s];
		s_themes[idx].map_selection_layout = s_live_map_strip;
		s_themes[idx].map_thumbnail_style = s_live_map_thumb;
	}
	return ok;
}

/* ---------- theme-linked custom UI map & style */

int ui_theme_linked_ui_map(char *out_id, unsigned long out_size)
{
	char cur_id[UI_THEME_ID_MAX];
	int hop;

	if (out_id && out_size)
		out_id[0] = 0;
	if (!s_initialized)
		ui_theme_init();
	copy_str(cur_id, sizeof(cur_id), ui_theme_active_id());
	for (hop = 0; hop < 8 && cur_id[0] && UI_THEME_STRCASECMP(cur_id, "default"); hop++)
	{
		long idx = theme_find_by_id(cur_id);
		if (idx <= 0 || idx >= s_theme_count)
			break;
		if (s_themes[idx].ui_map[0])
		{
			if (out_id && out_size)
				copy_str(out_id, out_size, s_themes[idx].ui_map);
			return 1;
		}
		copy_str(cur_id, sizeof(cur_id), s_themes[idx].inherits);
	}
	return 0;
}

int ui_theme_linked_ui_style(char *out_style, unsigned long out_size)
{
	char cur_id[UI_THEME_ID_MAX];
	int hop;

	if (out_style && out_size)
		out_style[0] = 0;
	if (!s_initialized)
		ui_theme_init();
	copy_str(cur_id, sizeof(cur_id), ui_theme_active_id());
	for (hop = 0; hop < 8 && cur_id[0] && UI_THEME_STRCASECMP(cur_id, "default"); hop++)
	{
		long idx = theme_find_by_id(cur_id);
		if (idx <= 0 || idx >= s_theme_count)
			break;
		if (s_themes[idx].ui_style[0])
		{
			if (out_style && out_size)
				copy_str(out_style, out_size, s_themes[idx].ui_style);
			return 1;
		}
		copy_str(cur_id, sizeof(cur_id), s_themes[idx].inherits);
	}
	return 0;
}

static int theme_ui_map_spec_safe(char const *spec)
{
	char const *p;

	if (!spec || !spec[0])
		return 0;
	if (spec[0] == '/' || spec[0] == '\\')
		return 0;
	if (strchr(spec, ':') != NULL)
		return 0;
	for (p = spec; *p; p++)
	{
		if (p[0] == '.' && p[1] == '.' && (p == spec || p[-1] == '/' || p[-1] == '\\'))
			return 0;
	}
	return 1;
}

int ui_theme_resolve_ui_map_file(char const *map_spec, char *out_path, unsigned long out_size)
{
	char clean[256];
	char stripped[256];
	char cur_id[UI_THEME_ID_MAX];
	char root[1024];
	char candidate[1400];
	struct posix_file_information info;
	size_t i, len, slen;
	int hop;

	if (out_path && out_size)
		out_path[0] = 0;
	if (!theme_ui_map_spec_safe(map_spec))
		return 0;
	if (!s_initialized)
		ui_theme_init();
	copy_str(clean, sizeof(clean), map_spec);
	for (i = 0; clean[i]; i++)
	{
		if (clean[i] == '\\')
			clean[i] = '/';
	}
	len = strlen(clean);
	if (len > 12 && !UI_THEME_STRNCASECMP(clean, "custom_maps/", 12))
		copy_str(stripped, sizeof(stripped), clean + 12);
	else if (len > 5 && !UI_THEME_STRNCASECMP(clean, "maps/", 5))
		copy_str(stripped, sizeof(stripped), clean + 5);
	else
		stripped[0] = 0;
	slen = strlen(stripped);

	themes_root_dir(root, sizeof(root), 0);
	copy_str(cur_id, sizeof(cur_id), ui_theme_active_id());
	for (hop = 0; hop < 8 && cur_id[0] && UI_THEME_STRCASECMP(cur_id, "default"); hop++)
	{
		long idx = theme_find_by_id(cur_id);
		int pass;

		if (idx <= 0 || idx >= s_theme_count)
			break;
		for (pass = 0; pass < 8; pass++)
		{
			if (pass == 0)
				snprintf(candidate, sizeof(candidate), "%s/%s/%s", root, cur_id, clean);
			else if (pass == 1)
			{
				if (len > 4 && !UI_THEME_STRCASECMP(clean + len - 4, ".map"))
					continue;
				snprintf(candidate, sizeof(candidate), "%s/%s/%s.map", root, cur_id, clean);
			}
			else if (pass == 2)
				snprintf(candidate, sizeof(candidate), "%s/%s/maps/%s", root, cur_id, clean);
			else if (pass == 3)
			{
				if (len > 4 && !UI_THEME_STRCASECMP(clean + len - 4, ".map"))
					continue;
				snprintf(candidate, sizeof(candidate), "%s/%s/maps/%s.map", root, cur_id, clean);
			}
			else if (pass == 4)
			{
				if (!stripped[0] || !theme_ui_map_spec_safe(stripped))
					continue;
				snprintf(candidate, sizeof(candidate), "%s/%s/maps/%s", root, cur_id, stripped);
			}
			else if (pass == 5)
			{
				if (!stripped[0] || !theme_ui_map_spec_safe(stripped) ||
					(slen > 4 && !UI_THEME_STRCASECMP(stripped + slen - 4, ".map")))
					continue;
				snprintf(candidate, sizeof(candidate), "%s/%s/maps/%s.map", root, cur_id, stripped);
			}
			else if (pass == 6)
			{
				if (!stripped[0] || !theme_ui_map_spec_safe(stripped))
					continue;
				snprintf(candidate, sizeof(candidate), "%s/%s/%s", root, cur_id, stripped);
			}
			else
			{
				if (!stripped[0] || !theme_ui_map_spec_safe(stripped) ||
					(slen > 4 && !UI_THEME_STRCASECMP(stripped + slen - 4, ".map")))
					continue;
				snprintf(candidate, sizeof(candidate), "%s/%s/%s.map", root, cur_id, stripped);
			}
			if (posix_stat(candidate, &info) == 0 && !(info.flags & _posix_file_is_directory))
			{
				if (out_path && out_size)
					copy_str(out_path, out_size, candidate);
				return 1;
			}
		}
		copy_str(cur_id, sizeof(cur_id), s_themes[idx].inherits);
	}
	return 0;
}

static int toml_line_is_key(char const *line, char const *key)
{
	char const *p = line;
	size_t klen = strlen(key);

	while (*p == ' ' || *p == '\t')
		p++;
	if (strncmp(p, key, klen) != 0)
		return 0;
	p += klen;
	while (*p == ' ' || *p == '\t')
		p++;
	return (*p == '=') ? 1 : 0;
}

int ui_theme_set_linked_ui_map(char const *ui_map_id, char const *ui_style_str, char *status_out, unsigned long status_size)
{
	char active_id[UI_THEME_ID_MAX];
	char root[1024], toml_path[1200];
	unsigned long sz = 0;
	unsigned char *raw;
	struct ui_strbuf out = { NULL, 0, 0 };
	int ok = 0;
	int wrote_map = 0;
	int wrote_style = 0;
	int in_section = 0;
	int has_map = (ui_map_id && ui_map_id[0]) ? 1 : 0;
	int has_style = (ui_style_str && ui_style_str[0]) ? 1 : 0;

	if (!s_initialized)
		ui_theme_init();
	copy_str(active_id, sizeof(active_id), ui_theme_active_id());
	if (!active_id[0] || !UI_THEME_STRCASECMP(active_id, "default"))
	{
		if (status_out && status_size)
			copy_str(status_out, status_size, "Switch to or create a custom theme first to link a UI map.");
		return 0;
	}
	theme_snapshot_active_file("theme.toml", "theme.toml");
	themes_root_dir(root, sizeof(root), 1);
	snprintf(toml_path, sizeof(toml_path), "%s/%s/theme.toml", root, active_id);
	raw = read_disk_file(toml_path, &sz);
	if (raw)
	{
		char *tstr = (char *)malloc((size_t)sz + 1);
		if (tstr)
		{
			char *line = tstr;

			memcpy(tstr, raw, (size_t)sz);
			tstr[sz] = '\0';
			while (*line)
			{
				char *nl = strchr(line, '\n');
				size_t line_len = nl ? (size_t)(nl - line + 1) : strlen(line);
				char *ws = line;

				while (*ws == ' ' || *ws == '\t')
					ws++;
				if (!in_section && *ws == '[')
				{
					if (has_map && !wrote_map)
					{
						sb_appendf(&out, "ui_map = \"%s\"\n", ui_map_id);
						wrote_map = 1;
					}
					if (has_style && !wrote_style)
					{
						sb_appendf(&out, "ui_style = \"%s\"\n", ui_style_str);
						wrote_style = 1;
					}
					if (out.len > 0 && out.data[out.len - 1] != '\n')
						sb_appendf(&out, "\n");
					in_section = 1;
				}
				if (!in_section && toml_line_is_key(line, "ui_map"))
				{
					if (has_map && !wrote_map)
					{
						sb_appendf(&out, "ui_map = \"%s\"\n", ui_map_id);
						wrote_map = 1;
					}
				}
				else if (!in_section && toml_line_is_key(line, "ui_style"))
				{
					if (has_style && !wrote_style)
					{
						sb_appendf(&out, "ui_style = \"%s\"\n", ui_style_str);
						wrote_style = 1;
					}
				}
				else
				{
					sb_append_raw(&out, line, line_len);
				}
				line = nl ? (nl + 1) : (line + line_len);
			}
			if (has_map && !wrote_map)
			{
				if (out.len > 0 && out.data[out.len - 1] != '\n')
					sb_appendf(&out, "\n");
				sb_appendf(&out, "ui_map = \"%s\"\n", ui_map_id);
			}
			if (has_style && !wrote_style)
			{
				if (out.len > 0 && out.data[out.len - 1] != '\n')
					sb_appendf(&out, "\n");
				sb_appendf(&out, "ui_style = \"%s\"\n", ui_style_str);
			}
			if (out.data)
				ok = write_text_file(toml_path, out.data);
			free(tstr);
		}
		free(raw);
	}
	else
	{
		sb_appendf(&out,
			"name = \"%s\"\n"
			"id = \"%s\"\n"
			"author = \"Player\"\n"
			"version = \"1.0\"\n"
			"inherits = \"default\"\n"
			"description = \"Customized UI & HUD layout\"\n",
			active_id, active_id);
		if (has_map)
			sb_appendf(&out, "ui_map = \"%s\"\n", ui_map_id);
		if (has_style)
			sb_appendf(&out, "ui_style = \"%s\"\n", ui_style_str);
		if (out.data)
			ok = write_text_file(toml_path, out.data);
	}
	free(out.data);
	if (ok)
	{
		ui_theme_scan();
		if (status_out && status_size)
		{
			if (has_map)
				snprintf(status_out, (size_t)status_size, "LINKED THEME '%s' TO %s", active_id, ui_map_id);
			else
				snprintf(status_out, (size_t)status_size, "UNLINKED THEME UI MAP (STOCK UI.MAP)");
		}
		platform_log("ui_theme: theme '%s' linked ui_map='%s' ui_style='%s'",
			active_id, has_map ? ui_map_id : "", has_style ? ui_style_str : "");
	}
	else if (status_out && status_size)
	{
		copy_str(status_out, status_size, "Failed to update theme.toml");
	}
	return ok;
}

int ui_theme_link_and_bundle_ui_map(
	char const *ui_map_id,
	char const *ui_style_str,
	char const *disk_map_path,
	int is_default_stock,
	char *status_out,
	unsigned long status_size)
{
	char active_id[UI_THEME_ID_MAX];
	char root[1024];
	char dst_path[1280];
	char linked_spec[256];
	char leaf[160];
	char const *slash;
	size_t llen;
	int bundled = 0;
	int ok;

	if (!s_initialized)
		ui_theme_init();
	copy_str(active_id, sizeof(active_id), ui_theme_active_id());
	if (!active_id[0] || !UI_THEME_STRCASECMP(active_id, "default"))
	{
		if (status_out && status_size)
			copy_str(status_out, status_size, "Switch to or create a custom theme first to link a UI map.");
		return 0;
	}

	/* Never copy or bundle stock Xbox ui.map; unlink instead. */
	if (!ui_map_id || !ui_map_id[0] || is_default_stock)
		return ui_theme_set_linked_ui_map("", ui_style_str, status_out, status_size);

	copy_str(linked_spec, sizeof(linked_spec), ui_map_id);
	leaf[0] = 0;

	if (disk_map_path && disk_map_path[0])
	{
		slash = strrchr(disk_map_path, '/');
		if (!slash)
			slash = strrchr(disk_map_path, '\\');
		copy_str(leaf, sizeof(leaf), slash ? (slash + 1) : disk_map_path);
		llen = strlen(leaf);
		if (theme_ui_map_spec_safe(leaf) &&
			strchr(leaf, '/') == NULL && strchr(leaf, '\\') == NULL &&
			llen > 4 && !UI_THEME_STRCASECMP(leaf + llen - 4, ".map") &&
			UI_THEME_STRCASECMP(leaf, "ui.map") != 0)
		{
			FILE *src = NULL;
			FILE *dst = NULL;
			long src_len = -1;
			long dst_len = -1;
			unsigned char buf[65536];
			size_t nread;

			themes_root_dir(root, sizeof(root), 1);
			snprintf(dst_path, sizeof(dst_path), "%s/%s/maps/%s", root, active_id, leaf);
			make_parent_dirs(dst_path);

			src = fopen(disk_map_path, "rb");
			if (src)
			{
				if (fseek(src, 0, SEEK_END) == 0)
					src_len = ftell(src);
				if (src_len > 0)
				{
					if (UI_THEME_STRCASECMP(disk_map_path, dst_path) != 0)
					{
						dst = fopen(dst_path, "rb");
						if (dst)
						{
							if (fseek(dst, 0, SEEK_END) == 0)
								dst_len = ftell(dst);
							fclose(dst);
							dst = NULL;
						}
						if (dst_len == src_len)
						{
							bundled = 1;
						}
						else if (fseek(src, 0, SEEK_SET) == 0)
						{
							dst = fopen(dst_path, "wb");
							if (dst)
							{
								bundled = 1;
								while ((nread = fread(buf, 1, sizeof(buf), src)) > 0)
								{
									if (fwrite(buf, 1, nread, dst) != nread)
									{
										bundled = 0;
										break;
									}
								}
								fclose(dst);
								dst = NULL;
								if (!bundled)
									remove(dst_path);
							}
						}
					}
					else
					{
						bundled = 1;
					}
				}
				fclose(src);
			}
			if (bundled)
				snprintf(linked_spec, sizeof(linked_spec), "maps/%s", leaf);
		}
	}

	ok = ui_theme_set_linked_ui_map(linked_spec, ui_style_str, status_out, status_size);
	if (ok && bundled && status_out && status_size)
	{
		snprintf(status_out, (size_t)status_size,
			"LINKED + BUNDLED '%s' INTO THEME '%s'", leaf, active_id);
	}
	return ok;
}
