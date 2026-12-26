/*
UI_LIVE_EDITOR.C

In-Engine Live UI Forge Mode ([F7]) for FaberCE UI & HUD Theme Customization.
Supports:
- Menu Mode over live 3D ui.map (and in-game Pause Menu): click/drag/resize
  any menu widget (including Settings panels & root backdrops), nudge with
  arrows, cycle text color/alignment, snap horizontally (including widescreen
  wings), import/export PNGs with instant unsaved preview, undo up to 64 edits,
  and warn before discarding unsaved edits on close.
- HUD & Overlays Mode in-game: select any drawn HUD panel or overlay (plus
  hidden elements via Prev/Next), drag offsets, cycle anchors (TL/TR/BL/BR/C),
  adjust scale, cycle tint, import HUD PNG, hide/show, undo, and save to
  05_hud/hud_layout.xml + overlays/overlays.xml.
*/

#include "cseries.h"
#include "bitmaps/bitmap_group.h"
#include "bitmaps/bitmap_group_lookup.h"
#include "bitmaps/bitmaps.h"
#include "input/input.h"
#include "main/console.h"
#include "rasterizer/xbox/rasterizer_xbox_hardware_bitmaps.h"
#include "rasterizer/rasterizer.h"
#include "render/render.h"
#include "tag_files/tag_groups.h"
#include "text/draw_string.h"
#include "text/font_group.h"

#include "halo_menus.h"
#include "halo_ui_pointer.h"
#include "halo_ui_theme.h"
#include "../src/platform.h"
#include "../src/hud_hires.h"
#include "hud_theme_bridge.h"
#include "ui_live_editor.h"
#include "ui_maps.h"
#include "../src/port_config.h"

extern int menu_functions_get_selected_map_card_context(
	char *out_map_id, unsigned long id_size,
	char *out_def_name, unsigned long name_size,
	char *out_def_desc, unsigned long desc_size,
	struct widget_instance **out_pic_widget);
extern void menu_functions_invalidate_map_card_cache(void);
extern void platform_log(char const *format, ...);
extern short cache_files_loaded_scenario_type(void);
#ifndef _scenario_type_main_menu
#define _scenario_type_main_menu 2
#endif

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#ifdef HALO_WINDOWS
#define ED_STRCASECMP _stricmp
#else
#include <strings.h>
#define ED_STRCASECMP strcasecmp
#endif

struct widget_instance;
extern struct widget_instance *ui_widget_port_active_screen(void);
static int ed_is_main_menu_context(void)
{
	return (cache_files_loaded_scenario_type() == _scenario_type_main_menu &&
		ui_widget_port_active_screen() != NULL) ? 1 : 0;
}
extern void ui_widget_port_reopen_active_screen(void);
extern boolean ui_widget_live_info(struct widget_instance *w, long *def_tag, char const **name_out,
	short *x_off, short *y_off, boolean *visible_out, rectangle2d *bounds_out,
	real_argb_color *text_color_out, struct widget_instance **child_out, struct widget_instance **next_out);
extern struct widget_instance *ui_widget_live_extended_description(struct widget_instance *w);
extern void ui_widget_live_apply(struct widget_instance *w, short x_off, short y_off, boolean visible,
	rectangle2d const *bounds, real_argb_color const *text_color);
extern void ui_widget_live_set_theme_hidden(struct widget_instance *w, boolean hidden);
extern boolean ui_widget_live_is_theme_hidden(struct widget_instance *w);
extern void ui_widget_live_clear_all_theme_hidden(void);
extern void ui_widget_live_shift_children(struct widget_instance *w, short dx, short dy);
extern short ui_widget_live_get_justification(struct widget_instance *w);
extern void ui_widget_live_set_justification(struct widget_instance *w, short justification);
extern boolean ui_widget_live_set_preview_png(struct widget_instance *w,
	unsigned char const *png_data, unsigned long png_size, unsigned long width, unsigned long height);
extern boolean ui_widget_live_set_preview_png_frame(struct widget_instance *w, short frame_index,
	unsigned char const *png_data, unsigned long png_size, unsigned long width, unsigned long height);
extern void ui_widget_live_clear_preview_png(struct widget_instance *w);
extern void ui_widget_live_clear_preview_png_frame(struct widget_instance *w, short frame_index);
extern void ui_widget_live_clear_all_previews(void);
extern void const *ui_widget_live_get_bitmap_texture(struct widget_instance *w, short *out_w, short *out_h);
extern boolean ui_widget_live_bitmap_info(struct widget_instance *w, char *out_bmp_name,
	unsigned long out_bmp_cap, short *out_frame_index, short *out_frame_count);
extern void ui_widget_live_parent_offset(struct widget_instance *w, short *out_px, short *out_py);
extern void draw_quad(rectangle2d *rectangle, pixel32 color);
extern long halo_screen_width(void);
extern long halo_screen_ui_offset_current(void);
extern long ui_theme_font(boolean large);
extern int g_forge_session_enabled;
extern int platform_pick_png_file(int start_dialog, char *out_path, unsigned long out_size);
extern int platform_save_png_file(int start_dialog, char const *default_name, char *out_path, unsigned long out_size);
extern int platform_ui_pointer_left_down(void);
extern unsigned long system_milliseconds(void);
extern FILE *platform_fopen_host(const char *path, const char *mode);

#define ED_MAX_WIDGETS 128
#define ED_MAX_BTNS 40
#define ED_MAX_UNDO 64
#define ED_MAX_BLOBS 64

struct ed_widget_entry
{
	struct widget_instance *inst;
	long def_tag;
	int is_menu_overlay;
	int is_root_screen;
	int has_parent;
	char widget_id[160];
	short x_off, y_off;
	short parent_x_off, parent_y_off;
	boolean visible;
	rectangle2d bounds;
	real_argb_color text_color;
	short screen_x0, screen_y0, screen_x1, screen_y1;
	char bmp_name[128];
	short bmp_frame_index;
	short bmp_frame_count;
};

struct ed_hud_candidate
{
	char id[64];
	int is_overlay;
	short x0, y0, x1, y1;
};

struct ed_toolbar_btn
{
	short x0, y0, x1, y1;
	char label[24];
	int action;
};

struct ed_png_blob
{
	char target_id[160];
	char rel_path[160];
	char filename[128];
	unsigned char *bytes;
	unsigned long size;
	unsigned long width;
	unsigned long height;
	int is_hud;
	int is_overlay;
};

struct ed_active_blob_ref
{
	char target_id[160];
	int blob_idx;
};

enum
{
	_ed_act_mode = 0,
	_ed_act_prev,
	_ed_act_next,
	_ed_act_grid_or_anchor,
	_ed_act_scale_or_import,
	_ed_act_export_png,
	_ed_act_color,
	_ed_act_align,
	_ed_act_snap,
	_ed_act_hide,
	_ed_act_undo,
	_ed_act_backdrop,
	_ed_act_hidden_next,
	_ed_act_unhide_all,
	_ed_act_sync_theme,
	_ed_act_revert_backup,
	_ed_act_mc_name,
	_ed_act_mc_desc,
	_ed_act_mc_import,
	_ed_act_mc_export,
	_ed_act_mc_revert,
	_ed_act_save,
	_ed_act_close,
	_ed_act_new_theme,
	_ed_act_reset_default,
	_ed_act_modal_save,
	_ed_act_modal_discard,
	_ed_act_modal_cancel,
	_ed_act_toggle_dock,
	_ed_act_mc_toggle,
	_ed_act_menu_layout,
	_ed_act_map_strip,
	_ed_act_map_thumb,
	_ed_act_link_ui_map
};

enum
{
	_ed_undo_menu_widget = 0,
	_ed_undo_menu_bitmap_frame,
	_ed_undo_menu_overlay,
	_ed_undo_hud,
	_ed_undo_overlay,
	_ed_undo_map_card,
	_ed_undo_menu_layout,
	_ed_undo_map_strip,
	_ed_undo_map_thumb
};

struct ed_undo_entry
{
	int kind;
	int layout_slot;
	int prev_layout_mode;
	char id[160];
	short x_off, y_off;
	boolean visible;
	rectangle2d bounds;
	real_argb_color text_color;
	short justification;
	short frame_index;
	int prev_blob_idx;
	int had_override;
	struct ui_theme_menu_widget_edit menu_snap;
	struct ui_theme_overlay_override overlay_snap;
	struct ui_theme_hud_override hud_snap;
	struct ui_theme_map_card_override mc_snap;
};

static int s_active = 0;
static int s_grid_snap = 1;
static int s_picking_png = 0;
static int s_picking_is_hud = 0;
static int s_mc_picking_png = 0;
static int s_saving_png = 0;
static int s_confirm_close = 0;
static int s_toolbar_bottom = 0;
static short s_hover_x = -1000;
static short s_hover_y = -1000;

/* Docked Map Card Editor state (when solo/mp/custom map screen is active) */
static char s_mc_id[64];
static char s_mc_def_name[96];
static char s_mc_def_desc[384];
static int s_mc_panel_visible = 0;
static int s_mc_panel_open = 1;
static int s_mc_focus = 0; /* 0 = none, 1 = name, 2 = description */
static int s_mc_typing_undo_pushed = 0;
static unsigned long s_mc_preview_gen = 1;
static struct widget_instance *s_mc_pic_widget = NULL;

static int ed_screen_layout_slot(struct widget_instance *screen)
{
	char const *tag_name = NULL;

	if (!screen || !ui_widget_live_info(screen, NULL, &tag_name, NULL, NULL, NULL, NULL, NULL, NULL, NULL) || !tag_name)
		return NONE;
	if (strstr(tag_name, "server_browser_screen") || strstr(tag_name, "join_game_screen"))
		return UI_THEME_LAYOUT_SERVER_BROWSER;
	if (strstr(tag_name, "lobby_screen") || strstr(tag_name, "preview_screen"))
		return UI_THEME_LAYOUT_LOBBY;
	if (strstr(tag_name, "map_vote_screen"))
		return UI_THEME_LAYOUT_MAP_VOTE;
	if (strstr(tag_name, "level_select_screen") || strstr(tag_name, "mp_map_select_screen") ||
		strstr(tag_name, "map_select_screen") || strstr(tag_name, "gametype_select_screen") ||
		strstr(tag_name, "gametype_edit_screen"))
		return UI_THEME_LAYOUT_MAP_SELECTION;
	if (strstr(tag_name, "video_settings_screen"))
		return UI_THEME_LAYOUT_VIDEO_SETTINGS;
	return NONE;
}

static void ed_toolbar_bounds(int in_menu, struct widget_instance *screen, short scr_h,
	short *tb_y0_out, short *tb_y1_out, int *layout_slot_out)
{
	int slot = in_menu ? ed_screen_layout_slot(screen) : NONE;
	short tb_h = (slot != NONE) ? 66 : 46;
	short tb_y0 = s_toolbar_bottom ? (short)(scr_h - 24 - tb_h) : 0;

	if (tb_y0_out) *tb_y0_out = tb_y0;
	if (tb_y1_out) *tb_y1_out = (short)(tb_y0 + tb_h);
	if (layout_slot_out) *layout_slot_out = slot;
}

static void ed_mc_panel_rect(short *x0, short *y0, short *x1, short *y1)
{
	int has_strip = (ed_screen_layout_slot(ui_widget_port_active_screen()) != NONE);
	short py0 = s_toolbar_bottom ? (has_strip ? 246 : 266) : 310;
	if (x0) *x0 = 12;
	if (y0) *y0 = py0;
	if (x1) *x1 = 232;
	if (y1) *y1 = (short)(py0 + 136);
}

static unsigned char *s_export_buf = NULL;
static unsigned long s_export_size = 0;

static struct ed_widget_entry s_widgets[ED_MAX_WIDGETS];
static long s_widget_count = 0;
static long s_selected_widget = -1;

static struct ed_hud_candidate s_hud_items[64];
static long s_hud_item_count = 0;
static long s_selected_hud = 0;

static int s_dragging = 0; /* 0 = none, 1 = move, 2 = resize BR, 3 = resize TL, 4 = resize TR, 5 = resize BL */
static int s_drag_undo_pushed = 0;
static short s_drag_last_x = 0;
static short s_drag_last_y = 0;
static int s_color_cycle = 0;
static char s_status_msg[160] = "UI FORGE MODE [F7]: CLICK ELEMENT, DRAG=MOVE, CORNERS=RESIZE";
static unsigned long s_status_until = 0;

static struct ed_undo_entry s_undo_stack[ED_MAX_UNDO];
static long s_undo_count = 0;
static long s_saved_undo_depth = 0;
static int s_dirty_overflow = 0;

static struct ed_png_blob s_png_blobs[ED_MAX_BLOBS];
static long s_png_blob_count = 0;
static struct ed_active_blob_ref s_active_blobs[ED_MAX_BLOBS];
static long s_active_blob_count = 0;

static struct bitmap_data s_faber_logo_preview;
static int s_faber_logo_preview_active = 0;
static struct bitmap_data s_profile_hdr_preview;
static int s_profile_hdr_preview_active = 0;

static struct ed_toolbar_btn s_btns[ED_MAX_BTNS];
static int s_btn_count = 0;

static char const *const k_standard_hud_ids[] = {
	"shield_panel", "health_panel", "motion_sensor", "weapon_panel",
	"grenades", "crosshair", "timer", "nav_points", "damage_indicators", "flashlight"
};
static char const *const k_standard_overlay_ids[] = {
	"firefight_status", "firefight_generators", "medals_popup",
	"social_chat", "social_feed", "fps_counter", "theater_bar", "armor_showcase",
	"menu_nameplate", "faber_logo", "profile_edit_header"
};

static unsigned long const k_preset_colors[] = {
	0xFFFFFFFFUL, 0xFF2896FFUL, 0xFF55FFAAUL, 0xFFFFCC33UL, 0xFFFF5566UL, 0xFFCC77FFUL
};

static void ed_set_status(char const *msg)
{
	snprintf(s_status_msg, sizeof(s_status_msg), "%s", msg ? msg : "");
	s_status_until = system_milliseconds() + 4500UL;
}

static int ed_is_dirty(void)
{
	return (s_undo_count != s_saved_undo_depth) || (s_dirty_overflow != 0);
}

static void ed_clear_export_buf(void)
{
	if (s_export_buf)
	{
		free(s_export_buf);
		s_export_buf = NULL;
	}
	s_export_size = 0;
}

static void ed_clear_overlay_preview(struct bitmap_data *bmp, int *active)
{
	if (bmp && active && *active)
	{
		if (bmp->hardware_format)
			halo_menus_art_unregister(bmp->hardware_format);
		rasterizer_bitmap_delete(bmp);
		memset(bmp, 0, sizeof(*bmp));
		*active = 0;
	}
}

static void ed_set_overlay_preview_blob(struct bitmap_data *bmp, int *active, char const *virtual_path, int blob_idx)
{
	struct ed_png_blob const *b;

	if (!bmp || !active)
		return;
	if (blob_idx < 0 || blob_idx >= s_png_blob_count || !s_png_blobs[blob_idx].bytes)
	{
		ed_clear_overlay_preview(bmp, active);
		return;
	}
	b = &s_png_blobs[blob_idx];
	if (!*active)
	{
		memset(bmp, 0, sizeof(*bmp));
		bmp->signature = BITMAP_GROUP_TAG;
		bmp->width = 4;
		bmp->height = 4;
		bmp->depth = 1;
		bmp->type = 0; /* _bitmap_type_2d */
		bmp->format = 11; /* _bitmap_format_a8r8g8b8 */
		bmp->flags = FLAG(0); /* _bitmap_has_power_of_two_dimensions_bit */
		bmp->tag_index = NONE;
		bmp->cache_block_index = NONE;
		if (!rasterizer_bitmap_new(bmp) || !bmp->hardware_format)
		{
			memset(bmp, 0, sizeof(*bmp));
			return;
		}
		*active = 1;
	}
	bmp->width = (short)PIN((long)b->width, 1L, 4096L);
	bmp->height = (short)PIN((long)b->height, 1L, 4096L);
	halo_menus_art_register_bytes(bmp->hardware_format, virtual_path, b->bytes, b->size);
}

static void ed_clear_faber_logo_preview(void)
{
	ed_clear_overlay_preview(&s_faber_logo_preview, &s_faber_logo_preview_active);
}

static void ed_set_faber_logo_preview_blob(int blob_idx)
{
	ed_set_overlay_preview_blob(&s_faber_logo_preview, &s_faber_logo_preview_active,
		"live_preview/faber_logo_live.png", blob_idx);
}

static void ed_clear_profile_hdr_preview(void)
{
	ed_clear_overlay_preview(&s_profile_hdr_preview, &s_profile_hdr_preview_active);
}

static void ed_set_profile_hdr_preview_blob(int blob_idx)
{
	ed_set_overlay_preview_blob(&s_profile_hdr_preview, &s_profile_hdr_preview_active,
		"live_preview/profile_edit_header_live.png", blob_idx);
}

struct bitmap_data *ui_live_editor_faber_logo_preview(void)
{
	return s_faber_logo_preview_active ? &s_faber_logo_preview : NULL;
}

struct bitmap_data *ui_live_editor_profile_header_preview(void)
{
	return s_profile_hdr_preview_active ? &s_profile_hdr_preview : NULL;
}

static int ed_find_active_blob(char const *target_id)
{
	long i;

	if (!target_id || !target_id[0])
		return -1;
	for (i = 0; i < s_active_blob_count; i++)
	{
		if (!ED_STRCASECMP(s_active_blobs[i].target_id, target_id))
			return s_active_blobs[i].blob_idx;
	}
	return -1;
}

static void ed_set_active_blob(char const *target_id, int blob_idx)
{
	long i;

	if (!target_id || !target_id[0])
		return;
	for (i = 0; i < s_active_blob_count; i++)
	{
		if (!ED_STRCASECMP(s_active_blobs[i].target_id, target_id))
		{
			s_active_blobs[i].blob_idx = blob_idx;
			return;
		}
	}
	if (blob_idx >= 0 && s_active_blob_count < ED_MAX_BLOBS)
	{
		snprintf(s_active_blobs[s_active_blob_count].target_id,
			sizeof(s_active_blobs[s_active_blob_count].target_id), "%s", target_id);
		s_active_blobs[s_active_blob_count].blob_idx = blob_idx;
		s_active_blob_count++;
	}
}

static int ed_blob_add(char const *target_id, char const *rel_path, char const *filename,
	unsigned char const *bytes, unsigned long size, unsigned long w, unsigned long h, int is_hud, int is_overlay)
{
	int slot_idx;
	struct ed_png_blob *b;
	unsigned char *copy_buf;

	if (!bytes || !size)
		return -1;
	copy_buf = (unsigned char *)malloc(size);
	if (!copy_buf)
		return -1;
	memcpy(copy_buf, bytes, size);
	if (s_png_blob_count >= ED_MAX_BLOBS)
	{
		long i;
		free(s_png_blobs[0].bytes);
		for (i = 0; i + 1 < s_png_blob_count; i++)
			s_png_blobs[i] = s_png_blobs[i + 1];
		s_png_blob_count--;
		for (i = 0; i < s_active_blob_count; i++)
		{
			if (s_active_blobs[i].blob_idx == 0)
				s_active_blobs[i].blob_idx = -1;
			else if (s_active_blobs[i].blob_idx > 0)
				s_active_blobs[i].blob_idx--;
		}
		for (i = 0; i < s_undo_count; i++)
		{
			if (s_undo_stack[i].prev_blob_idx == 0)
				s_undo_stack[i].prev_blob_idx = -1;
			else if (s_undo_stack[i].prev_blob_idx > 0)
				s_undo_stack[i].prev_blob_idx--;
		}
	}
	slot_idx = (int)s_png_blob_count++;
	b = &s_png_blobs[slot_idx];
	memset(b, 0, sizeof(*b));
	snprintf(b->target_id, sizeof(b->target_id), "%s", target_id ? target_id : "");
	snprintf(b->rel_path, sizeof(b->rel_path), "%s", rel_path ? rel_path : "");
	snprintf(b->filename, sizeof(b->filename), "%s", filename ? filename : "imported.png");
	b->bytes = copy_buf;
	b->size = size;
	b->width = w;
	b->height = h;
	b->is_hud = is_hud;
	b->is_overlay = is_overlay;
	return slot_idx;
}

static void ed_blobs_clear(void)
{
	long i;

	for (i = 0; i < s_png_blob_count; i++)
	{
		if (s_png_blobs[i].bytes)
			free(s_png_blobs[i].bytes);
	}
	memset(s_png_blobs, 0, sizeof(s_png_blobs));
	s_png_blob_count = 0;
	memset(s_active_blobs, 0, sizeof(s_active_blobs));
	s_active_blob_count = 0;
	ed_clear_faber_logo_preview();
	ed_clear_profile_hdr_preview();
}

static void ed_mc_blob_key(char const *map_id, char *out, size_t cap)
{
	snprintf(out, cap, "map_card:%s", map_id ? map_id : "");
}

unsigned char const *ui_live_editor_map_card_preview_png(
	char const *map_id, unsigned long *out_size, unsigned long *out_gen)
{
	char bkey[160];
	int bidx;

	if (out_size)
		*out_size = 0;
	if (out_gen)
		*out_gen = s_mc_preview_gen;
	if (!map_id || !map_id[0])
		return NULL;
	ed_mc_blob_key(map_id, bkey, sizeof(bkey));
	bidx = ed_find_active_blob(bkey);
	if (bidx >= 0 && bidx < s_png_blob_count && s_png_blobs[bidx].bytes)
	{
		if (out_size)
			*out_size = s_png_blobs[bidx].size;
		return s_png_blobs[bidx].bytes;
	}
	return NULL;
}

void ui_live_editor_note_map_cards_changed(void)
{
	s_mc_preview_gen++;
	if (s_mc_preview_gen == 0)
		s_mc_preview_gen = 1;
	menu_functions_invalidate_map_card_cache();
}

static struct ed_undo_entry *ed_undo_alloc_slot(void)
{
	if (s_undo_count >= ED_MAX_UNDO)
	{
		long i;
		if (s_saved_undo_depth < s_undo_count)
			s_dirty_overflow = 1;
		for (i = 0; i + 1 < s_undo_count; i++)
			s_undo_stack[i] = s_undo_stack[i + 1];
		s_undo_count--;
	}
	return &s_undo_stack[s_undo_count++];
}

static void ed_undo_push_map_card(char const *map_id)
{
	struct ed_undo_entry *u;
	struct ui_theme_map_card_override const *ov;
	char bkey[160];

	if (!map_id || !map_id[0])
		return;
	ed_mc_blob_key(map_id, bkey, sizeof(bkey));
	ov = ui_theme_map_card_get(map_id);
	u = ed_undo_alloc_slot();
	memset(u, 0, sizeof(*u));
	u->kind = _ed_undo_map_card;
	snprintf(u->id, sizeof(u->id), "%s", map_id);
	u->prev_blob_idx = ed_find_active_blob(bkey);
	u->had_override = (ov != NULL);
	if (ov)
		u->mc_snap = *ov;
}

static void ed_menu_bmp_blob_key(char const *bmp_name, short frame, char *out, size_t cap)
{
	snprintf(out, cap, "bmp:%s:%d", bmp_name ? bmp_name : "", (int)frame);
}

static int ed_is_multiframe_menu_widget(struct ed_widget_entry const *e)
{
	return (e && !e->is_menu_overlay && e->inst && e->bmp_name[0] && e->bmp_frame_count > 1 &&
		!(s_mc_id[0] && e->inst == s_mc_pic_widget));
}

static void ed_undo_push_menu_bitmap(struct ed_widget_entry const *e)
{
	struct ed_undo_entry *u;
	char bkey[160];
	short f;
	struct ui_theme_menu_widget_edit const *bm;

	if (!e || !e->bmp_name[0])
		return;
	f = (e->bmp_frame_index >= 0) ? e->bmp_frame_index : 0;
	ed_menu_bmp_blob_key(e->bmp_name, f, bkey, sizeof(bkey));
	bm = ui_theme_menu_bitmap_edit_find_const(e->bmp_name, (long)f);
	u = ed_undo_alloc_slot();
	memset(u, 0, sizeof(*u));
	u->kind = _ed_undo_menu_bitmap_frame;
	snprintf(u->id, sizeof(u->id), "%s", e->bmp_name);
	u->frame_index = f;
	u->prev_blob_idx = ed_find_active_blob(bkey);
	u->had_override = (bm != NULL);
	if (bm)
		u->menu_snap = *bm;
}

static void ed_undo_push_menu(struct ed_widget_entry const *e)
{
	struct ed_undo_entry *u;

	if (!e || !e->widget_id[0])
		return;
	u = ed_undo_alloc_slot();
	memset(u, 0, sizeof(*u));
	snprintf(u->id, sizeof(u->id), "%s", e->widget_id);
	u->prev_blob_idx = ed_find_active_blob(e->widget_id);
	if (e->is_menu_overlay)
	{
		struct ui_theme_overlay_override const *ov = ui_theme_overlay_get(e->widget_id);
		u->kind = _ed_undo_menu_overlay;
		u->had_override = (ov != NULL);
		if (ov)
			u->overlay_snap = *ov;
	}
	else
	{
		struct ui_theme_menu_widget_edit const *me = ui_theme_menu_edit_find_const(e->widget_id);
		u->kind = _ed_undo_menu_widget;
		u->x_off = e->x_off;
		u->y_off = e->y_off;
		u->visible = e->visible;
		u->bounds = e->bounds;
		u->text_color = e->text_color;
		u->justification = e->inst ? ui_widget_live_get_justification(e->inst) : 0;
		u->had_override = (me != NULL);
		if (me)
			u->menu_snap = *me;
	}
}

static void ed_undo_push_hud(struct ed_hud_candidate const *c)
{
	struct ed_undo_entry *u;

	if (!c || !c->id[0])
		return;
	u = ed_undo_alloc_slot();
	memset(u, 0, sizeof(*u));
	snprintf(u->id, sizeof(u->id), "%s", c->id);
	u->prev_blob_idx = ed_find_active_blob(c->id);
	if (c->is_overlay)
	{
		struct ui_theme_overlay_override const *ov = ui_theme_overlay_get(c->id);
		u->kind = _ed_undo_overlay;
		u->had_override = (ov != NULL);
		if (ov)
			u->overlay_snap = *ov;
	}
	else
	{
		struct ui_theme_hud_override const *hv = ui_theme_hud_get(c->id);
		u->kind = _ed_undo_hud;
		u->had_override = (hv != NULL);
		if (hv)
			u->hud_snap = *hv;
	}
}

static void ed_undo_push_layout_pref(int kind, int slot, int prev_mode)
{
	struct ed_undo_entry *u = ed_undo_alloc_slot();

	if (!u)
		return;
	memset(u, 0, sizeof(*u));
	u->kind = kind;
	u->layout_slot = slot;
	u->prev_layout_mode = prev_mode;
}

static void ed_undo_pop(void)
{
	struct ed_undo_entry u;
	char msg[96];

	if (s_undo_count <= 0)
	{
		ed_set_status("NOTHING TO UNDO");
		return;
	}
	u = s_undo_stack[--s_undo_count];
	if (u.kind == _ed_undo_menu_layout)
	{
		ui_theme_menu_layout_set_override(u.layout_slot, u.prev_layout_mode);
		ui_widget_port_reopen_active_screen();
		snprintf(msg, sizeof(msg), "UNDID MENU LAYOUT (%ld LEFT)", s_undo_count);
		ed_set_status(msg);
		return;
	}
	if (u.kind == _ed_undo_map_strip)
	{
		ui_theme_map_strip_set_override(u.prev_layout_mode);
		ui_widget_port_reopen_active_screen();
		snprintf(msg, sizeof(msg), "UNDID MAP STRIP (%ld LEFT)", s_undo_count);
		ed_set_status(msg);
		return;
	}
	if (u.kind == _ed_undo_map_thumb)
	{
		ui_theme_map_thumb_set_override(u.prev_layout_mode);
		ui_widget_port_reopen_active_screen();
		snprintf(msg, sizeof(msg), "UNDID MAP THUMB (%ld LEFT)", s_undo_count);
		ed_set_status(msg);
		return;
	}
	if (u.kind == _ed_undo_map_card)
	{
		char bkey[160];
		ed_mc_blob_key(u.id, bkey, sizeof(bkey));
		ed_set_active_blob(bkey, u.prev_blob_idx);
		ui_theme_map_card_restore(u.id, u.had_override, &u.mc_snap);
		ui_live_editor_note_map_cards_changed();
		s_mc_typing_undo_pushed = 0;
		snprintf(msg, sizeof(msg), "UNDID MAP CARD EDIT (%ld LEFT)", s_undo_count);
		ed_set_status(msg);
		return;
	}
	if (u.kind == _ed_undo_menu_bitmap_frame)
	{
		char bkey[160];
		long i;
		ed_menu_bmp_blob_key(u.id, u.frame_index, bkey, sizeof(bkey));
		ed_set_active_blob(bkey, u.prev_blob_idx);
		ui_theme_menu_bitmap_edit_restore(u.id, (long)u.frame_index, u.had_override, &u.menu_snap);
		for (i = 0; i < s_widget_count; i++)
		{
			if (!s_widgets[i].is_menu_overlay && s_widgets[i].inst && !strcmp(s_widgets[i].bmp_name, u.id))
			{
				if (u.prev_blob_idx >= 0 && u.prev_blob_idx < s_png_blob_count && s_png_blobs[u.prev_blob_idx].bytes)
				{
					struct ed_png_blob const *b = &s_png_blobs[u.prev_blob_idx];
					ui_widget_live_set_preview_png_frame(s_widgets[i].inst, u.frame_index,
						b->bytes, b->size, b->width, b->height);
				}
				else
				{
					ui_widget_live_clear_preview_png_frame(s_widgets[i].inst, u.frame_index);
				}
			}
		}
		snprintf(msg, sizeof(msg), "UNDID FRAME %d EDIT (%ld LEFT)", (int)u.frame_index + 1, s_undo_count);
		ed_set_status(msg);
		return;
	}
	ed_set_active_blob(u.id, u.prev_blob_idx);
	if (u.kind == _ed_undo_menu_widget)
	{
		long i;
		ui_theme_menu_edit_restore(u.id, u.had_override, &u.menu_snap);
		for (i = 0; i < s_widget_count; i++)
		{
			if (!s_widgets[i].is_menu_overlay && !strcmp(s_widgets[i].widget_id, u.id) && s_widgets[i].inst)
			{
				boolean was_hidden = (u.had_override && u.menu_snap.has_hidden && u.menu_snap.hidden) ? TRUE : FALSE;
				short prev_x = s_widgets[i].x_off;
				short prev_y = s_widgets[i].y_off;
				long j;

				s_widgets[i].x_off = u.x_off;
				s_widgets[i].y_off = u.y_off;
				s_widgets[i].visible = u.visible;
				s_widgets[i].bounds = u.bounds;
				s_widgets[i].text_color = u.text_color;
				ui_widget_live_apply(s_widgets[i].inst, u.x_off, u.y_off, u.visible, &u.bounds, &u.text_color);
				if (!s_widgets[i].is_root_screen && s_widgets[i].has_parent &&
					(u.x_off != prev_x || u.y_off != prev_y))
				{
					ui_widget_live_shift_children(s_widgets[i].inst,
						(short)(u.x_off - prev_x), (short)(u.y_off - prev_y));
				}
				ui_widget_live_set_theme_hidden(s_widgets[i].inst, was_hidden);
				s_widgets[i].visible = u.visible && !was_hidden;
				for (j = 0; j < s_widget_count; j++)
				{
					if (j == i || s_widgets[j].is_menu_overlay)
						continue;
					if ((s_widgets[i].def_tag != NONE && s_widgets[j].def_tag == s_widgets[i].def_tag) ||
						!strcmp(s_widgets[j].widget_id, u.id))
					{
						if (s_widgets[j].inst)
							ui_widget_live_set_theme_hidden(s_widgets[j].inst, was_hidden);
						s_widgets[j].visible = !was_hidden;
					}
				}
				ui_widget_live_set_justification(s_widgets[i].inst, u.justification);
				if (u.prev_blob_idx >= 0 && u.prev_blob_idx < s_png_blob_count && s_png_blobs[u.prev_blob_idx].bytes)
				{
					struct ed_png_blob const *b = &s_png_blobs[u.prev_blob_idx];
					ui_widget_live_set_preview_png(s_widgets[i].inst, b->bytes, b->size, b->width, b->height);
				}
				else
				{
					ui_widget_live_clear_preview_png(s_widgets[i].inst);
				}
				s_selected_widget = i;
				break;
			}
		}
	}
	else if (u.kind == _ed_undo_menu_overlay || u.kind == _ed_undo_overlay)
	{
		ui_theme_overlay_restore(u.id, u.had_override, &u.overlay_snap);
		if (!ED_STRCASECMP(u.id, "faber_logo"))
			ed_set_faber_logo_preview_blob(u.prev_blob_idx);
		else if (!ED_STRCASECMP(u.id, "profile_edit_header"))
			ed_set_profile_hdr_preview_blob(u.prev_blob_idx);
	}
	else if (u.kind == _ed_undo_hud)
	{
		ui_theme_hud_restore(u.id, u.had_override, &u.hud_snap);
	}
	snprintf(msg, sizeof(msg), "UNDID LAST EDIT (%ld LEFT)", s_undo_count);
	ed_set_status(msg);
}

static void ed_normalize_widget_name(char const *raw, char *out, size_t cap)
{
	char const *p = raw ? raw : "";
	size_t i = 0;

	if (strncmp(p, "pc\\", 3) == 0 || strncmp(p, "pc/", 3) == 0)
		p += 3;
	while (*p && i + 1 < cap)
	{
		char ch = *p++;
		out[i++] = (ch == '\\') ? '/' : ch;
	}
	out[i] = 0;
}

static void ed_collect_widgets_rec(struct widget_instance *w, struct widget_instance *root_screen,
	short parent_x, short parent_y, int has_parent)
{
	while (w && s_widget_count < ED_MAX_WIDGETS)
	{
		long def_tag = NONE;
		char const *name = NULL;
		short x_off = 0, y_off = 0;
		boolean visible = TRUE;
		rectangle2d bounds;
		real_argb_color tc;
		struct widget_instance *child = NULL, *next = NULL, *ext = NULL;

		if (ui_widget_live_info(w, &def_tag, &name, &x_off, &y_off, &visible, &bounds, &tc, &child, &next))
		{
			short abs_x = (short)(parent_x + x_off);
			short abs_y = (short)(parent_y + y_off);
			short sx0 = (short)(abs_x + bounds.x0);
			short sy0 = (short)(abs_y + bounds.y0);
			short sx1 = (short)(abs_x + bounds.x1);
			short sy1 = (short)(abs_y + bounds.y1);

			if (name && name[0])
			{
				struct ed_widget_entry *e = &s_widgets[s_widget_count++];
				memset(e, 0, sizeof(*e));
				e->inst = w;
				e->def_tag = def_tag;
				e->is_menu_overlay = 0;
				e->is_root_screen = (w == root_screen) ? 1 : 0;
				e->has_parent = (w == root_screen) ? 0 : has_parent;
				ed_normalize_widget_name(name, e->widget_id, sizeof(e->widget_id));
				e->x_off = x_off;
				e->y_off = y_off;
				ui_widget_live_parent_offset(w, &e->parent_x_off, &e->parent_y_off);
				e->visible = visible;
				e->bounds = bounds;
				e->text_color = tc;
				e->screen_x0 = sx0;
				e->screen_y0 = sy0;
				e->screen_x1 = sx1;
				e->screen_y1 = sy1;
				{
					char raw_bmp[160];
					if (ui_widget_live_bitmap_info(w, raw_bmp, sizeof(raw_bmp),
						&e->bmp_frame_index, &e->bmp_frame_count))
					{
						ed_normalize_widget_name(raw_bmp, e->bmp_name, sizeof(e->bmp_name));
					}
				}
			}
			ext = ui_widget_live_extended_description(w);
			if (ext)
				ed_collect_widgets_rec(ext, root_screen, abs_x, abs_y, 0);
			if (child)
				ed_collect_widgets_rec(child, root_screen, abs_x, abs_y, 1);
		}
		w = next;
	}
}

static void ed_append_menu_overlays(void)
{
	long rec_count = hud_theme_recorded_count();
	long i;

	for (i = 0; i < rec_count && s_widget_count < ED_MAX_WIDGETS; i++)
	{
		char id[64];
		int is_ov = 0;
		short x0 = 0, y0 = 0, x1 = 0, y1 = 0;

		if (!hud_theme_recorded_get(i, id, sizeof(id), &is_ov, &x0, &y0, &x1, &y1))
			continue;
		if (!is_ov)
			continue;
		if (ED_STRCASECMP(id, "menu_nameplate") != 0 &&
			ED_STRCASECMP(id, "faber_logo") != 0 &&
			ED_STRCASECMP(id, "profile_edit_header") != 0 &&
			ED_STRCASECMP(id, "armor_showcase") != 0 &&
			strncmp(id, "modern_", 7) != 0)
			continue;
		{
			struct ui_theme_overlay_override const *ov = ui_theme_overlay_get(id);
			struct ed_widget_entry *e = &s_widgets[s_widget_count++];

			memset(e, 0, sizeof(*e));
			e->inst = NULL;
			e->is_menu_overlay = 1;
			e->is_root_screen = 0;
			snprintf(e->widget_id, sizeof(e->widget_id), "%s", id);
			e->x_off = (ov && ov->has_x) ? ov->x : 0;
			e->y_off = (ov && ov->has_y) ? ov->y : 0;
			e->visible = !(ov && ov->hidden);
			e->bounds.x0 = x0;
			e->bounds.y0 = y0;
			e->bounds.x1 = x1;
			e->bounds.y1 = y1;
			e->screen_x0 = x0;
			e->screen_y0 = y0;
			e->screen_x1 = x1;
			e->screen_y1 = y1;
		}
	}
}

static void ed_refresh_hud_items(void)
{
	long rec_count = hud_theme_recorded_count();
	long i, k;

	s_hud_item_count = 0;
	for (i = 0; i < rec_count && s_hud_item_count < 64; i++)
	{
		struct ed_hud_candidate *c = &s_hud_items[s_hud_item_count++];
		hud_theme_recorded_get(i, c->id, sizeof(c->id), &c->is_overlay, &c->x0, &c->y0, &c->x1, &c->y1);
	}
	for (i = 0; i < (long)NUMBEROF(k_standard_hud_ids) && s_hud_item_count < 64; i++)
	{
		int found = 0;
		for (k = 0; k < s_hud_item_count; k++)
		{
			if (!ED_STRCASECMP(s_hud_items[k].id, k_standard_hud_ids[i])) { found = 1; break; }
		}
		if (!found)
		{
			struct ed_hud_candidate *c = &s_hud_items[s_hud_item_count++];
			snprintf(c->id, sizeof(c->id), "%s", k_standard_hud_ids[i]);
			c->is_overlay = 0;
			c->x0 = c->y0 = c->x1 = c->y1 = 0;
		}
	}
	for (i = 0; i < (long)NUMBEROF(k_standard_overlay_ids) && s_hud_item_count < 64; i++)
	{
		int found = 0;
		for (k = 0; k < s_hud_item_count; k++)
		{
			if (!ED_STRCASECMP(s_hud_items[k].id, k_standard_overlay_ids[i])) { found = 1; break; }
		}
		if (!found)
		{
			struct ed_hud_candidate *c = &s_hud_items[s_hud_item_count++];
			snprintf(c->id, sizeof(c->id), "%s", k_standard_overlay_ids[i]);
			c->is_overlay = 1;
			c->x0 = c->y0 = c->x1 = c->y1 = 0;
		}
	}
	if (s_selected_hud >= s_hud_item_count)
		s_selected_hud = 0;
}

static void ed_draw_outline(short x0, short y0, short x1, short y1, short thickness, pixel32 col)
{
	rectangle2d r;

	if (x1 <= x0 || y1 <= y0)
		return;
	r.x0 = x0; r.y0 = y0; r.x1 = x1; r.y1 = (short)(y0 + thickness);
	draw_quad(&r, col);
	r.y0 = (short)(y1 - thickness); r.y1 = y1;
	draw_quad(&r, col);
	r.x0 = x0; r.y0 = y0; r.x1 = (short)(x0 + thickness); r.y1 = y1;
	draw_quad(&r, col);
	r.x0 = (short)(x1 - thickness); r.x1 = x1;
	draw_quad(&r, col);
}

static int ed_is_user_hidden(struct ed_widget_entry const *e)
{
	struct ui_theme_menu_widget_edit const *me;

	if (!e)
		return 0;
	if (e->is_menu_overlay)
	{
		struct ui_theme_overlay_override const *ov = ui_theme_overlay_get(e->widget_id);
		return (ov && ov->hidden) ? 1 : 0;
	}
	if (e->inst && ui_widget_live_is_theme_hidden(e->inst))
		return 1;
	me = ui_theme_menu_edit_find_const(e->widget_id);
	if (me && me->has_hidden)
		return me->hidden ? 1 : 0;
	return 0;
}

static int ed_is_invisible_container(struct ed_widget_entry const *e)
{
	long w, h;

	if (!e || e->is_root_screen || e->is_menu_overlay || e->bmp_name[0])
		return 0;
	w = (long)(e->screen_x1 - e->screen_x0);
	h = (long)(e->screen_y1 - e->screen_y0);
	return (w >= 560 && h >= 400);
}

static char const *ed_short_widget_label(char const *widget_id)
{
	char const *last;
	char const *prev;

	if (!widget_id || !widget_id[0])
		return "";
	last = strrchr(widget_id, '/');
	if (!last || last == widget_id)
		return widget_id;
	for (prev = last - 1; prev > widget_id; prev--)
	{
		if (*prev == '/')
			return prev + 1;
	}
	return widget_id;
}

static void ed_draw_text_scaled(long font_index, short x0, short y0, short x1, short y1,
	short just, real base_scale, real_argb_color const *col, char const *txt)
{
	wchar_t wide[256];
	rectangle2d measure_bounds, text_bounds, cursor_bounds, draw_bounds;
	real avail_w, raw_w, scale, origin_x, draw_y;
	short cap_mid;
	long i;

	if (font_index == NONE || !txt || !txt[0] || x1 <= x0 || y1 <= y0)
		return;
	for (i = 0; txt[i] && i + 1 < 256; i++)
		wide[i] = (wchar_t)(unsigned char)txt[i];
	wide[i] = 0;

	measure_bounds.x0 = 0;
	measure_bounds.y0 = 0;
	measure_bounds.x1 = 2000;
	measure_bounds.y1 = 200;
	draw_string_set_draw_mode(font_index, NONE, 0, 0, col);
	draw_unicode_string_compute_bounds(&measure_bounds, wide, &text_bounds, &cursor_bounds);
	avail_w = (real)(x1 - x0);
	raw_w = (real)(text_bounds.x1 - text_bounds.x0);
	scale = base_scale;
	if (raw_w * scale > avail_w && raw_w > 1.0f)
	{
		scale = avail_w / raw_w;
		if (scale < 0.54f)
			scale = 0.54f;
	}
	if (raw_w * scale > avail_w)
	{
		long len = (long)wcslen(wide);
		while (len > 4 && raw_w * scale > avail_w)
		{
			len--;
			wide[len - 3] = L'.';
			wide[len - 2] = L'.';
			wide[len - 1] = L'.';
			wide[len] = 0;
			draw_string_set_draw_mode(font_index, NONE, 0, 0, col);
			draw_unicode_string_compute_bounds(&measure_bounds, wide, &text_bounds, &cursor_bounds);
			raw_w = (real)(text_bounds.x1 - text_bounds.x0);
		}
	}
	if (just == 2)
		origin_x = (real)x0 + (avail_w - raw_w * scale) * 0.5f;
	else if (just == 1)
		origin_x = (real)x1 - raw_w * scale;
	else
		origin_x = (real)x0;
	if (origin_x < (real)x0)
		origin_x = (real)x0;

	cap_mid = draw_unicode_string_capital_middle(&measure_bounds, wide);
	if (cap_mid <= 0)
		cap_mid = 8;
	draw_y = (real)y0 + ((real)(y1 - y0) * 0.5f) - ((real)cap_mid * scale) + 0.5f;

	draw_bounds.x0 = (short)origin_x;
	draw_bounds.y0 = (short)draw_y;
	draw_bounds.x1 = (short)(draw_bounds.x0 + (short)(avail_w / scale) + 2);
	draw_bounds.y1 = (short)(draw_bounds.y0 + 48);

	rasterizer_text_set_scale(scale, (real)draw_bounds.x0, (real)draw_bounds.y0);
	draw_string_set_draw_mode(font_index, NONE, 0, 0, col);
	rasterizer_draw_unicode_string(&draw_bounds, &draw_bounds, NULL, 0, wide);
	rasterizer_text_set_scale(1.0f, 0.0f, 0.0f);
}

static void ed_draw_text(long font_index, short x0, short y0, short x1, short y1, short just, real_argb_color const *col, char const *txt)
{
	ed_draw_text_scaled(font_index, x0, y0, x1, y1, just, 0.72f, col, txt);
}

static void ed_apply_map_card_import_png(char const *base, unsigned char const *buf,
	unsigned long sz, unsigned long pw, unsigned long ph, char const *status_msg)
{
	char bkey[160];
	char rel[160];
	int bidx;
	struct ui_theme_map_card_override *mc;

	ed_mc_blob_key(s_mc_id, bkey, sizeof(bkey));
	snprintf(rel, sizeof(rel), "03_menu_screens_and_maps/map_cards/%s.png", s_mc_id);
	bidx = ed_blob_add(bkey, rel, base, buf, sz, pw, ph, 0, 0);
	if (bidx >= 0)
	{
		ed_undo_push_map_card(s_mc_id);
		ed_set_active_blob(bkey, bidx);
		mc = ui_theme_map_card_get_mut(s_mc_id);
		if (mc)
		{
			mc->has_image = 1;
			snprintf(mc->image_rel, sizeof(mc->image_rel), "%s", rel);
		}
		ui_live_editor_note_map_cards_changed();
		ed_set_status(status_msg);
	}
}

static void ed_handle_png_copy(char const *src_path, int is_hud)
{
	FILE *f;
	long sz;
	unsigned char *buf;
	unsigned char *rgba;
	unsigned long pw = 0, ph = 0;
	char const *base;
	char rel[160];

	/* Use platform_fopen_host so real OS paths from SDL file picker are not mangled by Xbox path translation. */
	f = platform_fopen_host(src_path, "rb");
	if (!f)
	{
		ed_set_status("FAILED TO OPEN CHOSEN PNG");
		return;
	}
	if (fseek(f, 0, SEEK_END) != 0 || (sz = ftell(f)) <= 0 || sz > (16L << 20) || fseek(f, 0, SEEK_SET) != 0)
	{
		fclose(f);
		ed_set_status("INVALID PNG SIZE (MAX 16MB)");
		return;
	}
	buf = (unsigned char *)malloc((size_t)sz);
	if (!buf || fread(buf, 1, (size_t)sz, f) != (size_t)sz)
	{
		free(buf);
		fclose(f);
		ed_set_status("FAILED READING PNG");
		return;
	}
	fclose(f);

	rgba = hud_hires_decode_png_rgba(buf, (unsigned long)sz, &pw, &ph);
	if (!rgba)
	{
		free(buf);
		ed_set_status("INVALID PNG: USE 8-BIT NON-INTERLACED PNG (<=8192PX)");
		return;
	}
	free(rgba);

	base = strrchr(src_path, '/');
	{
		char const *bs = strrchr(src_path, '\\');
		if (bs && (!base || bs > base)) base = bs;
	}
	base = base ? (base + 1) : src_path;

	if (s_mc_picking_png && s_mc_id[0])
	{
		ed_apply_map_card_import_png(base, buf, (unsigned long)sz, pw, ph,
			"PREVIEWING MAP CARD PIC (CLICK SAVE XML* TO KEEP)");
		s_mc_picking_png = 0;
	}
	else if (is_hud && s_selected_hud >= 0 && s_selected_hud < s_hud_item_count)
	{
		struct ed_hud_candidate *c = &s_hud_items[s_selected_hud];
		int bidx;

		snprintf(rel, sizeof(rel), "05_hud/%s", base);
		bidx = ed_blob_add(c->id, rel, base, buf, (unsigned long)sz, pw, ph, 1, c->is_overlay);
		if (bidx >= 0)
		{
			ed_undo_push_hud(c);
			ed_set_active_blob(c->id, bidx);
			if (c->is_overlay)
			{
				struct ui_theme_overlay_override *ov = ui_theme_overlay_get_mut(c->id);
				if (ov) snprintf(ov->png, sizeof(ov->png), "%s", rel);
			}
			else
			{
				struct ui_theme_hud_override *hv = ui_theme_hud_get_mut(c->id);
				if (hv) snprintf(hv->png_override, sizeof(hv->png_override), "%s", rel);
			}
			ed_set_status("STAGED HUD PNG (CLICK SAVE TO APPLY & KEEP)");
		}
	}
	else if (!is_hud && s_selected_widget >= 0 && s_selected_widget < s_widget_count)
	{
		struct ed_widget_entry *e = &s_widgets[s_selected_widget];

		if (e->is_menu_overlay)
		{
			int is_logo = (!ED_STRCASECMP(e->widget_id, "faber_logo"));
			int is_prof_hdr = (!ED_STRCASECMP(e->widget_id, "profile_edit_header"));
			if (is_logo || is_prof_hdr)
			{
				int bidx;
				snprintf(rel, sizeof(rel), "menus/custom/%s", base);
				bidx = ed_blob_add(e->widget_id, rel, base, buf, (unsigned long)sz, pw, ph, 0, 1);
				if (bidx >= 0)
				{
					struct ui_theme_overlay_override *ov;
					ed_undo_push_menu(e);
					ed_set_active_blob(e->widget_id, bidx);
					if (is_logo)
						ed_set_faber_logo_preview_blob(bidx);
					else
						ed_set_profile_hdr_preview_blob(bidx);
					ov = ui_theme_overlay_get_mut(e->widget_id);
					if (ov) snprintf(ov->png, sizeof(ov->png), "%s", rel);
					ed_set_status("PREVIEWING IMPORTED PNG (UNSAVED - CLICK SAVE TO KEEP)");
				}
			}
			else
			{
				ed_set_status("SELECT A MENU WIDGET, HEADER, OR FABER LOGO TO IMPORT PNG");
			}
		}
		else if (s_mc_id[0] && e->inst == s_mc_pic_widget)
		{
			ed_apply_map_card_import_png(base, buf, (unsigned long)sz, pw, ph,
				"UPDATED ACTIVE MAP CARD PIC (PER-MAP, NOT SHARED)");
		}
		else if (ed_is_multiframe_menu_widget(e))
		{
			short f = (e->bmp_frame_index >= 0) ? e->bmp_frame_index : 0;
			char bkey[160];
			char fbase[160];
			int bidx;

			ed_menu_bmp_blob_key(e->bmp_name, f, bkey, sizeof(bkey));
			snprintf(fbase, sizeof(fbase), "f%d_%s", (int)f, base);
			snprintf(rel, sizeof(rel), "menus/custom/%s", fbase);
			bidx = ed_blob_add(bkey, rel, fbase, buf, (unsigned long)sz, pw, ph, 0, 0);
			if (bidx >= 0)
			{
				struct ui_theme_menu_widget_edit *bm;
				ed_undo_push_menu_bitmap(e);
				ed_set_active_blob(bkey, bidx);
				ui_widget_live_set_preview_png_frame(e->inst, f, buf, (unsigned long)sz, pw, ph);
				bm = ui_theme_menu_bitmap_edit_get_mut(e->bmp_name, (long)f);
				if (bm)
				{
					bm->has_png = 1;
					snprintf(bm->png, sizeof(bm->png), "custom/%s", fbase);
				}
				snprintf(rel, sizeof(rel), "PREVIEWING FRAME %d/%d PNG (UNSAVED - SAVE TO KEEP)",
					(int)f + 1, (int)e->bmp_frame_count);
				ed_set_status(rel);
			}
		}
		else
		{
			int bidx;
			snprintf(rel, sizeof(rel), "menus/custom/%s", base);
			bidx = ed_blob_add(e->widget_id, rel, base, buf, (unsigned long)sz, pw, ph, 0, 0);
			if (bidx >= 0)
			{
				struct ui_theme_menu_widget_edit *me;
				ed_undo_push_menu(e);
				ed_set_active_blob(e->widget_id, bidx);
				ui_widget_live_set_preview_png(e->inst, buf, (unsigned long)sz, pw, ph);
				me = ui_theme_menu_edit_get_mut(e->widget_id);
				if (me)
				{
					me->has_png = 1;
					snprintf(me->png, sizeof(me->png), "custom/%s", base);
				}
				ed_set_status("PREVIEWING IMPORTED PNG (UNSAVED - CLICK SAVE TO KEEP)");
			}
		}
	}
	free(buf);
}

static void ed_handle_png_export_write(char const *raw_dst_path)
{
	char final_path[1088];
	size_t len;
	FILE *f;

	if (!s_export_buf || !s_export_size || !raw_dst_path || !raw_dst_path[0])
	{
		ed_clear_export_buf();
		return;
	}
	len = strlen(raw_dst_path);
	if (len >= 4 && !ED_STRCASECMP(raw_dst_path + len - 4, ".png"))
		snprintf(final_path, sizeof(final_path), "%s", raw_dst_path);
	else
		snprintf(final_path, sizeof(final_path), "%s.png", raw_dst_path);

	f = platform_fopen_host(final_path, "wb");
	if (f && fwrite(s_export_buf, 1, (size_t)s_export_size, f) == (size_t)s_export_size)
	{
		fclose(f);
		ed_set_status("EXPORTED PNG SUCCESSFULLY");
	}
	else
	{
		if (f) fclose(f);
		ed_set_status("FAILED WRITING EXPORTED PNG");
	}
	ed_clear_export_buf();
}

static void ed_record_menu_edit_ex(struct ed_widget_entry const *e, int record_bounds, int record_hidden)
{
	struct ui_theme_menu_widget_edit *me;

	if (!e || !e->widget_id[0])
		return;
	me = ui_theme_menu_edit_get_mut(e->widget_id);
	if (!me)
		return;
	if (record_bounds)
	{
		me->has_left = 1;
		me->left = e->bounds.x0;
		me->has_top = 1;
		me->top = e->bounds.y0;
		me->has_width = 1;
		me->width = (long)(e->bounds.x1 - e->bounds.x0);
		me->has_height = 1;
		me->height = (long)(e->bounds.y1 - e->bounds.y0);
	}
	if (!e->is_root_screen && e->has_parent)
	{
		me->has_x = 1;
		me->x = (short)(e->x_off - e->parent_x_off);
		me->has_y = 1;
		me->y = (short)(e->y_off - e->parent_y_off);
	}
	if (record_hidden)
	{
		me->has_hidden = 1;
		me->hidden = ed_is_user_hidden(e) ? 1 : 0;
	}
}

static void ed_record_menu_edit(struct ed_widget_entry const *e)
{
	ed_record_menu_edit_ex(e, 1, 0);
}

static void ed_resize_menu_widget(struct ed_widget_entry *e, short dl, short dt, short dr, short db)
{
	if (!e)
		return;
	if (e->is_menu_overlay)
	{
		struct ui_theme_overlay_override *ov = ui_theme_overlay_get_mut(e->widget_id);
		long cur_w, cur_h, next_w, next_h;
		if (!ov)
			return;
		cur_w = (ov->has_w && ov->w > 0) ? ov->w : (long)(e->bounds.x1 - e->bounds.x0);
		cur_h = (ov->has_h && ov->h > 0) ? ov->h : (long)(e->bounds.y1 - e->bounds.y0);
		if (cur_w < 24) cur_w = 24;
		if (cur_h < 10) cur_h = 10;
		next_w = MAX(24L, cur_w - (long)dl + (long)dr);
		next_h = MAX(10L, cur_h - (long)dt + (long)db);
		if (dl != 0 && next_w != cur_w)
		{
			ov->has_x = 1;
			ov->x = (short)(ov->x + (short)(cur_w - next_w));
		}
		if (dt != 0 && next_h != cur_h)
		{
			ov->has_y = 1;
			ov->y = (short)(ov->y + (short)(cur_h - next_h));
		}
		ov->has_w = 1;
		ov->w = (short)next_w;
		ov->has_h = 1;
		ov->h = (short)next_h;
		return;
	}
	if (!e->inst)
		return;
	if (dl != 0)
		e->bounds.x0 = (short)MIN(e->bounds.x1 - 16, e->bounds.x0 + dl);
	if (dt != 0)
		e->bounds.y0 = (short)MIN(e->bounds.y1 - 12, e->bounds.y0 + dt);
	if (dr != 0)
		e->bounds.x1 = (short)MAX(e->bounds.x0 + 16, e->bounds.x1 + dr);
	if (db != 0)
		e->bounds.y1 = (short)MAX(e->bounds.y0 + 12, e->bounds.y1 + db);
	ui_widget_live_apply(e->inst, e->x_off, e->y_off, e->visible, &e->bounds, NULL);
	ed_record_menu_edit(e);
}

static void ed_scale_selected_hud(float delta_scale, short dw, short dh)
{
	struct ed_hud_candidate *c;

	if (s_selected_hud < 0 || s_selected_hud >= s_hud_item_count)
		return;
	c = &s_hud_items[s_selected_hud];
	if (c->is_overlay)
	{
		struct ui_theme_overlay_override *ov = ui_theme_overlay_get_mut(c->id);
		if (!ov)
			return;
		if (dw != 0 || dh != 0)
		{
			long cur_w = (ov->has_w && ov->w > 0) ? ov->w : (long)(c->x1 - c->x0);
			long cur_h = (ov->has_h && ov->h > 0) ? ov->h : (long)(c->y1 - c->y0);
			if (cur_w < 16) cur_w = 160;
			if (cur_h < 12) cur_h = 60;
			ov->has_w = 1;
			ov->w = MAX(16L, cur_w + (long)dw);
			ov->has_h = 1;
			ov->h = MAX(12L, cur_h + (long)dh);
		}
		if (delta_scale != 0.0f)
		{
			float next = (ov->has_scale ? ov->scale : 1.0f) + delta_scale;
			if (next < 0.35f) next = 0.35f;
			if (next > 3.0f) next = 3.0f;
			ov->has_scale = 1;
			ov->scale = next;
		}
	}
	else
	{
		struct ui_theme_hud_override *hv = ui_theme_hud_get_mut(c->id);
		if (hv)
		{
			float cur = hv->has_scale ? hv->scale_x : 1.0f;
			float next = cur + delta_scale + ((float)(dw + dh) * 0.006f);
			if (next < 0.35f) next = 0.35f;
			if (next > 3.0f) next = 3.0f;
			hv->has_scale = 1;
			hv->scale_x = hv->scale_y = next;
		}
	}
}

static void ed_nudge_selected(short dx, short dy, int resize_mode)
{
	if (ui_widget_port_active_screen())
	{
		if (s_selected_widget >= 0 && s_selected_widget < s_widget_count)
		{
			struct ed_widget_entry *e = &s_widgets[s_selected_widget];
			if (resize_mode)
			{
				ed_resize_menu_widget(e, 0, 0, dx, dy);
			}
			else if (e->is_menu_overlay)
			{
				struct ui_theme_overlay_override *ov = ui_theme_overlay_get_mut(e->widget_id);
				if (ov)
				{
					ov->has_x = 1;
					ov->x = (short)(ov->x + dx);
					ov->has_y = 1;
					ov->y = (short)(ov->y + dy);
				}
			}
			else if (e->is_root_screen || !e->has_parent)
			{
				/* Root backdrop or unparented widget (e.g. extended_description): shift bounds so XML persists */
				e->bounds.x0 = (short)(e->bounds.x0 + dx);
				e->bounds.x1 = (short)(e->bounds.x1 + dx);
				e->bounds.y0 = (short)(e->bounds.y0 + dy);
				e->bounds.y1 = (short)(e->bounds.y1 + dy);
				ui_widget_live_apply(e->inst, e->x_off, e->y_off, e->visible, &e->bounds, NULL);
				ed_record_menu_edit_ex(e, 1, 0);
			}
			else
			{
				e->x_off = (short)(e->x_off + dx);
				e->y_off = (short)(e->y_off + dy);
				ui_widget_live_apply(e->inst, e->x_off, e->y_off, e->visible, NULL, NULL);
				ui_widget_live_shift_children(e->inst, dx, dy);
				ed_record_menu_edit_ex(e, 0, 0);
			}
		}
	}
	else if (s_selected_hud >= 0 && s_selected_hud < s_hud_item_count)
	{
		if (resize_mode)
		{
			ed_scale_selected_hud(0.0f, dx, dy);
		}
		else
		{
			struct ed_hud_candidate *c = &s_hud_items[s_selected_hud];
			if (c->is_overlay)
			{
				struct ui_theme_overlay_override *ov = ui_theme_overlay_get_mut(c->id);
				if (ov)
				{
					ov->has_x = 1; ov->x = (short)(ov->x + dx);
					ov->has_y = 1; ov->y = (short)(ov->y + dy);
				}
			}
			else
			{
				struct ui_theme_hud_override *hv = ui_theme_hud_get_mut(c->id);
				if (hv)
				{
					hv->has_offset_x = 1; hv->offset_x = (short)(hv->offset_x + dx);
					hv->has_offset_y = 1; hv->offset_y = (short)(hv->offset_y + dy);
				}
			}
		}
	}
}

static void ed_save_all(int in_menu)
{
	char active_id[UI_THEME_ID_MAX];
	long i;

	ui_theme_ensure_editable_active(active_id, sizeof(active_id));
	for (i = 0; i < s_active_blob_count; i++)
	{
		int bidx = s_active_blobs[i].blob_idx;
		if (bidx >= 0 && bidx < s_png_blob_count && s_png_blobs[bidx].bytes && s_png_blobs[bidx].rel_path[0])
		{
			ui_theme_write_file(s_png_blobs[bidx].rel_path, s_png_blobs[bidx].bytes, s_png_blobs[bidx].size);
		}
	}
	if (in_menu)
	{
		ui_theme_menu_edits_save_xml();
		ui_theme_overlays_save_xml();
	}
	else
	{
		ui_theme_hud_save_xml();
		ui_theme_overlays_save_xml();
	}
	ui_theme_map_cards_save_toml();
	ui_theme_menu_layouts_save_toml();
	ed_blobs_clear();
	ui_widget_live_clear_all_previews();
	menu_functions_invalidate_map_card_cache();
	s_undo_count = 0;
	s_saved_undo_depth = 0;
	s_dirty_overflow = 0;
	s_confirm_close = 0;
	s_mc_focus = 0;
	s_mc_picking_png = 0;
	s_mc_typing_undo_pushed = 0;
	ui_live_editor_reset_widgets();
	ui_theme_request_reload();
	ui_live_editor_note_map_cards_changed();
	ed_set_status("SAVED OVERRIDES, MAP CARDS & RELOADED THEME!");
}

static void ed_discard_all(void)
{
	while (s_undo_count > s_saved_undo_depth && s_undo_count > 0)
		ed_undo_pop();
	ed_blobs_clear();
	ui_widget_live_clear_all_previews();
	menu_functions_invalidate_map_card_cache();
	ui_theme_reload_all_configs();
	if (s_dirty_overflow)
		ui_theme_request_reload();
	ui_live_editor_note_map_cards_changed();
	s_undo_count = 0;
	s_saved_undo_depth = 0;
	s_dirty_overflow = 0;
	s_confirm_close = 0;
	s_mc_focus = 0;
	s_mc_picking_png = 0;
	s_mc_typing_undo_pushed = 0;
	s_dragging = 0;
	s_drag_undo_pushed = 0;
	s_active = 0;
	ed_set_status("DISCARDED UNSAVED CHANGES");
}

static void ed_request_close(void)
{
	if (ed_is_dirty())
	{
		s_confirm_close = 1;
		s_mc_focus = 0;
		s_dragging = 0;
		s_drag_undo_pushed = 0;
	}
	else
	{
		ed_blobs_clear();
		ui_widget_live_clear_all_previews();
		menu_functions_invalidate_map_card_cache();
		s_confirm_close = 0;
		s_mc_focus = 0;
		s_mc_picking_png = 0;
		s_mc_typing_undo_pushed = 0;
		s_dragging = 0;
		s_drag_undo_pushed = 0;
		s_active = 0;
	}
}

void ui_live_editor_clear_widget_refs(void)
{
	s_widget_count = 0;
	s_selected_widget = -1;
	s_dragging = 0;
	s_drag_undo_pushed = 0;
	s_mc_pic_widget = NULL;
	s_mc_id[0] = 0;
	s_mc_focus = 0;
}

void ui_live_editor_reset_widgets(void)
{
	s_widget_count = 0;
	s_selected_widget = -1;
	s_dragging = 0;
	s_drag_undo_pushed = 0;
	s_confirm_close = 0;
	s_mc_focus = 0;
	s_mc_picking_png = 0;
	s_mc_typing_undo_pushed = 0;
	s_undo_count = 0;
	s_saved_undo_depth = 0;
	s_dirty_overflow = 0;
	ed_blobs_clear();
	ed_clear_export_buf();
	ui_widget_live_clear_all_previews();
	menu_functions_invalidate_map_card_cache();
}

static int ed_screen_tag_is_modern(struct widget_instance *screen)
{
	char const *tag_name = NULL;

	if (!screen || !ui_widget_live_info(screen, NULL, &tag_name, NULL, NULL, NULL, NULL, NULL, NULL, NULL) || !tag_name)
		return 0;
	if (strstr(tag_name, "\\modern\\") || strstr(tag_name, "/modern/") ||
		strstr(tag_name, "server_browser_screen") ||
		strstr(tag_name, "video_settings\\display\\") || strstr(tag_name, "video_settings/display/") ||
		strstr(tag_name, "video_settings\\modern_graphics\\") || strstr(tag_name, "video_settings/modern_graphics/") ||
		strstr(tag_name, "video_settings\\user_interface\\") || strstr(tag_name, "video_settings/user_interface/"))
		return 1;
	return 0;
}

int ui_live_editor_blocked_by_modern_layout(void)
{
	struct widget_instance *screen;
	int slot;

	/* Global display.ui_layout == "modern" disables Live UI Edit Mode [F7] for now. */
	if (ui_theme_menu_uses_modern(NONE))
		return 1;
	/* Also block if a per-menu override currently has a Modern OpenCE screen open. */
	screen = ui_widget_port_active_screen();
	if (!screen)
		return 0;
	if (ed_screen_tag_is_modern(screen))
		return 1;
	slot = ed_screen_layout_slot(screen);
	if (slot != NONE && ui_theme_menu_uses_modern(slot))
		return 1;
	return 0;
}

void ui_live_editor_toggle(void)
{
	if (!ed_is_main_menu_context())
	{
		s_active = 0;
		s_dragging = 0;
		s_confirm_close = 0;
		s_mc_focus = 0;
		platform_log("ui_editor: Live UI Edit Mode [F7] is only available on the Main Menu");
		return;
	}
	if (s_active)
	{
		ed_request_close();
		return;
	}
	if (ui_live_editor_blocked_by_modern_layout())
	{
		platform_log("ui_editor: Live UI Edit Mode [F7] is disabled on Modern (OpenCE) UI layout; switch UI LAYOUT to CLASSIC to edit menus");
		ed_set_status("UI EDITOR [F7] REQUIRES CLASSIC UI LAYOUT");
		return;
	}
	s_active = 1;
	s_dragging = 0;
	s_drag_undo_pushed = 0;
	s_confirm_close = 0;
	s_selected_widget = -1;
	s_undo_count = 0;
	s_saved_undo_depth = 0;
	s_dirty_overflow = 0;
	ed_set_status("UI FORGE MODE [F7]: CLICK ELEMENT, DRAG=MOVE, CORNERS=RESIZE");
}

int ui_live_editor_active(void)
{
	return s_active;
}

int ui_live_editor_is_typing(void)
{
	return (s_active && s_mc_focus != 0) ? 1 : 0;
}

int ui_live_editor_key_down(short key_code, short ascii_code)
{
	struct ui_theme_map_card_override *mc;
	char *buf;
	size_t max_len;
	size_t cur_len;

	if (!s_active || s_mc_focus == 0 || !s_mc_id[0])
		return 0;
	if (key_code == _key_escape)
	{
		s_mc_focus = 0;
		s_mc_typing_undo_pushed = 0;
		ed_set_status("FINISHED EDITING MAP CARD TEXT");
		return 1;
	}
	if (key_code == _key_tab)
	{
		s_mc_focus = (s_mc_focus == 1) ? 2 : 1;
		s_mc_typing_undo_pushed = 0;
		ed_set_status(s_mc_focus == 1 ? "TYPING MAP NAME (TAB/ENTER/ESC)" : "TYPING DESCRIPTION (TAB/ENTER/ESC)");
		return 1;
	}
	if (key_code == _key_return || key_code == _keypad_enter)
	{
		if (s_mc_focus == 1)
		{
			s_mc_focus = 2;
			s_mc_typing_undo_pushed = 0;
			ed_set_status("TYPING DESCRIPTION (ENTER/ESC TO FINISH)");
		}
		else
		{
			s_mc_focus = 0;
			s_mc_typing_undo_pushed = 0;
			ed_set_status("FINISHED EDITING MAP CARD");
		}
		return 1;
	}

	if (!s_mc_typing_undo_pushed)
	{
		ed_undo_push_map_card(s_mc_id);
		s_mc_typing_undo_pushed = 1;
	}
	mc = ui_theme_map_card_get_mut(s_mc_id);
	if (!mc)
		return 1;
	if (s_mc_focus == 1)
	{
		if (!mc->has_name)
		{
			snprintf(mc->display_name, sizeof(mc->display_name), "%s", s_mc_def_name);
			mc->has_name = 1;
		}
		buf = mc->display_name;
		max_len = sizeof(mc->display_name) - 1;
	}
	else
	{
		if (!mc->has_description)
		{
			snprintf(mc->description, sizeof(mc->description), "%s", s_mc_def_desc);
			mc->has_description = 1;
		}
		buf = mc->description;
		max_len = sizeof(mc->description) - 1;
	}

	cur_len = strlen(buf);
	if (key_code == _key_backspace)
	{
		if (cur_len > 0)
			buf[cur_len - 1] = 0;
		return 1;
	}
	if (ascii_code >= 32 && ascii_code <= 126 && cur_len < max_len)
	{
		buf[cur_len] = (char)ascii_code;
		buf[cur_len + 1] = 0;
		return 1;
	}
	return 1;
}

void ui_live_editor_poll_hotkeys(void)
{
	static unsigned long s_last_poll_ms = 0;
	static int s_arrow_ticks[4] = { 0, 0, 0, 0 };
	unsigned long now = system_milliseconds();
	unsigned int pressed = 0, held = 0;
	int shift, ctrl;

	if (now == s_last_poll_ms)
		return;
	s_last_poll_ms = now;

	if (!ed_is_main_menu_context())
	{
		s_active = 0;
		s_dragging = 0;
		s_confirm_close = 0;
		s_mc_focus = 0;
		platform_ui_editor_poll_keys(&pressed);
		return;
	}

	if (s_picking_png)
	{
		char picked[1024];
		int res = platform_pick_png_file(0, picked, sizeof(picked));
		if (res > 0)
		{
			s_picking_png = 0;
			ed_handle_png_copy(picked, s_picking_is_hud);
		}
		else if (res < 0)
		{
			s_picking_png = 0;
			s_mc_picking_png = 0;
			ed_set_status("PNG IMPORT CANCELLED");
		}
	}

	if (s_saving_png)
	{
		char saved_path[1024];
		int res = platform_save_png_file(0, NULL, saved_path, sizeof(saved_path));
		if (res > 0)
		{
			s_saving_png = 0;
			ed_handle_png_export_write(saved_path);
		}
		else if (res < 0)
		{
			s_saving_png = 0;
			ed_clear_export_buf();
			ed_set_status("PNG EXPORT CANCELLED");
		}
	}

	if (console_is_active())
		return;

	if (s_active && s_mc_focus != 0)
	{
		struct key_stroke ks;
		int guard = 0;

		/* Consume buffered typing before checking F7/F8/ESC/arrows so letters never nudge widgets. */
		while (guard++ < 16 && input_get_key(&ks))
		{
			ui_live_editor_key_down(ks.key_code, ks.ascii_code);
		}
		platform_ui_editor_poll_keys(&pressed);
		return;
	}

	held = platform_ui_editor_poll_keys(&pressed);
	shift = (held & PLATFORM_UI_ED_KEY_SHIFT) != 0;
	ctrl = (held & PLATFORM_UI_ED_KEY_CTRL) != 0;

	if ((pressed & PLATFORM_UI_ED_KEY_F7) && !g_forge_session_enabled)
		ui_live_editor_toggle();
	if ((pressed & PLATFORM_UI_ED_KEY_F8) && !faber_social_has_active_invite())
	{
		ui_live_editor_reset_widgets();
		ui_theme_request_reload();
		ed_set_status("RELOADING UI THEME...");
	}

	if (!s_active)
		return;

	if (ui_live_editor_blocked_by_modern_layout())
	{
		s_active = 0;
		s_dragging = 0;
		s_confirm_close = 0;
		ed_set_status("UI EDITOR CLOSED: MODERN UI LAYOUT IS READ-ONLY");
		return;
	}

	if (s_confirm_close)
	{
		if (pressed & PLATFORM_UI_ED_KEY_ESC)
		{
			s_confirm_close = 0;
			ed_set_status("KEPT EDITOR OPEN");
		}
		else if (pressed & PLATFORM_UI_ED_KEY_ENTER)
		{
			ed_save_all(ui_widget_port_active_screen() != NULL);
			s_active = 0;
		}
		return;
	}

	if (pressed & PLATFORM_UI_ED_KEY_ESC)
	{
		ed_request_close();
		return;
	}

	if (ctrl && (pressed & PLATFORM_UI_ED_KEY_Z))
		ed_undo_pop();

	if (pressed & (PLATFORM_UI_ED_KEY_PLUS | PLATFORM_UI_ED_KEY_MINUS))
	{
		short delta = (pressed & PLATFORM_UI_ED_KEY_PLUS) ? (shift ? 16 : 4) : (shift ? -16 : -4);
		if (ui_widget_port_active_screen() && s_selected_widget >= 0 && s_selected_widget < s_widget_count)
		{
			ed_undo_push_menu(&s_widgets[s_selected_widget]);
			ed_resize_menu_widget(&s_widgets[s_selected_widget], 0, 0, delta, delta);
		}
		else if (s_selected_hud >= 0 && s_selected_hud < s_hud_item_count)
		{
			ed_undo_push_hud(&s_hud_items[s_selected_hud]);
			ed_scale_selected_hud((pressed & PLATFORM_UI_ED_KEY_PLUS) ? 0.10f : -0.10f, 0, 0);
		}
	}

	{
		short step = shift ? 8 : 1;
		static unsigned int const arrow_masks[4] = {
			PLATFORM_UI_ED_KEY_LEFT, PLATFORM_UI_ED_KEY_RIGHT,
			PLATFORM_UI_ED_KEY_UP, PLATFORM_UI_ED_KEY_DOWN
		};
		static short const arrow_dx[4] = { -1, 1, 0, 0 };
		static short const arrow_dy[4] = { 0, 0, -1, 1 };
		int a;

		for (a = 0; a < 4; a++)
		{
			if ((held & arrow_masks[a]) || (pressed & arrow_masks[a]))
			{
				s_arrow_ticks[a]++;
				if (s_arrow_ticks[a] == 1)
				{
					if (ui_widget_port_active_screen() && s_selected_widget >= 0 && s_selected_widget < s_widget_count)
						ed_undo_push_menu(&s_widgets[s_selected_widget]);
					else if (!ui_widget_port_active_screen() && s_selected_hud >= 0 && s_selected_hud < s_hud_item_count)
						ed_undo_push_hud(&s_hud_items[s_selected_hud]);
				}
				if ((pressed & arrow_masks[a]) || s_arrow_ticks[a] == 1 ||
					(s_arrow_ticks[a] > 10 && (s_arrow_ticks[a] % 2) == 0))
				{
					ed_nudge_selected((short)(arrow_dx[a] * step), (short)(arrow_dy[a] * step), ctrl);
				}
			}
			else
			{
				s_arrow_ticks[a] = 0;
			}
		}
	}
}

static void ed_execute_button(int act, int in_menu)
{
	if (act == _ed_act_modal_cancel)
	{
		s_confirm_close = 0;
		ed_set_status("KEPT EDITOR OPEN");
		return;
	}
	else if (act == _ed_act_modal_discard)
	{
		ed_discard_all();
		return;
	}
	else if (act == _ed_act_modal_save)
	{
		ed_save_all(in_menu);
		s_active = 0;
		return;
	}

	if (act == _ed_act_close)
	{
		ed_request_close();
	}
	else if (act == _ed_act_toggle_dock)
	{
		s_toolbar_bottom = !s_toolbar_bottom;
		ed_set_status(s_toolbar_bottom ? "TOOLBAR DOCKED AT BOTTOM (HEADERS UNCOVERED)" : "TOOLBAR DOCKED AT TOP");
	}
	else if (act == _ed_act_mc_toggle)
	{
		s_mc_panel_open = !s_mc_panel_open;
		ed_set_status(s_mc_panel_open ? "MAP CARD PANEL SHOWN" : "MAP CARD PANEL HIDDEN");
	}
	else if (act == _ed_act_menu_layout && in_menu)
	{
		struct widget_instance *screen = ui_widget_port_active_screen();
		int slot = ed_screen_layout_slot(screen);
		if (slot != NONE)
		{
			static char const *const mode_names[] = { "INHERIT", "CLASSIC", "MODERN" };
			int cur = ui_theme_menu_layout_get_override(slot);
			int next = (cur + 1) % 2; /* keep Classic Live Editor open; use Settings > User Interface for Modern */
			char msg[96];

			ui_theme_ensure_editable_active(NULL, 0);
			ed_undo_push_layout_pref(_ed_undo_menu_layout, slot, cur);
			ui_theme_menu_layout_set_override(slot, next);
			snprintf(msg, sizeof(msg), "MENU LAYOUT: %s (SAVE XML TO PERSIST)", mode_names[next]);
			ed_set_status(msg);
			ui_widget_port_reopen_active_screen();
		}
	}
	else if (act == _ed_act_map_strip && in_menu)
	{
		static char const *const strip_names[] = { "INHERIT", "ORIGINAL", "FILMSTRIP" };
		int cur = ui_theme_map_strip_get_override();
		int next = (cur + 1) % 3;
		char msg[96];

		ui_theme_ensure_editable_active(NULL, 0);
		ed_undo_push_layout_pref(_ed_undo_map_strip, 0, cur);
		ui_theme_map_strip_set_override(next);
		snprintf(msg, sizeof(msg), "MAP STRIP: %s (SAVE XML TO PERSIST)", strip_names[next]);
		ed_set_status(msg);
		ui_widget_port_reopen_active_screen();
	}
	else if (act == _ed_act_map_thumb && in_menu)
	{
		static char const *const thumb_names[] = { "INHERIT", "DEFAULT", "ORIGINAL" };
		int cur = ui_theme_map_thumb_get_override();
		int next = (cur + 1) % 3;
		char msg[96];

		ui_theme_ensure_editable_active(NULL, 0);
		ed_undo_push_layout_pref(_ed_undo_map_thumb, 0, cur);
		ui_theme_map_thumb_set_override(next);
		snprintf(msg, sizeof(msg), "MAP THUMBNAIL: %s (SAVE XML TO PERSIST)", thumb_names[next]);
		ed_set_status(msg);
		ui_widget_port_reopen_active_screen();
	}
	else if (act == _ed_act_undo)
	{
		ed_undo_pop();
	}
	else if (act == _ed_act_prev && in_menu && s_widget_count > 0)
	{
		s_selected_widget = (s_selected_widget <= 0) ? (s_widget_count - 1) : (s_selected_widget - 1);
	}
	else if (act == _ed_act_next && in_menu && s_widget_count > 0)
	{
		s_selected_widget = (s_selected_widget + 1) % s_widget_count;
	}
	else if (act == _ed_act_backdrop && in_menu && s_widget_count > 0)
	{
		s_selected_widget = 0;
		ed_set_status("SELECTED BACKDROP - DRAG, RESIZE CORNERS, OR IMPORT PNG");
	}
	else if (act == _ed_act_prev && !in_menu && s_hud_item_count > 0)
	{
		s_selected_hud = (s_selected_hud - 1 + s_hud_item_count) % s_hud_item_count;
	}
	else if (act == _ed_act_next && !in_menu && s_hud_item_count > 0)
	{
		s_selected_hud = (s_selected_hud + 1) % s_hud_item_count;
	}
	else if (act == _ed_act_grid_or_anchor)
	{
		if (in_menu)
		{
			s_grid_snap = !s_grid_snap;
			ed_set_status(s_grid_snap ? "GRID SNAP: 8PX ON" : "GRID SNAP: OFF");
		}
		else if (s_selected_hud >= 0 && s_selected_hud < s_hud_item_count)
		{
			struct ed_hud_candidate *c = &s_hud_items[s_selected_hud];
			if (!c->is_overlay)
			{
				struct ui_theme_hud_override *hv;
				ed_undo_push_hud(c);
				hv = ui_theme_hud_get_mut(c->id);
				if (hv)
				{
					hv->anchor = (hv->anchor < 0) ? 0 : (hv->anchor + 1) % 5;
					ed_set_status("CYCLED HUD ANCHOR");
				}
			}
		}
	}
	else if (act == _ed_act_scale_or_import)
	{
		if (in_menu)
		{
			if (s_selected_widget >= 0 && s_selected_widget < s_widget_count)
			{
				struct ed_widget_entry *e = &s_widgets[s_selected_widget];
				if (e->is_menu_overlay &&
					ED_STRCASECMP(e->widget_id, "faber_logo") != 0 &&
					ED_STRCASECMP(e->widget_id, "profile_edit_header") != 0)
				{
					ed_set_status("NAMEPLATE ART IS MANAGED IN PROFILE -> CUSTOMISE EMBLEM");
				}
				else
				{
					s_picking_png = 1;
					s_picking_is_hud = 0;
					platform_pick_png_file(1, NULL, 0);
				}
			}
			else
				ed_set_status("SELECT A WIDGET FIRST");
		}
		else if (s_selected_hud >= 0 && s_selected_hud < s_hud_item_count)
		{
			struct ed_hud_candidate *c = &s_hud_items[s_selected_hud];
			ed_undo_push_hud(c);
			if (!c->is_overlay)
			{
				struct ui_theme_hud_override *hv = ui_theme_hud_get_mut(c->id);
				if (hv)
				{
					float next = hv->has_scale ? (hv->scale_x + 0.15f) : 1.15f;
					if (next > 1.75f) next = 0.70f;
					hv->has_scale = 1;
					hv->scale_x = hv->scale_y = next;
				}
			}
			else
			{
				struct ui_theme_overlay_override *ov = ui_theme_overlay_get_mut(c->id);
				if (ov)
				{
					float next = ov->has_scale ? (ov->scale + 0.15f) : 1.15f;
					if (next > 1.75f) next = 0.70f;
					ov->has_scale = 1;
					ov->scale = next;
				}
			}
		}
	}
	else if (act == _ed_act_export_png)
	{
		if (in_menu && s_selected_widget >= 0 && s_selected_widget < s_widget_count)
		{
			struct ed_widget_entry const *e = &s_widgets[s_selected_widget];
			char def_name[128];
			unsigned char *png_out = NULL;
			unsigned long png_sz = 0;

			ed_clear_export_buf();
			snprintf(def_name, sizeof(def_name), "ui_export.png");
			if (e->is_menu_overlay)
			{
				int is_logo = (!ED_STRCASECMP(e->widget_id, "faber_logo"));
				int is_prof_hdr = (!ED_STRCASECMP(e->widget_id, "profile_edit_header"));
				if (is_logo || is_prof_hdr)
				{
					int bidx = ed_find_active_blob(e->widget_id);
					if (bidx >= 0 && bidx < s_png_blob_count && s_png_blobs[bidx].bytes)
					{
						png_sz = s_png_blobs[bidx].size;
						png_out = (unsigned char *)malloc(png_sz);
						if (png_out) memcpy(png_out, s_png_blobs[bidx].bytes, png_sz);
						snprintf(def_name, sizeof(def_name), "%s", s_png_blobs[bidx].filename);
					}
					else
					{
						struct ui_theme_overlay_override const *ov = ui_theme_overlay_get(e->widget_id);
						if (ov && ov->png[0])
						{
							png_out = ui_theme_read_file(ov->png, &png_sz);
							snprintf(def_name, sizeof(def_name), "%s.png", e->widget_id);
						}
						if (!png_out && is_logo)
						{
							long tag = tag_loaded(BITMAP_GROUP_TAG, "pc\\main_menu\\faber_logo");
							struct bitmap_data *b;
							if (tag == NONE)
								tag = tag_loaded(BITMAP_GROUP_TAG, "ui\\shell\\main_menu\\faber_logo");
							b = (tag != NONE) ? bitmap_group_try_and_get_bitmap(tag, 0) : NULL;
							if (b && b->hardware_format)
								png_out = halo_menus_art_copy_png_bytes(b->hardware_format, &png_sz, def_name, sizeof(def_name));
						}
					}
				}
				else
				{
					ed_set_status("NO EXPORTABLE PNG ON THIS OVERLAY");
					return;
				}
			}
			else
			{
				int bidx = -1;
				if (ed_is_multiframe_menu_widget(e))
				{
					char bkey[160];
					ed_menu_bmp_blob_key(e->bmp_name,
						(e->bmp_frame_index >= 0) ? e->bmp_frame_index : 0, bkey, sizeof(bkey));
					bidx = ed_find_active_blob(bkey);
				}
				if (bidx < 0)
					bidx = ed_find_active_blob(e->widget_id);
				if (bidx >= 0 && bidx < s_png_blob_count && s_png_blobs[bidx].bytes)
				{
					png_sz = s_png_blobs[bidx].size;
					png_out = (unsigned char *)malloc(png_sz);
					if (png_out) memcpy(png_out, s_png_blobs[bidx].bytes, png_sz);
					snprintf(def_name, sizeof(def_name), "%s", s_png_blobs[bidx].filename);
				}
				else if (e->inst)
				{
					void const *tex = ui_widget_live_get_bitmap_texture(e->inst, NULL, NULL);
					if (tex)
						png_out = halo_menus_art_copy_png_bytes(tex, &png_sz, def_name, sizeof(def_name));
				}
			}
			if (png_out && png_sz > 0)
			{
				s_export_buf = png_out;
				s_export_size = png_sz;
				s_saving_png = 1;
				platform_save_png_file(1, def_name, NULL, 0);
			}
			else
			{
				if (png_out) free(png_out);
				ed_set_status("NO EXPORTABLE PNG ON SELECTED ELEMENT");
			}
		}
		else if (!in_menu && s_selected_hud >= 0 && s_selected_hud < s_hud_item_count)
		{
			s_picking_png = 1;
			s_picking_is_hud = 1;
			platform_pick_png_file(1, NULL, 0);
		}
		else
		{
			ed_set_status("SELECT AN ELEMENT FIRST");
		}
	}
	else if (act == _ed_act_color)
	{
		unsigned long col = k_preset_colors[s_color_cycle++ % NUMBEROF(k_preset_colors)];
		if (in_menu && s_selected_widget >= 0 && s_selected_widget < s_widget_count)
		{
			struct ed_widget_entry *e = &s_widgets[s_selected_widget];
			ed_undo_push_menu(e);
			if (e->is_menu_overlay)
			{
				struct ui_theme_overlay_override *ov = ui_theme_overlay_get_mut(e->widget_id);
				if (ov) { ov->has_text = 1; ov->text_argb = col; }
				ed_set_status("CYCLED OVERLAY TINT");
			}
			else
			{
				real_argb_color rc;
				struct ui_theme_menu_widget_edit *me = ui_theme_menu_edit_get_mut(e->widget_id);

				rc.alpha = (real)((col >> 24) & 0xFFu) / 255.0f;
				rc.red = (real)((col >> 16) & 0xFFu) / 255.0f;
				rc.green = (real)((col >> 8) & 0xFFu) / 255.0f;
				rc.blue = (real)(col & 0xFFu) / 255.0f;
				e->text_color = rc;
				ui_widget_live_apply(e->inst, e->x_off, e->y_off, e->visible, NULL, &rc);
				if (me)
				{
					me->has_color = 1;
					snprintf(me->color, sizeof(me->color), "#%08lX", col);
				}
				ed_set_status("UPDATED WIDGET COLOR");
			}
		}
		else if (!in_menu && s_selected_hud >= 0 && s_selected_hud < s_hud_item_count)
		{
			struct ed_hud_candidate *c = &s_hud_items[s_selected_hud];
			ed_undo_push_hud(c);
			if (!c->is_overlay)
			{
				struct ui_theme_hud_override *hv = ui_theme_hud_get_mut(c->id);
				if (hv) { hv->has_tint = 1; hv->tint_argb = col; }
			}
			else
			{
				struct ui_theme_overlay_override *ov = ui_theme_overlay_get_mut(c->id);
				if (ov) { ov->has_text = 1; ov->text_argb = col; }
			}
			ed_set_status("CYCLED ELEMENT TINT");
		}
	}
	else if (act == _ed_act_align)
	{
		if (in_menu && s_selected_widget >= 0 && s_selected_widget < s_widget_count)
		{
			struct ed_widget_entry *e = &s_widgets[s_selected_widget];
			if (e->is_menu_overlay || !e->inst)
			{
				ed_set_status("ALIGN APPLIES TO MENU TEXT WIDGETS (USE SNAP FOR POSITION)");
			}
			else
			{
				short cur_j = ui_widget_live_get_justification(e->inst);
				short next_j = (cur_j == 0) ? 2 : (cur_j == 2 ? 1 : 0);
				char const *name = (next_j == 2) ? "center" : (next_j == 1 ? "right" : "left");
				struct ui_theme_menu_widget_edit *me;

				ed_undo_push_menu(e);
				ui_widget_live_set_justification(e->inst, next_j);
				me = ui_theme_menu_edit_get_mut(e->widget_id);
				if (me)
				{
					me->has_align = 1;
					snprintf(me->align, sizeof(me->align), "%s", name);
				}
				ed_set_status((next_j == 2) ? "TEXT JUSTIFICATION: CENTER" :
					((next_j == 1) ? "TEXT JUSTIFICATION: RIGHT" : "TEXT JUSTIFICATION: LEFT"));
			}
		}
		else
		{
			ed_set_status("SELECT A MENU WIDGET FIRST");
		}
	}
	else if (act == _ed_act_snap)
	{
		if (in_menu && s_selected_widget >= 0 && s_selected_widget < s_widget_count)
		{
			struct ed_widget_entry *e = &s_widgets[s_selected_widget];
			short w = (short)(e->screen_x1 - e->screen_x0);
			short ui_extra = (short)((halo_screen_width() > 640) ? halo_screen_ui_offset_current() : 0);
			short targets[5];
			char const *msgs[5];
			int tcount = 0;
			int pick = 0, ti;
			short target_x, dx;

			if (w <= 0) w = 128;
			if (ui_extra > 16)
			{
				targets[tcount] = (short)(-ui_extra + 16);
				msgs[tcount++] = "SNAPPED: WIDESCREEN LEFT";
			}
			targets[tcount] = 16;
			msgs[tcount++] = "SNAPPED: 4:3 LEFT";
			targets[tcount] = (short)((640 - w) / 2);
			msgs[tcount++] = "SNAPPED: CENTER";
			targets[tcount] = (short)(624 - w);
			msgs[tcount++] = "SNAPPED: 4:3 RIGHT";
			if (ui_extra > 16)
			{
				targets[tcount] = (short)(640 + ui_extra - 16 - w);
				msgs[tcount++] = "SNAPPED: WIDESCREEN RIGHT";
			}

			for (ti = 0; ti < tcount; ti++)
			{
				if (e->screen_x0 < targets[ti] - 8)
				{
					pick = ti;
					break;
				}
			}
			target_x = targets[pick];
			dx = (short)(target_x - e->screen_x0);
			ed_undo_push_menu(e);
			if (e->is_menu_overlay)
			{
				struct ui_theme_overlay_override *ov = ui_theme_overlay_get_mut(e->widget_id);
				if (ov)
				{
					ov->has_x = 1;
					ov->x = (short)(ov->x + dx);
				}
			}
			else if ((e->is_root_screen || !e->has_parent) && e->inst)
			{
				e->bounds.x0 = (short)(e->bounds.x0 + dx);
				e->bounds.x1 = (short)(e->bounds.x1 + dx);
				ui_widget_live_apply(e->inst, e->x_off, e->y_off, e->visible, &e->bounds, NULL);
				ed_record_menu_edit_ex(e, 1, 0);
			}
			else if (e->inst)
			{
				e->x_off = (short)(e->x_off + dx);
				ui_widget_live_apply(e->inst, e->x_off, e->y_off, e->visible, NULL, NULL);
				ui_widget_live_shift_children(e->inst, dx, 0);
				ed_record_menu_edit_ex(e, 0, 0);
			}
			ed_set_status(msgs[pick]);
		}
		else
		{
			ed_set_status("SELECT A MENU WIDGET FIRST");
		}
	}
	else if (act == _ed_act_hide)
	{
		if (in_menu && s_selected_widget >= 0 && s_selected_widget < s_widget_count)
		{
			struct ed_widget_entry *e = &s_widgets[s_selected_widget];
			ed_undo_push_menu(e);
			if (e->is_menu_overlay)
			{
				struct ui_theme_overlay_override *ov = ui_theme_overlay_get_mut(e->widget_id);
				if (ov)
				{
					ov->hidden = !ov->hidden;
					e->visible = !ov->hidden;
					ed_set_status(ov->hidden ? "OVERLAY HIDDEN" : "OVERLAY SHOWN");
				}
			}
			else
			{
				int new_hidden = !ed_is_user_hidden(e);
				long j;

				ui_widget_live_set_theme_hidden(e->inst, new_hidden ? TRUE : FALSE);
				e->visible = !new_hidden;
				for (j = 0; j < s_widget_count; j++)
				{
					if (j == s_selected_widget || s_widgets[j].is_menu_overlay)
						continue;
					if ((e->def_tag != NONE && s_widgets[j].def_tag == e->def_tag) ||
						(!strcmp(s_widgets[j].widget_id, e->widget_id)))
					{
						if (s_widgets[j].inst)
							ui_widget_live_set_theme_hidden(s_widgets[j].inst, new_hidden ? TRUE : FALSE);
						s_widgets[j].visible = !new_hidden;
					}
				}
				ed_record_menu_edit_ex(e, 0, 1);
				ed_set_status(new_hidden ? "WIDGET HIDDEN (USE HIDDEN / UNHIDE TO RESTORE)" : "WIDGET SHOWN");
			}
		}
		else if (!in_menu && s_selected_hud >= 0 && s_selected_hud < s_hud_item_count)
		{
			struct ed_hud_candidate *c = &s_hud_items[s_selected_hud];
			ed_undo_push_hud(c);
			if (!c->is_overlay)
			{
				struct ui_theme_hud_override *hv = ui_theme_hud_get_mut(c->id);
				if (hv) hv->hidden = !hv->hidden;
			}
			else
			{
				struct ui_theme_overlay_override *ov = ui_theme_overlay_get_mut(c->id);
				if (ov) ov->hidden = !ov->hidden;
			}
			ed_set_status("TOGGLED ELEMENT VISIBILITY");
		}
	}
	else if (act == _ed_act_save)
	{
		ed_save_all(in_menu);
	}
	else if (act == _ed_act_new_theme)
	{
		char new_id[UI_THEME_ID_MAX];
		char status[160];

		ui_live_editor_reset_widgets();
		ui_theme_create_new("custom_theme", new_id, sizeof(new_id), status, sizeof(status));
		ed_set_status(status);
	}
	else if (act == _ed_act_reset_default)
	{
		char status[160];

		ui_live_editor_reset_widgets();
		ui_theme_reset_to_default(status, sizeof(status));
		ed_set_status(status);
	}
	else if (act == _ed_act_link_ui_map)
	{
		char map_id[128];
		char disk_path[512];
		char status[160];
		boolean is_stock = FALSE;
		char const *style = config_string("display.ui_style");

		map_id[0] = 0;
		disk_path[0] = 0;
		ui_maps_normalize_id(config_string("display.ui_map"), map_id, (long)sizeof(map_id));
		ui_maps_resolve_disk_path(map_id, disk_path, (long)sizeof(disk_path), &is_stock);
		ui_theme_link_and_bundle_ui_map(map_id, style, disk_path, is_stock ? 1 : 0, status, sizeof(status));
		ed_set_status(status);
	}
	else if (act == _ed_act_hidden_next && in_menu)
	{
		long start = (s_selected_widget >= 0 && s_selected_widget < s_widget_count) ? s_selected_widget : -1;
		long step;
		long found = -1;
		for (step = 1; step <= s_widget_count; step++)
		{
			long idx = (start + step + s_widget_count) % s_widget_count;
			if (ed_is_user_hidden(&s_widgets[idx]))
			{
				found = idx;
				break;
			}
		}
		if (found >= 0)
		{
			char msg[160];
			s_selected_widget = found;
			snprintf(msg, sizeof(msg), "HIDDEN: %s - CLICK SHOW ITEM TO RESTORE",
				ed_short_widget_label(s_widgets[found].widget_id));
			ed_set_status(msg);
		}
		else
		{
			ed_set_status("NO USER-HIDDEN WIDGETS ON THIS SCREEN");
		}
	}
	else if (act == _ed_act_unhide_all)
	{
		int cleared;
		long k;
		ui_widget_live_clear_all_theme_hidden();
		for (k = 0; k < s_widget_count; k++)
		{
			if (ed_is_user_hidden(&s_widgets[k]) && s_widgets[k].inst)
				ui_widget_live_set_theme_hidden(s_widgets[k].inst, FALSE);
		}
		cleared = ui_theme_menu_edits_clear_hidden();
		ui_theme_request_reload();
		{
			char msg[128];
			snprintf(msg, sizeof(msg), "UNHID %d HIDDEN WIDGET OVERRIDES", cleared);
			ed_set_status(msg);
		}
	}
	else if (act == _ed_act_sync_theme)
	{
		char status[160];
		ui_live_editor_reset_widgets();
		ui_theme_sync_repair_active(status, sizeof(status));
		ed_set_status(status);
	}
	else if (act == _ed_act_revert_backup)
	{
		char status[160];
		ui_live_editor_reset_widgets();
		if (ui_theme_restore_last_backup(status, sizeof(status)))
		{
			ui_theme_request_reload();
			ui_live_editor_note_map_cards_changed();
		}
		ed_set_status(status);
	}
	else if (act == _ed_act_mc_name && s_mc_panel_visible && s_mc_id[0])
	{
		struct key_stroke ks;
		int guard = 0;
		while (guard++ < 16 && input_get_key(&ks)) {}
		s_mc_focus = 1;
		s_mc_typing_undo_pushed = 0;
		ed_set_status("TYPING MAP NAME (ENTER=DESC, ESC=DONE)");
	}
	else if (act == _ed_act_mc_desc && s_mc_panel_visible && s_mc_id[0])
	{
		struct key_stroke ks;
		int guard = 0;
		while (guard++ < 16 && input_get_key(&ks)) {}
		s_mc_focus = 2;
		s_mc_typing_undo_pushed = 0;
		ed_set_status("TYPING DESCRIPTION (ENTER/ESC=DONE)");
	}
	else if (act == _ed_act_mc_import && s_mc_panel_visible && s_mc_id[0])
	{
		s_mc_focus = 0;
		s_picking_png = 1;
		s_picking_is_hud = 0;
		s_mc_picking_png = 1;
		platform_pick_png_file(1, NULL, 0);
	}
	else if (act == _ed_act_mc_export && s_mc_panel_visible && s_mc_id[0])
	{
		char bkey[160];
		char def_name[128];
		int bidx;
		unsigned char *png_out = NULL;
		unsigned long png_sz = 0;

		ed_clear_export_buf();
		ed_mc_blob_key(s_mc_id, bkey, sizeof(bkey));
		snprintf(def_name, sizeof(def_name), "%s_card.png", s_mc_id);
		bidx = ed_find_active_blob(bkey);
		if (bidx >= 0 && bidx < s_png_blob_count && s_png_blobs[bidx].bytes)
		{
			png_sz = s_png_blobs[bidx].size;
			png_out = (unsigned char *)malloc(png_sz);
			if (png_out)
				memcpy(png_out, s_png_blobs[bidx].bytes, png_sz);
		}
		else
		{
			struct ui_theme_map_card_override const *mc = ui_theme_map_card_get(s_mc_id);
			if (mc && mc->has_image && mc->image_rel[0])
				png_out = ui_theme_read_file(mc->image_rel, &png_sz);
		}
		if (!png_out && s_mc_pic_widget)
		{
			void const *tex = ui_widget_live_get_bitmap_texture(s_mc_pic_widget, NULL, NULL);
			if (tex)
				png_out = halo_menus_art_copy_png_bytes(tex, &png_sz, def_name, sizeof(def_name));
		}
		if (png_out && png_sz > 0)
		{
			s_export_buf = png_out;
			s_export_size = png_sz;
			s_saving_png = 1;
			platform_save_png_file(1, def_name, NULL, 0);
		}
		else
		{
			if (png_out)
				free(png_out);
			ed_set_status("NO EXPORTABLE MAP CARD IMAGE");
		}
	}
	else if (act == _ed_act_mc_revert && s_mc_panel_visible && s_mc_id[0])
	{
		char bkey[160];
		ed_undo_push_map_card(s_mc_id);
		ed_mc_blob_key(s_mc_id, bkey, sizeof(bkey));
		ed_set_active_blob(bkey, -1);
		ui_theme_map_card_remove(s_mc_id);
		ui_live_editor_note_map_cards_changed();
		s_mc_focus = 0;
		s_mc_typing_undo_pushed = 0;
		ed_set_status("REVERTED MAP CARD TO STOCK (CLICK SAVE XML* TO KEEP)");
	}
}

static int ed_hit_corner_handle(short cx, short cy, short x0, short y0, short x1, short y1)
{
	if (x1 <= x0 || y1 <= y0)
		return 0;
	if (cx >= x1 - 12 && cx <= x1 + 8 && cy >= y1 - 12 && cy <= y1 + 8) return 2; /* BR */
	if (cx >= x0 - 8 && cx <= x0 + 12 && cy >= y0 - 8 && cy <= y0 + 12) return 3; /* TL */
	if (cx >= x1 - 12 && cx <= x1 + 8 && cy >= y0 - 8 && cy <= y0 + 12) return 4; /* TR */
	if (cx >= x0 - 8 && cx <= x0 + 12 && cy >= y1 - 12 && cy <= y1 + 8) return 5; /* BL */
	return 0;
}

static void ed_draw_corner_handles(short x0, short y0, short x1, short y1, pixel32 col)
{
	rectangle2d r;

	if (x1 <= x0 || y1 <= y0)
		return;
	r.x0 = (short)(x0 - 2); r.y0 = (short)(y0 - 2); r.x1 = (short)(x0 + 7); r.y1 = (short)(y0 + 7); draw_quad(&r, col);
	r.x0 = (short)(x1 - 7); r.y0 = (short)(y0 - 2); r.x1 = (short)(x1 + 2); r.y1 = (short)(y0 + 7); draw_quad(&r, col);
	r.x0 = (short)(x0 - 2); r.y0 = (short)(y1 - 7); r.x1 = (short)(x0 + 7); r.y1 = (short)(y1 + 2); draw_quad(&r, col);
	r.x0 = (short)(x1 - 7); r.y0 = (short)(y1 - 7); r.x1 = (short)(x1 + 2); r.y1 = (short)(y1 + 2); draw_quad(&r, col);
}

int ui_live_editor_pointer(struct halo_ui_pointer const *pointer)
{
	struct widget_instance *screen;
	int in_menu;
	short px, py;
	int b;

	if (!s_active || !pointer)
		return 0;

	screen = ui_widget_port_active_screen();
	in_menu = (screen != NULL);

	if (in_menu)
	{
		px = pointer->x;
		py = pointer->y;
	}
	else
	{
		short vp_w = (short)(render.camera.viewport_bounds.x1 - render.camera.viewport_bounds.x0);
		short vp_h = (short)(render.camera.viewport_bounds.y1 - render.camera.viewport_bounds.y0);
		real full_w = (real)halo_screen_width();
		px = (short)(((real)pointer->x + (full_w - 640.0f) * 0.5f) * (real)vp_w / (full_w > 0.0f ? full_w : 640.0f));
		py = (short)((real)pointer->y * (real)vp_h / 480.0f);
	}
	s_hover_x = px;
	s_hover_y = py;

	if (s_confirm_close)
	{
		if (pointer->left_clicks)
		{
			short cx = in_menu ? pointer->click_x : px;
			short cy = in_menu ? pointer->click_y : py;

			for (b = 0; b < s_btn_count; b++)
			{
				if (cx >= s_btns[b].x0 && cx <= s_btns[b].x1 && cy >= s_btns[b].y0 && cy <= s_btns[b].y1)
				{
					ed_execute_button(s_btns[b].action, in_menu);
					return 1;
				}
			}
		}
		return 1;
	}

	if (pointer->left_clicks)
	{
		short cx = in_menu ? pointer->click_x : px;
		short cy = in_menu ? pointer->click_y : py;

		for (b = 0; b < s_btn_count; b++)
		{
			if (cx >= s_btns[b].x0 && cx <= s_btns[b].x1 && cy >= s_btns[b].y0 && cy <= s_btns[b].y1)
			{
				ed_execute_button(s_btns[b].action, in_menu);
				return 1;
			}
		}

		{
			short scr_h_cur = in_menu ? 480 : (short)(render.camera.viewport_bounds.y1 - render.camera.viewport_bounds.y0);
			short tb_y0, tb_y1;
			ed_toolbar_bounds(in_menu, screen, scr_h_cur, &tb_y0, &tb_y1, NULL);
			if ((cy >= tb_y0 && cy <= tb_y1) || cy >= scr_h_cur - 24)
				return 1;
		}

		if (in_menu && s_mc_panel_visible)
		{
			short mcx0, mcy0, mcx1, mcy1;
			ed_mc_panel_rect(&mcx0, &mcy0, &mcx1, &mcy1);
			if (cx >= mcx0 && cx <= mcx1 && cy >= mcy0 && cy <= mcy1)
				return 1;
		}
		s_mc_focus = 0;
		s_mc_typing_undo_pushed = 0;

		if (in_menu)
		{
			long best = -1;
			long best_area = 0x7FFFFFFFL;
			long i;
			int pass;

			if (s_selected_widget >= 0 && s_selected_widget < s_widget_count)
			{
				struct ed_widget_entry *sel = &s_widgets[s_selected_widget];
				int corner = ed_hit_corner_handle(cx, cy, sel->screen_x0, sel->screen_y0, sel->screen_x1, sel->screen_y1);
				if (corner)
				{
					s_dragging = corner;
					s_drag_undo_pushed = 0;
					s_drag_last_x = cx;
					s_drag_last_y = cy;
					return 1;
				}
			}

			/* Prioritize visible non-root widgets -> hidden non-root -> root backdrop */
			for (pass = 0; pass < 3 && best < 0; pass++)
			{
				best_area = 0x7FFFFFFFL;
				for (i = 0; i < s_widget_count; i++)
				{
					struct ed_widget_entry *e = &s_widgets[i];
					long w = (long)(e->screen_x1 - e->screen_x0);
					long h = (long)(e->screen_y1 - e->screen_y0);
					long area = w * h;
					int u_hidden = ed_is_user_hidden(e);

					if (ed_is_invisible_container(e))
						continue;
					if (pass == 0 && !(e->visible && !u_hidden && !e->is_root_screen))
						continue;
					if (pass == 1 && !((u_hidden || !e->visible) && !e->is_root_screen))
						continue;
					if (pass == 2 && !e->is_root_screen)
						continue;
					if (w > 2 && h > 2 && cx >= e->screen_x0 && cx <= e->screen_x1 &&
						cy >= e->screen_y0 && cy <= e->screen_y1 && area <= best_area)
					{
						best = i;
						best_area = area;
					}
				}
			}
			if (best >= 0)
			{
				s_selected_widget = best;
				s_dragging = 1;
				s_drag_undo_pushed = 0;
				s_drag_last_x = cx;
				s_drag_last_y = cy;
				return 1;
			}
		}
		else
		{
			long i;
			if (s_selected_hud >= 0 && s_selected_hud < s_hud_item_count)
			{
				struct ed_hud_candidate *sel = &s_hud_items[s_selected_hud];
				int corner = ed_hit_corner_handle(cx, cy, sel->x0, sel->y0, sel->x1, sel->y1);
				if (corner)
				{
					s_dragging = corner;
					s_drag_undo_pushed = 0;
					s_drag_last_x = cx;
					s_drag_last_y = cy;
					return 1;
				}
			}
			for (i = 0; i < s_hud_item_count; i++)
			{
				struct ed_hud_candidate *c = &s_hud_items[i];
				if (c->x1 > c->x0 && cx >= c->x0 && cx <= c->x1 && cy >= c->y0 && cy <= c->y1)
				{
					s_selected_hud = i;
					s_dragging = 1;
					s_drag_undo_pushed = 0;
					s_drag_last_x = cx;
					s_drag_last_y = cy;
					return 1;
				}
			}
		}
	}

	if (s_dragging && !platform_ui_pointer_left_down())
	{
		s_dragging = 0;
		s_drag_undo_pushed = 0;
	}
	else if (s_dragging)
	{
		short dx = (short)(px - s_drag_last_x);
		short dy = (short)(py - s_drag_last_y);

		if (s_grid_snap && in_menu)
		{
			dx = (short)((dx / 8) * 8);
			dy = (short)((dy / 8) * 8);
		}
		if (dx != 0 || dy != 0)
		{
			s_drag_last_x = (short)(s_drag_last_x + dx);
			s_drag_last_y = (short)(s_drag_last_y + dy);
			if (in_menu && s_selected_widget >= 0 && s_selected_widget < s_widget_count)
			{
				struct ed_widget_entry *e = &s_widgets[s_selected_widget];
				if (!s_drag_undo_pushed)
				{
					ed_undo_push_menu(e);
					s_drag_undo_pushed = 1;
				}
				if (s_dragging == 2)      ed_resize_menu_widget(e, 0, 0, dx, dy);
				else if (s_dragging == 3) ed_resize_menu_widget(e, dx, dy, 0, 0);
				else if (s_dragging == 4) ed_resize_menu_widget(e, 0, dy, dx, 0);
				else if (s_dragging == 5) ed_resize_menu_widget(e, dx, 0, 0, dy);
				else                      ed_nudge_selected(dx, dy, 0);
			}
			else if (!in_menu && s_selected_hud >= 0 && s_selected_hud < s_hud_item_count)
			{
				if (!s_drag_undo_pushed)
				{
					ed_undo_push_hud(&s_hud_items[s_selected_hud]);
					s_drag_undo_pushed = 1;
				}
				if (s_dragging >= 2)
				{
					short sdx = (s_dragging == 3 || s_dragging == 5) ? (short)(-dx) : dx;
					short sdy = (s_dragging == 3 || s_dragging == 4) ? (short)(-dy) : dy;
					ed_scale_selected_hud(0.0f, sdx, sdy);
				}
				else
				{
					ed_nudge_selected(dx, dy, 0);
				}
			}
		}
	}
	return 1;
}

static void ed_add_btn(short x, short y, short w, short h, char const *label, int action,
	long font_idx, real_argb_color const *tc)
{
	rectangle2d r;
	int hovered;

	if (s_btn_count >= ED_MAX_BTNS)
		return;
	r.x0 = x; r.y0 = y; r.x1 = (short)(x + w); r.y1 = (short)(y + h);
	hovered = (s_hover_x >= r.x0 && s_hover_x <= r.x1 && s_hover_y >= r.y0 && s_hover_y <= r.y1);
	draw_quad(&r, hovered ? 0xE014345CUL : 0xB8071324UL);
	ed_draw_outline(r.x0, r.y0, r.x1, r.y1, 1, hovered ? 0xFFFFCC33UL : 0xAA2896FFUL);
	ed_draw_text_scaled(font_idx, (short)(r.x0 + 3), (short)(r.y0 + 1), (short)(r.x1 - 3), (short)(r.y1 - 1),
		2, 0.68f, tc, label);
	s_btns[s_btn_count].x0 = r.x0;
	s_btns[s_btn_count].y0 = r.y0;
	s_btns[s_btn_count].x1 = r.x1;
	s_btns[s_btn_count].y1 = r.y1;
	snprintf(s_btns[s_btn_count].label, sizeof(s_btns[s_btn_count].label), "%s", label);
	s_btns[s_btn_count].action = action;
	s_btn_count++;
}

int ui_live_editor_should_draw(void)
{
	if (!ed_is_main_menu_context())
		return 0;
	return s_active || (s_status_msg[0] && system_milliseconds() < s_status_until);
}

void ui_live_editor_draw(void)
{
	struct widget_instance *screen;
	int in_menu;
	long font_idx;
	real_argb_color white = { 1.0f, 1.0f, 1.0f, 1.0f };
	real_argb_color cyan = { 1.0f, 0.36f, 0.72f, 1.0f };
	real_argb_color gold = { 1.0f, 1.0f, 0.85f, 0.25f };
	real_argb_color coral = { 1.0f, 1.0f, 0.45f, 0.45f };
	short scr_w, scr_h;
	short ui_extra = 0;
	short bar_left = 0, bar_right = 640;
	rectangle2d bar;
	long i;
	char info[160];
	char undo_lbl[20];
	char save_lbl[16];
	char align_lbl[16];
	int dirty;

	if (!ed_is_main_menu_context())
		return;
	if (!s_active)
	{
		if (system_milliseconds() < s_status_until && s_status_msg[0])
		{
			short toast_x0 = 12;
			short toast_x1 = 628;
			short toast_y0 = 452;
			short toast_y1 = 474;

			bar.x0 = toast_x0;
			bar.y0 = toast_y0;
			bar.x1 = toast_x1;
			bar.y1 = toast_y1;
			font_idx = ui_theme_font(FALSE);
			if (font_idx == NONE)
				font_idx = tag_loaded(FONT_GROUP_TAG, "ui\\small_ui");
			draw_quad(&bar, 0xD8071324UL);
			ed_draw_outline(toast_x0, toast_y0, toast_x1, toast_y1, 1, 0xCC2896FFUL);
			ed_draw_text_scaled(font_idx, (short)(toast_x0 + 8), (short)(toast_y0 + 3),
				(short)(toast_x1 - 8), toast_y1, 2, 0.72f, &cyan, s_status_msg);
		}
		return;
	}

	screen = ui_widget_port_active_screen();
	in_menu = (screen != NULL);
	dirty = ed_is_dirty();
	font_idx = ui_theme_font(FALSE);
	if (font_idx == NONE)
		font_idx = tag_loaded(FONT_GROUP_TAG, "ui\\small_ui");

	if (in_menu)
	{
		short tb_top, tb_bot;
		int lslot = NONE;
		short grid_y0;
		short grid_y1;

		ed_toolbar_bounds(1, screen, 480, &tb_top, &tb_bot, &lslot);
		grid_y0 = s_toolbar_bottom ? 0 : tb_bot;
		grid_y1 = s_toolbar_bottom ? tb_top : 456;
		(void)lslot;

		scr_w = 640;
		scr_h = 480;
		ui_extra = (short)((halo_screen_width() > 640) ? halo_screen_ui_offset_current() : 0);
		bar_left = (short)(-ui_extra);
		bar_right = (short)(640 + ui_extra);
		s_widget_count = 0;
		ed_collect_widgets_rec(screen, screen, 0, 0, 0);
		ed_append_menu_overlays();
		if (s_selected_widget >= s_widget_count)
			s_selected_widget = s_widget_count > 0 ? 0 : -1;

		if (s_grid_snap)
		{
			short gx, gy;
			for (gx = (short)(bar_left + 32); gx < bar_right; gx = (short)(gx + 32))
			{
				rectangle2d line = { gx, grid_y0, (short)(gx + 1), grid_y1 };
				draw_quad(&line, (gx == 0 || gx == 640) ? 0x552896FFUL : 0x16FFFFFFUL);
			}
			for (gy = (short)(grid_y0 + 16); gy < grid_y1; gy = (short)(gy + 32))
			{
				rectangle2d line = { bar_left, gy, bar_right, (short)(gy + 1) };
				draw_quad(&line, 0x16FFFFFFUL);
			}
		}
		else if (ui_extra > 0)
		{
			rectangle2d g0 = { 0, grid_y0, 1, grid_y1 };
			rectangle2d g1 = { 640, grid_y0, 641, grid_y1 };
			draw_quad(&g0, 0x402896FFUL);
			draw_quad(&g1, 0x402896FFUL);
		}

		for (i = 0; i < s_widget_count; i++)
		{
			struct ed_widget_entry const *e = &s_widgets[i];
			if (i == s_selected_widget)
				continue;
			if (ed_is_user_hidden(e))
			{
				rectangle2d gbox = { e->screen_x0, e->screen_y0, e->screen_x1, e->screen_y1 };
				draw_quad(&gbox, 0x38FF3355UL);
				ed_draw_outline(e->screen_x0, e->screen_y0, e->screen_x1, e->screen_y1, 1, 0xD8FF5566UL);
				ed_draw_text_scaled(font_idx, (short)(e->screen_x0 + 3), (short)(e->screen_y0 + 2),
					e->screen_x1, (short)(e->screen_y0 + 16), 0, 0.62f, &coral, "[HIDDEN]");
			}
			else if (!ed_is_invisible_container(e) && e->visible)
			{
				ed_draw_outline(e->screen_x0, e->screen_y0, e->screen_x1, e->screen_y1, 1, 0x552896FFUL);
			}
		}
		if (s_selected_widget >= 0 && s_selected_widget < s_widget_count)
		{
			struct ed_widget_entry const *sel = &s_widgets[s_selected_widget];
			if (ed_is_user_hidden(sel))
			{
				rectangle2d gbox = { sel->screen_x0, sel->screen_y0, sel->screen_x1, sel->screen_y1 };
				draw_quad(&gbox, 0x45FF3355UL);
				ed_draw_text_scaled(font_idx, (short)(sel->screen_x0 + 3), (short)(sel->screen_y0 + 2),
					sel->screen_x1, (short)(sel->screen_y0 + 16), 0, 0.62f, &gold, "[HIDDEN]");
			}
			ed_draw_outline(sel->screen_x0, sel->screen_y0, sel->screen_x1, sel->screen_y1, 2, 0xFFFFCC33UL);
			ed_draw_corner_handles(sel->screen_x0, sel->screen_y0, sel->screen_x1, sel->screen_y1, 0xFFFFCC33UL);
		}
	}
	else
	{
		scr_w = (short)(render.camera.viewport_bounds.x1 - render.camera.viewport_bounds.x0);
		scr_h = (short)(render.camera.viewport_bounds.y1 - render.camera.viewport_bounds.y0);
		bar_left = 0;
		bar_right = scr_w;
		ed_refresh_hud_items();
		for (i = 0; i < s_hud_item_count; i++)
		{
			struct ed_hud_candidate const *c = &s_hud_items[i];
			if (c->x1 <= c->x0 || c->y1 <= c->y0)
				continue;
			ed_draw_outline(c->x0, c->y0, c->x1, c->y1,
				(i == s_selected_hud) ? 2 : 1,
				(i == s_selected_hud) ? 0xFFFFCC33UL : 0x802896FFUL);
			if (i == s_selected_hud)
				ed_draw_corner_handles(c->x0, c->y0, c->x1, c->y1, 0xFFFFCC33UL);
		}
	}

	if (s_undo_count > 0)
		snprintf(undo_lbl, sizeof(undo_lbl), "UNDO (%ld)", s_undo_count);
	else
		snprintf(undo_lbl, sizeof(undo_lbl), "UNDO");
	snprintf(save_lbl, sizeof(save_lbl), dirty ? "SAVE XML*" : "SAVE XML");

	snprintf(align_lbl, sizeof(align_lbl), "ALIGN");
	if (in_menu && s_selected_widget >= 0 && s_selected_widget < s_widget_count &&
		!s_widgets[s_selected_widget].is_menu_overlay && s_widgets[s_selected_widget].inst)
	{
		short j = ui_widget_live_get_justification(s_widgets[s_selected_widget].inst);
		snprintf(align_lbl, sizeof(align_lbl), j == 2 ? "ALIGN: C" : (j == 1 ? "ALIGN: R" : "ALIGN: L"));
	}

	/* 2-Row Spacious Dockable Toolbar (+ compact Per-Menu Layout Strip when on a toggleable screen) */
	{
		short tb_y0, tb_y1;
		int layout_slot = NONE;
		short r1_y, r2_y, r3_y, sep_y;

		ed_toolbar_bounds(in_menu, screen, scr_h, &tb_y0, &tb_y1, &layout_slot);
		r1_y = (short)(tb_y0 + 3);
		r2_y = (short)(tb_y0 + 24);
		r3_y = (short)(tb_y0 + 45);
		sep_y = s_toolbar_bottom ? tb_y0 : (short)(tb_y1 - 1);

		bar.x0 = bar_left; bar.y0 = tb_y0; bar.x1 = bar_right; bar.y1 = tb_y1;
		draw_quad(&bar, 0xDE060F1CUL);
		{
			rectangle2d sep = { bar_left, sep_y, bar_right, (short)(sep_y + 1) };
			draw_quad(&sep, 0x902896FFUL);
		}
		s_btn_count = 0;
		if (in_menu)
		{
			int sel_hidden = (s_selected_widget >= 0 && s_selected_widget < s_widget_count &&
				ed_is_user_hidden(&s_widgets[s_selected_widget]));

			/* Row 1: Navigation, Backdrop, Grid, Undo, Dock, Save, Close */
			ed_add_btn(6,   r1_y, 50, 19, "PREV", _ed_act_prev, font_idx, &white);
			ed_add_btn(60,  r1_y, 50, 19, "NEXT", _ed_act_next, font_idx, &white);
			ed_add_btn(114, r1_y, 88, 19, "BACKDROP", _ed_act_backdrop, font_idx, &cyan);
			ed_add_btn(206, r1_y, 82, 19, s_grid_snap ? "GRID: 8PX" : "GRID: OFF", _ed_act_grid_or_anchor, font_idx, &cyan);
			ed_add_btn(292, r1_y, 86, 19, undo_lbl, _ed_act_undo, font_idx, s_undo_count > 0 ? &gold : &white);
			ed_add_btn(382, r1_y, 58, 19, s_toolbar_bottom ? "BAR ^" : "BAR v", _ed_act_toggle_dock, font_idx, &gold);
			ed_add_btn(444, r1_y, 88, 19, save_lbl, _ed_act_save, font_idx, dirty ? &gold : &white);
			ed_add_btn(536, r1_y, 96, 19, "DONE [F7]", _ed_act_close, font_idx, &white);

			/* Row 2: Selected Element Art, Color, Justification, Snap, Visibility */
			ed_add_btn(6,   r2_y, 98,  19, "IMPORT PNG", _ed_act_scale_or_import, font_idx, &white);
			ed_add_btn(108, r2_y, 98,  19, "EXPORT PNG", _ed_act_export_png, font_idx, &cyan);
			ed_add_btn(210, r2_y, 64,  19, "COLOR", _ed_act_color, font_idx, &white);
			ed_add_btn(278, r2_y, 84,  19, align_lbl, _ed_act_align, font_idx, &cyan);
			ed_add_btn(366, r2_y, 74,  19, "SNAP H", _ed_act_snap, font_idx, &cyan);
			ed_add_btn(444, r2_y, 96,  19, sel_hidden ? "SHOW ITEM" : "HIDE ITEM", _ed_act_hide, font_idx, sel_hidden ? &gold : &white);
			if (s_mc_id[0])
				ed_add_btn(544, r2_y, 88, 19, s_mc_panel_open ? "HIDE CARD" : "MAP CARD", _ed_act_mc_toggle, font_idx, &gold);

			/* Row 3 (20px Per-Menu Layout Strip when on a Dual Classic/Modern screen) */
			if (layout_slot != NONE)
			{
				static char const *const slot_titles[] = { "BROWSER", "LOBBY", "MAP VOTE", "MAPS/GT", "VIDEO" };
				static char const *const mode_lbls[] = { "INHERIT", "CLASSIC", "MODERN" };
				int mode = ui_theme_menu_layout_get_override(layout_slot);
				char btn_lbl[40];

				ed_draw_text_scaled(font_idx, 8, (short)(r3_y + 2), 96, (short)(r3_y + 18), 0, 0.65f, &cyan, "MENU LAYOUT:");
				snprintf(btn_lbl, sizeof(btn_lbl), "%s: %s", slot_titles[layout_slot], mode_lbls[PIN(mode, 0, 2)]);
				ed_add_btn(100, r3_y, 148, 18, btn_lbl, _ed_act_menu_layout, font_idx,
					mode == UI_THEME_LAYOUT_MODE_INHERIT ? &white : &gold);
				if (layout_slot == UI_THEME_LAYOUT_MAP_SELECTION)
				{
					static char const *const strip_lbls[] = { "STRIP: INHERIT", "STRIP: ORIG", "STRIP: FILM" };
					static char const *const thumb_lbls[] = { "THUMB: INHERIT", "THUMB: DEF", "THUMB: ORIG" };
					int st = ui_theme_map_strip_get_override();
					int th = ui_theme_map_thumb_get_override();

					ed_add_btn(256, r3_y, 118, 18, strip_lbls[PIN(st, 0, 2)], _ed_act_map_strip, font_idx, st ? &gold : &cyan);
					ed_add_btn(380, r3_y, 118, 18, thumb_lbls[PIN(th, 0, 2)], _ed_act_map_thumb, font_idx, th ? &gold : &cyan);
				}
			}
		}
		else
		{
			int sel_hidden = 0;
			if (s_selected_hud >= 0 && s_selected_hud < s_hud_item_count)
			{
				struct ed_hud_candidate const *c = &s_hud_items[s_selected_hud];
				if (c->is_overlay)
				{
					struct ui_theme_overlay_override const *ov = ui_theme_overlay_get(c->id);
					sel_hidden = (ov && ov->hidden);
				}
				else
				{
					struct ui_theme_hud_override const *hv = ui_theme_hud_get(c->id);
					sel_hidden = (hv && hv->hidden);
				}
			}
			ed_add_btn(6,   r1_y, 54, 19, "PREV", _ed_act_prev, font_idx, &white);
			ed_add_btn(64,  r1_y, 54, 19, "NEXT", _ed_act_next, font_idx, &white);
			ed_add_btn(122, r1_y, 76, 19, "ANCHOR", _ed_act_grid_or_anchor, font_idx, &cyan);
			ed_add_btn(202, r1_y, 84, 19, undo_lbl, _ed_act_undo, font_idx, s_undo_count > 0 ? &gold : &white);
			ed_add_btn(290, r1_y, 58, 19, s_toolbar_bottom ? "BAR ^" : "BAR v", _ed_act_toggle_dock, font_idx, &gold);
			ed_add_btn((short)(scr_w - 178), r1_y, 86, 19, save_lbl, _ed_act_save, font_idx, dirty ? &gold : &white);
			ed_add_btn((short)(scr_w - 88),  r1_y, 82, 19, "DONE [F7]", _ed_act_close, font_idx, &white);

			ed_add_btn(6,   r2_y, 96, 19, "IMPORT PNG", _ed_act_export_png, font_idx, &cyan);
			ed_add_btn(106, r2_y, 72, 19, "SCALE+", _ed_act_scale_or_import, font_idx, &white);
			ed_add_btn(182, r2_y, 64, 19, "TINT", _ed_act_color, font_idx, &white);
			ed_add_btn(250, r2_y, 92, 19, sel_hidden ? "SHOW ITEM" : "HIDE ITEM", _ed_act_hide, font_idx, sel_hidden ? &gold : &white);
		}
	}

	/* Bottom Status Bar */
	bar.x0 = bar_left; bar.y0 = (short)(scr_h - 24); bar.x1 = bar_right; bar.y1 = scr_h;
	draw_quad(&bar, 0xDE060F1CUL);
	{
		rectangle2d sep = { bar_left, (short)(scr_h - 24), bar_right, (short)(scr_h - 23) };
		draw_quad(&sep, 0x902896FFUL);
	}
	{
		short info_max_x = (short)(bar_right - 8);
		short bx = (short)(bar_right - 4);
		short by = (short)(scr_h - 21);

		bx = (short)(bx - 72); ed_add_btn(bx, by, 72, 19, "DEFAULT UI", _ed_act_reset_default, font_idx, &gold);
		bx = (short)(bx - 4 - 72); ed_add_btn(bx, by, 72, 19, "NEW THEME", _ed_act_new_theme, font_idx, &cyan);
		bx = (short)(bx - 4 - 64); ed_add_btn(bx, by, 64, 19, "LINK MAP", _ed_act_link_ui_map, font_idx, &gold);
		bx = (short)(bx - 4 - 46); ed_add_btn(bx, by, 46, 19, "SYNC", _ed_act_sync_theme, font_idx, &cyan);
		bx = (short)(bx - 4 - 52); ed_add_btn(bx, by, 52, 19, "REVERT", _ed_act_revert_backup, font_idx, &gold);
		if (in_menu)
		{
			int hidden_cnt = 0;
			for (i = 0; i < s_widget_count; i++)
			{
				if (ed_is_user_hidden(&s_widgets[i]))
					hidden_cnt++;
			}
			if (hidden_cnt > 0)
			{
				char hid_lbl[20];
				bx = (short)(bx - 4 - 52); ed_add_btn(bx, by, 52, 19, "UNHIDE", _ed_act_unhide_all, font_idx, &coral);
				snprintf(hid_lbl, sizeof(hid_lbl), "HIDDEN (%d)", hidden_cnt);
				bx = (short)(bx - 4 - 72); ed_add_btn(bx, by, 72, 19, hid_lbl, _ed_act_hidden_next, font_idx, &gold);
			}
			else
			{
				bx = (short)(bx - 4 - 72); ed_add_btn(bx, by, 72, 19, "HIDDEN (0)", _ed_act_hidden_next, font_idx, &cyan);
			}
		}
		info_max_x = (short)(bx - 6);

		if (in_menu && s_selected_widget >= 0 && s_selected_widget < s_widget_count)
		{
			struct ed_widget_entry const *sel = &s_widgets[s_selected_widget];
			char frame_tag[28] = "";
			if (sel->bmp_frame_count > 1)
				snprintf(frame_tag, sizeof(frame_tag), " [F%d/%d]",
					(int)(sel->bmp_frame_index >= 0 ? sel->bmp_frame_index : 0) + 1,
					(int)sel->bmp_frame_count);
			if (system_milliseconds() < s_status_until && s_status_msg[0])
			{
				snprintf(info, sizeof(info), "%s%s | %s (%d,%d) | %s",
					ui_theme_active_id(), dirty ? "*" : "",
					ed_short_widget_label(sel->widget_id),
					(int)sel->x_off, (int)sel->y_off, s_status_msg);
			}
			else
			{
				snprintf(info, sizeof(info), "%s%s | %s%s%s (%d,%d)",
					ui_theme_active_id(), dirty ? "*" : "",
					ed_short_widget_label(sel->widget_id),
					ed_is_user_hidden(sel) ? " [HIDDEN]" : "", frame_tag,
					(int)sel->x_off, (int)sel->y_off);
			}
		}
		else if (!in_menu && s_selected_hud >= 0 && s_selected_hud < s_hud_item_count)
		{
			snprintf(info, sizeof(info), "%s%s | HUD:%s | %s",
				ui_theme_active_id(), dirty ? "*" : "", s_hud_items[s_selected_hud].id,
				(system_milliseconds() < s_status_until) ? s_status_msg : "DRAG CORNERS=RESIZE");
		}
		else
		{
			snprintf(info, sizeof(info), "%s%s | %s", ui_theme_active_id(), dirty ? "*" : "", s_status_msg);
		}
		ed_draw_text_scaled(font_idx, (short)(bar_left + 6), (short)(scr_h - 22), info_max_x, scr_h,
			0, 0.66f, &cyan, info);
	}

	/* Docked Map Card Editor Panel (visible when a map selection screen is open) */
	s_mc_panel_visible = 0;
	if (in_menu && !s_confirm_close)
	{
		char ctx_id[64];
		char ctx_dname[96];
		char ctx_ddesc[384];
		struct widget_instance *ctx_pic = NULL;

		if (menu_functions_get_selected_map_card_context(ctx_id, sizeof(ctx_id),
			ctx_dname, sizeof(ctx_dname), ctx_ddesc, sizeof(ctx_ddesc), &ctx_pic))
		{
			short mcx0, mcy0, mcx1, mcy1;
			struct ui_theme_map_card_override const *mc;
			char hdr[80];
			char name_disp[104];
			char desc_disp[120];
			char const *cur_name;
			char const *cur_desc;

			ed_mc_panel_rect(&mcx0, &mcy0, &mcx1, &mcy1);
			if (strcmp(s_mc_id, ctx_id) != 0)
			{
				snprintf(s_mc_id, sizeof(s_mc_id), "%s", ctx_id);
				s_mc_focus = 0;
				s_mc_typing_undo_pushed = 0;
			}
			snprintf(s_mc_def_name, sizeof(s_mc_def_name), "%s", ctx_dname);
			snprintf(s_mc_def_desc, sizeof(s_mc_def_desc), "%s", ctx_ddesc);
			s_mc_pic_widget = ctx_pic;

			if (s_mc_panel_open)
			{
				rectangle2d panel = { mcx0, mcy0, mcx1, mcy1 };
				rectangle2d name_bg = { (short)(mcx0 + 6), (short)(mcy0 + 22), (short)(mcx1 - 6), (short)(mcy0 + 42) };
				rectangle2d desc_bg = { (short)(mcx0 + 6), (short)(mcy0 + 46), (short)(mcx1 - 6), (short)(mcy0 + 108) };
				s_mc_panel_visible = 1;

				mc = ui_theme_map_card_get(s_mc_id);
				cur_name = (mc && mc->has_name) ? mc->display_name : s_mc_def_name;
				cur_desc = (mc && mc->has_description) ? mc->description : s_mc_def_desc;

				draw_quad(&panel, 0xEC061124UL);
				ed_draw_outline(mcx0, mcy0, mcx1, mcy1, 1, 0xCC2896FFUL);
				snprintf(hdr, sizeof(hdr), "MAP CARD [%s]%s", s_mc_id, mc ? " *" : "");
				ed_draw_text(font_idx, (short)(mcx0 + 8), (short)(mcy0 + 4),
					(short)(mcx1 - 8), (short)(mcy0 + 20), 0, mc ? &gold : &cyan, hdr);

				/* Clickable Map Name Field */
				draw_quad(&name_bg, s_mc_focus == 1 ? 0xE8163A66UL : 0xD00B1C36UL);
				ed_draw_outline(name_bg.x0, name_bg.y0, name_bg.x1, name_bg.y1, 1,
					s_mc_focus == 1 ? 0xFFFFCC33UL : 0x802896FFUL);
				snprintf(name_disp, sizeof(name_disp), "NAME: %s%s", cur_name,
					(s_mc_focus == 1 && ((system_milliseconds() / 400) & 1)) ? "_" : "");
				ed_draw_text(font_idx, (short)(name_bg.x0 + 4), (short)(name_bg.y0 + 3),
					(short)(name_bg.x1 - 4), name_bg.y1, 0, s_mc_focus == 1 ? &gold : &white, name_disp);
				{
					struct ed_toolbar_btn *nb = (s_btn_count < ED_MAX_BTNS) ? &s_btns[s_btn_count++] : NULL;
					if (nb) { nb->x0 = name_bg.x0; nb->y0 = name_bg.y0; nb->x1 = name_bg.x1; nb->y1 = name_bg.y1; nb->action = _ed_act_mc_name; }
				}

				/* Clickable Map Description Field */
				draw_quad(&desc_bg, s_mc_focus == 2 ? 0xE8163A66UL : 0xD00B1C36UL);
				ed_draw_outline(desc_bg.x0, desc_bg.y0, desc_bg.x1, desc_bg.y1, 1,
					s_mc_focus == 2 ? 0xFFFFCC33UL : 0x802896FFUL);
				{
					size_t dlen = strlen(cur_desc);
					char const *caret = (s_mc_focus == 2 && ((system_milliseconds() / 400) & 1)) ? "_" : "";
					if (s_mc_focus == 2 && dlen > 94)
						snprintf(desc_disp, sizeof(desc_disp), "DESC: ...%s%s", cur_desc + (dlen - 94), caret);
					else
						snprintf(desc_disp, sizeof(desc_disp), "DESC: %.102s%s", cur_desc, caret);
				}
				ed_draw_text(font_idx, (short)(desc_bg.x0 + 4), (short)(desc_bg.y0 + 4),
					(short)(desc_bg.x1 - 4), (short)(desc_bg.y1 - 2), 0, s_mc_focus == 2 ? &gold : &white, desc_disp);
				{
					struct ed_toolbar_btn *db = (s_btn_count < ED_MAX_BTNS) ? &s_btns[s_btn_count++] : NULL;
					if (db) { db->x0 = desc_bg.x0; db->y0 = desc_bg.y0; db->x1 = desc_bg.x1; db->y1 = desc_bg.y1; db->action = _ed_act_mc_desc; }
				}

				ed_add_btn((short)(mcx0 + 6),   (short)(mcy0 + 112), 68, 19, "IMPORT PIC", _ed_act_mc_import, font_idx, &cyan);
				ed_add_btn((short)(mcx0 + 78),  (short)(mcy0 + 112), 68, 19, "EXPORT PIC", _ed_act_mc_export, font_idx, &white);
				ed_add_btn((short)(mcx0 + 150), (short)(mcy0 + 112), 64, 19, "REVERT", _ed_act_mc_revert, font_idx, &gold);
			}
		}
		else
		{
			s_mc_id[0] = 0;
			s_mc_focus = 0;
			s_mc_pic_widget = NULL;
		}
	}

	/* Unsaved-Changes Close Confirmation Modal */
	if (s_confirm_close)
	{
		short mx0 = (short)((scr_w / 2) - 170);
		short my0 = (short)((scr_h / 2) - 60);
		short mx1 = (short)(mx0 + 340);
		short my1 = (short)(my0 + 120);
		rectangle2d dim = { bar_left, 0, bar_right, scr_h };
		rectangle2d box = { mx0, my0, mx1, my1 };

		draw_quad(&dim, 0xA8000000UL);
		draw_quad(&box, 0xF408162EUL);
		ed_draw_outline(mx0, my0, mx1, my1, 2, 0xFFFFCC33UL);
		ed_draw_text(font_idx, (short)(mx0 + 14), (short)(my0 + 14), (short)(mx1 - 14), (short)(my0 + 36),
			2, &gold, "UNSAVED UI CHANGES");
		ed_draw_text(font_idx, (short)(mx0 + 14), (short)(my0 + 42), (short)(mx1 - 14), (short)(my0 + 66),
			2, &white, "SAVE CHANGES BEFORE CLOSING UI EDITOR?");

		/* Restrict click targets strictly to the 3 modal buttons */
		s_btn_count = 0;
		ed_add_btn((short)(mx0 + 16),  (short)(my0 + 78), 96, 26, "SAVE & EXIT", _ed_act_modal_save, font_idx, &gold);
		ed_add_btn((short)(mx0 + 122), (short)(my0 + 78), 96, 26, "DISCARD", _ed_act_modal_discard, font_idx, &coral);
		ed_add_btn((short)(mx0 + 228), (short)(my0 + 78), 96, 26, "CANCEL", _ed_act_modal_cancel, font_idx, &cyan);
	}
}
