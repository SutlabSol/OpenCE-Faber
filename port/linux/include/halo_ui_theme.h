/*
HALO_UI_THEME.H

Theme pack discovery, layered file fallback, color overrides, starter pack
export, hot-reload trigger polling, and XML layout overrides for HUD,
overlays, and menus (port/linux/src/ui_theme.c).

Themes live in <data_root>/Faber_data/themes/<id>/ alongside the built-in
"default" theme (embedded assets). All overrides are 100% client-side.
*/

#ifndef HALO_UI_THEME_H
#define HALO_UI_THEME_H

#define UI_THEME_MAX_THEMES 64
#define UI_THEME_ID_MAX 64
#define UI_THEME_MAX_HUD_OVERRIDES 64
#define UI_THEME_MAX_HUD_TEXTURES 128
#define UI_THEME_MAX_OVERLAY_OVERRIDES 48
#define UI_THEME_MAX_MENU_OVERRIDES 512
#define UI_THEME_MAX_MAP_CARDS 256

enum ui_theme_color_slot
{
	UI_THEME_COLOR_ACCENT = 0,
	UI_THEME_COLOR_PANEL_FILL = 1,
	UI_THEME_COLOR_PANEL_BOTTOM = 2,
	UI_THEME_COLOR_TEXT = 3,
	UI_THEME_COLOR_SELECTED = 4,
	UI_THEME_COLOR_BORDER = 5,
	UI_THEME_COLOR_SLOT_COUNT
};

enum ui_theme_anchor
{
	UI_THEME_ANCHOR_UNCHANGED = -1,
	UI_THEME_ANCHOR_TOP_LEFT = 0,
	UI_THEME_ANCHOR_TOP_RIGHT = 1,
	UI_THEME_ANCHOR_BOTTOM_LEFT = 2,
	UI_THEME_ANCHOR_BOTTOM_RIGHT = 3,
	UI_THEME_ANCHOR_CENTER = 4
};

struct ui_theme_hud_override
{
	char id[64];
	int anchor; /* UI_THEME_ANCHOR_* */
	int has_offset_x;
	short offset_x;
	int has_offset_y;
	short offset_y;
	int has_scale;
	float scale_x;
	float scale_y;
	int has_tint;
	unsigned long tint_argb;
	int hidden;
	int match_stock_only; /* -1 unset, 0 false, 1 true */
	char png_override[128];
};

struct ui_theme_overlay_override
{
	char id[64];
	int anchor; /* UI_THEME_ANCHOR_* */
	int has_x;
	short x;
	int has_y;
	short y;
	int has_w;
	short w;
	int has_h;
	short h;
	int has_scale;
	float scale;
	int has_bg;
	unsigned long bg_argb;
	int has_border;
	unsigned long border_argb;
	int has_text;
	unsigned long text_argb;
	int hidden;
	int side; /* 0 default, 1 left, 2 right */
	char png[128];
};

enum ui_theme_asset_section
{
	UI_THEME_SECTION_BITMAPS = 0,
	UI_THEME_SECTION_HUD = 1,
	UI_THEME_SECTION_TITLES = 2,
	UI_THEME_SECTION_SOCIAL = 3,
	UI_THEME_SECTION_FORGE = 4,
	UI_THEME_SECTION_FONTS = 5,
	UI_THEME_SECTION_CURSOR = 6,
	UI_THEME_SECTION_COUNT
};

struct ui_theme_menu_widget_edit
{
	char widget[160];
	char parent[160];
	char child[160];
	int has_x;
	long x;
	int has_y;
	long y;
	int has_left;
	long left;
	int has_top;
	long top;
	int has_width;
	long width;
	int has_height;
	long height;
	int has_color;
	char color[16];
	int has_bitmap;
	char bitmap[160];
	int has_frame;
	long frame;
	int has_png;
	char png[160];
	int has_hidden;
	int hidden;
	int has_align;
	char align[16];
};

struct ui_theme_map_card_override
{
	char map_id[64];
	char display_name[96];
	char description[384];
	char image_rel[160];
	int has_name;
	int has_description;
	int has_image;
};

enum ui_theme_menu_layout_slot
{
	UI_THEME_LAYOUT_SERVER_BROWSER = 0,
	UI_THEME_LAYOUT_LOBBY,
	UI_THEME_LAYOUT_MAP_VOTE,
	UI_THEME_LAYOUT_MAP_SELECTION,
	UI_THEME_LAYOUT_VIDEO_SETTINGS,
	UI_THEME_LAYOUT_SLOT_COUNT
};

enum ui_theme_menu_layout_mode
{
	UI_THEME_LAYOUT_MODE_INHERIT = 0,
	UI_THEME_LAYOUT_MODE_CLASSIC = 1,
	UI_THEME_LAYOUT_MODE_MODERN  = 2
};

enum ui_theme_map_strip_mode
{
	UI_THEME_MAP_STRIP_INHERIT   = 0,
	UI_THEME_MAP_STRIP_ORIGINAL  = 1,
	UI_THEME_MAP_STRIP_FILMSTRIP = 2
};

enum ui_theme_map_thumb_mode
{
	UI_THEME_MAP_THUMB_INHERIT  = 0,
	UI_THEME_MAP_THUMB_DEFAULT  = 1,
	UI_THEME_MAP_THUMB_ORIGINAL = 2
};

/* Lifecycle & discovery */
void ui_theme_init(void);
void ui_theme_scan(void);
long ui_theme_count(void);
char const *ui_theme_id(long index);
char const *ui_theme_name(long index);
char const *ui_theme_author(long index);
char const *ui_theme_version(long index);
char const *ui_theme_description(long index);
char const *ui_theme_inherits(long index);
char const *ui_theme_active_id(void);
int ui_theme_is_default_active(void);

/* File resolution (active -> inherits -> NULL) */
int ui_theme_resolve_file(char const *rel_path, char *out_path, unsigned long out_size);
unsigned char *ui_theme_read_file(char const *rel_path, unsigned long *out_size);
int ui_theme_write_file(char const *rel_path, void const *data, unsigned long size);
int ui_theme_ensure_editable_active(char *out_id, unsigned long out_size);
int ui_theme_export_starter(char const *theme_id, char *status_out, unsigned long status_size);
int ui_theme_reset_to_default(char *status_out, unsigned long status_size);
int ui_theme_create_new(char const *base_id, char *out_id, unsigned long out_size,
	char *status_out, unsigned long status_size);

/* Color overrides */
int ui_theme_color_override(int slot, unsigned long *out_argb);

/* Asset map lookups from theme.toml ([bitmaps], [hud], [titles], [social], [forge], [fonts], [cursor]) */
int ui_theme_asset_map_lookup(int section, char const *key, char *out_rel_path, unsigned long out_size);
long ui_theme_asset_map_count(int section);
int ui_theme_asset_map_get(int section, long index, char *out_key, unsigned long key_size,
	char *out_rel_path, unsigned long path_size);

/* Reload & external trigger */
void ui_theme_request_reload(void);
int ui_theme_consume_reload_requested(void);
unsigned long ui_theme_generation(void);
void ui_theme_poll_external_trigger(void);
void ui_theme_reload_all_configs(void);

/* HUD layout & texture overrides (hud/hud_layout.xml) */
void ui_theme_hud_reload(void);
struct ui_theme_hud_override const *ui_theme_hud_get(char const *id);
struct ui_theme_hud_override *ui_theme_hud_get_mut(char const *id);
void ui_theme_hud_restore(char const *id, int had_entry, struct ui_theme_hud_override const *snapshot);
int ui_theme_hud_save_xml(void);
int ui_theme_hud_texture_for(char const *tag, long bitmap, char *out_png, unsigned long out_size,
	int *out_match_stock_only);

/* Overlays layout overrides (overlays/overlays.xml) */
void ui_theme_overlays_reload(void);
struct ui_theme_overlay_override const *ui_theme_overlay_get(char const *id);
struct ui_theme_overlay_override *ui_theme_overlay_get_mut(char const *id);
void ui_theme_overlay_restore(char const *id, int had_entry, struct ui_theme_overlay_override const *snapshot);
int ui_theme_overlays_save_xml(void);

/* Editable menu overrides buffer (menus/overrides.xml) for [F7] UI Forge Mode */
void ui_theme_menu_edits_clear(void);
void ui_theme_menu_edits_reload(void);
struct ui_theme_menu_widget_edit const *ui_theme_menu_edit_find_const(char const *widget_name);
struct ui_theme_menu_widget_edit *ui_theme_menu_edit_get_mut(char const *widget_name);
void ui_theme_menu_edit_restore(char const *widget_name, int had_entry, struct ui_theme_menu_widget_edit const *snapshot);
struct ui_theme_menu_widget_edit const *ui_theme_menu_bitmap_edit_find_const(char const *bitmap_name, long frame);
struct ui_theme_menu_widget_edit *ui_theme_menu_bitmap_edit_get_mut(char const *bitmap_name, long frame);
void ui_theme_menu_bitmap_edit_restore(char const *bitmap_name, long frame, int had_entry, struct ui_theme_menu_widget_edit const *snapshot);
int ui_theme_menu_edits_save_xml(void);
int ui_theme_menu_edits_clear_hidden(void);
long ui_theme_menu_edit_count(void);
struct ui_theme_menu_widget_edit const *ui_theme_menu_edit_at(long index);

/* Per-map card overrides (map_cards.toml: name, description, preview image bound to canonical map_id) */
void ui_theme_map_cards_reload(void);
void ui_theme_map_cards_clear(void);
struct ui_theme_map_card_override const *ui_theme_map_card_get(char const *map_id);
struct ui_theme_map_card_override *ui_theme_map_card_get_mut(char const *map_id);
void ui_theme_map_card_restore(char const *map_id, int had_entry, struct ui_theme_map_card_override const *snapshot);
int ui_theme_map_card_remove(char const *map_id);
int ui_theme_map_cards_save_toml(void);
long ui_theme_map_card_count(void);
struct ui_theme_map_card_override const *ui_theme_map_card_at(long index);

/* Canonical map stem helpers */
char const *ui_theme_campaign_map_id(short level_index);
char const *ui_theme_stock_mp_map_id(short mp_index);
void ui_theme_canonical_map_id(char const *raw_name_or_path, char *out_id, unsigned long out_size);

/* 1-click rolling backup snapshot & restore / non-destructive sync */
int ui_theme_restore_last_backup(char *status_out, unsigned long status_size);
int ui_theme_sync_repair_active(char *status_out, unsigned long status_size);

/* Per-menu Classic vs Modern layout overrides ([menu_layouts] in theme.toml) */
int ui_theme_menu_layout_get_override(int slot);
void ui_theme_menu_layout_set_override(int slot, int mode);
int ui_theme_menu_uses_modern(int slot);
char const *ui_theme_menu_layout_slot_key(int slot);
char const *ui_theme_menu_layout_slot_label(int slot);
int ui_theme_map_strip_get_override(void);
void ui_theme_map_strip_set_override(int mode);
int ui_theme_map_selection_uses_filmstrip(void);
int ui_theme_map_thumb_get_override(void);
void ui_theme_map_thumb_set_override(int mode);
int ui_theme_map_thumbnails_use_original(void);
int ui_theme_menu_layouts_save_toml(void);
void ui_theme_menu_layouts_reload(void);

/* Theme-linked custom UI map & style (ui_map / ui_style in theme.toml) */
int ui_theme_linked_ui_map(char *out_id, unsigned long out_size);
int ui_theme_linked_ui_style(char *out_style, unsigned long out_size);
int ui_theme_resolve_ui_map_file(char const *map_spec, char *out_path, unsigned long out_size);
int ui_theme_set_linked_ui_map(char const *ui_map_id, char const *ui_style_str, char *status_out, unsigned long status_size);
int ui_theme_link_and_bundle_ui_map(char const *ui_map_id, char const *ui_style_str,
	char const *disk_map_path, int is_default_stock, char *status_out, unsigned long status_size);

#endif /* HALO_UI_THEME_H */
