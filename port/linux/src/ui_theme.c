/*
UI_THEME.C

Theme pack discovery, layered file resolution, color overrides, starter pack
export, hot-reload trigger polling, and XML layout overrides for HUD,
overlays, and menus (halo_ui_theme.h).
*/

#include "halo_ui_theme.h"
#include "hud_hires.h"
#include "menu_files.h"
#include "platform.h"
#include "port_config.h"
#include "posix.h"
#include "expat.h"
#include "tomlc17.h"

#include <ctype.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#ifdef HALO_WINDOWS
#define UI_THEME_STRCASECMP _stricmp
#else
#include <strings.h>
#define UI_THEME_STRCASECMP strcasecmp
#endif

struct ui_theme_info
{
	char id[UI_THEME_ID_MAX];
	char name[128];
	char author[128];
	char version[32];
	char description[256];
	char inherits[UI_THEME_ID_MAX];
	int has_colors[UI_THEME_COLOR_SLOT_COUNT];
	unsigned long colors[UI_THEME_COLOR_SLOT_COUNT];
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

static unsigned long s_trigger_last_poll_ms = 0;
static unsigned long s_trigger_last_mtime_sec = 0;
static unsigned long s_trigger_last_mtime_nsec = 0;
static int s_trigger_seen = 0;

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
	toml_free(res);
}

/* ---------- discovery */

void ui_theme_scan(void)
{
	char root[1024];
	void *dir;
	char entry[256];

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

/* ---------- starter theme exporter */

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
	char path[1200];
	char toml_buf[1024];
	unsigned int i;
	long exported = 0;

	sanitize_theme_id(theme_id, clean_id, sizeof(clean_id));
	themes_root_dir(root, sizeof(root), 1);
	snprintf(theme_dir, sizeof(theme_dir), "%s/%s", root, clean_id);
	posix_make_directory(theme_dir);

	snprintf(toml_buf, sizeof(toml_buf),
		"name = \"%s\"\n"
		"id = \"%s\"\n"
		"author = \"Player\"\n"
		"version = \"1.0\"\n"
		"inherits = \"default\"\n"
		"description = \"Starter UI & HUD theme exported from FaberCE defaults.\"\n\n"
		"[colors]\n"
		"# accent = \"#FF2896FF\"\n"
		"# panel_fill = \"#BF0A2649\"\n"
		"# panel_bottom = \"#BF050D1C\"\n"
		"# text = \"#FF2896FF\"\n"
		"# selected = \"#FFFFFFFF\"\n"
		"# border = \"#FF2896FF\"\n",
		clean_id, clean_id);
	snprintf(path, sizeof(path), "%s/theme.toml", theme_dir);
	write_text_file(path, toml_buf);

	snprintf(path, sizeof(path), "%s/menus/overrides.xml", theme_dir);
	write_text_file(path,
		"<?xml version=\"1.0\" encoding=\"UTF-8\"?>\n"
		"<!-- Non-breaking menu overrides: reposition, resize, recolor, or reskin any widget. -->\n"
		"<menus>\n"
		"  <!-- Example: <override widget=\"main_menu/faber_logo\" x=\"364\" y=\"100\"/> -->\n"
		"</menus>\n");

	snprintf(path, sizeof(path), "%s/hud/hud_layout.xml", theme_dir);
	write_text_file(path,
		"<?xml version=\"1.0\" encoding=\"UTF-8\"?>\n"
		"<!-- Customize HUD element anchors, offsets, scales, tints, and visibility. -->\n"
		"<hud_layout>\n"
		"  <!-- Anchors: top_left, top_right, bottom_left, bottom_right, center -->\n"
		"  <!-- <element id=\"shield_panel\" anchor=\"top_right\" offset_x=\"20\" offset_y=\"20\" scale=\"1.00\" visible=\"true\"/> -->\n"
		"  <!-- <element id=\"health_panel\" anchor=\"top_right\" offset_x=\"20\" offset_y=\"54\" scale=\"1.00\" visible=\"true\"/> -->\n"
		"  <!-- <element id=\"motion_sensor\" anchor=\"bottom_left\" offset_x=\"24\" offset_y=\"24\" scale=\"1.00\" visible=\"true\"/> -->\n"
		"  <!-- <element id=\"weapon_panel\" anchor=\"top_left\" offset_x=\"20\" offset_y=\"20\" scale=\"1.00\" visible=\"true\"/> -->\n"
		"  <!-- <element id=\"grenades\" anchor=\"top_left\" offset_x=\"20\" offset_y=\"70\" scale=\"1.00\" visible=\"true\"/> -->\n"
		"  <!-- <element id=\"crosshair\" anchor=\"center\" offset_x=\"0\" offset_y=\"0\" scale=\"1.00\" visible=\"true\"/> -->\n"
		"</hud_layout>\n");

	snprintf(path, sizeof(path), "%s/overlays/overlays.xml", theme_dir);
	write_text_file(path,
		"<?xml version=\"1.0\" encoding=\"UTF-8\"?>\n"
		"<!-- Customize Social, Firefight, Medals, Armor Showcase, and Overlay Menu panels. -->\n"
		"<overlays>\n"
		"  <!-- <element id=\"social_tab\" side=\"right\" visible=\"true\"/> -->\n"
		"  <!-- <element id=\"firefight_status\" anchor=\"bottom_right\" offset_x=\"18\" offset_y=\"18\" scale=\"1.00\" visible=\"true\"/> -->\n"
		"  <!-- <element id=\"medals_popup\" anchor=\"bottom_left\" offset_x=\"21\" offset_y=\"140\" scale=\"1.00\" visible=\"true\"/> -->\n"
		"</overlays>\n");

	snprintf(path, sizeof(path), "%s/fonts/fonts.json", theme_dir);
	write_text_file(path,
		"{\n"
		"  \"fonts\": [\n"
		"    { \"tag\": \"ui\\\\large_ui\", \"file\": \"Overpass-900.ttf\" },\n"
		"    { \"tag\": \"ui\\\\interstate\", \"file\": \"Overpass-900.ttf\" },\n"
		"    { \"tag\": \"ui\\\\small_ui\", \"file\": \"Overpass-750.ttf\" }\n"
		"  ]\n"
		"}\n");

	snprintf(path, sizeof(path), "%s/README.txt", theme_dir);
	write_text_file(path,
		"FaberCE UI & HUD Theme Pack\n"
		"===========================\n"
		"- menus/           : Override any menu XML or PNG (same relative path as port/assets/menus/).\n"
		"- menus/overrides.xml : Non-breaking <override widget=\"...\" .../> rules (auto-written by [F7] UI Edit Mode).\n"
		"- hud/hud_layout.xml  : Reposition/scale/tint/hide HUD elements and map loose PNGs in hud/images/.\n"
		"- overlays/overlays.xml : Customize Social, Firefight, Medals, Armor Hall, Theater, and Quick Overlay.\n"
		"- social/          : Drop social_forge_*.png replacements.\n"
		"- forge/           : Drop forge_ui.xml and Forge PNG panel backgrounds.\n"
		"- fonts/           : Drop custom .ttf files and map them in fonts.json.\n"
		"- cursor/          : Drop menu_cursor.png.\n");

	/* Export embedded menu XMLs & PNGs into menus/ as ready-to-edit reference */
	for (i = 0; i < menu_files_embedded_count; i++)
	{
		const struct menu_file_embedded *emb = &menu_files_embedded[i];
		FILE *f;

		if (!emb->path || !emb->data || !emb->size)
			continue;
		snprintf(path, sizeof(path), "%s/menus/%s", theme_dir, emb->path);
		make_parent_dirs(path);
		f = fopen(path, "wb");
		if (f)
		{
			fwrite(emb->data, 1, emb->size, f);
			fclose(f);
			exported++;
		}
	}

	ui_theme_scan();
	if (status_out && status_size)
	{
		snprintf(status_out, (size_t)status_size, "Exported %ld files to Faber_data/themes/%s/",
			exported, clean_id);
	}
	platform_log("ui_theme: exported starter pack (%ld menu files) to %s", exported, theme_dir);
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
	char path[1200];
	char toml_buf[1024];
	struct posix_file_information info;
	int n;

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
	posix_make_directory(theme_dir);

	snprintf(toml_buf, sizeof(toml_buf),
		"name = \"%s\"\n"
		"id = \"%s\"\n"
		"author = \"Player\"\n"
		"version = \"1.0\"\n"
		"inherits = \"default\"\n"
		"description = \"New custom UI & HUD theme\"\n",
		chosen_id, chosen_id);
	snprintf(path, sizeof(path), "%s/theme.toml", theme_dir);
	write_text_file(path, toml_buf);

	snprintf(path, sizeof(path), "%s/menus/overrides.xml", theme_dir);
	write_text_file(path,
		"<?xml version=\"1.0\" encoding=\"UTF-8\"?>\n"
		"<!-- Generated by FaberCE UI Edit Mode [F7] -->\n"
		"<menus>\n"
		"</menus>\n");

	snprintf(path, sizeof(path), "%s/hud/hud_layout.xml", theme_dir);
	write_text_file(path,
		"<?xml version=\"1.0\" encoding=\"UTF-8\"?>\n"
		"<hud_layout>\n"
		"</hud_layout>\n");

	snprintf(path, sizeof(path), "%s/overlays/overlays.xml", theme_dir);
	write_text_file(path,
		"<?xml version=\"1.0\" encoding=\"UTF-8\"?>\n"
		"<overlays>\n"
		"</overlays>\n");

	config_write("display.ui_theme", chosen_id);
	ui_theme_menu_edits_clear();
	ui_theme_reload_all_configs();
	ui_theme_request_reload();
	platform_log("ui_theme: created and activated new theme %s", chosen_id);
	if (out_id && out_size)
		copy_str(out_id, out_size, chosen_id);
	if (status_out && status_size)
		snprintf(status_out, (size_t)status_size, "Created & activated theme: %s", chosen_id);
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

int ui_theme_hud_save_xml(void)
{
	char buf[16384];
	size_t off = 0;
	long i;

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
	return ui_theme_write_file("hud/hud_layout.xml", buf, (unsigned long)off);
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

int ui_theme_menu_edits_save_xml(void)
{
	char *buf;
	size_t cap = 65536;
	size_t off = 0;
	long i;
	int ok;

	buf = (char *)malloc(cap);
	if (!buf)
		return 0;
	off += (size_t)snprintf(buf + off, cap - off,
		"<?xml version=\"1.0\" encoding=\"UTF-8\"?>\n"
		"<!-- Generated by FaberCE UI Edit Mode [F7] -->\n<menus>\n");
	for (i = 0; i < s_menu_edit_count && off + 512 < cap; i++)
	{
		struct ui_theme_menu_widget_edit const *e = &s_menu_edits[i];

		if (e->widget[0])
			off += (size_t)snprintf(buf + off, cap - off, "  <override widget=\"%s\"", e->widget);
		else if (e->parent[0] && e->child[0])
			off += (size_t)snprintf(buf + off, cap - off, "  <override parent=\"%s\" child=\"%s\"", e->parent, e->child);
		else if (e->bitmap[0])
			off += (size_t)snprintf(buf + off, cap - off, "  <override bitmap=\"%s\"", e->bitmap);
		else
			continue;
		if (e->has_frame)
			off += (size_t)snprintf(buf + off, cap - off, " frame=\"%ld\"", e->frame);
		if (e->has_x)
			off += (size_t)snprintf(buf + off, cap - off, " x=\"%ld\"", e->x);
		if (e->has_y)
			off += (size_t)snprintf(buf + off, cap - off, " y=\"%ld\"", e->y);
		if (e->has_left)
			off += (size_t)snprintf(buf + off, cap - off, " left=\"%ld\"", e->left);
		if (e->has_top)
			off += (size_t)snprintf(buf + off, cap - off, " top=\"%ld\"", e->top);
		if (e->has_width)
			off += (size_t)snprintf(buf + off, cap - off, " width=\"%ld\"", e->width);
		if (e->has_height)
			off += (size_t)snprintf(buf + off, cap - off, " height=\"%ld\"", e->height);
		if (e->has_color)
			off += (size_t)snprintf(buf + off, cap - off, " color=\"%s\"", e->color);
		if (e->has_bitmap && e->widget[0])
			off += (size_t)snprintf(buf + off, cap - off, " bitmap=\"%s\"", e->bitmap);
		if (e->has_png)
			off += (size_t)snprintf(buf + off, cap - off, " png=\"%s\"", e->png);
		if (e->has_hidden)
			off += (size_t)snprintf(buf + off, cap - off, " hidden=\"%s\"", e->hidden ? "true" : "false");
		off += (size_t)snprintf(buf + off, cap - off, "/>\n");
	}
	off += (size_t)snprintf(buf + off, cap - off, "</menus>\n");
	ok = ui_theme_write_file("menus/overrides.xml", buf, (unsigned long)off);
	free(buf);
	return ok;
}
