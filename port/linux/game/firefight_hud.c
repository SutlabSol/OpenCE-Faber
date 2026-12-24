/*
FIREFIGHT_HUD.C

Halo 1 CE-styled Firefight HUD module:
- Firefight Status Panel (Total Session Game Time Counter MM:SS / H:MM:SS,
  Shared Lives Pool, Set / Round / Wave, Enemies Remaining, Next Wave Timer,
  Enemy Health/Shield Escalation %)
- Pre-Round Preparation Countdown Banner ("ROUND X STARTS IN XXs — RESUPPLY & BOARD VEHICLES")
- Animated Wave / Boss / Skull / Ordnance Announcement Banners
- Generator Defense Alpha / Beta / Gamma Shield & Health Bars + Lockdown status
- 3D->2D World-to-Screen Navpoints for Stragglers (<= 3 enemies) & Ordnance Drops
- Scoreboard & Post-Game Carnage Report header formatters
*/

#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "cseries/cseries.h"
#include "memory/data.h"
#include "game/game.h"
#include "game/game_engine.h"
#include "game/players.h"
#include "interface/hud.h"
#include "interface/hud_definitions.h"
#include "interface/hud_messaging.h"
#include "interface/interface.h"
#include "math/real_math.h"
#include "objects/objects.h"
#include "physics/collisions.h"
#include "rasterizer/rasterizer.h"
#include "render/render.h"
#include "render/render_camera_projection.h"
#include "render/render_cameras.h"
#include "scenario/scenario.h"
#include "tag_files/tag_files.h"
#include "tag_files/tag_groups.h"
#include "text/draw_string.h"
#include "text/font_group.h"
#include "text/unicode.h"
#include "units/units.h"

#include "halo_firefight.h"
#include "halo_skulls.h"
#include "input/input.h"
#include "cache/texture_cache.h"
#include "main/console.h"
#include "campaign_score.h"
#include "campaign_medals.h"
#include "ui_maps.h"
#include "halo_ui_theme.h"
#include "halo_ui_pointer.h"
#include "../src/hud_hires.h"
#include "hud_theme_bridge.h"
#include "bitmaps/bitmaps.h"
#include "bitmaps/bitmap_group.h"
#include "interface/ui_widget.h"
#include "rasterizer/rasterizer_swizzle.h"
#include <xtl.h>
#include "rasterizer/xbox/rasterizer_xbox.h"
#include "../../third_party/zlib/zlib_prefixed.h"
#include "mcc_rank_icons_data.h"
#include "mcc_emblem_nameplate_data.h"
#include "faber_social_ui_data.h"
#include "faber_events.h"
#include "faber_social.h"
#include "faber_armor.h"
#include "faber_lite_loader.h"

extern real_rgb_color player_profile_get_rgb_color(long color_index);

unsigned long system_milliseconds(void);
void draw_quad(rectangle2d const *bounds, pixel32 color);
struct bitmap_data *bitmap_group_try_and_get_bitmap(long bitmap_group_index, short bitmap_index);
short find_nav_point(char const *name);
short hud_get_nav_point_render_type(short local_player_index, real_point3d const *head, real_point3d const *position, long reference_object_index);
void custom_render_nav_point(short local_player_index, real_point3d const *position_pointer, short nav_index, short waypoint_type);
void render_interpolation_object_point(long object_index, real_point3d *point);
extern int forge_ff_get_zone_markers(unsigned char ff_type, float *out_xyz3, float *out_radius, unsigned char *out_channel, int max_count);
extern boolean network_chat_typing(void);
extern boolean network_chat_is_text_typing(void);
extern boolean network_game_distributed_client(void);
extern boolean network_replay_playing(void);
extern boolean faber_social_is_typing(void);
extern int faber_guide_is_open(void);
extern int ui_live_editor_active(void);
extern unsigned char platform_halo_key_is_down(short halo_key_code);
extern unsigned short platform_raw_gamepad_buttons(short local_player_index);
extern boolean game_engine_showing_postgame(void);
extern boolean cinematic_in_progress(void);
extern FILE *platform_fopen_host(char const *path, char const *mode);

typedef char verify_ff_key_esc[_key_escape == 0 ? 1 : -1];
typedef char verify_ff_key_1[_key_1 == 17 ? 1 : -1];
typedef char verify_ff_key_8[_key_8 == 24 ? 1 : -1];
typedef char verify_ff_key_q[_key_q == 31 ? 1 : -1];
typedef char verify_ff_key_w[_key_w == 32 ? 1 : -1];
typedef char verify_ff_key_e[_key_e == 33 ? 1 : -1];
typedef char verify_ff_key_a[_key_a == 45 ? 1 : -1];
typedef char verify_ff_key_s[_key_s == 46 ? 1 : -1];
typedef char verify_ff_key_d[_key_d == 47 ? 1 : -1];
typedef char verify_ff_key_ret[_key_return == 56 ? 1 : -1];
typedef char verify_ff_key_c[_key_c == 60 ? 1 : -1];
typedef char verify_ff_key_b[_key_b == 62 ? 1 : -1];
typedef char verify_ff_key_up[_key_up_arrow == 77 ? 1 : -1];
typedef char verify_ff_key_dn[_key_down_arrow == 78 ? 1 : -1];
typedef char verify_ff_key_lt[_key_left_arrow == 79 ? 1 : -1];
typedef char verify_ff_key_rt[_key_right_arrow == 80 ? 1 : -1];

static boolean g_ff_hud_prev_keys[32];
static unsigned long s_ff_esc_close_ms = 0;
static boolean s_req_rect_valid = FALSE;
static real s_req_ox0 = 0.0f, s_req_oy0 = 0.0f, s_req_ow = 0.0f, s_req_oh = 0.0f;
static real s_req_vp_x0 = 0.0f, s_req_vp_y0 = 0.0f, s_req_scale = 1.0f;
static boolean s_req_pad_prev[MAXIMUM_NUMBER_OF_LOCAL_PLAYERS][6];
static long s_req_last_local_p = NONE;
static boolean s_dir_cam_prev_key = FALSE;

static boolean ff_hud_key_edge(short slot, short key_code)
{
	boolean down = platform_halo_key_is_down(key_code) != 0;
	boolean edge = (down && !g_ff_hud_prev_keys[slot]);
	g_ff_hud_prev_keys[slot] = down;
	return edge;
}

static void ff_hud_sync_req_keys(void)
{
	static short const kcodes[17] = {
		_key_b, _key_e, _key_escape,
		_key_q, _key_right_arrow, _key_left_arrow,
		_key_up_arrow, _key_down_arrow, _key_return,
		_key_1, _key_2, _key_3, _key_4, _key_5, _key_6, _key_7, _key_8
	};
	short i;
	for (i = 0; i < 17; i++)
		g_ff_hud_prev_keys[i] = platform_halo_key_is_down(kcodes[i]) != 0;
}

boolean firefight_hud_capturing_input(void)
{
	return firefight_active() &&
		!game_engine_showing_postgame() && !cinematic_in_progress() && !skull_active(_skull_blind) &&
		(ff_state.req_menu_open || ff_state.director_cam_active);
}

boolean firefight_hud_recently_closed_esc(void)
{
	return (s_ff_esc_close_ms != 0 && (system_milliseconds() - s_ff_esc_close_ms) < 250UL);
}

boolean firefight_hud_req_pointer_active(void)
{
	return firefight_active() && ff_state.req_menu_open &&
		!ui_widgets_active() && !console_is_active() &&
		!game_engine_showing_postgame() && !cinematic_in_progress() && !skull_active(_skull_blind);
}

boolean firefight_hud_handle_pointer(struct halo_ui_pointer const *pointer)
{
	real scale_use;
	real mx, my, cx, cy;
	short item_cnt, scroll_top, vis, ti;

	if (!pointer || !firefight_hud_req_pointer_active() || !s_req_rect_valid)
		return FALSE;

	scale_use = (s_req_scale > 0.0f) ? s_req_scale : 1.0f;
	{
		real px = (real)(pointer->x + (halo_screen_width() - 640) * 0.5f);
		real py = (real)pointer->y;
		real pcx = (real)(pointer->click_x + (halo_screen_width() - 640) * 0.5f);
		real pcy = (real)pointer->click_y;
		mx = (px - s_req_vp_x0) / scale_use;
		my = (py - s_req_vp_y0) / scale_use;
		cx = (pcx - s_req_vp_x0) / scale_use;
		cy = (pcy - s_req_vp_y0) / scale_use;
	}

	item_cnt = firefight_req_tab_item_count(ff_state.req_menu_tab);
	scroll_top = (ff_state.req_menu_cursor >= 8) ? (short)(ff_state.req_menu_cursor - 7) : 0;

	if (pointer->wheel_steps != 0 && item_cnt > 0)
	{
		short next = (short)(ff_state.req_menu_cursor - pointer->wheel_steps);
		ff_state.req_menu_cursor = (short)PIN(next, 0, item_cnt - 1);
		return TRUE;
	}

	if (mx >= s_req_ox0 && mx <= s_req_ox0 + s_req_ow &&
		my >= s_req_oy0 + 40.0f && my <= s_req_oy0 + 40.0f + 8.0f * 16.0f)
	{
		short row = (short)((my - (s_req_oy0 + 40.0f)) / 16.0f);
		if (row >= 0 && row < 8 && (scroll_top + row) < item_cnt)
			ff_state.req_menu_cursor = (short)(scroll_top + row);
	}

	if (pointer->right_clicks)
	{
		ff_state.req_menu_open = FALSE;
		s_ff_esc_close_ms = system_milliseconds();
		return TRUE;
	}

	if (pointer->left_clicks)
	{
		if (cx < s_req_ox0 || cx > s_req_ox0 + s_req_ow ||
			cy < s_req_oy0 || cy > s_req_oy0 + s_req_oh)
		{
			ff_state.req_menu_open = FALSE;
			s_ff_esc_close_ms = system_milliseconds();
			return TRUE;
		}
		if (cy >= s_req_oy0 + 21.0f && cy <= s_req_oy0 + 35.0f)
		{
			real tw_tab = (s_req_ow - 16.0f) * 0.25f;
			for (ti = 0; ti < 4; ti++)
			{
				real tx_t = s_req_ox0 + 8.0f + (real)ti * tw_tab;
				if (cx >= tx_t && cx <= tx_t + tw_tab - 2.0f)
				{
					ff_state.req_menu_tab = ti;
					ff_state.req_menu_cursor = 0;
					return TRUE;
				}
			}
		}
		for (vis = 0; vis < 8 && (scroll_top + vis) < item_cnt; vis++)
		{
			real ry_i = s_req_oy0 + 40.0f + (real)vis * 16.0f;
			if (cy >= ry_i && cy <= ry_i + 15.0f)
			{
				short buy_idx = (short)(scroll_top + vis);
				ff_state.req_menu_cursor = buy_idx;
				if (game_connection() == _game_connection_network_client)
				{
					char cmd[40];
					short p_slot = (s_req_last_local_p != NONE) ? (short)DATUM_INDEX_TO_ABSOLUTE_INDEX(s_req_last_local_p) : 0;
					snprintf(cmd, sizeof(cmd), "!FFREQ:%d:%d:%d", (int)p_slot, (int)ff_state.req_menu_tab, (int)buy_idx);
					firefight_network_send_client_command_for_player(s_req_last_local_p, cmd);
				}
				else if (s_req_last_local_p != NONE)
				{
					firefight_handle_req_purchase(s_req_last_local_p, ff_state.req_menu_tab, buy_idx);
				}
				return TRUE;
			}
		}
		return TRUE;
	}

	return (mx >= s_req_ox0 && mx <= s_req_ox0 + s_req_ow &&
		my >= s_req_oy0 && my <= s_req_oy0 + s_req_oh);
}

/* ---------- constants */

/* Halo CE HUD palette backed by Dual-UI Theme Bridge (OpenCE #FF2896FF / sampled ui.map accent) */
#define FF_HUD_PANEL_FILL  ui_theme_panel_fill()
#define FF_HUD_PANEL_BOT   ui_theme_panel_bottom()
#define FF_HUD_HEADER_FILL 0xBF000000
#define FF_HUD_PANEL_EDGE  ui_theme_accent_color()
#define FF_HUD_WARN_FILL   0xBF481010
#define FF_HUD_WARN_BOT    0xBF220606
#define FF_HUD_WARN_EDGE   0xFFFF4444
#define FF_HUD_BAR_BG      ui_theme_panel_bottom()
#define FF_HUD_SHIELD_BAR  ui_theme_accent_color()
#define FF_HUD_HEALTH_BAR  0xFF40E070
#define FF_HUD_LOCK_BAR    0xFFFFCC33

enum
{
	_ff_text_left = 0,
	_ff_text_right = 1,
	_ff_text_center = 2
};

/* ---------- helpers */

static pixel32 ff_lerp_argb(pixel32 c0, pixel32 c1, real t)
{
	long a0 = (long)((c0 >> 24) & 0xFF);
	long r0 = (long)((c0 >> 16) & 0xFF);
	long g0 = (long)((c0 >> 8) & 0xFF);
	long b0 = (long)(c0 & 0xFF);
	long a1 = (long)((c1 >> 24) & 0xFF);
	long r1 = (long)((c1 >> 16) & 0xFF);
	long g1 = (long)((c1 >> 8) & 0xFF);
	long b1 = (long)(c1 & 0xFF);
	unsigned long a = (unsigned long)PIN((long)(a0 + (a1 - a0) * t + 0.5f), 0L, 255L);
	unsigned long r = (unsigned long)PIN((long)(r0 + (r1 - r0) * t + 0.5f), 0L, 255L);
	unsigned long g = (unsigned long)PIN((long)(g0 + (g1 - g0) * t + 0.5f), 0L, 255L);
	unsigned long b = (unsigned long)PIN((long)(b0 + (b1 - b0) * t + 0.5f), 0L, 255L);

	return (pixel32)((a << 24) | (r << 16) | (g << 8) | b);
}

static void ff_draw_bitmap_uv(
	struct bitmap_data *bitmap,
	short x0,
	short y0,
	short x1,
	short y1,
	real u0,
	real v0,
	real u1,
	real v1,
	pixel32 tint_argb)
{
	struct dynamic_screen_vertex vertices[4];
	struct rasterizer_dynamic_screen_geometry_parameters parameters;
	int v;

	if (!bitmap || !bitmap->hardware_format || x1 <= x0 || y1 <= y0 || ((tint_argb >> 24) & 0xFFUL) == 0)
		return;

	for (v = 0; v < 4; v++)
	{
		vertices[v].position.x = (v % 3) ? (real)x1 : (real)x0;
		vertices[v].position.y = (v > 1) ? (real)y1 : (real)y0;
		vertices[v].texture_coordinates.x = (v % 3) ? u1 : u0;
		vertices[v].texture_coordinates.y = (v > 1) ? v1 : v0;
		vertices[v].color = tint_argb;
	}

	csmemset(&parameters, 0, sizeof(parameters));
	parameters.meter_parameters = NULL;
	parameters.map_offset[0] = NULL;
	parameters.map_wrapped[0] = FALSE;
	parameters.map_wrapped[1] = FALSE;
	parameters.map_wrapped[2] = FALSE;
	parameters.map_scale[0].i = 1.0f;
	parameters.map_scale[0].j = 1.0f;
	parameters.map_texture_scale[0].i = 1.0f;
	parameters.map_texture_scale[0].j = 1.0f;
	parameters.point_sampled = FALSE;
	parameters.framebuffer_blend_function = 0;
	parameters.map[0] = bitmap;
	parameters.map[1] = NULL;
	parameters.map[2] = NULL;

	rasterizer_psuedo_dynamic_screen_quad_draw(&parameters, vertices);
}

struct ff_ce_bitmap_tag_cache_entry
{
	char const *name;
	long tag_index;
};

static struct ff_ce_bitmap_tag_cache_entry s_ce_bmp_cache[16];
static short s_ce_bmp_cache_count = 0;
static long s_ce_bmp_cache_scenario = NONE;

static long ff_find_cached_ce_bitmap_tag(
	char const *tag_name)
{
	short i;
	long tag_idx;

	if (!tag_name || !tag_name[0])
		return NONE;

	if (s_ce_bmp_cache_scenario != global_scenario_index)
	{
		s_ce_bmp_cache_scenario = global_scenario_index;
		s_ce_bmp_cache_count = 0;
	}

	for (i = 0; i < s_ce_bmp_cache_count; i++)
	{
		if (s_ce_bmp_cache[i].name == tag_name || strcmp(s_ce_bmp_cache[i].name, tag_name) == 0)
			return s_ce_bmp_cache[i].tag_index;
	}

	tag_idx = tag_loaded(BITMAP_GROUP_TAG, tag_name);
	if (s_ce_bmp_cache_count < (short)NUMBEROF(s_ce_bmp_cache))
	{
		s_ce_bmp_cache[s_ce_bmp_cache_count].name = tag_name;
		s_ce_bmp_cache[s_ce_bmp_cache_count].tag_index = tag_idx;
		s_ce_bmp_cache_count++;
	}
	return tag_idx;
}

static boolean ff_draw_ce_menu_bitmap_uv(
	char const *tag_name,
	short frame_idx,
	short x0,
	short y0,
	short x1,
	short y1,
	real u0,
	real v0,
	real u1,
	real v1,
	pixel32 tint_argb)
{
	long tag_idx;
	struct bitmap_data *bmp;

	if (!tag_name || !tag_name[0] || x1 <= x0 || y1 <= y0)
		return FALSE;

	tag_idx = ff_find_cached_ce_bitmap_tag(tag_name);
	if (tag_idx == NONE)
		return FALSE;

	bmp = bitmap_group_get_bitmap_from_sequence(tag_idx, 0, frame_idx);
	if (!bmp && frame_idx != 0)
		bmp = bitmap_group_get_bitmap_from_sequence(tag_idx, 0, 0);
	if (!bmp || !bmp->hardware_format || bmp->width <= 0 || bmp->height <= 0)
		return FALSE;

	ff_draw_bitmap_uv(bmp, x0, y0, x1, y1, u0, v0, u1, v1, tint_argb);
	return TRUE;
}

/* Draws a 3-slice horizontally rounded Halo CE option/row pill bar using pc\bitmaps\option_bkds_sm
 * (exact same rounded bar style used in the Forge menu). */
boolean firefight_draw_ce_rounded_pill(
	short px0,
	short py0,
	short px1,
	short py1,
	short frame_idx,
	real scale,
	pixel32 tint_argb)
{
	short w = (short)(px1 - px0);
	short h = (short)(py1 - py0);
	short cap = (short)MIN(w / 2, MAX(4, (int)(12.0f * scale + 0.5f)));
	real v1 = 28.0f / 32.0f;
	real u_cap = 16.0f / 256.0f;

	if (w <= 2 || h <= 2 || ((tint_argb >> 24) & 0xFFUL) == 0)
		return FALSE;

	if (w <= cap * 2)
	{
		return ff_draw_ce_menu_bitmap_uv(
			"pc\\bitmaps\\option_bkds_sm", frame_idx,
			px0, py0, px1, py1,
			0.0f, 0.0f, 1.0f, v1, tint_argb);
	}

	if (ff_draw_ce_menu_bitmap_uv("pc\\bitmaps\\option_bkds_sm", frame_idx, px0, py0, (short)(px0 + cap), py1, 0.0f, 0.0f, u_cap, v1, tint_argb) &&
		ff_draw_ce_menu_bitmap_uv("pc\\bitmaps\\option_bkds_sm", frame_idx, (short)(px0 + cap), py0, (short)(px1 - cap), py1, u_cap, 0.0f, 1.0f - u_cap, v1, tint_argb) &&
		ff_draw_ce_menu_bitmap_uv("pc\\bitmaps\\option_bkds_sm", frame_idx, (short)(px1 - cap), py0, px1, py1, 1.0f - u_cap, 0.0f, 1.0f, v1, tint_argb))
	{
		return TRUE;
	}
	return FALSE;
}

/* Draws the authentic 9-slice Halo CE pause/objectives container box with rounded blue corners
 * (exact same rounded panel style used in the Forge menu). */
void firefight_draw_ce_rounded_box(
	short px0,
	short py0,
	short px1,
	short py1,
	short header_px,
	real scale,
	pixel32 tint_argb,
	pixel32 fallback_fill,
	pixel32 fallback_edge)
{
	short w = (short)(px1 - px0);
	short h = (short)(py1 - py0);
	boolean with_header = (header_px > 0 && header_px < h - 4);
	char const *top_left   = with_header ? "pc\\pause\\objectives_left"   : "pc\\pause\\pausebox_left";
	char const *top_center = with_header ? "pc\\pause\\objectives_center" : "pc\\pause\\pausebox_center";
	char const *top_right  = with_header ? "pc\\pause\\objectives_right"  : "pc\\pause\\pausebox_right";
	char const *obj_left   = "pc\\pause\\objectives_left";
	char const *obj_center = "pc\\pause\\objectives_center";
	char const *obj_right  = "pc\\pause\\objectives_right";
	short frame_idx = 1;
	short cap_w = (short)MIN(w / 3, MAX(6, (int)(14.0f * scale + 0.5f)));
	short top_h = with_header
		? (short)PIN(header_px, (short)8, (short)(h - 6))
		: (short)MIN(h / 2, MAX(4, (int)(11.0f * scale + 0.5f)));
	short bot_h = (short)MIN(h - top_h, MAX(4, (int)(11.0f * scale + 0.5f)));
	real v_top_end = with_header ? (30.0f / 256.0f) : (14.0f / 256.0f);
	real v_body_start = 32.0f / 256.0f;
	real v_body_end = 211.0f / 256.0f;
	real v_bot_end = 225.0f / 256.0f;

	if (w <= 6 || h <= 6 || ((tint_argb >> 24) & 0xFFUL) == 0)
		return;

	/* Compact single-row bars without headers use the 3-slice Halo CE rounded pill (option_bkds_sm) */
	if (!with_header && h <= (short)(20.0f * scale + 0.5f))
	{
		if (firefight_draw_ce_rounded_pill(px0, py0, px1, py1, 0, scale, tint_argb))
			return;
	}

	if (w > cap_w * 2 && top_h > 0 && bot_h > 0)
	{
		boolean ok =
			ff_draw_ce_menu_bitmap_uv(top_left, frame_idx, px0, py0, (short)(px0 + cap_w), (short)(py0 + top_h), 0.0f, 0.0f, 1.0f, v_top_end, tint_argb) &&
			ff_draw_ce_menu_bitmap_uv(top_center, frame_idx, (short)(px0 + cap_w), py0, (short)(px1 - cap_w), (short)(py0 + top_h), 0.0f, 0.0f, 1.0f, v_top_end, tint_argb) &&
			ff_draw_ce_menu_bitmap_uv(top_right, frame_idx, (short)(px1 - cap_w), py0, px1, (short)(py0 + top_h), 0.0f, 0.0f, 1.0f, v_top_end, tint_argb);

		if (ok && (py1 - bot_h) > (py0 + top_h))
		{
			ok =
				ff_draw_ce_menu_bitmap_uv(obj_left, frame_idx, px0, (short)(py0 + top_h), (short)(px0 + cap_w), (short)(py1 - bot_h), 0.0f, v_body_start, 1.0f, v_body_end, tint_argb) &&
				ff_draw_ce_menu_bitmap_uv(obj_center, frame_idx, (short)(px0 + cap_w), (short)(py0 + top_h), (short)(px1 - cap_w), (short)(py1 - bot_h), 0.0f, v_body_start, 1.0f, v_body_end, tint_argb) &&
				ff_draw_ce_menu_bitmap_uv(obj_right, frame_idx, (short)(px1 - cap_w), (short)(py0 + top_h), px1, (short)(py1 - bot_h), 0.0f, v_body_start, 1.0f, v_body_end, tint_argb);
		}

		if (ok)
		{
			ok =
				ff_draw_ce_menu_bitmap_uv(obj_left, frame_idx, px0, (short)(py1 - bot_h), (short)(px0 + cap_w), py1, 0.0f, v_body_end, 1.0f, v_bot_end, tint_argb) &&
				ff_draw_ce_menu_bitmap_uv(obj_center, frame_idx, (short)(px0 + cap_w), (short)(py1 - bot_h), (short)(px1 - cap_w), py1, 0.0f, v_body_end, 1.0f, v_bot_end, tint_argb) &&
				ff_draw_ce_menu_bitmap_uv(obj_right, frame_idx, (short)(px1 - cap_w), (short)(py1 - bot_h), px1, py1, 0.0f, v_body_end, 1.0f, v_bot_end, tint_argb);
		}

		if (ok)
			return;
	}

	/* Fallback if menu bitmap tags are not present */
	{
		short border_px = (short)MAX(2, (int)(2.0f * scale + 0.5f));
		short corner_in = (short)MAX(2, (int)(3.0f * scale + 0.5f));
		short header_end_y = with_header ? (short)(py0 + top_h) : py0;
		short divider_end_y = (header_end_y > py0) ? (short)MIN(py1 - border_px, header_end_y + border_px) : py0;
		short body_y0 = (divider_end_y > py0) ? divider_end_y : (short)(py0 + border_px);
		short body_y1 = (short)(py1 - border_px);
		short inner_x0 = (short)(px0 + border_px);
		short inner_x1 = (short)(px1 - border_px);
		pixel32 bot_fill = (fallback_fill == FF_HUD_WARN_FILL) ? FF_HUD_WARN_BOT : FF_HUD_PANEL_BOT;
		rectangle2d r;
		int band;

		if (inner_x1 <= inner_x0 || body_y1 <= py0 + border_px)
			return;

		r.x0 = (short)(px0 + corner_in);
		r.x1 = (short)(px1 - corner_in);
		r.y0 = py0;
		r.y1 = (short)(py0 + border_px);
		if (r.x1 > r.x0)
			draw_quad(&r, fallback_edge);

		r.y0 = (short)(py1 - border_px);
		r.y1 = py1;
		if (r.x1 > r.x0)
			draw_quad(&r, fallback_edge);

		r.x0 = px0;
		r.x1 = inner_x0;
		r.y0 = (short)(py0 + border_px);
		r.y1 = body_y1;
		draw_quad(&r, fallback_edge);

		r.x0 = inner_x1;
		r.x1 = px1;
		draw_quad(&r, fallback_edge);

		if (header_end_y > py0 + border_px)
		{
			r.x0 = inner_x0;
			r.x1 = inner_x1;
			r.y0 = (short)(py0 + border_px);
			r.y1 = header_end_y;
			draw_quad(&r, FF_HUD_HEADER_FILL);

			r.y0 = header_end_y;
			r.y1 = divider_end_y;
			draw_quad(&r, fallback_edge);
		}

		if (body_y1 > body_y0)
		{
			short body_h = (short)(body_y1 - body_y0);
			for (band = 0; band < 3; band++)
			{
				short by0 = (short)(body_y0 + (body_h * band) / 3);
				short by1 = (band == 2) ? body_y1 : (short)(body_y0 + (body_h * (band + 1)) / 3);
				if (by1 > by0)
				{
					pixel32 fill_color = ff_lerp_argb(fallback_fill, bot_fill, (real)band * 0.5f);
					r.x0 = inner_x0;
					r.x1 = inner_x1;
					r.y0 = by0;
					r.y1 = by1;
					draw_quad(&r, fill_color);
				}
			}
		}
	}
}

static void draw_ce_hud_box(
	real vx0,
	real vy0,
	real scale,
	real x0,
	real y0,
	real x1,
	real y1,
	real header_h,
	pixel32 top_fill,
	pixel32 edge)
{
	short px0 = (short)(vx0 + x0 * scale + 0.5f);
	short py0 = (short)(vy0 + y0 * scale + 0.5f);
	short px1 = (short)MAX(vx0 + x1 * scale + 0.5f, px0 + 6);
	short py1 = (short)MAX(vy0 + y1 * scale + 0.5f, py0 + 6);
	short header_px = (header_h > 0.0f && y0 + header_h < y1)
		? (short)(header_h * scale + 0.5f)
		: 0;

	firefight_draw_ce_rounded_box(px0, py0, px1, py1, header_px, scale, 0xFFFFFFFFUL, top_fill, edge);
}

static void ff_draw_box(
	real vx0,
	real vy0,
	real scale,
	real x0,
	real y0,
	real x1,
	real y1,
	real header_h,
	pixel32 fill,
	pixel32 edge)
{
	draw_ce_hud_box(vx0, vy0, scale, x0, y0, x1, y1, header_h, fill, edge);
}

static void ff_draw_quad(
	real vx0,
	real vy0,
	real scale,
	real x0,
	real y0,
	real x1,
	real y1,
	pixel32 col)
{
	rectangle2d r;
	r.x0 = (short)(vx0 + x0 * scale + 0.5f);
	r.y0 = (short)(vy0 + y0 * scale + 0.5f);
	r.x1 = (short)(vx0 + x1 * scale + 0.5f);
	r.y1 = (short)(vy0 + y1 * scale + 0.5f);
	if (r.x1 > r.x0 && r.y1 > r.y0)
		draw_quad(&r, col);
}

static void ff_draw_text(
	long font_index,
	short line_height,
	real vx0,
	real vy0,
	real scale,
	char const *ascii_text,
	real x0,
	real x1,
	real y,
	real text_scale,
	short justification,
	real_argb_color const *color)
{
	real avail_w = MAX(1.0f, x1 - x0);
	real eff_scale = text_scale;
	real draw_x, ox, oy, final_scale;
	wchar_t wide[128];
	rectangle2d measure_bounds, ink, cursor, bounds;
	short ink_w;
	long i;

	if (!ascii_text || !ascii_text[0] || font_index == NONE)
		return;

	for (i = 0; i < (long)NUMBEROF(wide) - 1 && ascii_text[i]; i++)
		wide[i] = (wchar_t)(unsigned char)ascii_text[i];
	wide[i] = 0;

	draw_string_set_draw_mode(font_index, NONE, _ff_text_left, 0, color);
	measure_bounds.x0 = 0;
	measure_bounds.y0 = 0;
	measure_bounds.x1 = 4096;
	measure_bounds.y1 = (short)(line_height * 2);
	draw_unicode_string_compute_bounds(&measure_bounds, wide, &ink, &cursor);

	ink_w = (ink.x1 > ink.x0) ? (short)(ink.x1 - ink.x0) : 1;
	if ((real)ink_w * eff_scale > avail_w)
		eff_scale = avail_w / (real)ink_w;

	if (justification == _ff_text_center)
		draw_x = x0 + (avail_w - (real)ink_w * eff_scale) * 0.5f;
	else if (justification == _ff_text_right)
		draw_x = x1 - (real)ink_w * eff_scale;
	else
		draw_x = x0;

	ox = vx0 + draw_x * scale;
	oy = vy0 + y * scale;
	final_scale = scale * eff_scale;

	bounds.x0 = (short)(ox - (ink.x0 > 0 ? ink.x0 : 0));
	bounds.y0 = (short)oy;
	bounds.x1 = (short)(bounds.x0 + ink_w + 64);
	bounds.y1 = (short)(oy + line_height * 2);

	rasterizer_text_set_scale(final_scale, ox, oy);
	rasterizer_draw_unicode_string(&bounds, NULL, NULL, 0, wide);
	rasterizer_text_set_scale(1.0f, 0.0f, 0.0f);
}

static void format_elapsed_time(long elapsed_ticks, char *out_buf, size_t buf_size)
{
	long total_seconds = MAX(0L, elapsed_ticks / TICKS_PER_SECOND);
	long hours = total_seconds / 3600L;
	long minutes = (total_seconds / 60L) % 60L;
	long seconds = total_seconds % 60L;

	if (hours > 0)
		snprintf(out_buf, buf_size, "%ld:%02ld:%02ld", hours, minutes, seconds);
	else
		snprintf(out_buf, buf_size, "%02ld:%02ld", minutes, seconds);
}

/* ---------- 3D -> 2D Navpoints (Stragglers & Resupply Drops) */

static void draw_world_navpoint(
	long font_index,
	short line_height,
	real scale,
	real_point3d const *world_pos,
	char const *label,
	pixel32 box_color,
	real_argb_color const *text_color,
	boolean is_friendly_marker)
{
	real_point3d view_pt;
	real_point2d screen_pt;
	real dist;
	char full_label[48];
	rectangle2d marker;
	short pill_x0, pill_y0, pill_x1, pill_y1;
	boolean drew_friendly_bitmap = FALSE;

	matrix4x3_transform_point(&render.frustum.world_to_view, world_pos, &view_pt);
	if (!render_camera_view_to_screen(&render.camera, &render.frustum, &view_pt, &screen_pt))
	{
		/* When ordnance is off-screen, render a green off-screen directional arrow */
		if (is_friendly_marker && render.local_player_index != NONE && hud_globals && hud_globals->waypoint.arrows.count > 0)
		{
			static long s_default_arrow_scenario = NONE;
			static short s_default_arrow_index = NONE;
			short arrow_index;

			if (s_default_arrow_scenario != global_scenario_index)
			{
				s_default_arrow_scenario = global_scenario_index;
				s_default_arrow_index = find_nav_point("default");
			}
			arrow_index = s_default_arrow_index;
			if (arrow_index == NONE)
				arrow_index = 0;
			if (arrow_index >= 0 && arrow_index < hud_globals->waypoint.arrows.count)
			{
				struct ff_hud_waypoint_arrow
				{
					char name[0x20];
					long unused0[2];
					unsigned long color;
					real opacity;
					real fade;
					short sequence_indices[3];
					short pad;
					long unused1[4];
					unsigned long flags;
					long unused2[6];
				};
				struct ff_hud_waypoint_arrow *arrow = TAG_BLOCK_GET_ELEMENT(
					&hud_globals->waypoint.arrows,
					arrow_index,
					struct ff_hud_waypoint_arrow);
				unsigned long saved_color = arrow->color;
				arrow->color = 0x0040E070;
				custom_render_nav_point(
					render.local_player_index,
					world_pos,
					arrow_index,
					1 /* _waypoint_off_screen */);
				arrow->color = saved_color;
			}
		}
		return;
	}

	screen_pt.x -= (real)render.camera.viewport_bounds.x0;
	screen_pt.y -= (real)render.camera.viewport_bounds.y0;
	dist = distance3d(&render.camera.position, world_pos);
	snprintf(full_label, sizeof(full_label), "%s [%dm]", label, (int)(dist * 3.0f + 0.5f));

	pill_x0 = (short)(screen_pt.x - 48.0f * scale + 0.5f);
	pill_y0 = (short)(screen_pt.y - 21.0f * scale + 0.5f);
	pill_x1 = (short)(screen_pt.x + 48.0f * scale + 0.5f);
	pill_y1 = (short)(screen_pt.y - 8.0f * scale + 0.5f);
	firefight_draw_ce_rounded_pill(pill_x0, pill_y0, pill_x1, pill_y1, 0, scale, 0xD8FFFFFFUL);

	if (is_friendly_marker)
	{
		long mp_hud_tag_index = interface_get_tag_index(_interface_bitmap_multiplayer_hud);
		if (mp_hud_tag_index != NONE)
		{
			struct bitmap_data *bitmap = bitmap_group_get_bitmap_from_sequence(
				mp_hud_tag_index,
				0,
				0);
			if (bitmap && _texture_cache_bitmap_get_hardware_format(bitmap, FALSE, TRUE))
			{
				point2d position;
				real_rectangle2d clip;
				real depth_factor;
				real fade;

				position.x = (short)fast_ftol(screen_pt.x);
				position.y = (short)fast_ftol(screen_pt.y);
				depth_factor = 1.0f -
					((-view_pt.z - render.frustum.z_near) * 100.0f) /
					(render.frustum.z_far - render.frustum.z_near);
				fade = PIN(depth_factor, 0.25f, 1.0f);
				clip.x0 = 0.0f;
				clip.x1 = 1.0f;
				clip.y0 = (1.0f - fade) * 0.5f;
				clip.y1 = 1.0f;
				interface_draw_bitmap(
					bitmap,
					&position,
					&clip,
					1.0f,
					0.0f,
					1.0f);
				drew_friendly_bitmap = TRUE;
			}
		}
	}

	if (!drew_friendly_bitmap)
	{
		/* Draw a downward chevron/diamond marker instead of a flat square */
		short cx = (short)(screen_pt.x + 0.5f);
		short cy = (short)(screen_pt.y + 1.0f * scale + 0.5f);
		short row;
		for (row = 0; row < 5; row++)
		{
			short half_w = (short)((4 - row) * scale + 0.5f);
			marker.x0 = cx - half_w;
			marker.x1 = cx + half_w + 1;
			marker.y0 = cy + (short)(row * scale);
			marker.y1 = marker.y0 + (short)(scale + 0.5f);
			if (marker.y1 <= marker.y0)
				marker.y1 = marker.y0 + 1;
			draw_quad(&marker, box_color);
		}
	}

	ff_draw_text(
		font_index,
		line_height,
		screen_pt.x - 46.0f * scale,
		screen_pt.y - 19.5f * scale,
		scale,
		full_label,
		0.0f,
		92.0f,
		0.0f,
		0.48f,
		_ff_text_center,
		text_color);
}

/* ---------- Generator Defense HUD Bars */

static void draw_generator_bars(
	long font_index,
	short line_height,
	real vx0,
	real vy0,
	real scale)
{
	static char const *const gen_names[3] = { "ALPHA GEN", "BETA GEN", "GAMMA GEN" };
	real base_x = 14.0f;
	real base_y = 106.0f;
	real card_w = 136.0f;
	real card_h = 24.0f;
	short g;
	struct ui_theme_overlay_override const *ov;

	if (ff_state.generator_count <= 0)
		return;
	ov = ui_theme_overlay_get("firefight_generators");
	if (ov && ov->hidden)
		return;
	if (ov)
	{
		if (ov->has_x) base_x += (real)ov->x;
		if (ov->has_y) base_y += (real)ov->y;
		if (ov->has_scale) { card_w *= ov->scale; card_h *= ov->scale; }
	}
	hud_theme_record_rect("firefight_generators", 1,
		(short)(vx0 + base_x * scale),
		(short)(vy0 + base_y * scale),
		(short)(vx0 + (base_x + card_w) * scale),
		(short)(vy0 + (base_y + (card_h + 4.0f) * ff_state.generator_count) * scale));

	for (g = 0; g < ff_state.generator_count && g < FIREFIGHT_MAX_GENERATORS; g++)
	{
		struct firefight_generator_state const *gen = &ff_state.generators[g];
		real y = base_y + g * (card_h + 4.0f);
		real_argb_color white = { 1.0f, 0.95f, 0.95f, 0.95f };
		real_argb_color red = { 1.0f, 1.0f, 0.35f, 0.35f };
		real_argb_color gold = { 1.0f, 1.0f, 0.85f, 0.25f };
		boolean destroyed = !gen->alive;
		real health_frac = (gen->max_health > 0) ? ((real)gen->health / (real)gen->max_health) : 0.0f;
		real shield_frac = (gen->max_shield > 0) ? ((real)gen->shield / (real)gen->max_shield) : 0.0f;
		char status_str[32];

		ff_draw_box(
			vx0, vy0, scale,
			base_x, y, base_x + card_w, y + card_h,
			0.0f,
			destroyed ? FF_HUD_WARN_FILL : FF_HUD_PANEL_FILL,
			destroyed ? FF_HUD_WARN_EDGE : FF_HUD_PANEL_EDGE);

		ff_draw_text(
			font_index, line_height, vx0, vy0, scale,
			gen_names[g],
			base_x + 6.0f, base_x + 76.0f, y + 3.0f,
			0.51f, _ff_text_left, &white);

		if (destroyed)
		{
			ff_draw_text(
				font_index, line_height, vx0, vy0, scale,
				"DESTROYED",
				base_x + 78.0f, base_x + card_w - 6.0f, y + 3.0f,
				0.51f, _ff_text_right, &red);
		}
		else if (gen->lockdown_ticks > 0)
		{
			snprintf(status_str, sizeof(status_str), "LOCK %ds",
				(int)((gen->lockdown_ticks + TICKS_PER_SECOND - 1) / TICKS_PER_SECOND));
			ff_draw_text(
				font_index, line_height, vx0, vy0, scale,
				status_str,
				base_x + 78.0f, base_x + card_w - 6.0f, y + 3.0f,
				0.51f, _ff_text_right, &gold);
		}
		else
		{
			snprintf(status_str, sizeof(status_str), "%d%%",
				(int)(health_frac * 100.0f + 0.5f));
			ff_draw_text(
				font_index, line_height, vx0, vy0, scale,
				status_str,
				base_x + 78.0f, base_x + card_w - 6.0f, y + 3.0f,
				0.51f, _ff_text_right, &white);
		}

		/* Shield & Health bar strips */
		if (!destroyed)
		{
			real bar_x0 = base_x + 6.0f;
			real bar_w = card_w - 12.0f;
			rectangle2d bar_rect;

			/* Background */
			bar_rect.x0 = (short)(vx0 + bar_x0 * scale);
			bar_rect.y0 = (short)(vy0 + (y + 14.0f) * scale);
			bar_rect.x1 = (short)(vx0 + (bar_x0 + bar_w) * scale);
			bar_rect.y1 = (short)(vy0 + (y + 20.0f) * scale);
			draw_quad(&bar_rect, FF_HUD_BAR_BG);

			/* Health fill */
			bar_rect.x1 = (short)(vx0 + (bar_x0 + bar_w * PIN(health_frac, 0.0f, 1.0f)) * scale);
			bar_rect.y1 = (short)(vy0 + (y + 17.0f) * scale);
			draw_quad(&bar_rect, gen->lockdown_ticks > 0 ? FF_HUD_LOCK_BAR : FF_HUD_HEALTH_BAR);

			/* Shield fill */
			bar_rect.y0 = (short)(vy0 + (y + 17.0f) * scale);
			bar_rect.y1 = (short)(vy0 + (y + 20.0f) * scale);
			bar_rect.x1 = (short)(vx0 + (bar_x0 + bar_w * PIN(shield_frac, 0.0f, 1.0f)) * scale);
			draw_quad(&bar_rect, FF_HUD_SHIELD_BAR);

			/* 3D World-to-Screen Navpoint over active generator */
			{
				real_point3d gen_nav = gen->position;
				gen_nav.z += 1.25f;
				draw_world_navpoint(
					font_index,
					line_height,
					scale,
					&gen_nav,
					gen_names[g],
					gen->under_attack_ticks > 0 ? FF_HUD_WARN_EDGE : FF_HUD_PANEL_EDGE,
					gen->under_attack_ticks > 0 ? &red : (gen->lockdown_ticks > 0 ? &gold : &white),
					FALSE);
			}
		}
	}
}

struct ff_skull_hud_def
{
	char const *name;
	char const *code;
	char const *desc;
	pixel32 badge_color;
};

static struct ff_skull_hud_def const s_ff_skull_hud_defs[NUMBER_OF_FIREFIGHT_SKULLS] =
{
	{ "IRON",           "IRN", "TEAM WIPE ENDS THE SET",                 0xFFE83A3A },
	{ "BLACK EYE",      "BLK", "SHIELDS ONLY RECHARGE ON MELEE",         0xFFB668FF },
	{ "TOUGH LUCK",     "TLK", "ENEMIES DODGE GRENADES & ROCKETS",       0xFFF09828 },
	{ "CATCH",          "CAT", "ENEMIES THROW MORE GRENADES",            0xFF38C8F0 },
	{ "CLOUD",          "FOG", "MOTION TRACKER DISABLED",                0xFF90A8C0 },
	{ "FAMINE",         "FAM", "DROPPED WEAPONS HAVE LESS AMMO",         0xFFD4A838 },
	{ "TILT",           "TLT", "ENEMY SHIELD & ARMOR RESISTANCE UP",     0xFF4288F5 },
	{ "MYTHIC",         "MYT", "ENEMIES HAVE 2X HEALTH & SHIELDS",       0xFFFF5038 },
	{ "THUNDERSTORM",   "THN", "ENEMIES PROMOTED TO HIGHER RANKS",       0xFFFFD038 },
	{ "BLIND",          "BLD", "HUD & FIRST-PERSON WEAPON HIDDEN",       0xFF808898 },
	{ "BOOM",           "BOM", "2X EXPLOSION RADIUS & DAMAGE",           0xFFFF6E28 },
	{ "COWBELL",        "CWB", "ACCELERATED EXPLOSIVE KNOCKBACK",        0xFF50E088 },
	{ "GRUNT BIRTHDAY", "GBP", "HEADSHOTS DETONATE IN CONFETTI",         0xFFF570C0 }
};

static void draw_hud_mini_skull_icon(
	real vx0,
	real vy0,
	real scale,
	real cx,
	real cy,
	real radius,
	pixel32 bone_col,
	pixel32 eye_col)
{
	/* Cranium */
	ff_draw_quad(vx0, vy0, scale, cx - radius * 0.85f, cy - radius * 0.90f, cx + radius * 0.85f, cy + radius * 0.25f, bone_col);
	ff_draw_quad(vx0, vy0, scale, cx - radius * 0.65f, cy - radius * 1.05f, cx + radius * 0.65f, cy - radius * 0.85f, bone_col);
	/* Jaw & teeth */
	ff_draw_quad(vx0, vy0, scale, cx - radius * 0.52f, cy + radius * 0.25f, cx + radius * 0.52f, cy + radius * 0.85f, bone_col);
	/* Eye sockets */
	ff_draw_quad(vx0, vy0, scale, cx - radius * 0.58f, cy - radius * 0.42f, cx - radius * 0.16f, cy + radius * 0.02f, eye_col);
	ff_draw_quad(vx0, vy0, scale, cx + radius * 0.16f, cy - radius * 0.42f, cx + radius * 0.58f, cy + radius * 0.02f, eye_col);
	/* Nasal cavity */
	ff_draw_quad(vx0, vy0, scale, cx - radius * 0.10f, cy + radius * 0.02f, cx + radius * 0.10f, cy + radius * 0.28f, eye_col);
}

static void draw_wave_progress_pips_and_skulls(
	long font_index,
	short line_height,
	real vx0,
	real vy0,
	real scale,
	real panel_x,
	real panel_y,
	real panel_w)
{
	real strip_y = panel_y - 16.0f;
	real cur_x = panel_x;
	short r, w, bit;
	short cur_round = PIN(ff_state.current_round, (short)1, (short)FIREFIGHT_ROUNDS_PER_SET);
	short cur_wave = PIN(ff_state.current_wave, (short)1, (short)FIREFIGHT_WAVES_PER_ROUND);
	short shown_skulls = 0;
	real_argb_color skull_txt_col = { 1.0f, 0.85f, 0.94f, 1.0f };

	/* Round boxes and wave pips inside active round */
	for (r = 1; r <= FIREFIGHT_ROUNDS_PER_SET; r++)
	{
		boolean is_past = (!ff_state.in_bonus_round && r < cur_round) || ff_state.in_bonus_round;
		boolean is_current = (!ff_state.in_bonus_round && r == cur_round);
		real box_w = is_current ? 32.0f : 14.0f;
		real box_h = 13.0f;
		short rx0 = (short)(vx0 + cur_x * scale + 0.5f);
		short ry0 = (short)(vy0 + strip_y * scale + 0.5f);
		short rx1 = (short)(vx0 + (cur_x + box_w) * scale + 0.5f);
		short ry1 = (short)(vy0 + (strip_y + box_h) * scale + 0.5f);
		pixel32 accent_col = FF_HUD_PANEL_EDGE;
		pixel32 border_c = is_current ? ff_lerp_argb(accent_col, 0xFFFFFFFFUL, 0.35f) : (is_past ? accent_col : 0xB01C4878);
		pixel32 fill_c = is_current ? 0xD8142848 : (is_past ? 0xC0124278 : 0x98061020);

		if (!firefight_draw_ce_rounded_pill(
				rx0, ry0, rx1, ry1,
				is_current ? 1 : 0,
				scale,
				is_current ? 0xFFFFFFFFUL : (is_past ? 0xF088D0FFUL : 0xC090B8E0UL)))
		{
			ff_draw_quad(vx0, vy0, scale, cur_x, strip_y, cur_x + box_w, strip_y + box_h, border_c);
			ff_draw_quad(vx0, vy0, scale, cur_x + 1.0f, strip_y + 1.0f, cur_x + box_w - 1.0f, strip_y + box_h - 1.0f, fill_c);
		}

		if (is_past)
		{
			/* Solid completed round bar in theme accent color */
			ff_draw_quad(vx0, vy0, scale, cur_x + 3.0f, strip_y + 3.0f, cur_x + box_w - 3.0f, strip_y + box_h - 3.0f, FF_HUD_PANEL_EDGE);
		}
		else if (is_current)
		{
			/* 3 Wave Pips inside current round */
			for (w = 1; w <= FIREFIGHT_WAVES_PER_ROUND; w++)
			{
				real pip_x = cur_x + 3.5f + (real)(w - 1) * 8.8f;
				real pip_w = 7.2f;
				pixel32 pip_c;

				if (w < cur_wave)
					pip_c = FF_HUD_PANEL_EDGE; /* Cleared wave */
				else if (w == cur_wave)
					pip_c = (w == FIREFIGHT_WAVES_PER_ROUND) ? 0xFFFF6040 : 0xFFFFFFFF; /* Active wave (crisp white, red-orange on Boss wave) */
				else
					pip_c = 0x90102848; /* Upcoming wave */

				ff_draw_quad(vx0, vy0, scale, pip_x, strip_y + 3.0f, pip_x + pip_w, strip_y + box_h - 3.0f, pip_c);
			}
		}

		cur_x += box_w + 2.5f;
	}

	/* Active hazard skull badges + overflow count (+N) */
	{
		real badge_right = panel_x + panel_w;
		short total_skulls = 0;
		for (bit = 0; bit < NUMBER_OF_FIREFIGHT_SKULLS; bit++)
		{
			if ((ff_state.active_skulls & (1UL << bit)) != 0)
				total_skulls++;
		}
		for (bit = NUMBER_OF_FIREFIGHT_SKULLS - 1; bit >= 0 && shown_skulls < 4; bit--)
		{
			if ((ff_state.active_skulls & (1UL << bit)) == 0)
				continue;
			{
				real bw = 25.0f;
				real bx0 = badge_right - bw;
				short sx0 = (short)(vx0 + bx0 * scale + 0.5f);
				short sy0 = (short)(vy0 + strip_y * scale + 0.5f);
				short sx1 = (short)(vx0 + (bx0 + bw) * scale + 0.5f);
				short sy1 = (short)(vy0 + (strip_y + 13.0f) * scale + 0.5f);
				pixel32 sc = s_ff_skull_hud_defs[bit].badge_color;

				if (bx0 < cur_x + 2.0f)
					break;
				if (!firefight_draw_ce_rounded_pill(sx0, sy0, sx1, sy1, 0, scale, 0xFFFFFFFFUL))
				{
					ff_draw_quad(vx0, vy0, scale, bx0, strip_y, bx0 + bw, strip_y + 13.0f, FF_HUD_PANEL_EDGE);
					ff_draw_quad(vx0, vy0, scale, bx0 + 1.0f, strip_y + 1.0f, bx0 + bw - 1.0f, strip_y + 12.0f, 0xD80A1424);
				}
				draw_hud_mini_skull_icon(vx0, vy0, scale, bx0 + 5.5f, strip_y + 6.5f, 3.2f, sc, 0xFF0A1424);
				ff_draw_text(font_index, line_height, vx0, vy0, scale,
					s_ff_skull_hud_defs[bit].code, bx0 + 9.0f, bx0 + bw - 1.5f, strip_y + 1.0f,
					0.42f, _ff_text_center, &skull_txt_col);
				badge_right = bx0 - 2.0f;
				shown_skulls++;
			}
		}
		if (total_skulls > shown_skulls)
		{
			char ov_buf[12];
			real ov_w = 18.0f;
			real ov_x0 = badge_right - ov_w;
			if (ov_x0 >= cur_x + 2.0f)
			{
				snprintf(ov_buf, sizeof(ov_buf), "+%d", (int)(total_skulls - shown_skulls));
				ff_draw_quad(vx0, vy0, scale, ov_x0, strip_y, ov_x0 + ov_w, strip_y + 13.0f, 0xD80A1424);
				ff_draw_text(font_index, line_height, vx0, vy0, scale,
					ov_buf, ov_x0 + 1.0f, ov_x0 + ov_w - 1.0f, strip_y + 1.0f,
					0.42f, _ff_text_center, &skull_txt_col);
			}
		}
	}
}

static void format_banner_strings(
	short banner_type,
	short banner_data,
	char *title_out,
	size_t title_size,
	char *sub_out,
	size_t sub_size)
{
	title_out[0] = '\0';
	sub_out[0] = '\0';

	switch (banner_type)
	{
	case _ff_banner_set_start:
		snprintf(title_out, title_size, "SET %d START", (int)banner_data);
		snprintf(sub_out, sub_size, "PREPARE FOR COMBAT");
		break;
	case _ff_banner_round_start:
		snprintf(title_out, title_size, "ROUND %d", (int)banner_data);
		snprintf(sub_out, sub_size, "HOLD YOUR GROUND");
		break;
	case _ff_banner_wave_start:
		snprintf(title_out, title_size, "WAVE %d", (int)banner_data);
		snprintf(sub_out, sub_size, "HOSTILES INBOUND");
		break;
	case _ff_banner_boss_wave:
		snprintf(title_out, title_size, "BOSS WAVE %d", (int)banner_data);
		snprintf(sub_out, sub_size, "ELIMINATE HIGH-VALUE TARGETS");
		break;
	case _ff_banner_reinforcements:
		snprintf(title_out, title_size, "REINFORCEMENTS");
		snprintf(sub_out, sub_size, "ENEMY SQUADS DEPLOYING");
		break;
	case _ff_banner_bonus_round:
		snprintf(title_out, title_size, "BONUS ROUND: %s", firefight_bonus_style_name((byte)banner_data));
		snprintf(sub_out, sub_size, "GRUNT BIRTHDAY ACTIVE - BONUS LIVES & SCORE!");
		break;
	case _ff_banner_set_complete:
		snprintf(title_out, title_size, "SET %d COMPLETE", (int)banner_data);
		snprintf(sub_out, sub_size, "BONUS LIVES AWARDED");
		break;
	case _ff_banner_skull_activated:
		if (banner_data >= 0 && banner_data < NUMBER_OF_FIREFIGHT_SKULLS)
		{
			snprintf(title_out, title_size, "SKULL ACTIVE: %s", s_ff_skull_hud_defs[banner_data].name);
			snprintf(sub_out, sub_size, "%s", s_ff_skull_hud_defs[banner_data].desc);
		}
		else
		{
			snprintf(title_out, title_size, "SKULL ACTIVATED");
			snprintf(sub_out, sub_size, "ENEMY MODIFIER ENGAGED");
		}
		break;
	case _ff_banner_last_man_standing:
		snprintf(title_out, title_size, "LAST MAN STANDING");
		snprintf(sub_out, sub_size, "SURVIVE TO KEEP THE TEAM ALIVE");
		break;
	case _ff_banner_generator_under_attack:
		snprintf(title_out, title_size, "GENERATOR %c UNDER ATTACK", 'A' + PIN(banner_data, 0, 2));
		snprintf(sub_out, sub_size, "DEFEND THE GENERATOR");
		break;
	case _ff_banner_generator_locked_down:
		snprintf(title_out, title_size, "GENERATOR %c LOCKED DOWN", 'A' + PIN(banner_data, 0, 2));
		snprintf(sub_out, sub_size, "BLAST SHIELDS ACTIVE FOR 30s");
		break;
	case _ff_banner_generator_destroyed:
		snprintf(title_out, title_size, "GENERATOR %c DESTROYED", 'A' + PIN(banner_data, 0, 2));
		snprintf(sub_out, sub_size, "DEFENSIVE PERIMETER BREACHED");
		break;
	case _ff_banner_ordnance_drop:
		snprintf(title_out, title_size, "WEAPON & AMMO DROP INBOUND");
		snprintf(sub_out, sub_size, "RESUPPLY CACHE DEPLOYED AT BASE");
		break;
	case _ff_banner_heavy_ordnance_drop:
		snprintf(title_out, title_size, "HEAVY ANTI-ARMOR DROP");
		snprintf(sub_out, sub_size, "ROCKETS, SNIPER & OVERSHIELD DEPLOYED");
		break;
	case _ff_banner_dropship_inbound:
		snprintf(title_out, title_size, "DROPSHIP INBOUND");
		snprintf(sub_out, sub_size, "PHANTOM / PELICAN INSERTION DETECTED");
		break;
	case _ff_banner_vehicle_deployed:
		snprintf(title_out, title_size, "VEHICLE DEPLOYED");
		snprintf(sub_out, sub_size, "ARMORED SUPPORT AT PLAYER BASE");
		break;
	case _ff_banner_bonus_life:
		snprintf(title_out, title_size, "+%d BONUS LIFE", (int)MAX(1, banner_data));
		snprintf(sub_out, sub_size, "TEAM REINFORCEMENT EARNED");
		break;
	case _ff_banner_victory:
		snprintf(title_out, title_size, "FIREFIGHT VICTORY");
		snprintf(sub_out, sub_size, "ALL SETS CLEARED");
		break;
	case _ff_banner_defeat:
		snprintf(title_out, title_size, "FIREFIGHT OVER");
		snprintf(sub_out, sub_size, "TEAM ELIMINATED");
		break;
	case _ff_banner_hvt_incoming:
		snprintf(title_out, title_size, "HVT BOSS INBOUND");
		snprintf(sub_out, sub_size, "%s - ELIMINATE FOR LOOT", firefight_hvt_title_name(banner_data));
		break;
	case _ff_banner_hvt_slain:
		snprintf(title_out, title_size, "HVT ELIMINATED");
		snprintf(sub_out, sub_size, "%s (+1500 PTS & POWER LOOT)", firefight_hvt_title_name(banner_data));
		break;
	case _ff_banner_wave_twist:
		snprintf(title_out, title_size, "WAVE TWIST ACTIVE");
		snprintf(sub_out, sub_size, "%s", firefight_wave_twist_name((byte)banner_data));
		break;
	case _ff_banner_koth_moved:
		snprintf(title_out, title_size, "KOTH HILL MOVED");
		snprintf(sub_out, sub_size, "CAPTURE THE NEW HILL ZONE");
		break;
	case _ff_banner_koth_captured:
		snprintf(title_out, title_size, "HILL CAPTURED");
		snprintf(sub_out, sub_size, "+1 BONUS LIFE & HEAVY ORDNANCE DEPLOYED");
		break;
	case _ff_banner_trigger_event:
		snprintf(title_out, title_size, "TACTICAL EVENT");
		snprintf(sub_out, sub_size, "MAP TRIGGER #%d ACTIVATED", (int)banner_data);
		break;
	case _ff_banner_req_purchased:
		snprintf(title_out, title_size, "REQUISITION APPROVED");
		snprintf(sub_out, sub_size, "SUPPLY DEPLOYED TO BATTLEFIELD");
		break;
	case _ff_banner_escalation_tier:
		snprintf(title_out, title_size, "ESCALATION TIER %d / 14", (int)PIN(banner_data + 1, 1, 14));
		snprintf(sub_out, sub_size, "NEW WEAPON EQUIPPED");
		break;
	case _ff_banner_director_drop:
		snprintf(title_out, title_size, "AI DIRECTOR SURGE");
		snprintf(sub_out, sub_size, "NEW THREATS DEPLOYED");
		break;
	default:
		break;
	}
}

/* ---------- Main Firefight HUD Draw */

void firefight_hud_draw(void)
{
	long font_index;
	struct font_header *font;
	short line_height;
	real vx0, vy0, vw, vh, scale;
	real panel_x = 14.0f;
	real panel_w = 196.0f;
	real panel_h = 56.0f;
	real panel_y;
	real_argb_color white = { 1.0f, 0.96f, 0.98f, 1.0f };
	real_argb_color cyan = { 1.0f, 0.42f, 0.78f, 1.0f };
	real_argb_color gold = { 1.0f, 1.0f, 0.85f, 0.25f };
	real_argb_color red = { 1.0f, 1.0f, 0.35f, 0.35f };
	real_argb_color green = { 1.0f, 0.35f, 1.0f, 0.45f };
	char line1_left[48], line1_right[32];
	char line2_left[48], line2_right[32];
	char line3_left[48], line3_right[32];
	char time_str[24];
	boolean prep_phase;

	if (!firefight_active())
		return;

	font_index = hud_get_font_index();
	if (font_index == NONE)
		return;
	font = font_definition_get(font_index);
	if (!font)
		return;
	line_height = (short)(font->ascending_height + font->descending_height);
	if (line_height <= 0)
		return;

	vx0 = 0.0f;
	vy0 = 0.0f;
	vw = (real)(render.camera.viewport_bounds.x1 - render.camera.viewport_bounds.x0);
	vh = (real)(render.camera.viewport_bounds.y1 - render.camera.viewport_bounds.y0);
	scale = vh / 480.0f;
	if (scale <= 0.0f)
		return;

	prep_phase = (ff_state.phase_state == _ff_phase_pre_set || ff_state.phase_state == _ff_phase_pre_round);

	/* Bottom-left Firefight status panel above motion sensor */
	panel_y = 480.0f - 140.0f - panel_h;
	{
		struct ui_theme_overlay_override const *ov = ui_theme_overlay_get("firefight_status");
		pixel32 fill_c = (ff_state.shared_lives_remaining >= 0 && ff_state.shared_lives_remaining <= 1) ? FF_HUD_WARN_FILL : FF_HUD_PANEL_FILL;
		pixel32 edge_c = (ff_state.shared_lives_remaining >= 0 && ff_state.shared_lives_remaining <= 1) ? FF_HUD_WARN_EDGE : FF_HUD_PANEL_EDGE;

		if (ov)
		{
			if (ov->has_x) panel_x += (real)ov->x;
			if (ov->has_y) panel_y += (real)ov->y;
			if (ov->has_bg) fill_c = (pixel32)ov->bg_argb;
			if (ov->has_border) edge_c = (pixel32)ov->border_argb;
		}
		if (!ov || !ov->hidden)
		{
			hud_theme_record_rect("firefight_status", 1,
				(short)(vx0 + panel_x * scale),
				(short)(vy0 + panel_y * scale),
				(short)(vx0 + (panel_x + panel_w) * scale),
				(short)(vy0 + (panel_y + panel_h) * scale));
			draw_wave_progress_pips_and_skulls(font_index, line_height, vx0, vy0, scale, panel_x, panel_y, panel_w);
			ff_draw_box(
				vx0, vy0, scale,
				panel_x, panel_y, panel_x + panel_w, panel_y + panel_h,
				18.0f, fill_c, edge_c);

	/* Row 1 (Header Strip): SET X RND Y WAVE Z  |  TIME MM:SS */
	if (ff_state.in_bonus_round)
	{
		snprintf(line1_left, sizeof(line1_left), "SET %d | BONUS ROUND", (int)ff_state.current_set);
	}
	else
	{
		snprintf(line1_left, sizeof(line1_left), "SET %d | RND %d | WAVE %d",
			(int)ff_state.current_set, (int)ff_state.current_round, (int)ff_state.current_wave);
	}
	format_elapsed_time(ff_state.session_elapsed_ticks, time_str, sizeof(time_str));
	snprintf(line1_right, sizeof(line1_right), "TIME %s", time_str);

	ff_draw_text(font_index, line_height, vx0, vy0, scale,
		line1_left, panel_x + 7.0f, panel_x + 128.0f, panel_y + 4.0f,
		0.54f, _ff_text_left, &white);
	ff_draw_text(font_index, line_height, vx0, vy0, scale,
		line1_right, panel_x + 130.0f, panel_x + panel_w - 7.0f, panel_y + 4.0f,
		0.54f, _ff_text_right, &cyan);

	/* Row 2: LIVES: XX  |  HOSTILES: XX */
	if (ff_state.shared_lives_remaining < 0)
		snprintf(line2_left, sizeof(line2_left), "LIVES: INF");
	else
		snprintf(line2_left, sizeof(line2_left), "LIVES: %d", (int)ff_state.shared_lives_remaining);

	snprintf(line2_right, sizeof(line2_right), "HOSTILES: %d", (int)ff_state.enemies_alive);

	ff_draw_text(font_index, line_height, vx0, vy0, scale,
		line2_left, panel_x + 7.0f, panel_x + 104.0f, panel_y + 23.0f,
		0.58f, _ff_text_left, (ff_state.shared_lives_remaining >= 0 && ff_state.shared_lives_remaining <= 1) ? &red : &gold);
	ff_draw_text(font_index, line_height, vx0, vy0, scale,
		line2_right, panel_x + 106.0f, panel_x + panel_w - 7.0f, panel_y + 23.0f,
		0.58f, _ff_text_right, &white);

	/* Row 3: NEXT WAVE timer / Prep Countdown  |  Enemy Vitality Scale */
	if (prep_phase)
	{
		long prep_sec = (ff_state.phase_timer_ticks + TICKS_PER_SECOND - 1) / TICKS_PER_SECOND;
		snprintf(line3_left, sizeof(line3_left), "PREP TIME: 0:%02ld", MAX(0L, prep_sec));
	}
	else if (ff_state.next_wave_timer_ticks > 0)
	{
		long wave_sec = MAX(0L, ff_state.next_wave_timer_ticks / TICKS_PER_SECOND);
		snprintf(line3_left, sizeof(line3_left), "NEXT WAVE: %ld:%02ld", wave_sec / 60L, wave_sec % 60L);
	}
	else
	{
		snprintf(line3_left, sizeof(line3_left), "NEXT WAVE: ON CLEAR");
	}

	snprintf(line3_right, sizeof(line3_right), "HP %d%%",
		(int)(firefight_set_vitality_scale_get() * 100.0f + 0.5f));

	ff_draw_text(font_index, line_height, vx0, vy0, scale,
		line3_left, panel_x + 7.0f, panel_x + 132.0f, panel_y + 39.0f,
		0.51f, _ff_text_left, &cyan);
	ff_draw_text(font_index, line_height, vx0, vy0, scale,
		line3_right, panel_x + 134.0f, panel_x + panel_w - 7.0f, panel_y + 39.0f,
		0.51f, _ff_text_right, &cyan);
		}
	}

	/* Pre-round preparation countdown banner */
	if (prep_phase && ff_state.phase_timer_ticks > 0)
	{
		real bw = 280.0f;
		real bh = 38.0f;
		real bx = (vw / scale - bw) * 0.5f;
		real by = 52.0f;
		long secs = (ff_state.phase_timer_ticks + TICKS_PER_SECOND - 1) / TICKS_PER_SECOND;
		char prep_title[64];
		short active_round_skull = NONE;
		short bit;

		for (bit = 0; bit < NUMBER_OF_FIREFIGHT_SKULLS; bit++)
		{
			if ((ff_state.round_skulls & (1UL << bit)) != 0)
			{
				active_round_skull = bit;
				break;
			}
		}

		ff_draw_box(vx0, vy0, scale, bx, by, bx + bw, by + bh, 19.0f, FF_HUD_PANEL_FILL, FF_HUD_LOCK_BAR);
		snprintf(prep_title, sizeof(prep_title), "ROUND %d STARTS IN %lds",
			(int)ff_state.current_round, MAX(1L, secs));
		ff_draw_text(font_index, line_height, vx0, vy0, scale,
			prep_title, bx + 8.0f, bx + bw - 8.0f, by + 4.0f,
			0.68f, _ff_text_center, &gold);
		ff_draw_text(font_index, line_height, vx0, vy0, scale,
			"RESUPPLY & BOARD VEHICLES", bx + 8.0f, bx + bw - 8.0f, by + 23.0f,
			0.51f, _ff_text_center, &cyan);

		if (active_round_skull != NONE)
		{
			char sk_title[64];
			real sby = by + bh + 4.0f;
			pixel32 sk_col = s_ff_skull_hud_defs[active_round_skull].badge_color;

			ff_draw_box(vx0, vy0, scale, bx, sby, bx + bw, sby + 34.0f, 17.0f, FF_HUD_WARN_FILL, sk_col);
			draw_hud_mini_skull_icon(vx0, vy0, scale, bx + 16.0f, sby + 9.0f, 5.2f, 0xFFF2ECE0, sk_col);
			draw_hud_mini_skull_icon(vx0, vy0, scale, bx + bw - 16.0f, sby + 9.0f, 5.2f, 0xFFF2ECE0, sk_col);
			snprintf(sk_title, sizeof(sk_title), "SKULL ACTIVE: %s", s_ff_skull_hud_defs[active_round_skull].name);
			ff_draw_text(font_index, line_height, vx0, vy0, scale,
				sk_title, bx + 26.0f, bx + bw - 26.0f, sby + 2.5f,
				0.58f, _ff_text_center, &gold);
			ff_draw_text(font_index, line_height, vx0, vy0, scale,
				s_ff_skull_hud_defs[active_round_skull].desc, bx + 10.0f, bx + bw - 10.0f, sby + 20.0f,
				0.48f, _ff_text_center, &white);
		}
	}
	/* Wave / Boss / Skull / Ordnance announcement banner */
	else if (ff_state.banner_timer_ticks > 0 && ff_state.banner_type != _ff_banner_none)
	{
		char banner_title[64];
		char banner_sub[64];
		real bw = 280.0f;
		real bh = 38.0f;
		real bx = (vw / scale - bw) * 0.5f;
		real by = 52.0f;

		format_banner_strings(
			ff_state.banner_type,
			ff_state.banner_data,
			banner_title, sizeof(banner_title),
			banner_sub, sizeof(banner_sub));

		if (banner_title[0] != '\0')
		{
			boolean is_skull_b = (ff_state.banner_type == _ff_banner_skull_activated);
			pixel32 edge_c = is_skull_b && ff_state.banner_data >= 0 && ff_state.banner_data < NUMBER_OF_FIREFIGHT_SKULLS
				? s_ff_skull_hud_defs[ff_state.banner_data].badge_color
				: FF_HUD_PANEL_EDGE;

			ff_draw_box(vx0, vy0, scale, bx, by, bx + bw, by + bh, 19.0f, is_skull_b ? FF_HUD_WARN_FILL : FF_HUD_PANEL_FILL, edge_c);
			if (is_skull_b)
			{
				draw_hud_mini_skull_icon(vx0, vy0, scale, bx + 16.0f, by + 10.0f, 5.5f, 0xFFF2ECE0, edge_c);
				draw_hud_mini_skull_icon(vx0, vy0, scale, bx + bw - 16.0f, by + 10.0f, 5.5f, 0xFFF2ECE0, edge_c);
			}
			ff_draw_text(font_index, line_height, vx0, vy0, scale,
				banner_title, bx + 8.0f, bx + bw - 8.0f, by + 4.0f,
				0.68f, _ff_text_center, &gold);
			if (banner_sub[0] != '\0')
			{
				ff_draw_text(font_index, line_height, vx0, vy0, scale,
					banner_sub, bx + 8.0f, bx + bw - 8.0f, by + 23.0f,
					0.51f, _ff_text_center, &cyan);
			}
		}
	}

	/* Generator defense status bars */
	draw_generator_bars(font_index, line_height, vx0, vy0, scale);

	/* Straggler and resupply world-to-screen navpoints */
	if (ff_state.straggler_navpoints_active && ff_state.enemies_alive > 0 && ff_state.enemies_alive <= FIREFIGHT_STRAGGLER_THRESHOLD)
	{
		static long s_red_arrow_scenario = NONE;
		static short s_red_arrow_cached = NONE;
		static struct
		{
			long scenario_index;
			long unit_index;
			long tick_bucket;
			short local_player_index;
			short waypoint_type;
		} s_straggler_los_cache[FIREFIGHT_MAX_TRACKED_ENEMIES];
		short local_player_index = render.local_player_index;
		short red_arrow_index;
		long tick_bucket = game_time_get() / 3L;
		short i;

		if (s_red_arrow_scenario != global_scenario_index)
		{
			s_red_arrow_scenario = global_scenario_index;
			s_red_arrow_cached = find_nav_point("target_red");
			if (s_red_arrow_cached == NONE)
				s_red_arrow_cached = find_nav_point("default_red");
			csmemset(s_straggler_los_cache, 0, sizeof(s_straggler_los_cache));
			for (i = 0; i < FIREFIGHT_MAX_TRACKED_ENEMIES; i++)
				s_straggler_los_cache[i].unit_index = NONE;
		}
		red_arrow_index = s_red_arrow_cached;
		if (red_arrow_index == NONE && hud_globals && hud_globals->waypoint.arrows.count > 0)
			red_arrow_index = (hud_globals->waypoint.arrows.count > 1) ? 1 : 0;

		for (i = 0; i < FIREFIGHT_MAX_TRACKED_ENEMIES; i++)
		{
			long unit_index = ff_state.tracked_enemy_units[i];
			struct unit_datum *unit;
			real_point3d nav_pos;

			if (unit_index == NONE)
				continue;
			unit = (struct unit_datum *)object_try_and_get_and_verify_type(unit_index, _object_mask_unit);
			if (!unit || unit->object.body_vitality <= 0.0f || TEST_FLAG(unit->object.damage_flags, _object_dead_bit))
				continue;

			nav_pos = unit->object.bounding_sphere_center;
			render_interpolation_object_point(unit_index, &nav_pos);
			nav_pos.z += unit->object.bounding_sphere_radius * 0.65f + 0.15f;

			if (local_player_index != NONE && red_arrow_index != NONE)
			{
				short waypoint_type;
				if (s_straggler_los_cache[i].scenario_index == global_scenario_index &&
					s_straggler_los_cache[i].unit_index == unit_index &&
					s_straggler_los_cache[i].local_player_index == local_player_index &&
					s_straggler_los_cache[i].tick_bucket == tick_bucket)
				{
					waypoint_type = s_straggler_los_cache[i].waypoint_type;
				}
				else
				{
					waypoint_type = hud_get_nav_point_render_type(
						local_player_index,
						&render.camera.position,
						&nav_pos,
						unit_index);
					s_straggler_los_cache[i].scenario_index = global_scenario_index;
					s_straggler_los_cache[i].unit_index = unit_index;
					s_straggler_los_cache[i].local_player_index = local_player_index;
					s_straggler_los_cache[i].tick_bucket = tick_bucket;
					s_straggler_los_cache[i].waypoint_type = waypoint_type;
				}
				custom_render_nav_point(
					local_player_index,
					&nav_pos,
					red_arrow_index,
					waypoint_type);
			}
			else
			{
				draw_world_navpoint(
					font_index, line_height, scale,
					&nav_pos, "HOSTILE", FF_HUD_WARN_EDGE, &red, FALSE);
			}
		}
		if (network_game_distributed_client() && ff_state.client_straggler_count > 0)
		{
			short si;
			for (si = 0; si < ff_state.client_straggler_count && si < FIREFIGHT_STRAGGLER_THRESHOLD; si++)
			{
				real_point3d sp = ff_state.client_straggler_pos[si];
				sp.z += 0.9f;
				draw_world_navpoint(
					font_index, line_height, scale,
					&sp, "HOSTILE", FF_HUD_WARN_EDGE, &red, FALSE);
			}
		}
	}

	/* 3D HVT boss navpoint */
	if (ff_state.hvt_active && ff_state.hvt_world_pos_valid)
	{
		real_point3d hp = ff_state.hvt_world_pos;
		hp.z += 1.4f;
		draw_world_navpoint(
			font_index, line_height, scale,
			&hp, "HVT", FF_HUD_WARN_EDGE, &gold, FALSE);
	}

	if (ff_state.ordnance_navpoint_ticks > 0)
	{
		real_point3d ord_pos = ff_state.last_ordnance_position;
		ord_pos.z += 0.4f;
		draw_world_navpoint(
			font_index, line_height, scale,
			&ord_pos,
			ff_state.last_ordnance_is_heavy ? "HEAVY ORDNANCE" : "ORDNANCE",
			0xE040E070, &green, TRUE);
	}

	/* Kill-streak combo pill and decay strip */
	if (ff_state.combo_timer_ticks > 0 && ff_state.combo_multiplier > 1.01f)
	{
		real cx0 = panel_x + panel_w + 6.0f;
		real cy0 = panel_y + panel_h - 24.0f;
		real cw = 96.0f;
		real ch = 24.0f;
		real frac = PIN((real)ff_state.combo_timer_ticks / (real)(6 * TICKS_PER_SECOND), 0.0f, 1.0f);
		char cstr[32];

		ff_draw_box(vx0, vy0, scale, cx0, cy0, cx0 + cw, cy0 + ch, 0.0f, FF_HUD_PANEL_FILL, FF_HUD_PANEL_EDGE);
		snprintf(cstr, sizeof(cstr), "COMBO x%.1f", (double)ff_state.combo_multiplier);
		ff_draw_text(font_index, line_height, vx0, vy0, scale,
			cstr, cx0 + 4.0f, cx0 + cw - 4.0f, cy0 + 2.5f,
			0.50f, _ff_text_center, &gold);
		ff_draw_quad(vx0, vy0, scale, cx0 + 5.0f, cy0 + ch - 6.0f, cx0 + cw - 5.0f, cy0 + ch - 3.0f, FF_HUD_BAR_BG);
		ff_draw_quad(vx0, vy0, scale, cx0 + 5.0f, cy0 + ch - 6.0f, cx0 + 5.0f + (cw - 10.0f) * frac, cy0 + ch - 3.0f, FF_HUD_SHIELD_BAR);
	}

	/* Active wave twist badge */
	if (ff_state.active_wave_twist != _ff_twist_none)
	{
		real tx0 = panel_x;
		real ty0 = panel_y - 34.0f;
		real tw = panel_w;
		real th = 15.0f;
		char tstr[48];

		ff_draw_box(vx0, vy0, scale, tx0, ty0, tx0 + tw, ty0 + th, 0.0f, FF_HUD_PANEL_FILL, FF_HUD_PANEL_EDGE);
		snprintf(tstr, sizeof(tstr), "TWIST: %s", firefight_wave_twist_name(ff_state.active_wave_twist));
		ff_draw_text(font_index, line_height, vx0, vy0, scale,
			tstr, tx0 + 4.0f, tx0 + tw - 4.0f, ty0 + 1.5f,
			0.45f, _ff_text_center, &cyan);
	}

	/* HVT boss health and shield bar */
	if (ff_state.hvt_active)
	{
		real hw = 220.0f;
		real hh = 28.0f;
		real hx0 = (vw / scale - hw) * 0.5f;
		real hy0 = 14.0f;
		real bar_x0 = hx0 + 8.0f;
		real bar_w = hw - 16.0f;
		char boss_title[64];

		ff_draw_box(vx0, vy0, scale, hx0, hy0, hx0 + hw, hy0 + hh, 0.0f, FF_HUD_WARN_FILL, FF_HUD_PANEL_EDGE);
		snprintf(boss_title, sizeof(boss_title), "HVT: %s", firefight_hvt_title_name(ff_state.hvt_title_id));
		ff_draw_text(font_index, line_height, vx0, vy0, scale,
			boss_title, hx0 + 6.0f, hx0 + hw - 6.0f, hy0 + 2.5f,
			0.50f, _ff_text_center, &gold);

		ff_draw_quad(vx0, vy0, scale, bar_x0, hy0 + 16.0f, bar_x0 + bar_w, hy0 + 23.0f, FF_HUD_BAR_BG);
		ff_draw_quad(vx0, vy0, scale, bar_x0, hy0 + 16.0f, bar_x0 + bar_w * PIN(ff_state.hvt_hp_frac, 0.0f, 1.0f), hy0 + 19.5f, 0xFFFF4444);
		ff_draw_quad(vx0, vy0, scale, bar_x0, hy0 + 19.5f, bar_x0 + bar_w * PIN(ff_state.hvt_shd_frac, 0.0f, 1.0f), hy0 + 23.0f, FF_HUD_SHIELD_BAR);
	}

	/* Firefight KOTH hill progress bar and navpoint */
	if (ff_state.koth_active)
	{
		real kx0 = 14.0f;
		real ky0 = 106.0f + (real)ff_state.generator_count * 28.0f;
		real kw = 136.0f;
		real kh = 24.0f;
		real kfrac = (ff_state.koth_target_ticks > 0) ?
			PIN((real)ff_state.koth_progress_ticks / (real)ff_state.koth_target_ticks, 0.0f, 1.0f) : 0.0f;
		char klbl[32], kpct[16];
		real_point3d nav_hill = ff_state.koth_hill_pos;

		ff_draw_box(vx0, vy0, scale, kx0, ky0, kx0 + kw, ky0 + kh, 0.0f,
			ff_state.koth_contested ? FF_HUD_WARN_FILL : FF_HUD_PANEL_FILL,
			ff_state.koth_contested ? FF_HUD_WARN_EDGE : FF_HUD_PANEL_EDGE);
		snprintf(klbl, sizeof(klbl), ff_state.koth_contested ? "HILL %d CONTESTED" : "HILL %d", (int)ff_state.koth_hill_index + 1);
		snprintf(kpct, sizeof(kpct), "%d%%", (int)(kfrac * 100.0f + 0.5f));
		ff_draw_text(font_index, line_height, vx0, vy0, scale, klbl, kx0 + 6.0f, kx0 + 96.0f, ky0 + 3.0f, 0.48f, _ff_text_left, ff_state.koth_contested ? &red : &gold);
		ff_draw_text(font_index, line_height, vx0, vy0, scale, kpct, kx0 + 98.0f, kx0 + kw - 6.0f, ky0 + 3.0f, 0.48f, _ff_text_right, &white);

		ff_draw_quad(vx0, vy0, scale, kx0 + 6.0f, ky0 + 15.0f, kx0 + kw - 6.0f, ky0 + 20.0f, FF_HUD_BAR_BG);
		ff_draw_quad(vx0, vy0, scale, kx0 + 6.0f, ky0 + 15.0f, kx0 + 6.0f + (kw - 12.0f) * kfrac, ky0 + 20.0f, FF_HUD_SHIELD_BAR);

		nav_hill.z += 1.2f;
		draw_world_navpoint(
			font_index, line_height, scale,
			&nav_hill,
			ff_state.koth_contested ? "HILL [CONTESTED]" : "KOTH HILL",
			ff_state.koth_contested ? FF_HUD_WARN_EDGE : FF_HUD_PANEL_EDGE,
			ff_state.koth_contested ? &red : &gold,
			TRUE);
	}

	/* Requisition credits badge and non-pausing REQ terminal overlay */
	{
		struct game_variant_options const *opts = game_variant_options_get();
		short cur_lp = (render.local_player_index >= 0 && render.local_player_index < MAXIMUM_NUMBER_OF_LOCAL_PLAYERS) ?
			render.local_player_index : 0;
		long local_p = local_player_get_player_index(cur_lp);
		struct player_datum *local_lp = (local_p != NONE) ? player_try_and_get(local_p) : NULL;
		short p_slot = (local_p != NONE) ? (short)DATUM_INDEX_TO_ABSOLUTE_INDEX(local_p) : NONE;
		real vwidth = vw / scale;
		boolean banner_vis = (prep_phase && ff_state.phase_timer_ticks > 0) ||
			(ff_state.banner_timer_ticks > 0 && ff_state.banner_type != _ff_banner_none);
		real side_y_base = (vwidth < 760.0f && banner_vis) ? 134.0f : 82.0f;
		boolean hud_input_allowed = !ui_widgets_active() && !console_is_active() &&
			!network_chat_is_text_typing() && !faber_social_is_typing() &&
			!faber_guide_is_open() && !ui_live_editor_active() && !network_replay_playing();
		unsigned short raw_pad = platform_raw_gamepad_buttons(cur_lp);
		boolean pd_up = (raw_pad & 0x01) != 0;
		boolean pd_dn = (raw_pad & 0x02) != 0;
		boolean pd_lt = (raw_pad & 0x04) != 0 || (raw_pad & 0x80) != 0;
		boolean pd_rt = (raw_pad & 0x08) != 0 || (raw_pad & 0x40) != 0;
		boolean pd_a = (raw_pad & 0x10) != 0;
		boolean pd_b = (raw_pad & 0x20) != 0;

		s_req_last_local_p = local_p;
		s_req_rect_valid = FALSE;

		if (ui_widgets_active() || game_engine_showing_postgame() || cinematic_in_progress() ||
			(local_lp && local_lp->unit_index == NONE) ||
			(local_lp && local_lp->unit_index != NONE && (!unit_try_and_get(local_lp->unit_index) ||
				TEST_FLAG(unit_try_and_get(local_lp->unit_index)->object.damage_flags, _object_dead_bit))))
		{
			ff_state.req_menu_open = FALSE;
			ff_state.director_cam_active = FALSE;
		}
		if (!ff_state.req_menu_open)
		{
			s_req_pad_prev[cur_lp][0] = pd_up;
			s_req_pad_prev[cur_lp][1] = pd_dn;
			s_req_pad_prev[cur_lp][2] = pd_lt;
			s_req_pad_prev[cur_lp][3] = pd_rt;
			s_req_pad_prev[cur_lp][4] = pd_a;
			s_req_pad_prev[cur_lp][5] = pd_b;
		}

		/* Downed / Revive HUD & 3D teammate navpoints */
		if (opts && opts->firefight_revive_enabled && player_data)
		{
			struct data_iterator dit;
			struct player_datum *dp;
			data_iterator_new(&dit, player_data);
			while ((dp = (struct player_datum *)data_iterator_next(&dit)) != NULL)
			{
				short ds = (short)DATUM_INDEX_TO_ABSOLUTE_INDEX(dit.datum_index);
				struct unit_datum *du;
				if (ds < 0 || ds >= HALO_PORT_MAXIMUM_NETWORK_PLAYERS || ff_state.downed_ticks[ds] <= 0)
					continue;
				if (!local_lp || dp->quit_out_of_game || dp->team_index != local_lp->team_index)
					continue;
				du = (dp->unit_index != NONE) ? unit_try_and_get(dp->unit_index) : NULL;
				if (dit.datum_index != local_p && du && !TEST_FLAG(du->object.damage_flags, _object_dead_bit))
				{
					real_point3d dpos;
					object_get_origin(dp->unit_index, &dpos);
					dpos.z += 1.0f;
					draw_world_navpoint(font_index, line_height, scale, &dpos, "REVIVE [HOLD E]", FF_HUD_WARN_EDGE, &red, TRUE);
				}
			}
			if (p_slot >= 0 && p_slot < HALO_PORT_MAXIMUM_NETWORK_PLAYERS && ff_state.downed_ticks[p_slot] > 0)
			{
				real dw_b = 200.0f;
				real dh_b = 30.0f;
				real dx_b = (vwidth - dw_b) * 0.5f;
				real dy_b = 340.0f;
				real bleed_f = PIN((real)ff_state.downed_ticks[p_slot] / (real)(20 * TICKS_PER_SECOND), 0.0f, 1.0f);
				real rev_f = PIN((real)ff_state.revive_progress_ticks[p_slot] / (real)(3 * TICKS_PER_SECOND), 0.0f, 1.0f);
				char db[48];
				ff_draw_box(vx0, vy0, scale, dx_b, dy_b, dx_b + dw_b, dy_b + dh_b, 0.0f, FF_HUD_WARN_FILL, FF_HUD_WARN_EDGE);
				snprintf(db, sizeof(db), rev_f > 0.01f ? "BEING REVIVED..." : "DOWNED - BLEEDOUT %ds",
					(int)((ff_state.downed_ticks[p_slot] + TICKS_PER_SECOND - 1) / TICKS_PER_SECOND));
				ff_draw_text(font_index, line_height, vx0, vy0, scale, db, dx_b + 6.0f, dx_b + dw_b - 6.0f, dy_b + 3.0f, 0.50f, _ff_text_center, &white);
				ff_draw_quad(vx0, vy0, scale, dx_b + 8.0f, dy_b + 19.0f, dx_b + dw_b - 8.0f, dy_b + 24.0f, FF_HUD_BAR_BG);
				ff_draw_quad(vx0, vy0, scale, dx_b + 8.0f, dy_b + 19.0f, dx_b + 8.0f + (dw_b - 16.0f) * (rev_f > 0.01f ? rev_f : bleed_f), dy_b + 24.0f, rev_f > 0.01f ? 0xFF40E070 : 0xFFFF4444);
			}
		}

		if (opts && opts->firefight_submode == _ff_submode_requisition)
		{
			boolean near_req_pad = FALSE;
			long credits = (p_slot >= 0 && p_slot < HALO_PORT_MAXIMUM_NETWORK_PLAYERS) ?
				ff_state.req_credits[p_slot] : 0;
			real rx0 = vwidth - 208.0f;
			real ry0 = side_y_base;
			real rw = 164.0f;
			real rh = 20.0f;
			char rbuf[64];

			if (local_p != NONE)
			{
				struct player_datum *lp = player_try_and_get(local_p);
				if (lp && lp->unit_index != NONE)
				{
					float xyz[48], rads[16];
					unsigned char chans[16];
					int n_pads = forge_ff_get_zone_markers(12, xyz, rads, chans, 16);
					if (n_pads > 0)
					{
						real_point3d ppos;
						int pi;
						object_get_origin(lp->unit_index, &ppos);
						for (pi = 0; pi < n_pads; pi++)
						{
							real_point3d mp;
							mp.x = xyz[pi * 3]; mp.y = xyz[pi * 3 + 1]; mp.z = xyz[pi * 3 + 2];
							if (distance3d(&ppos, &mp) <= (rads[pi] >= 1.5f ? rads[pi] : 4.5f))
							{
								near_req_pad = TRUE;
								break;
							}
						}
					}
				}
			}

			if (hud_input_allowed)
			{
				if (ff_hud_key_edge(0, _key_b) || (near_req_pad && ff_hud_key_edge(1, _key_e)))
				{
					ff_state.req_menu_open = !ff_state.req_menu_open;
				}
				if (ff_state.req_menu_open && ff_hud_key_edge(2, _key_escape))
				{
					ff_state.req_menu_open = FALSE;
					s_ff_esc_close_ms = system_milliseconds();
				}
			}
			else
			{
				ff_hud_sync_req_keys();
			}

			ff_draw_box(vx0, vy0, scale, rx0, ry0, rx0 + rw, ry0 + rh, 0.0f, FF_HUD_PANEL_FILL, FF_HUD_PANEL_EDGE);
			snprintf(rbuf, sizeof(rbuf), "REQ: %ld CR  %s", credits, near_req_pad ? "[E/B] REQ" : "[B] OPEN");
			ff_draw_text(font_index, line_height, vx0, vy0, scale,
				rbuf, rx0 + 6.0f, rx0 + rw - 6.0f, ry0 + 3.0f, 0.48f, _ff_text_center, &gold);

			if (ff_state.req_menu_open)
			{
				static char const *const tab_names[4] = { "WEAPONS", "GEAR", "VEHICLES", "STRIKES" };
				short item_cnt;
				short scroll_top = 0;
				short ti, vis;
				real ox0 = vwidth - 276.0f;
				real oy0 = side_y_base + 24.0f;
				real ow = 232.0f;
				real oh = 186.0f;
				char hdr[64];
				boolean pad_buy = FALSE;

				{
					real fb_h = (real)(render.camera.window_bounds.y1 - render.camera.window_bounds.y0);
					real full_scale = (fb_h > 0.0f) ? (fb_h / 480.0f) : 1.0f;
					s_req_rect_valid = TRUE;
					s_req_ox0 = ox0;
					s_req_oy0 = oy0;
					s_req_ow = ow;
					s_req_oh = oh;
					s_req_vp_x0 = (real)render.camera.viewport_bounds.x0 / full_scale;
					s_req_vp_y0 = (real)render.camera.viewport_bounds.y0 / full_scale;
					s_req_scale = (full_scale > 0.0f) ? (scale / full_scale) : 1.0f;
				}

				if (hud_input_allowed)
				{
					if (ff_hud_key_edge(3, _key_q) || ff_hud_key_edge(4, _key_right_arrow))
					{
						ff_state.req_menu_tab = (short)((ff_state.req_menu_tab + 1) % 4);
						ff_state.req_menu_cursor = 0;
					}
					if (ff_hud_key_edge(5, _key_left_arrow))
					{
						ff_state.req_menu_tab = (short)((ff_state.req_menu_tab + 3) % 4);
						ff_state.req_menu_cursor = 0;
					}
					{
						if (pd_lt && !s_req_pad_prev[cur_lp][2]) { ff_state.req_menu_tab = (short)((ff_state.req_menu_tab + 3) % 4); ff_state.req_menu_cursor = 0; }
						if (pd_rt && !s_req_pad_prev[cur_lp][3]) { ff_state.req_menu_tab = (short)((ff_state.req_menu_tab + 1) % 4); ff_state.req_menu_cursor = 0; }
						if (pd_b && !s_req_pad_prev[cur_lp][5])
						{
							ff_state.req_menu_open = FALSE;
							s_ff_esc_close_ms = system_milliseconds();
							pad_buy = FALSE;
						}
						else if (pd_a && !s_req_pad_prev[cur_lp][4])
						{
							pad_buy = TRUE;
						}
						s_req_pad_prev[cur_lp][2] = pd_lt; s_req_pad_prev[cur_lp][3] = pd_rt;
						s_req_pad_prev[cur_lp][4] = pd_a; s_req_pad_prev[cur_lp][5] = pd_b;
						if (item_cnt = firefight_req_tab_item_count(ff_state.req_menu_tab), item_cnt > 0)
						{
							if (pd_up && !s_req_pad_prev[cur_lp][0]) ff_state.req_menu_cursor = (short)((ff_state.req_menu_cursor + item_cnt - 1) % item_cnt);
							if (pd_dn && !s_req_pad_prev[cur_lp][1]) ff_state.req_menu_cursor = (short)((ff_state.req_menu_cursor + 1) % item_cnt);
						}
						s_req_pad_prev[cur_lp][0] = pd_up; s_req_pad_prev[cur_lp][1] = pd_dn;
					}
				}

				item_cnt = firefight_req_tab_item_count(ff_state.req_menu_tab);
				if (item_cnt > 0)
				{
					if (hud_input_allowed)
					{
						if (ff_hud_key_edge(6, _key_up_arrow))
							ff_state.req_menu_cursor = (short)((ff_state.req_menu_cursor + item_cnt - 1) % item_cnt);
						if (ff_hud_key_edge(7, _key_down_arrow))
							ff_state.req_menu_cursor = (short)((ff_state.req_menu_cursor + 1) % item_cnt);
					}
					ff_state.req_menu_cursor = (short)PIN(ff_state.req_menu_cursor, 0, item_cnt - 1);
					scroll_top = (ff_state.req_menu_cursor >= 8) ? (short)(ff_state.req_menu_cursor - 7) : 0;
				}

				if (hud_input_allowed && ff_state.req_menu_open)
				{
					short buy_idx = -1;
					short ki;
					if (ff_hud_key_edge(8, _key_return) || pad_buy)
						buy_idx = ff_state.req_menu_cursor;
					for (ki = 0; ki < 8; ki++)
					{
						short mapped_idx = (short)(scroll_top + ki);
						if (ff_hud_key_edge((short)(9 + ki), (short)(_key_1 + ki)) && mapped_idx < item_cnt)
							buy_idx = mapped_idx;
					}
					if (buy_idx >= 0)
					{
						if (game_connection() == _game_connection_network_client)
						{
							char cmd[40];
							snprintf(cmd, sizeof(cmd), "!FFREQ:%d:%d:%d", (int)p_slot, (int)ff_state.req_menu_tab, (int)buy_idx);
							firefight_network_send_client_command_for_player(local_p, cmd);
						}
						else if (local_p != NONE)
						{
							firefight_handle_req_purchase(local_p, ff_state.req_menu_tab, buy_idx);
						}
					}
				}

				ff_draw_box(vx0, vy0, scale, ox0, oy0, ox0 + ow, oy0 + oh, 18.0f, FF_HUD_PANEL_FILL, FF_HUD_PANEL_EDGE);
				if (item_cnt > 8)
					snprintf(hdr, sizeof(hdr), "REQ (%d/%d)  |  %ld CR", (int)ff_state.req_menu_cursor + 1, (int)item_cnt, credits);
				else
					snprintf(hdr, sizeof(hdr), "REQ STATION  |  %ld CR", credits);
				ff_draw_text(font_index, line_height, vx0, vy0, scale,
					hdr, ox0 + 8.0f, ox0 + ow - 8.0f, oy0 + 3.0f, 0.50f, _ff_text_left, &gold);

				for (ti = 0; ti < 4; ti++)
				{
					real tw_tab = (ow - 16.0f) * 0.25f;
					real tx_t = ox0 + 8.0f + (real)ti * tw_tab;
					boolean sel_tab = (ti == ff_state.req_menu_tab);
					ff_draw_quad(vx0, vy0, scale, tx_t, oy0 + 21.0f, tx_t + tw_tab - 2.0f, oy0 + 35.0f,
						sel_tab ? FF_HUD_PANEL_EDGE : FF_HUD_BAR_BG);
					ff_draw_text(font_index, line_height, vx0, vy0, scale,
						tab_names[ti], tx_t + 2.0f, tx_t + tw_tab - 4.0f, oy0 + 22.5f,
						0.40f, _ff_text_center, sel_tab ? &white : &cyan);
				}

				for (vis = 0; vis < 8 && (scroll_top + vis) < item_cnt; vis++)
				{
					short ii = (short)(scroll_top + vis);
					char iname[40], ilabel[56], icost[20];
					long cost = 0;
					real ry_i = oy0 + 40.0f + (real)vis * 16.0f;
					boolean sel_i = (ii == ff_state.req_menu_cursor);
					boolean can_afford;

					if (!firefight_req_get_item_info(ff_state.req_menu_tab, ii, iname, sizeof(iname), &cost))
						continue;
					can_afford = (credits >= cost);
					if (sel_i)
					{
						pixel32 hi_c = (FF_HUD_PANEL_EDGE & 0x00FFFFFFUL) | 0x60000000UL;
						ff_draw_quad(vx0, vy0, scale, ox0 + 6.0f, ry_i, ox0 + ow - 6.0f, ry_i + 14.0f, hi_c);
					}
					snprintf(ilabel, sizeof(ilabel), "%s%d. %.26s", sel_i ? "> " : "", (int)vis + 1, iname);
					snprintf(icost, sizeof(icost), "%ld", cost);
					ff_draw_text(font_index, line_height, vx0, vy0, scale,
						ilabel, ox0 + 10.0f, ox0 + ow - 56.0f, ry_i + 1.5f,
						0.43f, _ff_text_left, can_afford ? &white : &red);
					ff_draw_text(font_index, line_height, vx0, vy0, scale,
						icost, ox0 + ow - 54.0f, ox0 + ow - 10.0f, ry_i + 1.5f,
						0.43f, _ff_text_right, can_afford ? &gold : &red);
				}

				ff_draw_text(font_index, line_height, vx0, vy0, scale,
					"[Q/L/R] TAB  [UP/DN/1-8] BUY  [B] CLOSE",
					ox0 + 6.0f, ox0 + ow - 6.0f, oy0 + oh - 15.0f,
					0.39f, _ff_text_center, &cyan);
			}
		}

		/* Escalation ladder tier progress pill */
		if (opts && opts->firefight_submode == _ff_submode_escalation &&
			p_slot >= 0 && p_slot < HALO_PORT_MAXIMUM_NETWORK_PLAYERS)
		{
			short tier = (short)PIN(ff_state.esc_tier[p_slot], 0, 13);
			short cur_k = ff_state.esc_tier_kills[p_slot];
			short req_k = firefight_escalation_required_kills();
			real efrac = (req_k > 0) ? PIN((real)cur_k / (real)req_k, 0.0f, 1.0f) : 0.0f;
			real ex0 = vwidth - 236.0f;
			real ey0 = side_y_base;
			real ew = 192.0f;
			real eh = 28.0f;
			char wname[40], ebuf[64], kbuf[16];

			firefight_escalation_get_weapon_name(tier, wname, sizeof(wname));
			ff_draw_box(vx0, vy0, scale, ex0, ey0, ex0 + ew, ey0 + eh, 0.0f, FF_HUD_PANEL_FILL, FF_HUD_PANEL_EDGE);
			snprintf(ebuf, sizeof(ebuf), "TIER %d/14: %.18s", (int)tier + 1, wname);
			snprintf(kbuf, sizeof(kbuf), "%d/%d", (int)cur_k, (int)req_k);
			ff_draw_text(font_index, line_height, vx0, vy0, scale,
				ebuf, ex0 + 6.0f, ex0 + ew - 38.0f, ey0 + 3.0f, 0.45f, _ff_text_left, &gold);
			ff_draw_text(font_index, line_height, vx0, vy0, scale,
				kbuf, ex0 + ew - 36.0f, ex0 + ew - 6.0f, ey0 + 3.0f, 0.45f, _ff_text_right, &white);
			ff_draw_quad(vx0, vy0, scale, ex0 + 6.0f, ey0 + 18.0f, ex0 + ew - 6.0f, ey0 + 23.0f, FF_HUD_BAR_BG);
			ff_draw_quad(vx0, vy0, scale, ex0 + 6.0f, ey0 + 18.0f, ex0 + 6.0f + (ew - 12.0f) * efrac, ey0 + 23.0f, FF_HUD_SHIELD_BAR);
		}

		/* Versus Raider/Defender HUD badge */
		if (opts && opts->firefight_submode == _ff_submode_versus)
		{
			struct player_datum *lp = (local_p != NONE) ? player_try_and_get(local_p) : NULL;
			boolean is_raider = (lp && lp->team_index == 1);
			real vx_b = vwidth - 220.0f;
			real vy_b = 82.0f;
			real vw_b = 176.0f;
			real vh_b = 22.0f;
			char vbuf[64];

			ff_draw_box(vx0, vy0, scale, vx_b, vy_b, vx_b + vw_b, vy_b + vh_b, 0.0f,
				is_raider ? FF_HUD_WARN_FILL : FF_HUD_PANEL_FILL,
				is_raider ? FF_HUD_WARN_EDGE : FF_HUD_PANEL_EDGE);
			if (ff_state.versus_raider_lives_remaining < 0)
			{
				snprintf(vbuf, sizeof(vbuf), "%s | RAIDER LIVES: INF",
					is_raider ? "RAIDER" : "SPARTAN");
			}
			else
			{
				snprintf(vbuf, sizeof(vbuf), "%s | RAIDER LIVES: %d",
					is_raider ? "RAIDER" : "SPARTAN",
					(int)ff_state.versus_raider_lives_remaining);
			}
			ff_draw_text(font_index, line_height, vx0, vy0, scale,
				vbuf, vx_b + 6.0f, vx_b + vw_b - 6.0f, vy_b + 4.0f,
				0.45f, _ff_text_center, is_raider ? &red : &cyan);
		}

		/* AI Director commander overlay */
		if (opts && opts->firefight_submode == _ff_submode_director)
		{
			struct player_datum *lp = (local_p != NONE) ? player_try_and_get(local_p) : NULL;
			short total_p = 0;
			boolean is_commander = (lp && lp->team_index == 1);
			if (player_data)
			{
				struct data_iterator pit;
				struct player_datum *pd;
				data_iterator_new(&pit, player_data);
				while ((pd = (struct player_datum *)data_iterator_next(&pit)) != NULL)
				{
					if (!pd->quit_out_of_game)
						total_p++;
				}
			}
			if (total_p <= 1)
				is_commander = TRUE;

			if (is_commander)
			{
				static boolean dir_prev_keys[8];
				static char const *const dir_labels[8] = {
					"[1] GRUNTS (40)", "[2] JACKALS (60)",
					"[3] ELITES (100)", "[4] HUNTERS (160)",
					"[5] LIGHT VEH (140)", "[6] HEAVY VEH (220)",
					"[7] HVT BOSS (260)", "[8] SKULL TRAP (120)"
				};
				static short const dir_costs[8] = { 40, 60, 100, 160, 140, 220, 260, 120 };
				real dx0 = vwidth - 296.0f;
				real dy0 = side_y_base;
				real dw = 252.0f;
				real dh = 132.0f;
				real frac_b = (ff_state.director_max_budget > 0) ?
					PIN((real)ff_state.director_budget / (real)ff_state.director_max_budget, 0.0f, 1.0f) : 0.0f;
				char dbuf[64];
				short di;
				real tx = render.camera.position.x + render.camera.forward.i * 16.0f;
				real ty = render.camera.position.y + render.camera.forward.j * 16.0f;
				real tz = render.camera.position.z + render.camera.forward.k * 16.0f;
				real_point3d aim_pt;
				int target_status = 0; /* 0=READY, 1=TOO_CLOSE, 2=EXCLUDED */

				/* [C] toggles overhead tactical camera */
				{
					boolean c_down = platform_halo_key_is_down(_key_c) != 0;
					if (hud_input_allowed && c_down && !s_dir_cam_prev_key)
					{
						ff_state.director_cam_active = !ff_state.director_cam_active;
						if (ff_state.director_cam_active)
						{
							ff_state.director_cam_pos = render.camera.position;
							ff_state.director_cam_pos.z += 18.0f;
							ff_state.director_cam_yaw = (real)atan2((double)render.camera.forward.j, (double)render.camera.forward.i);
							ff_state.director_cam_pitch = -0.85f;
						}
					}
					s_dir_cam_prev_key = c_down;
				}
				if (hud_input_allowed)
				{
					if (ff_state.director_cam_active)
					{
						real cy = (real)cos((double)ff_state.director_cam_yaw);
						real sy = (real)sin((double)ff_state.director_cam_yaw);
						real step = 0.55f;
						if (platform_halo_key_is_down(_key_w)) { ff_state.director_cam_pos.x += cy * step; ff_state.director_cam_pos.y += sy * step; }
						if (platform_halo_key_is_down(_key_s)) { ff_state.director_cam_pos.x -= cy * step; ff_state.director_cam_pos.y -= sy * step; }
						if (platform_halo_key_is_down(_key_a)) { ff_state.director_cam_pos.x -= sy * step; ff_state.director_cam_pos.y += cy * step; }
						if (platform_halo_key_is_down(_key_d)) { ff_state.director_cam_pos.x += sy * step; ff_state.director_cam_pos.y -= cy * step; }
						if (platform_halo_key_is_down(_key_e)) ff_state.director_cam_pos.z += 0.35f;
						if (platform_halo_key_is_down(_key_q)) ff_state.director_cam_pos.z -= 0.35f;
						if (platform_halo_key_is_down(_key_left_arrow)) ff_state.director_cam_yaw += 0.04f;
						if (platform_halo_key_is_down(_key_right_arrow)) ff_state.director_cam_yaw -= 0.04f;
						if (platform_halo_key_is_down(_key_up_arrow)) ff_state.director_cam_pitch = MIN(-0.20f, ff_state.director_cam_pitch + 0.025f);
						if (platform_halo_key_is_down(_key_down_arrow)) ff_state.director_cam_pitch = MAX(-1.45f, ff_state.director_cam_pitch - 0.025f);
						if (platform_halo_key_is_down(_key_escape))
						{
							ff_state.director_cam_active = FALSE;
							s_ff_esc_close_ms = system_milliseconds();
						}
					}
				}

				/* Raycast ground drop point */
				{
					struct collision_result cr;
					real_point3d rs = render.camera.position;
					real_vector3d rv;
					rv.i = render.camera.forward.i * 120.0f;
					rv.j = render.camera.forward.j * 120.0f;
					rv.k = render.camera.forward.k * 120.0f;
					if (collision_test_vector(FLAG(_collision_test_structure_bit) | FLAG(_collision_test_objects_scenery_bit) | FLAG(_collision_test_objects_machines_bit), &rs, &rv, NONE, &cr))
					{
						tx = cr.point.x;
						ty = cr.point.y;
						tz = cr.point.z;
					}
				}

				aim_pt.x = tx; aim_pt.y = ty; aim_pt.z = tz;
				ff_state.director_aim_pos = aim_pt;
				ff_state.director_aim_valid = TRUE;
				if (player_data)
				{
					struct data_iterator pit2;
					struct player_datum *pd2;
					data_iterator_new(&pit2, player_data);
					while ((pd2 = (struct player_datum *)data_iterator_next(&pit2)) != NULL)
					{
						if (!pd2->quit_out_of_game && pd2->team_index == 0 && pd2->unit_index != NONE)
						{
							struct unit_datum *u2 = (struct unit_datum *)object_try_and_get_and_verify_type(
								pd2->unit_index, _object_mask_unit);
							if (u2 && !TEST_FLAG(u2->object.damage_flags, _object_dead_bit))
							{
								real_point3d pp2;
								object_get_origin(pd2->unit_index, &pp2);
								if (distance3d(&pp2, &aim_pt) < 12.0f)
								{
									target_status = 1;
									break;
								}
							}
						}
					}
				}
				if (target_status == 0)
				{
					float xyz[96], rads[32];
					unsigned char chans[32];
					int n_ex = forge_ff_get_zone_markers(15, xyz, rads, chans, 32);
					int ei;
					for (ei = 0; ei < n_ex; ei++)
					{
						real_point3d ep;
						real r = (rads[ei] >= 1.5f) ? rads[ei] : 6.0f;
						ep.x = xyz[ei * 3]; ep.y = xyz[ei * 3 + 1]; ep.z = xyz[ei * 3 + 2];
						if (distance3d(&aim_pt, &ep) <= r)
						{
							target_status = 2;
							break;
						}
					}
				}

				for (di = 0; di < 8; di++)
				{
					boolean down = platform_halo_key_is_down((short)(_key_1 + di)) != 0;
					if (hud_input_allowed && down && !dir_prev_keys[di])
					{
						if (game_connection() == _game_connection_network_client)
						{
							char dcmd[64];
							snprintf(dcmd, sizeof(dcmd), "!FFDIR:%d:%.2f:%.2f:%.2f", (int)di, (double)tx, (double)ty, (double)tz);
							firefight_network_send_client_command_for_player(local_p, dcmd);
						}
						else
						{
							firefight_handle_director_command(di, tx, ty, tz);
						}
					}
					dir_prev_keys[di] = down;
				}

				if (ff_state.director_cam_active)
				{
					real_point3d rpt = aim_pt;
					rpt.z += 0.6f;
					draw_world_navpoint(font_index, line_height, scale, &rpt,
						target_status == 1 ? "TOO CLOSE" : (target_status == 2 ? "EXCLUDED" : "DROP HERE"),
						target_status == 0 ? 0xE040E070 : FF_HUD_WARN_EDGE,
						target_status == 0 ? &green : &red, FALSE);
				}

				ff_draw_box(vx0, vy0, scale, dx0, dy0, dx0 + dw, dy0 + dh, 18.0f, FF_HUD_PANEL_FILL, FF_HUD_PANEL_EDGE);
				if (ff_state.director_skull_trap_ticks > 0)
				{
					snprintf(dbuf, sizeof(dbuf), "AI DIRECTOR | %d CR | TRAP %ds",
						(int)ff_state.director_budget,
						(int)((ff_state.director_skull_trap_ticks + TICKS_PER_SECOND - 1) / TICKS_PER_SECOND));
				}
				else
				{
					snprintf(dbuf, sizeof(dbuf), "AI DIRECTOR | THREAT: %d / %d CR",
						(int)ff_state.director_budget, (int)ff_state.director_max_budget);
				}
				ff_draw_text(font_index, line_height, vx0, vy0, scale,
					dbuf, dx0 + 8.0f, dx0 + dw - 8.0f, dy0 + 3.0f, 0.46f, _ff_text_center, &gold);

				ff_draw_quad(vx0, vy0, scale, dx0 + 8.0f, dy0 + 19.0f, dx0 + dw - 8.0f, dy0 + 23.0f, FF_HUD_BAR_BG);
				ff_draw_quad(vx0, vy0, scale, dx0 + 8.0f, dy0 + 19.0f, dx0 + 8.0f + (dw - 16.0f) * frac_b, dy0 + 23.0f, FF_HUD_SHIELD_BAR);

				for (di = 0; di < 8; di++)
				{
					real col_x = dx0 + 8.0f + (real)(di % 2) * ((dw - 16.0f) * 0.5f);
					real row_y = dy0 + 28.0f + (real)(di / 2) * 16.0f;
					boolean afford = (ff_state.director_budget >= dir_costs[di]);
					ff_draw_text(font_index, line_height, vx0, vy0, scale,
						dir_labels[di], col_x, col_x + (dw - 20.0f) * 0.5f, row_y,
						0.39f, _ff_text_left, afford ? &white : &red);
				}

				ff_draw_text(font_index, line_height, vx0, vy0, scale,
					target_status == 1 ? "DROP: TOO CLOSE (<12 WU)  [C] CAM" :
					(target_status == 2 ? "DROP: EXCLUSION ZONE  [C] CAM" : "DROP: READY  [C] TACTICAL CAM"),
					dx0 + 8.0f, dx0 + dw - 8.0f, dy0 + dh - 17.0f,
					0.40f, _ff_text_center, target_status == 0 ? &green : &red);
			}
		}
	}
}

void firefight_hud_post_rasterize(void)
{
	faber_events_update();
	faber_social_update();
	if (game_in_progress())
		faber_social_draw(FALSE);
}

void firefight_format_scoreboard_title(
	wchar_t *title_string,
	long count,
	boolean postgame)
{
	char narrow[160];
	char time_str[24];
	long i;

	(void)postgame;
	if (!title_string || count <= 0)
		return;

	format_elapsed_time(ff_state.session_elapsed_ticks, time_str, sizeof(time_str));
	if (ff_state.shared_lives_remaining < 0)
	{
		snprintf(
			narrow,
			sizeof(narrow),
			"FIREFIGHT | SET %d RND %d WAVE %d | LIVES: INF | TIME: %s | SCORE: %ld",
			(int)ff_state.current_set,
			(int)ff_state.current_round,
			(int)ff_state.current_wave,
			time_str,
			firefight_team_total_score());
	}
	else
	{
		snprintf(
			narrow,
			sizeof(narrow),
			"FIREFIGHT | SET %d RND %d WAVE %d | LIVES: %d | TIME: %s | SCORE: %ld",
			(int)ff_state.current_set,
			(int)ff_state.current_round,
			(int)ff_state.current_wave,
			(int)ff_state.shared_lives_remaining,
			time_str,
			firefight_team_total_score());
	}

	for (i = 0; i < count - 1 && narrow[i]; i++)
		title_string[i] = (wchar_t)(unsigned char)narrow[i];
	title_string[i] = 0;
}

boolean firefight_hud_format_scoreboard_title(
	wchar_t *title_string,
	long count)
{
	if (!firefight_active() || !title_string || count <= 0)
		return FALSE;

	firefight_format_scoreboard_title(title_string, count, FALSE);
	return TRUE;
}

void firefight_format_postgame_summary(
	wchar_t *line1,
	wchar_t *line2,
	long count)
{
	struct firefight_map_record best;
	char const *map_name = (global_scenario_index != NONE) ? tag_get_name(global_scenario_index) : "map";
	char narrow1[160];
	char narrow2[160];
	char time_str[24];
	long i;

	format_elapsed_time(ff_state.session_elapsed_ticks, time_str, sizeof(time_str));
	snprintf(
		narrow1,
		sizeof(narrow1),
		"REACHED SET %d RND %d WAVE %d | TIME: %s | TEAM SCORE: %ld",
		(int)ff_state.current_set,
		(int)ff_state.current_round,
		(int)ff_state.current_wave,
		time_str,
		firefight_team_total_score());

	if (firefight_stats_get_map_record(map_name, 0, &best) && best.best_score > 0)
	{
		snprintf(
			narrow2,
			sizeof(narrow2),
			"PERSONAL BEST: %ld PTS (SET %d RND %d WAVE %d)",
			best.best_score,
			(int)best.best_set,
			(int)best.best_round,
			(int)best.best_wave);
	}
	else
	{
		snprintf(
			narrow2,
			sizeof(narrow2),
			"SKULL MULTIPLIER: %.2fx | VITALITY SCALE: %d%%",
			(double)firefight_score_multiplier_get(),
			(int)(firefight_set_vitality_scale_get() * 100.0f + 0.5f));
	}

	if (line1 && count > 0)
	{
		for (i = 0; i < count - 1 && narrow1[i]; i++)
			line1[i] = (wchar_t)(unsigned char)narrow1[i];
		line1[i] = 0;
	}
	if (line2 && count > 0)
	{
		for (i = 0; i < count - 1 && narrow2[i]; i++)
			line2[i] = (wchar_t)(unsigned char)narrow2[i];
		line2[i] = 0;
	}
}

void firefight_hud_draw_postgame_summary(
	void (*drawline_fn)(wchar_t const *string, long row_index, short justification))
{
	wchar_t line1[160];
	wchar_t line2[160];

	if (!drawline_fn)
		return;

	firefight_format_postgame_summary(line1, line2, 160);
	drawline_fn(line1, 4, 0);
	drawline_fn(line2, 5, 0);
}

/* ---------- MCC Rank Icons & Customizable Emblem Renderer ---------- */

static pixel32 ff_apply_alpha(pixel32 argb, real alpha)
{
	unsigned long a = (unsigned long)((argb >> 24) & 0xFF);
	a = (unsigned long)PIN((long)((real)a * PIN(alpha, 0.0f, 1.0f) + 0.5f), 0L, 255L);
	return (pixel32)((argb & 0x00FFFFFFUL) | (a << 24));
}

static pixel32 const s_halo_emblem_colors[18] =
{
	0xFFECECEC, /* 0: White */
	0xFF26262A, /* 1: Black */
	0xFFD62B2B, /* 2: Red */
	0xFF245EE0, /* 3: Blue */
	0xFF7E848C, /* 4: Gray */
	0xFFF0C829, /* 5: Yellow */
	0xFF33A63C, /* 6: Green */
	0xFFF278B0, /* 7: Pink */
	0xFF853CC4, /* 8: Purple */
	0xFF29D4E6, /* 9: Cyan */
	0xFF1F42A6, /* 10: Cobalt */
	0xFFF0801F, /* 11: Orange */
	0xFF1F968C, /* 12: Teal */
	0xFF5E8049, /* 13: Sage */
	0xFF754E30, /* 14: Brown */
	0xFFC7B080, /* 15: Tan */
	0xFF821C26, /* 16: Maroon */
	0xFFF0736B  /* 17: Salmon */
};

#define FF_ICON_TEX_DIM 32
#define FF_ICON_HI_DIM 128
#define FF_ICON_HI_MIPS 4
#define FF_ICON_GRID_DIM 16
#define FF_ICON_MAX_RECTS 128

struct ff_hw_icon_entry
{
	boolean valid;
	unsigned long long key;
	struct bitmap_data bitmap;
};

static struct ff_hw_icon_entry s_hw_icon_cache[128];
static int s_hw_icon_next = 0;

#define FF_NP_W 512
#define FF_NP_H 128
#define FF_NP_MIPS 4
#define FF_NP_HW_CACHE_SLOTS 32

static struct ff_hw_icon_entry s_hw_nameplate_cache[FF_NP_HW_CACHE_SLOTS];
static int s_hw_nameplate_next = 0;
static IDirect3DDevice8 *s_hw_cache_device = NULL;
static boolean s_ff_emblem_atlases_probed = FALSE;
static volatile long s_cosmetics_cache_dirty = 0;
static unsigned char *s_fg_atlas_rgba = NULL;
static unsigned long s_fg_atlas_w = 0;
static unsigned long s_fg_atlas_h = 0;
static unsigned char *s_bg_atlas_rgba = NULL;
static unsigned long s_bg_atlas_w = 0;
static unsigned long s_bg_atlas_h = 0;
static unsigned long s_np_miss_ms[FIREFIGHT_NAMEPLATE_MAX_ID + 1];

struct ff_cached_icon_rect
{
	unsigned char x0, y0, x1, y1;
	pixel32 col;
};

struct ff_cached_icon_mesh
{
	boolean valid;
	unsigned long long key;
	short rect_count;
	struct ff_cached_icon_rect rects[FF_ICON_MAX_RECTS];
};

static struct ff_cached_icon_mesh s_rank_mesh_cache[8];
static int s_rank_mesh_next = 0;
static struct ff_cached_icon_mesh s_emblem_mesh_cache[8];
static int s_emblem_mesh_next = 0;

void firefight_hud_invalidate_cosmetics_cache(void)
{
#if defined(__clang__) || defined(__GNUC__)
	__atomic_store_n(&s_cosmetics_cache_dirty, 1L, __ATOMIC_RELEASE);
#else
	s_cosmetics_cache_dirty = 1L;
#endif
}

static void ff_consume_cosmetics_invalidation(void)
{
	long dirty;
	int i;

#if defined(__clang__) || defined(__GNUC__)
	dirty = __atomic_exchange_n(&s_cosmetics_cache_dirty, 0L, __ATOMIC_ACQ_REL);
#else
	dirty = s_cosmetics_cache_dirty;
	s_cosmetics_cache_dirty = 0L;
#endif
	if (!dirty)
		return;

	/* Keep hardware_format textures intact so ff_draw_hw_* re-locks and reuses slots cleanly without leaking GPU memory. */
	for (i = 0; i < FF_NP_HW_CACHE_SLOTS; i++)
		s_hw_nameplate_cache[i].valid = FALSE;
	for (i = 0; i < 128; i++)
	{
		if (s_hw_icon_cache[i].key & 0x400000000000ULL)
			s_hw_icon_cache[i].valid = FALSE;
	}
	for (i = 0; i < 8; i++)
		s_emblem_mesh_cache[i].valid = FALSE;
	csmemset(s_np_miss_ms, 0, sizeof(s_np_miss_ms));
	if (s_fg_atlas_rgba)
	{
		free(s_fg_atlas_rgba);
		s_fg_atlas_rgba = NULL;
	}
	s_fg_atlas_w = 0;
	s_fg_atlas_h = 0;
	if (s_bg_atlas_rgba)
	{
		free(s_bg_atlas_rgba);
		s_bg_atlas_rgba = NULL;
	}
	s_bg_atlas_w = 0;
	s_bg_atlas_h = 0;
	s_ff_emblem_atlases_probed = FALSE;
}

static boolean ff_load_png_rgba_file(
	char const *path,
	unsigned char **out_rgba,
	unsigned long *out_w,
	unsigned long *out_h)
{
	FILE *fp;
	long sz;
	unsigned char *bytes;
	unsigned char *rgba;
	unsigned long pw = 0, ph = 0;

	if (!path || !path[0] || !out_rgba || !out_w || !out_h)
		return FALSE;
	*out_rgba = NULL;
	*out_w = 0;
	*out_h = 0;

	fp = platform_fopen_host(path, "rb");
	if (!fp)
		return FALSE;
	if (fseek(fp, 0, SEEK_END) != 0 || (sz = ftell(fp)) <= 8 || sz > (16L * 1024L * 1024L) ||
		fseek(fp, 0, SEEK_SET) != 0)
	{
		fclose(fp);
		return FALSE;
	}
	bytes = (unsigned char *)malloc((size_t)sz);
	if (!bytes)
	{
		fclose(fp);
		return FALSE;
	}
	if (fread(bytes, 1, (size_t)sz, fp) != (size_t)sz)
	{
		free(bytes);
		fclose(fp);
		return FALSE;
	}
	fclose(fp);

	rgba = hud_hires_decode_png_rgba(bytes, (unsigned long)sz, &pw, &ph);
	free(bytes);
	if (!rgba || pw == 0 || ph == 0)
	{
		if (rgba)
			free(rgba);
		return FALSE;
	}
	*out_rgba = rgba;
	*out_w = pw;
	*out_h = ph;
	return TRUE;
}

static void ff_ensure_emblem_atlases_loaded(void)
{
	char fg_path[512];
	char bg_path[512];
	char const *cos_dir;

	if (s_ff_emblem_atlases_probed)
		return;
	s_ff_emblem_atlases_probed = TRUE;
	fg_path[0] = '\0';
	bg_path[0] = '\0';
	cos_dir = getenv("HALO_FABER_COSMETICS_DIR");
	if (cos_dir && cos_dir[0])
	{
		snprintf(fg_path, sizeof(fg_path), "%s/emblems_fg_atlas.png", cos_dir);
		snprintf(bg_path, sizeof(bg_path), "%s/emblems_bg_atlas.png", cos_dir);
		if (fg_path[0])
			ff_load_png_rgba_file(fg_path, &s_fg_atlas_rgba, &s_fg_atlas_w, &s_fg_atlas_h);
		if (bg_path[0])
			ff_load_png_rgba_file(bg_path, &s_bg_atlas_rgba, &s_bg_atlas_w, &s_bg_atlas_h);
	}
	if ((!s_fg_atlas_rgba || !s_bg_atlas_rgba) &&
		!fl_loader_is_hub_managed() && fl_loader_is_ready() && fl_loader_is_signed_in())
	{
		fg_path[0] = '\0';
		bg_path[0] = '\0';
		fl_loader_get_emblem_atlases(fg_path, sizeof(fg_path), bg_path, sizeof(bg_path));
		if (!s_fg_atlas_rgba && fg_path[0])
			ff_load_png_rgba_file(fg_path, &s_fg_atlas_rgba, &s_fg_atlas_w, &s_fg_atlas_h);
		if (!s_bg_atlas_rgba && bg_path[0])
			ff_load_png_rgba_file(bg_path, &s_bg_atlas_rgba, &s_bg_atlas_w, &s_bg_atlas_h);
	}
}

static void ff_hw_validate_device(void)
{
	int i;
	if (s_hw_cache_device == global_d3d_device)
		return;
	s_hw_cache_device = global_d3d_device;
	for (i = 0; i < 128; i++)
	{
		s_hw_icon_cache[i].valid = FALSE;
		s_hw_icon_cache[i].bitmap.hardware_format = NULL;
	}
	for (i = 0; i < FF_NP_HW_CACHE_SLOTS; i++)
	{
		s_hw_nameplate_cache[i].valid = FALSE;
		s_hw_nameplate_cache[i].bitmap.hardware_format = NULL;
	}
}

static boolean ff_zlib_decompress(
	struct mcc_compressed_blob const *blob,
	unsigned char *out_buf,
	unsigned long out_cap)
{
	z_stream strm;
	int rc;

	if (!blob || !blob->data || blob->comp_size == 0 || !out_buf || out_cap < blob->raw_size)
		return FALSE;
	csmemset(&strm, 0, sizeof(strm));
	strm.next_in = (Bytef *)blob->data;
	strm.avail_in = (uInt)blob->comp_size;
	strm.next_out = (Bytef *)out_buf;
	strm.avail_out = (uInt)out_cap;
	if (inflateInit(&strm) != Z_OK)
		return FALSE;
	rc = inflate(&strm, Z_FINISH);
	inflateEnd(&strm);
	return (rc == Z_STREAM_END || (rc == Z_OK && strm.total_out == blob->raw_size));
}

static void ff_downsample_2x_rect(pixel32 const *src, int src_w, int src_h, pixel32 *dst)
{
	int dst_w = src_w >> 1;
	int dst_h = src_h >> 1;
	int y, x;

	for (y = 0; y < dst_h; y++)
	{
		for (x = 0; x < dst_w; x++)
		{
			pixel32 c00 = src[(y * 2) * src_w + (x * 2)];
			pixel32 c01 = src[(y * 2) * src_w + (x * 2 + 1)];
			pixel32 c10 = src[(y * 2 + 1) * src_w + (x * 2)];
			pixel32 c11 = src[(y * 2 + 1) * src_w + (x * 2 + 1)];
			unsigned long a00 = (c00 >> 24) & 0xFF;
			unsigned long a01 = (c01 >> 24) & 0xFF;
			unsigned long a10 = (c10 >> 24) & 0xFF;
			unsigned long a11 = (c11 >> 24) & 0xFF;
			unsigned long a_sum = a00 + a01 + a10 + a11;

			if (a_sum == 0)
			{
				dst[y * dst_w + x] = 0;
			}
			else
			{
				unsigned long r = (((c00 >> 16) & 0xFF) * a00 + ((c01 >> 16) & 0xFF) * a01 +
					((c10 >> 16) & 0xFF) * a10 + ((c11 >> 16) & 0xFF) * a11 + (a_sum >> 1)) / a_sum;
				unsigned long g = (((c00 >> 8) & 0xFF) * a00 + ((c01 >> 8) & 0xFF) * a01 +
					((c10 >> 8) & 0xFF) * a10 + ((c11 >> 8) & 0xFF) * a11 + (a_sum >> 1)) / a_sum;
				unsigned long b = ((c00 & 0xFF) * a00 + (c01 & 0xFF) * a01 +
					(c10 & 0xFF) * a10 + (c11 & 0xFF) * a11 + (a_sum >> 1)) / a_sum;
				unsigned long a = (a_sum + 2) >> 2;
				if (r > 255) r = 255;
				if (g > 255) g = 255;
				if (b > 255) b = 255;
				if (a > 255) a = 255;
				dst[y * dst_w + x] = (pixel32)((a << 24) | (r << 16) | (g << 8) | b);
			}
		}
	}
}

static void ff_downsample_2x(pixel32 const *src, int src_dim, pixel32 *dst)
{
	int dst_dim = src_dim >> 1;
	int y, x;

	for (y = 0; y < dst_dim; y++)
	{
		for (x = 0; x < dst_dim; x++)
		{
			pixel32 c00 = src[(y * 2) * src_dim + (x * 2)];
			pixel32 c01 = src[(y * 2) * src_dim + (x * 2 + 1)];
			pixel32 c10 = src[(y * 2 + 1) * src_dim + (x * 2)];
			pixel32 c11 = src[(y * 2 + 1) * src_dim + (x * 2 + 1)];
			unsigned long a00 = (c00 >> 24) & 0xFF;
			unsigned long a01 = (c01 >> 24) & 0xFF;
			unsigned long a10 = (c10 >> 24) & 0xFF;
			unsigned long a11 = (c11 >> 24) & 0xFF;
			unsigned long a_sum = a00 + a01 + a10 + a11;

			if (a_sum == 0)
			{
				dst[y * dst_dim + x] = 0;
			}
			else
			{
				unsigned long r = (((c00 >> 16) & 0xFF) * a00 + ((c01 >> 16) & 0xFF) * a01 +
					((c10 >> 16) & 0xFF) * a10 + ((c11 >> 16) & 0xFF) * a11 + (a_sum >> 1)) / a_sum;
				unsigned long g = (((c00 >> 8) & 0xFF) * a00 + ((c01 >> 8) & 0xFF) * a01 +
					((c10 >> 8) & 0xFF) * a10 + ((c11 >> 8) & 0xFF) * a11 + (a_sum >> 1)) / a_sum;
				unsigned long b = ((c00 & 0xFF) * a00 + (c01 & 0xFF) * a01 +
					(c10 & 0xFF) * a10 + (c11 & 0xFF) * a11 + (a_sum >> 1)) / a_sum;
				unsigned long a = (a_sum + 2) >> 2;
				if (r > 255) r = 255;
				if (g > 255) g = 255;
				if (b > 255) b = 255;
				if (a > 255) a = 255;
				dst[y * dst_dim + x] = (pixel32)((a << 24) | (r << 16) | (g << 8) | b);
			}
		}
	}
}

static long ff_color_dist_argb(pixel32 c1, pixel32 c2)
{
	long a1 = (long)((c1 >> 24) & 0xFF);
	long a2 = (long)((c2 >> 24) & 0xFF);
	long r1 = ((long)((c1 >> 16) & 0xFF) * a1) / 255;
	long g1 = ((long)((c1 >> 8) & 0xFF) * a1) / 255;
	long b1 = ((long)(c1 & 0xFF) * a1) / 255;
	long r2 = ((long)((c2 >> 16) & 0xFF) * a2) / 255;
	long g2 = ((long)((c2 >> 8) & 0xFF) * a2) / 255;
	long b2 = ((long)(c2 & 0xFF) * a2) / 255;
	long dr = r1 - r2, dg = g1 - g2, db = b1 - b2, da = a1 - a2;
	return dr * dr * 2 + dg * dg * 4 + db * db + da * da * 2;
}

static pixel32 ff_lerp_premul_argb(pixel32 c1, pixel32 c2, real t)
{
	real a1 = (real)((c1 >> 24) & 0xFF);
	real a2 = (real)((c2 >> 24) & 0xFF);
	real a = a1 + (a2 - a1) * t;
	long ai = (long)(a + 0.5f);
	real r1, g1, b1, r2, g2, b2;
	long r, g, b;

	if (ai <= 0)
		return 0;
	r1 = (real)((c1 >> 16) & 0xFF) * a1;
	g1 = (real)((c1 >> 8) & 0xFF) * a1;
	b1 = (real)(c1 & 0xFF) * a1;
	r2 = (real)((c2 >> 16) & 0xFF) * a2;
	g2 = (real)((c2 >> 8) & 0xFF) * a2;
	b2 = (real)(c2 & 0xFF) * a2;
	r = PIN((long)((r1 + (r2 - r1) * t) / a + 0.5f), 0L, 255L);
	g = PIN((long)((g1 + (g2 - g1) * t) / a + 0.5f), 0L, 255L);
	b = PIN((long)((b1 + (b2 - b1) * t) / a + 0.5f), 0L, 255L);
	ai = PIN(ai, 0L, 255L);
	return (pixel32)(((unsigned long)ai << 24) | ((unsigned long)r << 16) | ((unsigned long)g << 8) | (unsigned long)b);
}

static pixel32 ff_grid_get_clamped(pixel32 const *grid, int w, int h, int x, int y)
{
	if (x < 0) x = 0;
	else if (x >= w) x = w - 1;
	if (y < 0) y = 0;
	else if (y >= h) y = h - 1;
	return grid[y * w + x];
}

static void ff_xbr_2x(pixel32 const *src, int w, int h, pixel32 *dst)
{
	int out_w = w * 2;
	int y, x;

	for (y = 0; y < h; y++)
	{
		for (x = 0; x < w; x++)
		{
			pixel32 E = ff_grid_get_clamped(src, w, h, x, y);
			pixel32 B = ff_grid_get_clamped(src, w, h, x, y - 1);
			pixel32 D = ff_grid_get_clamped(src, w, h, x - 1, y);
			pixel32 F = ff_grid_get_clamped(src, w, h, x + 1, y);
			pixel32 H = ff_grid_get_clamped(src, w, h, x, y + 1);
			pixel32 A = ff_grid_get_clamped(src, w, h, x - 1, y - 1);
			pixel32 C = ff_grid_get_clamped(src, w, h, x + 1, y - 1);
			pixel32 G = ff_grid_get_clamped(src, w, h, x - 1, y + 1);
			pixel32 I = ff_grid_get_clamped(src, w, h, x + 1, y + 1);
			pixel32 e0 = E, e1 = E, e2 = E, e3 = E;

			if (ff_color_dist_argb(B, H) > 400 && ff_color_dist_argb(D, F) > 400)
			{
				if (ff_color_dist_argb(D, B) < ff_color_dist_argb(E, A) &&
					ff_color_dist_argb(E, D) > 100 && ff_color_dist_argb(E, B) > 100)
					e0 = ff_lerp_premul_argb(E, ff_lerp_premul_argb(D, B, 0.5f), 0.75f);
				if (ff_color_dist_argb(B, F) < ff_color_dist_argb(E, C) &&
					ff_color_dist_argb(E, B) > 100 && ff_color_dist_argb(E, F) > 100)
					e1 = ff_lerp_premul_argb(E, ff_lerp_premul_argb(B, F, 0.5f), 0.75f);
				if (ff_color_dist_argb(D, H) < ff_color_dist_argb(E, G) &&
					ff_color_dist_argb(E, D) > 100 && ff_color_dist_argb(E, H) > 100)
					e2 = ff_lerp_premul_argb(E, ff_lerp_premul_argb(D, H, 0.5f), 0.75f);
				if (ff_color_dist_argb(F, H) < ff_color_dist_argb(E, I) &&
					ff_color_dist_argb(E, F) > 100 && ff_color_dist_argb(E, H) > 100)
					e3 = ff_lerp_premul_argb(E, ff_lerp_premul_argb(F, H, 0.5f), 0.75f);
			}
			dst[(y * 2) * out_w + (x * 2)] = e0;
			dst[(y * 2) * out_w + (x * 2 + 1)] = e1;
			dst[(y * 2 + 1) * out_w + (x * 2)] = e2;
			dst[(y * 2 + 1) * out_w + (x * 2 + 1)] = e3;
		}
	}
}

static void ff_smooth_icon_128(pixel32 const *src, pixel32 *dst)
{
	static int const k_dy[9] = { 0, -1, 1, 0, 0, -1, -1, 1, 1 };
	static int const k_dx[9] = { 0, 0, 0, -1, 1, -1, 1, -1, 1 };
	static real const k_w[9] = { 4.0f, 1.0f, 1.0f, 1.0f, 1.0f, 0.5f, 0.5f, 0.5f, 0.5f };
	int y, x, k;

	for (y = 0; y < FF_ICON_HI_DIM; y++)
	{
		for (x = 0; x < FF_ICON_HI_DIM; x++)
		{
			real r_sum = 0.0f, g_sum = 0.0f, b_sum = 0.0f, a_sum = 0.0f, w_sum = 0.0f;
			real a_avg;

			for (k = 0; k < 9; k++)
			{
				pixel32 nc = ff_grid_get_clamped(src, FF_ICON_HI_DIM, FF_ICON_HI_DIM, x + k_dx[k], y + k_dy[k]);
				real na = (real)((nc >> 24) & 0xFF) / 255.0f;
				real w = k_w[k];
				r_sum += (real)((nc >> 16) & 0xFF) * na * w;
				g_sum += (real)((nc >> 8) & 0xFF) * na * w;
				b_sum += (real)(nc & 0xFF) * na * w;
				a_sum += (real)((nc >> 24) & 0xFF) * w;
				w_sum += w;
			}
			a_avg = a_sum / w_sum;
			if (a_avg < 4.0f)
			{
				dst[y * FF_ICON_HI_DIM + x] = 0;
			}
			else
			{
				real a_norm = a_avg / 255.0f;
				long r = PIN((long)((r_sum / w_sum) / a_norm + 0.5f), 0L, 255L);
				long g = PIN((long)((g_sum / w_sum) / a_norm + 0.5f), 0L, 255L);
				long b = PIN((long)((b_sum / w_sum) / a_norm + 0.5f), 0L, 255L);
				long a = PIN((long)(a_avg + 0.5f), 0L, 255L);
				dst[y * FF_ICON_HI_DIM + x] = (pixel32)(((unsigned long)a << 24) |
					((unsigned long)r << 16) | ((unsigned long)g << 8) | (unsigned long)b);
			}
		}
	}
}

struct ff_metal_palette
{
	unsigned char light[3];
	unsigned char mid[3];
	unsigned char dark[3];
};

static struct ff_metal_palette const s_ff_metal_bronze = { { 248, 188, 128 }, { 198, 122, 58 }, { 108, 56, 22 } };
static struct ff_metal_palette const s_ff_metal_silver = { { 248, 252, 255 }, { 186, 198, 212 }, { 98, 110, 126 } };
static struct ff_metal_palette const s_ff_metal_gold   = { { 255, 242, 146 }, { 228, 178, 52 },  { 132, 88, 16 } };
static struct ff_metal_palette const s_ff_metal_cyan   = { { 195, 254, 255 }, { 68, 212, 238 },  { 22, 108, 138 } };

struct ff_emblem_sdf_layer
{
	real sdf;
	struct ff_metal_palette const *metal;
};

static real ff_sd_segment(real px, real py, real ax, real ay, real bx, real by)
{
	real vx = bx - ax, vy = by - ay;
	real wx = px - ax, wy = py - ay;
	real c1 = vx * wx + vy * wy;
	real c2 = vx * vx + vy * vy;
	real t = (c2 > 1e-8f) ? PIN(c1 / c2, 0.0f, 1.0f) : 0.0f;
	real dx = px - (ax + t * vx);
	real dy = py - (ay + t * vy);
	return square_root(dx * dx + dy * dy);
}

static real ff_eval_chevron_sdf(real ex, real ey, real cy, real arm_x, real drop_y, real thick, boolean upward)
{
	real ax = (ex >= 0.0f) ? ex : -ex;
	real d = upward
		? ff_sd_segment(ax, ey, 0.0f, cy - drop_y, arm_x, cy)
		: ff_sd_segment(ax, ey, 0.0f, cy + drop_y, arm_x, cy);
	return thick - d;
}

static real ff_eval_diamond_sdf(real ex, real ey, real cy, real rad, real hole_rad)
{
	real ax = (ex >= 0.0f) ? ex : -ex;
	real ay = (ey - cy >= 0.0f) ? (ey - cy) : -(ey - cy);
	real d_outer = (rad - (ax + ay)) * 0.7071f;
	if (hole_rad > 0.0f)
	{
		real d_inner = ((ax + ay) - hole_rad) * 0.7071f;
		return MIN(d_outer, d_inner);
	}
	return d_outer;
}

static int ff_eval_mcc_rank_emblem(short r, real ex, real ey, struct ff_emblem_sdf_layer out_layers[4])
{
	int n = 0;

	if (r == 0)
	{
		out_layers[n].sdf = ff_eval_diamond_sdf(ex, ey, 0.0f, 0.145f, 0.048f);
		out_layers[n++].metal = &s_ff_metal_silver;
	}
	else if (r == 1)
	{
		out_layers[n].sdf = ff_eval_chevron_sdf(ex, ey, 0.01f, 0.165f, 0.135f, 0.046f, FALSE);
		out_layers[n++].metal = &s_ff_metal_bronze;
		out_layers[n].sdf = ff_eval_diamond_sdf(ex, ey, -0.055f, 0.125f, 0.042f);
		out_layers[n++].metal = &s_ff_metal_silver;
	}
	else if (r >= 2 && r <= 4)
	{
		if (r == 2)
		{
			out_layers[n].sdf = ff_eval_chevron_sdf(ex, ey, -0.04f, 0.185f, 0.145f, 0.054f, FALSE);
			out_layers[n++].metal = &s_ff_metal_bronze;
		}
		else if (r == 3)
		{
			out_layers[n].sdf = ff_eval_chevron_sdf(ex, ey, -0.10f, 0.185f, 0.145f, 0.048f, FALSE);
			out_layers[n++].metal = &s_ff_metal_bronze;
			out_layers[n].sdf = ff_eval_chevron_sdf(ex, ey, 0.03f, 0.185f, 0.145f, 0.048f, FALSE);
			out_layers[n++].metal = &s_ff_metal_bronze;
		}
		else
		{
			out_layers[n].sdf = ff_eval_chevron_sdf(ex, ey, -0.075f, 0.185f, 0.145f, 0.046f, FALSE);
			out_layers[n++].metal = &s_ff_metal_bronze;
			out_layers[n].sdf = ff_eval_chevron_sdf(ex, ey, 0.05f, 0.185f, 0.145f, 0.046f, FALSE);
			out_layers[n++].metal = &s_ff_metal_bronze;
			out_layers[n].sdf = ff_eval_diamond_sdf(ex, ey, -0.135f, 0.075f, 0.0f);
			out_layers[n++].metal = &s_ff_metal_bronze;
		}
	}
	else if (r >= 5 && r <= 7)
	{
		if (r == 5)
		{
			out_layers[n].sdf = ff_eval_chevron_sdf(ex, ey, -0.04f, 0.185f, 0.145f, 0.054f, FALSE);
			out_layers[n++].metal = &s_ff_metal_silver;
		}
		else if (r == 6)
		{
			out_layers[n].sdf = ff_eval_chevron_sdf(ex, ey, -0.10f, 0.185f, 0.145f, 0.048f, FALSE);
			out_layers[n++].metal = &s_ff_metal_silver;
			out_layers[n].sdf = ff_eval_chevron_sdf(ex, ey, 0.03f, 0.185f, 0.145f, 0.048f, FALSE);
			out_layers[n++].metal = &s_ff_metal_silver;
		}
		else
		{
			out_layers[n].sdf = ff_eval_chevron_sdf(ex, ey, -0.075f, 0.185f, 0.145f, 0.046f, FALSE);
			out_layers[n++].metal = &s_ff_metal_silver;
			out_layers[n].sdf = ff_eval_chevron_sdf(ex, ey, 0.05f, 0.185f, 0.145f, 0.046f, FALSE);
			out_layers[n++].metal = &s_ff_metal_silver;
			out_layers[n].sdf = ff_eval_diamond_sdf(ex, ey, -0.135f, 0.075f, 0.0f);
			out_layers[n++].metal = &s_ff_metal_silver;
		}
	}
	else if (r == 8)
	{
		out_layers[n].sdf = ff_eval_diamond_sdf(ex, ey, 0.0f, 0.21f, 0.068f);
		out_layers[n++].metal = &s_ff_metal_silver;
	}
	else if (r == 9)
	{
		out_layers[n].sdf = ff_eval_chevron_sdf(ex, ey, 0.05f, 0.175f, 0.14f, 0.046f, FALSE);
		out_layers[n++].metal = &s_ff_metal_silver;
		out_layers[n].sdf = ff_eval_diamond_sdf(ex, ey, -0.045f, 0.185f, 0.058f);
		out_layers[n++].metal = &s_ff_metal_silver;
	}
	else if (r == 10)
	{
		out_layers[n].sdf = ff_eval_diamond_sdf(ex, ey, 0.065f, 0.125f, 0.0f);
		out_layers[n++].metal = &s_ff_metal_bronze;
		out_layers[n].sdf = ff_eval_chevron_sdf(ex, ey, -0.07f, 0.185f, 0.145f, 0.050f, FALSE);
		out_layers[n++].metal = &s_ff_metal_silver;
	}
	else if (r == 11)
	{
		out_layers[n].sdf = ff_eval_chevron_sdf(ex, ey, 0.01f, 0.175f, 0.135f, 0.043f, FALSE);
		out_layers[n++].metal = &s_ff_metal_silver;
		out_layers[n].sdf = ff_eval_chevron_sdf(ex, ey, 0.115f, 0.175f, 0.135f, 0.043f, FALSE);
		out_layers[n++].metal = &s_ff_metal_silver;
		out_layers[n].sdf = ff_eval_diamond_sdf(ex, ey, -0.075f, 0.175f, 0.055f);
		out_layers[n++].metal = &s_ff_metal_silver;
	}
	else if (r >= 12 && r <= 14)
	{
		if (r == 12)
		{
			out_layers[n].sdf = ff_eval_chevron_sdf(ex, ey, -0.04f, 0.185f, 0.145f, 0.054f, FALSE);
			out_layers[n++].metal = &s_ff_metal_gold;
		}
		else if (r == 13)
		{
			out_layers[n].sdf = ff_eval_chevron_sdf(ex, ey, -0.10f, 0.185f, 0.145f, 0.048f, FALSE);
			out_layers[n++].metal = &s_ff_metal_gold;
			out_layers[n].sdf = ff_eval_chevron_sdf(ex, ey, 0.03f, 0.185f, 0.145f, 0.048f, FALSE);
			out_layers[n++].metal = &s_ff_metal_gold;
		}
		else
		{
			out_layers[n].sdf = ff_eval_chevron_sdf(ex, ey, -0.075f, 0.185f, 0.145f, 0.046f, FALSE);
			out_layers[n++].metal = &s_ff_metal_gold;
			out_layers[n].sdf = ff_eval_chevron_sdf(ex, ey, 0.05f, 0.185f, 0.145f, 0.046f, FALSE);
			out_layers[n++].metal = &s_ff_metal_gold;
			out_layers[n].sdf = ff_eval_diamond_sdf(ex, ey, -0.135f, 0.075f, 0.0f);
			out_layers[n++].metal = &s_ff_metal_gold;
		}
	}
	else if (r == 15)
	{
		out_layers[n].sdf = ff_eval_diamond_sdf(ex, ey, 0.0f, 0.21f, 0.068f);
		out_layers[n++].metal = &s_ff_metal_gold;
	}
	else if (r == 16)
	{
		out_layers[n].sdf = ff_eval_chevron_sdf(ex, ey, 0.05f, 0.175f, 0.14f, 0.046f, FALSE);
		out_layers[n++].metal = &s_ff_metal_gold;
		out_layers[n].sdf = ff_eval_diamond_sdf(ex, ey, -0.045f, 0.185f, 0.058f);
		out_layers[n++].metal = &s_ff_metal_gold;
	}
	else if (r == 17)
	{
		out_layers[n].sdf = ff_eval_chevron_sdf(ex, ey, 0.01f, 0.175f, 0.135f, 0.043f, FALSE);
		out_layers[n++].metal = &s_ff_metal_gold;
		out_layers[n].sdf = ff_eval_chevron_sdf(ex, ey, 0.115f, 0.175f, 0.135f, 0.043f, FALSE);
		out_layers[n++].metal = &s_ff_metal_gold;
		out_layers[n].sdf = ff_eval_diamond_sdf(ex, ey, -0.075f, 0.175f, 0.055f);
		out_layers[n++].metal = &s_ff_metal_gold;
	}
	else if (r == 18)
	{
		out_layers[n].sdf = ff_eval_diamond_sdf(ex, ey, 0.07f, 0.125f, 0.0f);
		out_layers[n++].metal = &s_ff_metal_gold;
		out_layers[n].sdf = ff_eval_chevron_sdf(ex, ey, -0.06f, 0.185f, 0.14f, 0.048f, FALSE);
		out_layers[n++].metal = &s_ff_metal_gold;
		out_layers[n].sdf = ff_eval_diamond_sdf(ex, ey, -0.125f, 0.068f, 0.0f);
		out_layers[n++].metal = &s_ff_metal_gold;
	}
	else if (r == 19)
	{
		out_layers[n].sdf = ff_eval_chevron_sdf(ex, ey, -0.06f, 0.175f, 0.135f, 0.042f, TRUE);
		out_layers[n++].metal = &s_ff_metal_gold;
		out_layers[n].sdf = ff_eval_chevron_sdf(ex, ey, 0.06f, 0.175f, 0.135f, 0.042f, FALSE);
		out_layers[n++].metal = &s_ff_metal_gold;
		out_layers[n].sdf = ff_eval_diamond_sdf(ex, ey, 0.0f, 0.185f, 0.058f);
		out_layers[n++].metal = &s_ff_metal_gold;
	}
	else if (r >= 20 && r <= 22)
	{
		real cy = (r == 21) ? -0.03f : 0.0f;
		if (r == 21)
		{
			out_layers[n].sdf = ff_eval_chevron_sdf(ex, ey, 0.06f, 0.18f, 0.14f, 0.045f, FALSE);
			out_layers[n++].metal = &s_ff_metal_gold;
		}
		else if (r == 22)
		{
			out_layers[n].sdf = ff_eval_chevron_sdf(ex, ey, -0.06f, 0.18f, 0.14f, 0.044f, TRUE);
			out_layers[n++].metal = &s_ff_metal_gold;
			out_layers[n].sdf = ff_eval_chevron_sdf(ex, ey, 0.06f, 0.18f, 0.14f, 0.044f, FALSE);
			out_layers[n++].metal = &s_ff_metal_gold;
		}
		out_layers[n].sdf = ff_eval_diamond_sdf(ex, ey, cy, 0.21f, 0.0f);
		out_layers[n++].metal = &s_ff_metal_gold;
		out_layers[n].sdf = ff_eval_diamond_sdf(ex, ey, cy, 0.11f, 0.0f);
		out_layers[n++].metal = &s_ff_metal_cyan;
	}
	else if (r == 23)
	{
		out_layers[n].sdf = ff_eval_chevron_sdf(ex, ey, 0.08f, 0.17f, 0.11f, 0.042f, TRUE);
		out_layers[n++].metal = &s_ff_metal_cyan;
		out_layers[n].sdf = ff_eval_chevron_sdf(ex, ey, -0.06f, 0.18f, 0.135f, 0.048f, FALSE);
		out_layers[n++].metal = &s_ff_metal_gold;
		out_layers[n].sdf = ff_eval_diamond_sdf(ex, ey, -0.125f, 0.068f, 0.0f);
		out_layers[n++].metal = &s_ff_metal_gold;
	}
	else if (r == 24)
	{
		out_layers[n].sdf = ff_eval_chevron_sdf(ex, ey, 0.12f, 0.17f, 0.11f, 0.042f, TRUE);
		out_layers[n++].metal = &s_ff_metal_cyan;
		out_layers[n].sdf = ff_eval_diamond_sdf(ex, ey, -0.03f, 0.195f, 0.058f);
		out_layers[n++].metal = &s_ff_metal_gold;
	}
	else if (r == 25)
	{
		out_layers[n].sdf = ff_eval_chevron_sdf(ex, ey, -0.06f, 0.20f, 0.14f, 0.044f, TRUE);
		out_layers[n++].metal = &s_ff_metal_silver;
		out_layers[n].sdf = ff_eval_chevron_sdf(ex, ey, 0.12f, 0.17f, 0.11f, 0.042f, TRUE);
		out_layers[n++].metal = &s_ff_metal_cyan;
		out_layers[n].sdf = ff_eval_diamond_sdf(ex, ey, 0.0f, 0.195f, 0.058f);
		out_layers[n++].metal = &s_ff_metal_gold;
	}
	else
	{
		real dist = square_root(ex * ex + (ey - 0.01f) * (ey - 0.01f));
		real ad = (dist - 0.195f >= 0.0f) ? (dist - 0.195f) : -(dist - 0.195f);
		out_layers[n].sdf = (ey > -0.13f) ? (0.044f - ad) : -1.0f;
		out_layers[n++].metal = &s_ff_metal_gold;
		if (r == 26)
		{
			out_layers[n].sdf = ff_eval_diamond_sdf(ex, ey, 0.0f, 0.155f, 0.0f);
			out_layers[n++].metal = &s_ff_metal_cyan;
		}
		else if (r == 27)
		{
			out_layers[n].sdf = ff_eval_diamond_sdf(ex, ey, 0.03f, 0.135f, 0.0f);
			out_layers[n++].metal = &s_ff_metal_cyan;
			out_layers[n].sdf = ff_eval_diamond_sdf(ex, ey, -0.15f, 0.095f, 0.0f);
			out_layers[n++].metal = &s_ff_metal_cyan;
		}
		else if (r == 28)
		{
			out_layers[n].sdf = ff_eval_chevron_sdf(ex, ey, 0.02f, 0.145f, 0.105f, 0.044f, FALSE);
			out_layers[n++].metal = &s_ff_metal_cyan;
			out_layers[n].sdf = ff_eval_diamond_sdf(ex, ey, -0.14f, 0.11f, 0.0f);
			out_layers[n++].metal = &s_ff_metal_cyan;
		}
		else
		{
			out_layers[n].sdf = ff_eval_chevron_sdf(ex, ey, 0.04f, 0.155f, 0.12f, 0.046f, FALSE);
			out_layers[n++].metal = &s_ff_metal_cyan;
			out_layers[n].sdf = ff_eval_diamond_sdf(ex, ey, -0.04f, 0.12f, 0.0f);
			out_layers[n++].metal = &s_ff_metal_silver;
			out_layers[n].sdf = ff_eval_diamond_sdf(ex, ey, -0.16f, 0.11f, 0.0f);
			out_layers[n++].metal = &s_ff_metal_cyan;
		}
	}
	return n;
}

static boolean ff_draw_hw_icon_pixels(
	unsigned long long key,
	pixel32 const *pixels_128x128,
	short x0,
	short y0,
	short size,
	real alpha)
{
	struct ff_hw_icon_entry *entry = NULL;
	int i;

	if (!global_d3d_device)
		return FALSE;
	ff_hw_validate_device();

	for (i = 0; i < 128; i++)
	{
		if (s_hw_icon_cache[i].valid &&
			s_hw_icon_cache[i].key == key &&
			s_hw_icon_cache[i].bitmap.hardware_format != NULL)
		{
			entry = &s_hw_icon_cache[i];
			break;
		}
	}

	if (!entry && pixels_128x128)
	{
		static pixel32 s_mip64[64 * 64];
		static pixel32 s_mip32[32 * 32];
		static pixel32 s_mip16[16 * 16];
		pixel32 const *mip_ptrs[FF_ICON_HI_MIPS];
		short mip_dims[FF_ICON_HI_MIPS] = { 128, 64, 32, 16 };
		short mip;

		entry = &s_hw_icon_cache[s_hw_icon_next];
		s_hw_icon_next = (s_hw_icon_next + 1) & 127;

		if (!entry->bitmap.hardware_format)
		{
			csmemset(&entry->bitmap, 0, sizeof(entry->bitmap));
			entry->bitmap.signature = 'bitm';
			entry->bitmap.width = FF_ICON_HI_DIM;
			entry->bitmap.height = FF_ICON_HI_DIM;
			entry->bitmap.depth = 1;
			entry->bitmap.type = 0; /* _bitmap_type_2d */
			entry->bitmap.format = 11; /* _bitmap_format_a8r8g8b8 */
			entry->bitmap.flags = 1; /* _bitmap_has_power_of_two_dimensions_bit */
			entry->bitmap.mipmap_count = FF_ICON_HI_MIPS - 1;
			entry->bitmap.pixels_offset = 0;
			entry->bitmap.pixels_size = FF_ICON_HI_DIM * FF_ICON_HI_DIM * 4;
			entry->bitmap.tag_index = NONE;
			entry->bitmap.cache_block_index = NONE;
			if (IDirect3DDevice8_CreateTexture(
					global_d3d_device,
					FF_ICON_HI_DIM,
					FF_ICON_HI_DIM,
					FF_ICON_HI_MIPS,
					0,
					D3DFMT_A8R8G8B8,
					D3DPOOL_MANAGED,
					(IDirect3DTexture8 **)&entry->bitmap.hardware_format) < 0)
			{
				entry->bitmap.hardware_format = NULL;
				return FALSE;
			}
		}

		ff_downsample_2x(pixels_128x128, 128, s_mip64);
		ff_downsample_2x(s_mip64, 64, s_mip32);
		ff_downsample_2x(s_mip32, 32, s_mip16);
		mip_ptrs[0] = pixels_128x128;
		mip_ptrs[1] = s_mip64;
		mip_ptrs[2] = s_mip32;
		mip_ptrs[3] = s_mip16;

		for (mip = 0; mip < FF_ICON_HI_MIPS; mip++)
		{
			D3DLOCKED_RECT locked_rect;
			csmemset(&locked_rect, 0, sizeof(locked_rect));
			if (IDirect3DTexture8_LockRect(
					(IDirect3DTexture8 *)entry->bitmap.hardware_format,
					(UINT)mip,
					&locked_rect,
					NULL,
					D3DLOCK_NOOVERWRITE) >= 0 && locked_rect.pBits)
			{
				rasterizer_xbox_bitmap_swizzle2d_long(
					locked_rect.pBits,
					mip_ptrs[mip],
					mip_dims[mip],
					mip_dims[mip]);
				IDirect3DTexture8_UnlockRect(
					(IDirect3DTexture8 *)entry->bitmap.hardware_format,
					(UINT)mip);
			}
			else
			{
				return FALSE;
			}
		}

		entry->valid = TRUE;
		entry->key = key;
	}

	if (entry && entry->bitmap.hardware_format)
	{
		rectangle2d rect;
		short dim = MAX(8, size);
		pixel32 argb = ff_apply_alpha(0xFFFFFFFFUL, PIN(alpha, 0.0f, 1.0f));
		rect.x0 = x0;
		rect.y0 = y0;
		rect.x1 = (short)(x0 + dim);
		rect.y1 = (short)(y0 + dim);
		draw_bitmap_in_rect(&entry->bitmap, &rect, NULL, NULL, argb, NULL, TRUE);
		return TRUE;
	}

	return FALSE;
}

static boolean ff_draw_hw_nameplate_pixels(
	unsigned long long key,
	pixel32 const *pixels_512x128,
	short x0,
	short y0,
	short x1,
	short y1,
	real alpha)
{
	struct ff_hw_icon_entry *entry = NULL;
	int i;

	if (!global_d3d_device || x1 <= x0 || y1 <= y0)
		return FALSE;
	ff_hw_validate_device();

	for (i = 0; i < FF_NP_HW_CACHE_SLOTS; i++)
	{
		if (s_hw_nameplate_cache[i].valid &&
			s_hw_nameplate_cache[i].key == key &&
			s_hw_nameplate_cache[i].bitmap.hardware_format != NULL)
		{
			entry = &s_hw_nameplate_cache[i];
			break;
		}
	}

	if (!entry && pixels_512x128)
	{
		static pixel32 s_mip1[256 * 64];
		static pixel32 s_mip2[128 * 32];
		static pixel32 s_mip3[64 * 16];
		pixel32 const *mip_ptrs[FF_NP_MIPS];
		short mip_w[FF_NP_MIPS] = { 512, 256, 128, 64 };
		short mip_h[FF_NP_MIPS] = { 128, 64, 32, 16 };
		short mip;

		entry = &s_hw_nameplate_cache[s_hw_nameplate_next];
		s_hw_nameplate_next = (s_hw_nameplate_next + 1) & (FF_NP_HW_CACHE_SLOTS - 1);

		if (!entry->bitmap.hardware_format)
		{
			csmemset(&entry->bitmap, 0, sizeof(entry->bitmap));
			entry->bitmap.signature = 'bitm';
			entry->bitmap.width = FF_NP_W;
			entry->bitmap.height = FF_NP_H;
			entry->bitmap.depth = 1;
			entry->bitmap.type = 0; /* _bitmap_type_2d */
			entry->bitmap.format = 11; /* _bitmap_format_a8r8g8b8 */
			entry->bitmap.flags = 1; /* _bitmap_has_power_of_two_dimensions_bit */
			entry->bitmap.mipmap_count = FF_NP_MIPS - 1;
			entry->bitmap.pixels_offset = 0;
			entry->bitmap.pixels_size = FF_NP_W * FF_NP_H * 4;
			entry->bitmap.tag_index = NONE;
			entry->bitmap.cache_block_index = NONE;
			if (IDirect3DDevice8_CreateTexture(
					global_d3d_device,
					FF_NP_W,
					FF_NP_H,
					FF_NP_MIPS,
					0,
					D3DFMT_A8R8G8B8,
					D3DPOOL_MANAGED,
					(IDirect3DTexture8 **)&entry->bitmap.hardware_format) < 0)
			{
				entry->bitmap.hardware_format = NULL;
				return FALSE;
			}
		}

		ff_downsample_2x_rect(pixels_512x128, 512, 128, s_mip1);
		ff_downsample_2x_rect(s_mip1, 256, 64, s_mip2);
		ff_downsample_2x_rect(s_mip2, 128, 32, s_mip3);
		mip_ptrs[0] = pixels_512x128;
		mip_ptrs[1] = s_mip1;
		mip_ptrs[2] = s_mip2;
		mip_ptrs[3] = s_mip3;

		for (mip = 0; mip < FF_NP_MIPS; mip++)
		{
			D3DLOCKED_RECT locked_rect;
			csmemset(&locked_rect, 0, sizeof(locked_rect));
			if (IDirect3DTexture8_LockRect(
					(IDirect3DTexture8 *)entry->bitmap.hardware_format,
					(UINT)mip,
					&locked_rect,
					NULL,
					D3DLOCK_NOOVERWRITE) >= 0 && locked_rect.pBits)
			{
				rasterizer_xbox_bitmap_swizzle2d_long(
					locked_rect.pBits,
					mip_ptrs[mip],
					mip_w[mip],
					mip_h[mip]);
				IDirect3DTexture8_UnlockRect(
					(IDirect3DTexture8 *)entry->bitmap.hardware_format,
					(UINT)mip);
			}
			else
			{
				return FALSE;
			}
		}

		entry->valid = TRUE;
		entry->key = key;
	}

	if (entry && entry->bitmap.hardware_format)
	{
		rectangle2d dst, src;
		real w = (real)(x1 - x0);
		real h = (real)(y1 - y0);
		real dst_aspect = (h > 1.0f) ? (w / h) : 4.0f;
		pixel32 argb = ff_apply_alpha(0xFFFFFFFFUL, PIN(alpha, 0.0f, 1.0f));

		dst.x0 = x0;
		dst.y0 = y0;
		dst.x1 = x1;
		dst.y1 = y1;
		if (dst_aspect < 3.6f)
		{
			short crop_w = (short)PIN((long)(128.0f * dst_aspect + 0.5f), 208L, 512L);
			src.x0 = (short)(512 - crop_w);
			src.x1 = 512;
			src.y0 = 0;
			src.y1 = 128;
		}
		else if (dst_aspect > 5.2f)
		{
			short crop_h = (short)PIN((long)(512.0f / (dst_aspect * 0.85f) + 0.5f), 84L, 128L);
			src.x0 = 0;
			src.x1 = 512;
			src.y0 = (short)((128 - crop_h) / 2);
			src.y1 = (short)(src.y0 + crop_h);
		}
		else
		{
			src.x0 = 0;
			src.y0 = 0;
			src.x1 = 512;
			src.y1 = 128;
		}
		draw_bitmap_in_rect(&entry->bitmap, &dst, &src, NULL, argb, NULL, TRUE);
		return TRUE;
	}

	return FALSE;
}

/* ff_cached_icon_rect / ff_cached_icon_mesh defined above */

static void ff_build_merged_icon_mesh(
	pixel32 grid[FF_ICON_GRID_DIM][FF_ICON_GRID_DIM],
	struct ff_cached_icon_mesh *out_mesh,
	unsigned long long key)
{
	short gy, gx;
	out_mesh->valid = TRUE;
	out_mesh->key = key;
	out_mesh->rect_count = 0;

	for (gy = 0; gy < FF_ICON_GRID_DIM; gy++)
	{
		for (gx = 0; gx < FF_ICON_GRID_DIM; gx++)
		{
			pixel32 c = grid[gy][gx];
			short gx1, gy1, tx, cy;
			if (c == 0)
				continue;

			gx1 = (short)(gx + 1);
			while (gx1 < FF_ICON_GRID_DIM && grid[gy][gx1] == c)
				gx1++;

			gy1 = (short)(gy + 1);
			while (gy1 < FF_ICON_GRID_DIM)
			{
				boolean row_matches = TRUE;
				for (tx = gx; tx < gx1; tx++)
				{
					if (grid[gy1][tx] != c)
					{
						row_matches = FALSE;
						break;
					}
				}
				if (!row_matches)
					break;
				gy1++;
			}

			for (cy = gy; cy < gy1; cy++)
			{
				for (tx = gx; tx < gx1; tx++)
					grid[cy][tx] = 0;
			}

			if (out_mesh->rect_count < FF_ICON_MAX_RECTS)
			{
				struct ff_cached_icon_rect *r = &out_mesh->rects[out_mesh->rect_count++];
				r->x0 = (unsigned char)gx;
				r->y0 = (unsigned char)gy;
				r->x1 = (unsigned char)gx1;
				r->y1 = (unsigned char)gy1;
				r->col = c;
			}
		}
	}
}

static void ff_draw_cached_icon_mesh(
	struct ff_cached_icon_mesh const *mesh,
	short x0,
	short y0,
	short size,
	real alpha)
{
	short w = MAX(8, size);
	short h = MAX(8, size);
	short i;

	for (i = 0; i < mesh->rect_count; i++)
	{
		struct ff_cached_icon_rect const *r = &mesh->rects[i];
		rectangle2d q;
		q.x0 = (short)(x0 + ((int)r->x0 * (int)w + (FF_ICON_GRID_DIM / 2)) / FF_ICON_GRID_DIM);
		q.x1 = (short)(x0 + ((int)r->x1 * (int)w + (FF_ICON_GRID_DIM / 2)) / FF_ICON_GRID_DIM);
		q.y0 = (short)(y0 + ((int)r->y0 * (int)h + (FF_ICON_GRID_DIM / 2)) / FF_ICON_GRID_DIM);
		q.y1 = (short)(y0 + ((int)r->y1 * (int)h + (FF_ICON_GRID_DIM / 2)) / FF_ICON_GRID_DIM);
		if (q.x1 > q.x0 && q.y1 > q.y0)
		{
			pixel32 col = (alpha < 0.999f) ? ff_apply_alpha(r->col, alpha) : r->col;
			draw_quad(&q, col);
		}
	}
}

void firefight_draw_mcc_rank_icon(
	short x0,
	short y0,
	short size,
	short tour_number,
	short rank_in_tour,
	real alpha)
{
	short t_idx = (short)PIN(tour_number - 1, 0, 10);
	short r_idx = (short)PIN(rank_in_tour - 1, 0, 29);
	unsigned long long key = ((unsigned long long)t_idx << 8) | (unsigned long long)r_idx | 0x80000000ULL;
	unsigned long const *pal = s_mcc_tour_palettes[t_idx];
	unsigned char const *idx_buf = s_mcc_rank_icon_indices[t_idx][r_idx];
	struct ff_cached_icon_mesh *mesh = NULL;
	int i;

	if (global_d3d_device)
	{
		if (ff_draw_hw_icon_pixels(key, NULL, x0, y0, size, alpha))
			return;
		{
			static pixel32 s_shield32[32 * 32];
			static pixel32 s_buf64[64 * 64];
			static pixel32 s_raw128[FF_ICON_HI_DIM * FF_ICON_HI_DIM];
			static pixel32 s_pixels128[FF_ICON_HI_DIM * FF_ICON_HI_DIM];
			unsigned char const *r0_buf = s_mcc_rank_icon_indices[t_idx][0];
			pixel32 cav_top = (pixel32)pal[r0_buf[8 * 32 + 12]];
			pixel32 cav_bot = (pixel32)pal[r0_buf[9 * 32 + 11]];
			real inv = 2.0f / (real)FF_ICON_HI_DIM;
			real min_ey = 1.0f, max_ey = -1.0f, ey_center = 0.0f;
			real ey_span = 0.0f, em_scale = 1.22f;
			int py, px, li;

			/* Probe tight SDF bounds so asymmetric/chevron rank emblems sit dead-center in the shield cavity */
			for (py = 0; py < FF_ICON_HI_DIM; py += 2)
			{
				real probe_ey = (((real)py + 0.5f) * inv - 1.0f) / 1.22f;
				for (px = 0; px < FF_ICON_HI_DIM; px += 2)
				{
					real probe_ex = (((real)px + 0.5f) * inv - 1.0f) / 1.22f;
					struct ff_emblem_sdf_layer p_layers[4];
					int p_n = ff_eval_mcc_rank_emblem(r_idx, probe_ex, probe_ey, p_layers);
					for (li = 0; li < p_n; li++)
					{
						if (p_layers[li].sdf >= 0.0f)
						{
							if (probe_ey < min_ey) min_ey = probe_ey;
							if (probe_ey > max_ey) max_ey = probe_ey;
							break;
						}
					}
				}
			}
			if (max_ey >= min_ey)
			{
				ey_center = 0.5f * (min_ey + max_ey);
				ey_span = max_ey - min_ey;
				if (ey_span > 0.50f)
					em_scale = 1.22f * 0.50f / ey_span;
			}

			for (py = 0; py < 32; py++)
			{
				for (px = 0; px < 32; px++)
				{
					int sx = (px < 16) ? px : (31 - px);
					if (py >= 8 && py <= 20 && sx >= 10 && (py + (15 - sx)) <= 22)
					{
						real gt = (real)(py - 8) / 12.0f;
						s_shield32[py * 32 + px] = ff_lerp_premul_argb(cav_top, cav_bot, gt);
					}
					else
					{
						s_shield32[py * 32 + px] = (pixel32)pal[r0_buf[py * 32 + sx]];
					}
				}
			}

			ff_xbr_2x(s_shield32, 32, 32, s_buf64);
			ff_xbr_2x(s_buf64, 64, 64, s_raw128);
			ff_smooth_icon_128(s_raw128, s_pixels128);

			for (py = 0; py < FF_ICON_HI_DIM; py++)
			{
				real ny = ((real)py + 0.5f) * inv - 1.0f;
				real ey = (ny + 0.094f) / em_scale + ey_center;

				for (px = 0; px < FF_ICON_HI_DIM; px++)
				{
					pixel32 base = s_pixels128[py * FF_ICON_HI_DIM + px];
					unsigned long ba = (base >> 24) & 0xFF;
					real nx, ex;
					real cr, cg, cb;
					struct ff_emblem_sdf_layer layers[4];
					int n_layers;

					if (ba == 0)
						continue;

					nx = ((real)px + 0.5f) * inv - 1.0f;
					ex = nx / em_scale;
					cr = (real)((base >> 16) & 0xFF);
					cg = (real)((base >> 8) & 0xFF);
					cb = (real)(base & 0xFF);
					n_layers = ff_eval_mcc_rank_emblem(r_idx, ex, ey, layers);

					for (li = 0; li < n_layers; li++)
					{
						real esd = layers[li].sdf;
						if (esd > -0.028f)
						{
							if (esd < 0.0f)
							{
								real t_sh = (esd + 0.028f) / 0.028f;
								real mul = 1.0f - 0.72f * t_sh;
								cr *= mul;
								cg *= mul;
								cb *= mul;
							}
							else
							{
								real t_cov = MIN(1.0f, esd / 0.018f);
								struct ff_metal_palette const *mp = layers[li].metal;
								unsigned char const *ecol;
								real elight = -0.6f * ex - 0.8f * ey;

								if (esd < 0.032f && elight > 0.02f)
									ecol = mp->light;
								else if (esd < 0.032f && elight < -0.02f)
									ecol = mp->dark;
								else
									ecol = (elight < 0.12f) ? mp->mid : mp->light;

								cr = cr * (1.0f - t_cov) + (real)ecol[0] * t_cov;
								cg = cg * (1.0f - t_cov) + (real)ecol[1] * t_cov;
								cb = cb * (1.0f - t_cov) + (real)ecol[2] * t_cov;
							}
						}
					}

					s_pixels128[py * FF_ICON_HI_DIM + px] = (pixel32)(
						(ba << 24) |
						((unsigned long)PIN((long)(cr + 0.5f), 0L, 255L) << 16) |
						((unsigned long)PIN((long)(cg + 0.5f), 0L, 255L) << 8) |
						(unsigned long)PIN((long)(cb + 0.5f), 0L, 255L));
				}
			}

			if (ff_draw_hw_icon_pixels(key, s_pixels128, x0, y0, size, alpha))
				return;
		}
	}

	for (i = 0; i < 8; i++)
	{
		if (s_rank_mesh_cache[i].valid && s_rank_mesh_cache[i].key == key)
		{
			mesh = &s_rank_mesh_cache[i];
			break;
		}
	}

	if (!mesh)
	{
		pixel32 grid[FF_ICON_GRID_DIM][FF_ICON_GRID_DIM];
		short py, px;

		for (py = 0; py < FF_ICON_GRID_DIM; py++)
		{
			for (px = 0; px < FF_ICON_GRID_DIM; px++)
			{
				int sy = py * 2 + (py >= (FF_ICON_GRID_DIM / 2) ? 1 : 0);
				int sx = px * 2 + (px >= (FF_ICON_GRID_DIM / 2) ? 1 : 0);
				grid[py][px] = (pixel32)pal[idx_buf[sy * FF_ICON_TEX_DIM + sx]];
			}
		}

		mesh = &s_rank_mesh_cache[s_rank_mesh_next];
		s_rank_mesh_next = (s_rank_mesh_next + 1) & 7;
		ff_build_merged_icon_mesh(grid, mesh, key);
	}

	ff_draw_cached_icon_mesh(mesh, x0, y0, size, alpha);
}

void firefight_draw_h3_ranked_icon(
	short x0,
	short y0,
	short size,
	short ranked_index,
	real alpha)
{
	short idx = (short)PIN(ranked_index, 0, 41);
	unsigned long long key = 0x20000000ULL | (unsigned long long)idx;
	unsigned long const *pal = s_h3_ranked_palette;
	unsigned char const *idx_buf = s_h3_ranked_icon_indices[idx];
	struct ff_cached_icon_mesh *mesh = NULL;
	int i;

	if (global_d3d_device)
	{
		if (ff_draw_hw_icon_pixels(key, NULL, x0, y0, size, alpha))
			return;
		{
			static pixel32 s_src32[32 * 32];
			static pixel32 s_buf64[64 * 64];
			static pixel32 s_raw128[FF_ICON_HI_DIM * FF_ICON_HI_DIM];
			static pixel32 s_pixels128[FF_ICON_HI_DIM * FF_ICON_HI_DIM];

			for (i = 0; i < 32 * 32; i++)
				s_src32[i] = (pixel32)pal[idx_buf[i]];
			ff_xbr_2x(s_src32, 32, 32, s_buf64);
			ff_xbr_2x(s_buf64, 64, 64, s_raw128);
			ff_smooth_icon_128(s_raw128, s_pixels128);
			if (ff_draw_hw_icon_pixels(key, s_pixels128, x0, y0, size, alpha))
				return;
		}
	}

	for (i = 0; i < 8; i++)
	{
		if (s_rank_mesh_cache[i].valid && s_rank_mesh_cache[i].key == key)
		{
			mesh = &s_rank_mesh_cache[i];
			break;
		}
	}

	if (!mesh)
	{
		pixel32 grid[FF_ICON_GRID_DIM][FF_ICON_GRID_DIM];
		short py, px;

		for (py = 0; py < FF_ICON_GRID_DIM; py++)
		{
			for (px = 0; px < FF_ICON_GRID_DIM; px++)
			{
				int sy = py * 2 + (py >= (FF_ICON_GRID_DIM / 2) ? 1 : 0);
				int sx = px * 2 + (px >= (FF_ICON_GRID_DIM / 2) ? 1 : 0);
				grid[py][px] = (pixel32)pal[idx_buf[sy * FF_ICON_TEX_DIM + sx]];
			}
		}

		mesh = &s_rank_mesh_cache[s_rank_mesh_next];
		s_rank_mesh_next = (s_rank_mesh_next + 1) & 7;
		ff_build_merged_icon_mesh(grid, mesh, key);
	}

	ff_draw_cached_icon_mesh(mesh, x0, y0, size, alpha);
}

void firefight_draw_player_emblem(
	short x0,
	short y0,
	short size,
	struct firefight_emblem_info const *emblem,
	real alpha)
{
	struct firefight_emblem_info def_emb = { 0, 1, TRUE, 11, 0, 3, 0 };
	struct firefight_emblem_info const *e = emblem ? emblem : &def_emb;
	short fg_id = (short)PIN(e->foreground, 0, FIREFIGHT_EMBLEM_FOREGROUND_COUNT - 1);
	short bg_id = (short)PIN(e->background, 0, FIREFIGHT_EMBLEM_BACKGROUND_COUNT - 1);
	unsigned long long sec = e->secondary_layer ? 1ULL : 0ULL;
	unsigned long long c_pri = (unsigned long long)PIN(e->primary_color, 0, FIREFIGHT_EMBLEM_COLOR_COUNT - 1);
	unsigned long long c_sec = (unsigned long long)PIN(e->secondary_color, 0, FIREFIGHT_EMBLEM_COLOR_COUNT - 1);
	unsigned long long c_bg = (unsigned long long)PIN(e->background_color, 0, FIREFIGHT_EMBLEM_COLOR_COUNT - 1);
	unsigned long long key = 0x400000000000ULL | ((unsigned long long)fg_id << 36) |
		((unsigned long long)bg_id << 30) | (sec << 28) | (c_pri << 16) | (c_sec << 8) | c_bg;
	struct ff_cached_icon_mesh *mesh = NULL;
	static unsigned char s_fg_mask[FF_ICON_HI_DIM * FF_ICON_HI_DIM * 2];
	static unsigned char s_bg_mask[FF_ICON_HI_DIM * FF_ICON_HI_DIM * 2];
	static pixel32 s_pixels128[FF_ICON_HI_DIM * FF_ICON_HI_DIM];
	boolean have_fg, have_bg;
	pixel32 col_pri = s_halo_emblem_colors[c_pri];
	pixel32 col_sec = s_halo_emblem_colors[c_sec];
	pixel32 col_bg = s_halo_emblem_colors[c_bg];
	int i;

	ff_consume_cosmetics_invalidation();

	if (global_d3d_device && ff_draw_hw_icon_pixels(key, NULL, x0, y0, size, alpha))
		return;

	for (i = 0; !global_d3d_device && i < 8; i++)
	{
		if (s_emblem_mesh_cache[i].valid && s_emblem_mesh_cache[i].key == key)
		{
			ff_draw_cached_icon_mesh(&s_emblem_mesh_cache[i], x0, y0, size, alpha);
			return;
		}
	}

	ff_ensure_emblem_atlases_loaded();
	have_fg = FALSE;
	have_bg = FALSE;
	if (s_fg_atlas_rgba)
	{
		unsigned long fg_tx = (unsigned long)(fg_id % 16) * 64UL;
		unsigned long fg_ty = (unsigned long)(fg_id / 16) * 64UL;
		if (fg_tx + 64UL <= s_fg_atlas_w && fg_ty + 64UL <= s_fg_atlas_h)
		{
			short py, px;
			for (py = 0; py < FF_ICON_HI_DIM; py++)
			{
				unsigned long sy = (unsigned long)(py >> 1);
				for (px = 0; px < FF_ICON_HI_DIM; px++)
				{
					unsigned long sx = (unsigned long)(px >> 1);
					size_t fi = ((size_t)(fg_ty + sy) * (size_t)s_fg_atlas_w + (size_t)(fg_tx + sx)) * 4u;
					int idx = py * FF_ICON_HI_DIM + px;
					s_fg_mask[idx * 2] = s_fg_atlas_rgba[fi];
					s_fg_mask[idx * 2 + 1] = s_fg_atlas_rgba[fi + 1];
				}
			}
			have_fg = TRUE;
		}
	}
	if (!have_fg && fg_id >= 0 && fg_id < (short)NUMBEROF(mcc_emblem_fg))
		have_fg = ff_zlib_decompress(&mcc_emblem_fg[fg_id], s_fg_mask, sizeof(s_fg_mask));
	if (!have_fg)
	{
		/* Clean neutral crest silhouette when Season 2+ emblem is rendered offline without emblems_fg_atlas.png */
		short py, px;
		memset(s_fg_mask, 0, sizeof(s_fg_mask));
		for (py = 0; py < FF_ICON_HI_DIM; py++)
		{
			int dy = abs((int)py - (FF_ICON_HI_DIM / 2));
			for (px = 0; px < FF_ICON_HI_DIM; px++)
			{
				int dx = abs((int)px - (FF_ICON_HI_DIM / 2));
				int manh = dx + dy;
				if (manh <= 44)
				{
					int idx = py * FF_ICON_HI_DIM + px;
					unsigned char cls = (manh >= 37) ? 3 : 1;
					s_fg_mask[idx * 2] = (unsigned char)((cls << 6) | 63);
					s_fg_mask[idx * 2 + 1] = (cls == 3) ? 40 : (unsigned char)(235 - manh * 2);
				}
			}
		}
		have_fg = TRUE;
	}

	if (bg_id > 0)
	{
		if (s_bg_atlas_rgba)
		{
			unsigned long bg_tx = (unsigned long)(bg_id % 4) * 64UL;
			unsigned long bg_ty = (unsigned long)(bg_id / 4) * 64UL;
			if (bg_tx + 64UL <= s_bg_atlas_w && bg_ty + 64UL <= s_bg_atlas_h)
			{
				short py, px;
				for (py = 0; py < FF_ICON_HI_DIM; py++)
				{
					unsigned long sy = (unsigned long)(py >> 1);
					for (px = 0; px < FF_ICON_HI_DIM; px++)
					{
						unsigned long sx = (unsigned long)(px >> 1);
						size_t bi = ((size_t)(bg_ty + sy) * (size_t)s_bg_atlas_w + (size_t)(bg_tx + sx)) * 4u;
						int idx = py * FF_ICON_HI_DIM + px;
						s_bg_mask[idx * 2] = s_bg_atlas_rgba[bi];
						s_bg_mask[idx * 2 + 1] = s_bg_atlas_rgba[bi + 1];
					}
				}
				have_bg = TRUE;
			}
		}
		if (!have_bg)
			have_bg = ff_zlib_decompress(&mcc_emblem_bg[bg_id], s_bg_mask, sizeof(s_bg_mask));
	}

	if (have_fg)
	{
		real pri_r = (real)((col_pri >> 16) & 0xFF), pri_g = (real)((col_pri >> 8) & 0xFF), pri_b = (real)(col_pri & 0xFF);
		real sec_r = sec ? (real)((col_sec >> 16) & 0xFF) : pri_r;
		real sec_g = sec ? (real)((col_sec >> 8) & 0xFF) : pri_g;
		real sec_b = sec ? (real)(col_sec & 0xFF) : pri_b;
		real bg_r = (real)((col_bg >> 16) & 0xFF), bg_g = (real)((col_bg >> 8) & 0xFF), bg_b = (real)(col_bg & 0xFF);
		short py, px;

		for (py = 0; py < FF_ICON_HI_DIM; py++)
		{
			for (px = 0; px < FF_ICON_HI_DIM; px++)
			{
				int idx = py * FF_ICON_HI_DIM + px;
				real out_r = 0.0f, out_g = 0.0f, out_b = 0.0f, out_a = 0.0f;
				unsigned char b0, lum;
				unsigned char cls, a6;

				/* Beveled background plate tinted by col_bg */
				if (have_bg)
				{
					unsigned char ba = s_bg_mask[idx * 2];
					unsigned char blum = s_bg_mask[idx * 2 + 1];
					if (ba > 0)
					{
						real af = (real)ba / 255.0f;
						if (blum <= 24)
						{
							out_r = 6.0f; out_g = 10.0f; out_b = 18.0f;
						}
						else if (blum <= 165)
						{
							real shade = (real)blum / 148.0f;
							out_r = MIN(255.0f, bg_r * shade);
							out_g = MIN(255.0f, bg_g * shade);
							out_b = MIN(255.0f, bg_b * shade);
						}
						else
						{
							real spec_t = (real)(blum - 165) / 90.0f;
							real base_r = MIN(255.0f, bg_r * 1.12f);
							real base_g = MIN(255.0f, bg_g * 1.12f);
							real base_b = MIN(255.0f, bg_b * 1.12f);
							out_r = base_r + (255.0f - base_r) * spec_t * 0.85f;
							out_g = base_g + (255.0f - base_g) * spec_t * 0.85f;
							out_b = base_b + (255.0f - base_b) * spec_t * 0.85f;
						}
						out_a = af;
					}
				}

				/* 2px drop shadow behind visible foreground layers */
				if (px >= 2 && py >= 3)
				{
					int sidx = (py - 3) * FF_ICON_HI_DIM + (px - 2);
					unsigned char sb0 = s_fg_mask[sidx * 2];
					unsigned char scls = (unsigned char)(sb0 >> 6);
					unsigned char sa6 = sb0 & 63;
					if (scls != 0 && (sec || scls != 2) && sa6 > 0)
					{
						real sh_a = ((real)sa6 / 63.0f) * 0.55f;
						out_r *= (1.0f - sh_a);
						out_g *= (1.0f - sh_a);
						out_b *= (1.0f - sh_a);
						if (!have_bg && out_a < sh_a)
						{
							out_a = sh_a;
							out_r = 4.0f; out_g = 8.0f; out_b = 16.0f;
						}
					}
				}

				/* Halo 3 multi-layer foreground */
				b0 = s_fg_mask[idx * 2];
				lum = s_fg_mask[idx * 2 + 1];
				cls = (unsigned char)(b0 >> 6);
				a6 = (unsigned char)(b0 & 63);
				if (cls != 0 && (sec || cls != 2) && a6 > 0)
				{
					real fa = (real)a6 / 63.0f;
					real fr, fg_c, fb;
					real flum = (real)lum / 255.0f;

					if (cls == 3)
					{
						fr = 8.0f; fg_c = 12.0f; fb = 20.0f;
					}
					else if (cls == 2)
					{
						real sh = 0.28f + 0.72f * flum;
						real spec = (flum > 0.88f) ? (flum - 0.88f) * 1.4f * 255.0f : 0.0f;
						fr = MIN(255.0f, sec_r * sh + spec);
						fg_c = MIN(255.0f, sec_g * sh + spec);
						fb = MIN(255.0f, sec_b * sh + spec);
					}
					else
					{
						real sh = 0.22f + 0.78f * flum;
						real spec = (flum > 0.90f) ? (flum - 0.90f) * 1.6f * 255.0f : 0.0f;
						fr = MIN(255.0f, pri_r * sh + spec);
						fg_c = MIN(255.0f, pri_g * sh + spec);
						fb = MIN(255.0f, pri_b * sh + spec);
					}

					{
						real comb_a = fa + out_a * (1.0f - fa);
						if (comb_a > 0.001f)
						{
							out_r = (fr * fa + out_r * out_a * (1.0f - fa)) / comb_a;
							out_g = (fg_c * fa + out_g * out_a * (1.0f - fa)) / comb_a;
							out_b = (fb * fa + out_b * out_a * (1.0f - fa)) / comb_a;
						}
						out_a = comb_a;
					}
				}

				if (out_a < 0.01f)
				{
					s_pixels128[idx] = 0;
				}
				else
				{
					unsigned long oa = (unsigned long)PIN((long)(out_a * 255.0f + 0.5f), 0L, 255L);
					unsigned long or_c = (unsigned long)PIN((long)(out_r + 0.5f), 0L, 255L);
					unsigned long og_c = (unsigned long)PIN((long)(out_g + 0.5f), 0L, 255L);
					unsigned long ob_c = (unsigned long)PIN((long)(out_b + 0.5f), 0L, 255L);
					s_pixels128[idx] = (pixel32)((oa << 24) | (or_c << 16) | (og_c << 8) | ob_c);
				}
			}
		}

		if (global_d3d_device && ff_draw_hw_icon_pixels(key, s_pixels128, x0, y0, size, alpha))
			return;
	}

	{
		pixel32 grid[FF_ICON_GRID_DIM][FF_ICON_GRID_DIM];
		short py, px;
		for (py = 0; py < FF_ICON_GRID_DIM; py++)
		{
			for (px = 0; px < FF_ICON_GRID_DIM; px++)
			{
				grid[py][px] = have_fg ? s_pixels128[(py * 8 + 4) * FF_ICON_HI_DIM + (px * 8 + 4)] : col_pri;
			}
		}
		mesh = &s_emblem_mesh_cache[s_emblem_mesh_next];
		s_emblem_mesh_next = (s_emblem_mesh_next + 1) & 7;
		ff_build_merged_icon_mesh(grid, mesh, key);
		ff_draw_cached_icon_mesh(mesh, x0, y0, size, alpha);
	}
}

static void draw_screen_quad(short x0, short y0, short x1, short y1, pixel32 col)
{
	rectangle2d r;
	if (x1 <= x0 || y1 <= y0)
		return;
	r.x0 = x0;
	r.y0 = y0;
	r.x1 = x1;
	r.y1 = y1;
	draw_quad(&r, col);
}

static void draw_clipped_quad(short cx0, short cy0, short cx1, short cy1, short x0, short y0, short x1, short y1, pixel32 col)
{
	short rx0 = MAX(cx0, x0), ry0 = MAX(cy0, y0);
	short rx1 = MIN(cx1, x1), ry1 = MIN(cy1, y1);
	draw_screen_quad(rx0, ry0, rx1, ry1, col);
}

static boolean ff_resolve_cosmetic_nameplate_png(short id, char *out_path, size_t cap)
{
	char const *cos_dir;
	FILE *fp;

	if (!out_path || cap == 0 || id < 0 || id > FIREFIGHT_NAMEPLATE_MAX_ID)
		return FALSE;
	out_path[0] = '\0';

	/* Hub-mounted cosmetics directory (HALO_FABER_COSMETICS_DIR) */
	cos_dir = getenv("HALO_FABER_COSMETICS_DIR");
	if (cos_dir && cos_dir[0])
	{
		snprintf(out_path, cap, "%s/nameplates/np_%02d.png", cos_dir, (int)id);
		fp = platform_fopen_host(out_path, "rb");
		if (fp)
		{
			fclose(fp);
			return TRUE;
		}
		snprintf(out_path, cap, "%s/np_%02d.png", cos_dir, (int)id);
		fp = platform_fopen_host(out_path, "rb");
		if (fp)
		{
			fclose(fp);
			return TRUE;
		}
		out_path[0] = '\0';
	}

	/* On-demand streamed cache via FaberOnlineLite.dll */
	if (!fl_loader_is_hub_managed() && fl_loader_is_ready())
	{
		if (fl_loader_get_cosmetic_png((int)id, out_path, cap) && out_path[0])
		{
			fp = platform_fopen_host(out_path, "rb");
			if (fp)
			{
				fclose(fp);
				return TRUE;
			}
			out_path[0] = '\0';
		}
	}
	return FALSE;
}

static boolean ff_load_external_png(char const *path, pixel32 *out_pixels)
{
	FILE *fp;
	long sz;
	unsigned char *bytes;
	unsigned char *rgba;
	unsigned long pw = 0, ph = 0;
	int y, x;

	if (!path || !path[0] || !out_pixels)
		return FALSE;
	fp = platform_fopen_host(path, "rb");
	if (!fp)
		return FALSE;
	if (fseek(fp, 0, SEEK_END) != 0 || (sz = ftell(fp)) <= 8 || sz > (8L * 1024L * 1024L) ||
		fseek(fp, 0, SEEK_SET) != 0)
	{
		fclose(fp);
		return FALSE;
	}
	bytes = (unsigned char *)malloc((size_t)sz);
	if (!bytes)
	{
		fclose(fp);
		return FALSE;
	}
	if (fread(bytes, 1, (size_t)sz, fp) != (size_t)sz)
	{
		free(bytes);
		fclose(fp);
		return FALSE;
	}
	fclose(fp);

	rgba = hud_hires_decode_png_rgba(bytes, (unsigned long)sz, &pw, &ph);
	free(bytes);
	if (!rgba || pw == 0 || ph == 0)
	{
		if (rgba)
			free(rgba);
		return FALSE;
	}

	for (y = 0; y < FF_NP_H; y++)
	{
		unsigned long sy = (unsigned long)(((unsigned long long)y * ph) / FF_NP_H);
		if (sy >= ph) sy = ph - 1;
		for (x = 0; x < FF_NP_W; x++)
		{
			unsigned long sx = (unsigned long)(((unsigned long long)x * pw) / FF_NP_W);
			unsigned char const *px;
			if (sx >= pw) sx = pw - 1;
			px = rgba + (sy * pw + sx) * 4UL;
			out_pixels[y * FF_NP_W + x] = (pixel32)(
				((unsigned long)px[3] << 24) |
				((unsigned long)px[0] << 16) |
				((unsigned long)px[1] << 8) |
				(unsigned long)px[2]);
		}
	}
	free(rgba);
	return TRUE;
}

void firefight_draw_mcc_nameplate(
	short x0,
	short y0,
	short x1,
	short y1,
	short nameplate_id,
	pixel32 armor_accent,
	real alpha)
{
	short id = (short)PIN(nameplate_id, 0, FIREFIGHT_NAMEPLATE_MAX_ID);
	short w = (short)(x1 - x0);
	short h = (short)(y1 - y0);
	pixel32 border_col;
	boolean animated = firefight_stats_nameplate_is_animated(id);
	boolean hw_drawn = FALSE;
	unsigned long now_ms;

	if (w <= 8 || h <= 6)
		return;

	ff_consume_cosmetics_invalidation();

	border_col = ((armor_accent & 0x00FFFFFFUL) != 0)
		? (0xFF000000UL | (armor_accent & 0x00FFFFFFUL))
		: 0xFF38BDF8UL;
	now_ms = system_milliseconds();

	if (global_d3d_device)
	{
		unsigned long long key = 0x600000000000ULL | (unsigned long long)id;
		hw_drawn = ff_draw_hw_nameplate_pixels(key, NULL, x0, y0, x1, y1, alpha);
		if (!hw_drawn && (s_np_miss_ms[id] == 0 || (now_ms - s_np_miss_ms[id]) >= 15000UL))
		{
			static pixel32 s_np_pixels[FF_NP_W * FF_NP_H];
			char streamed_png[512];
			if (ff_resolve_cosmetic_nameplate_png(id, streamed_png, sizeof(streamed_png)) &&
				ff_load_external_png(streamed_png, s_np_pixels))
			{
				s_np_miss_ms[id] = 0;
				hw_drawn = ff_draw_hw_nameplate_pixels(key, s_np_pixels, x0, y0, x1, y1, alpha);
			}
			else
			{
				s_np_miss_ms[id] = now_ms ? now_ms : 1UL;
			}
		}
	}

	if (!hw_drawn)
	{
		/* Clean neutral local Halo frame when offline, signed out, or nameplate PNG is uncached */
		pixel32 bg_left = 0xE60B1828UL;
		pixel32 bg_right = ff_lerp_argb(0xE6050D1CUL, border_col, 0.16f);
		short b;
		for (b = 0; b < 4; b++)
		{
			short bx0 = (short)(x0 + (w * b) / 4);
			short bx1 = (b == 3) ? x1 : (short)(x0 + (w * (b + 1)) / 4);
			draw_screen_quad(bx0, y0, bx1, y1, ff_apply_alpha(ff_lerp_argb(bg_left, bg_right, (real)b / 3.0f), alpha));
		}
	}

	/* Live 60 FPS Per-Theme Animated Overlays (only when genuine centralized PNG nameplate is rendered) */
	if (hw_drawn && animated)
	{
		unsigned long ms = system_milliseconds();
		short cx0 = (short)(x0 + 4), cy0 = (short)(y0 + 1), cx1 = (short)(x1 - 1), cy1 = (short)(y1 - 1);
		short s;
		int p;

		if (id == 10 || id == 11 || id == 57)
		{
			/* Theme B: Flaming Embers / Yappening Confetti + Warm Metallic Sheen */
			real phase = (real)(ms % 2200UL) / 2200.0f;
			real beam_cx = (real)x0 - 20.0f + phase * ((real)w + 60.0f);
			for (s = 0; s < 5; s++)
			{
				short sy0 = (short)(y0 + 2 + (s * (h - 4)) / 5);
				short sy1 = (short)(y0 + 2 + ((s + 1) * (h - 4)) / 5);
				short sx0 = (short)(beam_cx - (real)s * 4.0f);
				draw_clipped_quad(cx0, cy0, cx1, cy1, sx0, sy0, (short)(sx0 + 14), sy1, ff_apply_alpha(0x34FFB438UL, alpha));
			}
			for (p = 0; p < 8; p++)
			{
				real pt = fmodf((real)(ms + (unsigned long)(p * 310)) / 1450.0f, 1.0f);
				short px = (short)(x0 + 8 + ((p * 37 + (int)(sinf(pt * 6.28f) * 8.0f)) % MAX(16, w - 16)));
				short py = (short)(y1 - 3 - (short)(pt * (real)(h - 6)));
				real pa = sinf(pt * 3.14159f) * alpha;
				pixel32 ec = (id == 57 && (p & 1)) ? 0xEE58E8FFUL : ((p & 1) ? 0xEEFFDD55UL : 0xEEFF6622UL);
				draw_clipped_quad(cx0, cy0, cx1, cy1, px, py, (short)(px + 3), (short)(py + 2), ff_apply_alpha(ec, pa));
			}
		}
		else if (id == 12 || id == 58)
		{
			/* Theme C: Forerunner Scanwave & Outbreak Bio-Spore Pulse */
			real sweep = fmodf((real)ms / 2400.0f, 1.0f);
			short sx = (short)(x0 + (short)(sweep * (real)w));
			pixel32 wc = (id == 58) ? 0x5264F848UL : 0x5248E8FFUL;
			draw_clipped_quad(cx0, cy0, cx1, cy1, (short)(sx - 10), cy0, (short)(sx + 10), cy1, ff_apply_alpha(wc, alpha));
			draw_clipped_quad(cx0, cy0, cx1, cy1, (short)(sx - 1), cy0, (short)(sx + 2), cy1, ff_apply_alpha(0x72FFFFFFUL, alpha));
			for (p = 0; p < 6; p++)
			{
				real pt = fmodf((real)(ms + (unsigned long)(p * 470)) / 1900.0f, 1.0f);
				short px = (short)(x0 + 16 + ((p * 43) % MAX(20, w - 24)));
				short py = (short)(cy0 + 3 + ((p * 17) % MAX(8, h - 8)));
				draw_clipped_quad(cx0, cy0, cx1, cy1, px, py, (short)(px + 2), (short)(py + 2),
					ff_apply_alpha((id == 58) ? 0xCC9CFF58UL : 0xCC70F2FFUL, sinf(pt * 3.14159f) * alpha));
			}
		}
		else if (id == 13 || id >= 16)
		{
			/* Theme D: Slipspace / Platinum Dual Chromatic Portal Sweep + Diamond Sparkles */
			real p1 = fmodf((real)ms / 2100.0f, 1.0f);
			short bx = (short)(x0 - 24 + (short)(p1 * (real)(w + 56)));
			draw_clipped_quad(cx0, cy0, cx1, cy1, bx, cy0, (short)(bx + 18), cy1, ff_apply_alpha(0x349872FFUL, alpha));
			draw_clipped_quad(cx0, cy0, cx1, cy1, (short)(bx + 8), cy0, (short)(bx + 16), cy1, ff_apply_alpha(0x406CF4FFUL, alpha));
			for (p = 0; p < 7; p++)
			{
				real pt = fmodf((real)(ms + (unsigned long)(p * 370)) / 1600.0f, 1.0f);
				short px = (short)(x0 + w / 4 + ((p * 31 + (int)(pt * 24.0f)) % MAX(16, (w * 3) / 4 - 12)));
				short py = (short)(cy0 + 4 + ((p * 19) % MAX(8, h - 10)));
				draw_clipped_quad(cx0, cy0, cx1, cy1, px, py, (short)(px + 2), (short)(py + 2),
					ff_apply_alpha(0xEECCFAFFUL, sinf(pt * 3.14159f) * alpha));
			}
		}
		else
		{
			/* Theme A: Orbital / Winter / Anniversary Gold Holographic Sheen & Snow/Starfield */
			real phase = (real)(ms % 2800UL) / 2800.0f;
			real beam_cx = (real)x0 - 24.0f + phase * ((real)w + 72.0f);
			pixel32 star_col = (id == 56) ? 0xEEE8FAFFUL : ((id == 59 || id == 14) ? 0xEEFFE470UL : 0xEEB8EFFFUL);
			for (s = 0; s < 4; s++)
			{
				short sy0 = (short)(y0 + 2 + (s * (h - 4)) / 4);
				short sy1 = (short)(y0 + 2 + ((s + 1) * (h - 4)) / 4);
				short sx0 = (short)(beam_cx - (real)s * 3.0f);
				draw_clipped_quad(cx0, cy0, cx1, cy1, sx0, sy0, (short)(sx0 + 14), sy1, ff_apply_alpha(0x2EFFFFFFUL, alpha));
			}
			for (p = 0; p < 7; p++)
			{
				real pt = fmodf((real)(ms + (unsigned long)(p * 410)) / 2100.0f, 1.0f);
				short px = (short)(x0 + 12 + ((p * 41) % MAX(16, w - 20)));
				short py = (id == 56)
					? (short)(cy0 + (short)(pt * (real)(h - 6)))
					: (short)(cy0 + 4 + ((p * 13) % MAX(8, h - 10)));
				draw_clipped_quad(cx0, cy0, cx1, cy1, px, py, (short)(px + 2), (short)(py + 2),
					ff_apply_alpha(star_col, sinf(pt * 3.14159f) * alpha));
			}
		}

		{
			real pulse = 0.5f + 0.5f * sinf((real)ms * 0.0055f);
			border_col = ff_lerp_argb(border_col, 0xFFFFFFFFUL, 0.35f * pulse);
		}
	}

	/* Left accent bar & outer frame */
	{
		pixel32 bc = ff_apply_alpha(border_col, alpha);
		draw_screen_quad(x0, y0, (short)(x0 + 4), y1, bc);
		draw_screen_quad(x0, y0, x1, (short)(y0 + 1), bc);
		draw_screen_quad(x0, (short)(y1 - 1), x1, y1, bc);
		draw_screen_quad((short)(x1 - 1), y0, x1, y1, bc);
	}
}

void firefight_draw_visor_accent_strip(
	short x0,
	short y0,
	short x1,
	short y1,
	short visor_style,
	real alpha)
{
	struct faber_visor_style_desc const *vs;
	short w = (short)(x1 - x0);
	short h = (short)(y1 - y0);
	short sx0, sx1, sy0, sy1, band;
	pixel32 hi_c, lo_c;

	if (w < 24 || h < 8 || alpha <= 0.01f || !firefight_stats_visors_enabled())
		return;
	vs = faber_armor_visor_style_get(visor_style);
	if (!vs)
		return;

	hi_c = 0xFF000000UL |
		((unsigned long)vs->hi_r << 16) |
		((unsigned long)vs->hi_g << 8) |
		(unsigned long)vs->hi_b;
	lo_c = 0xFF000000UL |
		((unsigned long)vs->lo_r << 16) |
		((unsigned long)vs->lo_g << 8) |
		(unsigned long)vs->lo_b;

	sx0 = (short)(x1 - 4);
	sx1 = (short)(x1 - 1);
	sy0 = (short)(y0 + 1);
	sy1 = (short)(y1 - 1);
	if (sx0 <= x0 + 6 || sy1 <= sy0)
		return;

	draw_screen_quad((short)(sx0 - 1), sy0, sx0, sy1, ff_apply_alpha(0xA0040810UL, alpha));
	for (band = 0; band < 4; band++)
	{
		short by0 = (short)(sy0 + ((sy1 - sy0) * band) / 4);
		short by1 = (band == 3) ? sy1 : (short)(sy0 + ((sy1 - sy0) * (band + 1)) / 4);
		pixel32 col = ff_lerp_argb(hi_c, lo_c, (real)band / 3.0f);
		draw_screen_quad(sx0, by0, sx1, by1, ff_apply_alpha(col, alpha));
	}
}

void firefight_hud_draw_pgcr_extras(
	long mvp_player_index,
	short mvp_row)
{
	static unsigned long s_pgcr_anim_start_ms = 0;
	static long s_last_pgcr_mvp = -999;
	unsigned long now_ms = system_milliseconds();
	real anim_t;
	long font_index = hud_get_font_index();
	struct font_header *font;
	short line_height;
	real vx0 = (real)(-render.camera.viewport_bounds.x0);
	real vy0 = (real)(-render.camera.viewport_bounds.y0);
	real scale = 1.0f;
	long local_p = local_player_get_player_index(0);
	short top_medal_ids[3] = { NONE, NONE, NONE };
	short top_medal_counts[3] = { 0, 0, 0 };
	short top_medal_num = 0;
	struct firefight_postgame_xp_summary xp_sum;
	struct firefight_emblem_info emb;
	real_argb_color gold = { 1.0f, 1.0f, 0.85f, 0.28f };
	real_argb_color cyan = { 1.0f, 0.62f, 0.85f, 1.0f };
	real_argb_color white = { 1.0f, 0.95f, 0.95f, 0.95f };
	real_argb_color green = { 1.0f, 0.38f, 1.0f, 0.52f };

	if (font_index == NONE)
		return;
	font = font_definition_get(font_index);
	if (!font)
		return;
	line_height = (short)(font->ascending_height + font->descending_height);
	if (line_height <= 0)
		return;

	if (s_last_pgcr_mvp != mvp_player_index || (now_ms - s_pgcr_anim_start_ms) > 60000UL)
	{
		s_last_pgcr_mvp = mvp_player_index;
		s_pgcr_anim_start_ms = now_ms;
	}
	anim_t = PIN((real)(now_ms - s_pgcr_anim_start_ms) / 1800.0f, 0.0f, 1.0f);

	/* Top performer [MVP] row highlight */
	if (mvp_player_index != NONE && mvp_row >= 8)
	{
		real ry = (real)(mvp_row * 18);
		ff_draw_quad(vx0, vy0, scale, 42.0f, ry - 1.0f, 594.0f, ry + 17.0f, 0x28FFD040);
		ff_draw_quad(vx0, vy0, scale, 6.0f, ry + 1.0f, 40.0f, ry + 15.0f, 0xFFE8B828);
		ff_draw_quad(vx0, vy0, scale, 7.0f, ry + 2.0f, 39.0f, ry + 14.0f, 0xE6382406);
		ff_draw_text(font_index, line_height, vx0, vy0, scale,
			"MVP", 7.0f, 39.0f, ry + 1.5f, 0.50f, _ff_text_center, &gold);
	}

	/* Left PGCR showcase: local nameplate and top 3 medals */
	{
		real lx0 = 45.0f, ly0 = 326.0f, lx1 = 308.0f, ly1 = 406.0f;
		long target_p = (local_p != NONE) ? local_p : mvp_player_index;
		long medals_bmp = campaign_medals_bitmap();
		short m;

		firefight_stats_get_emblem(NONE, &emb);
		ff_draw_box(vx0, vy0, scale, lx0, ly0, lx1, ly1, 18.0f, FF_HUD_PANEL_FILL, FF_HUD_PANEL_EDGE);
		firefight_draw_mcc_nameplate(
			(short)(vx0 + lx0 + 2.0f),
			(short)(vy0 + ly0 + 2.0f),
			(short)(vx0 + lx1 - 2.0f),
			(short)(vy0 + ly0 + 19.0f),
			emb.nameplate,
			0,
			0.85f);
		firefight_draw_visor_accent_strip(
			(short)(vx0 + lx0 + 2.0f),
			(short)(vy0 + ly0 + 2.0f),
			(short)(vx0 + lx1 - 2.0f),
			(short)(vy0 + ly0 + 19.0f),
			faber_armor_get_visor_style(NONE),
			0.85f);
		ff_draw_text(font_index, line_height, vx0, vy0, scale,
			"TOP MEDALS & MVP SHOWCASE", lx0 + 8.0f, lx1 - 8.0f, ly0 + 3.0f,
			0.52f, _ff_text_left, &gold);

		top_medal_num = firefight_stats_get_player_top_medals(target_p, top_medal_ids, top_medal_counts, 3);
		if (top_medal_num <= 0)
		{
			ff_draw_text(font_index, line_height, vx0, vy0, scale,
				"NO MEDALS EARNED THIS MATCH", lx0 + 10.0f, lx1 - 10.0f, ly0 + 42.0f,
				0.54f, _ff_text_center, &cyan);
		}
		else
		{
			real slot_w = (lx1 - lx0 - 16.0f) / 3.0f;
			for (m = 0; m < top_medal_num; m++)
			{
				short mid = top_medal_ids[m];
				real sx0 = lx0 + 8.0f + (real)m * slot_w;
				real scx = sx0 + slot_w * 0.5f;
				struct bitmap_data *bmp = (medals_bmp != NONE && mid >= 0 && mid < NUMBER_OF_CAMPAIGN_MEDALS)
					? bitmap_group_try_and_get_bitmap(medals_bmp, mid)
					: NULL;
				char cnt_str[24];
				char lbl_str[32];

				ff_draw_quad(vx0, vy0, scale, sx0 + 2.0f, ly0 + 22.0f, sx0 + slot_w - 2.0f, ly1 - 4.0f, 0x6008182E);
				if (bmp)
				{
					rectangle2d mb;
					mb.x0 = (short)(vx0 + scx - 15.0f);
					mb.x1 = (short)(vx0 + scx + 15.0f);
					mb.y0 = (short)(vy0 + ly0 + 24.0f);
					mb.y1 = (short)(vy0 + ly0 + 54.0f);
					draw_bitmap_in_rect(bmp, &mb, NULL, NULL, 0xFFFFFFFF, NULL, TRUE);
				}
				else
				{
					ff_draw_quad(vx0, vy0, scale, scx - 10.0f, ly0 + 27.0f, scx + 10.0f, ly0 + 47.0f, 0xFFD4A838);
				}

				snprintf(cnt_str, sizeof(cnt_str), "x%d", (int)top_medal_counts[m]);
				ff_draw_text(font_index, line_height, vx0, vy0, scale,
					cnt_str, sx0 + 4.0f, sx0 + slot_w - 4.0f, ly0 + 24.0f,
					0.52f, _ff_text_right, &gold);

				if (mid >= 0 && mid < NUMBER_OF_CAMPAIGN_MEDALS && campaign_medal_descriptions[mid].label)
				{
					snprintf(lbl_str, sizeof(lbl_str), "%.13s", campaign_medal_descriptions[mid].label);
					ff_draw_text(font_index, line_height, vx0, vy0, scale,
						lbl_str, sx0 + 2.0f, sx0 + slot_w - 2.0f, ly0 + 58.0f,
						0.45f, _ff_text_center, &white);
				}
			}
		}
	}

	/* Right PGCR showcase: Career XP breakdown and rank bar */
	{
		real rx0 = 316.0f, ry0 = 326.0f, rx1 = 595.0f, ry1 = 406.0f;
		char hdr_right[48];
		char rk_line[64];
		char xp_line[80];
		char bar_label[48];
		long disp_xp_in_rank;
		long span_xp;
		real fill_frac;

		firefight_stats_get_postgame_xp_summary(&xp_sum);
		ff_draw_box(
			vx0, vy0, scale, rx0, ry0, rx1, ry1, 18.0f,
			FF_HUD_PANEL_FILL,
			xp_sum.promoted ? 0xFFFFD038 : FF_HUD_PANEL_EDGE);

		ff_draw_text(font_index, line_height, vx0, vy0, scale,
			xp_sum.promoted ? "RANK PROMOTED!" : "CAREER XP PROGRESSION",
			rx0 + 8.0f, rx0 + 175.0f, ry0 + 3.0f,
			0.52f, _ff_text_left, xp_sum.promoted ? &gold : &white);

		snprintf(hdr_right, sizeof(hdr_right), "+%ld XP EARNED", (long)(xp_sum.total_gained_xp * anim_t + 0.5f));
		ff_draw_text(font_index, line_height, vx0, vy0, scale,
			hdr_right, rx0 + 176.0f, rx1 - 8.0f, ry0 + 3.0f,
			0.52f, _ff_text_right, &green);

		/* Rank Icon + Rank Title & Tour */
		firefight_draw_mcc_rank_icon(
			(short)(vx0 + rx0 + 8.0f),
			(short)(vy0 + ry0 + 24.0f),
			32,
			xp_sum.after_rank.tour_number,
			xp_sum.after_rank.rank_in_tour,
			1.0f);

		snprintf(
			rk_line,
			sizeof(rk_line),
			"%s (%s - Rk %d)",
			xp_sum.after_rank.rank_name,
			xp_sum.after_rank.tour_name,
			(int)xp_sum.after_rank.rank_in_tour);
		ff_draw_text(font_index, line_height, vx0, vy0, scale,
			rk_line, rx0 + 46.0f, rx1 - 8.0f, ry0 + 23.0f,
			0.54f, _ff_text_left, &gold);

		snprintf(
			xp_line,
			sizeof(xp_line),
			"KILLS +%ld  |  MEDALS +%ld  |  BONUS +%ld",
			xp_sum.combat_xp,
			xp_sum.medal_xp,
			xp_sum.match_bonus_xp);
		ff_draw_text(font_index, line_height, vx0, vy0, scale,
			xp_line, rx0 + 46.0f, rx1 - 8.0f, ry0 + 39.0f,
			0.46f, _ff_text_left, &cyan);

		/* Animated XP Progress Bar */
		span_xp = MAX(1L, xp_sum.after_rank.xp_for_next_rank);
		disp_xp_in_rank = (long)((real)xp_sum.after_rank.xp_in_rank * anim_t + 0.5f);
		fill_frac = PIN((real)disp_xp_in_rank / (real)span_xp, 0.0f, 1.0f);

		{
			real bx0 = rx0 + 8.0f, by0 = ry0 + 60.0f, bx1 = rx1 - 8.0f, by1 = ry0 + 76.0f;
			real fill_w = (bx1 - bx0 - 2.0f) * fill_frac;

			ff_draw_quad(vx0, vy0, scale, bx0, by0, bx1, by1, FF_HUD_PANEL_EDGE);
			ff_draw_quad(vx0, vy0, scale, bx0 + 1.0f, by0 + 1.0f, bx1 - 1.0f, by1 - 1.0f, 0xD8061020);
			if (fill_w > 1.0f)
			{
				ff_draw_quad(
					vx0, vy0, scale,
					bx0 + 1.0f, by0 + 1.0f, bx0 + 1.0f + fill_w, by1 - 1.0f,
					xp_sum.promoted ? 0xFFE8B828 : FF_HUD_PANEL_EDGE);
			}
			snprintf(bar_label, sizeof(bar_label), "%ld / %ld XP", disp_xp_in_rank, span_xp);
			ff_draw_text(font_index, line_height, vx0, vy0, scale,
				bar_label, bx0 + 4.0f, bx1 - 4.0f, by0 + 1.5f,
				0.48f, _ff_text_center, &white);
		}
	}
}

/* ---------- Client-Side Mythic Armor Effects (FX_ID:0..15) */

enum ff_armor_fx_style
{
	_ff_fx_none = 0,
	_ff_fx_aura,
	_ff_fx_mist,
	_ff_fx_sparks,
	_ff_fx_flame,
	_ff_fx_ring,
	_ff_fx_spore,
	_ff_fx_confetti,
	_ff_fx_lightning
};

struct ff_armor_fx_spec
{
	short anchor; /* 0=none, 1=spine, 2=head, 3=aura */
	short style;
	unsigned char hi_r, hi_g, hi_b;
	unsigned char lo_r, lo_g, lo_b;
};

static struct ff_armor_fx_spec const k_ff_armor_fx_specs[16] =
{
	{ 0, _ff_fx_none,      100, 116, 139,  30,  41,  59 },
	{ 1, _ff_fx_aura,       56, 189, 248,   3, 105, 161 },
	{ 2, _ff_fx_mist,      186, 230, 253,   2, 132, 199 },
	{ 1, _ff_fx_sparks,    250, 204,  21, 180,  83,   9 },
	{ 2, _ff_fx_flame,     168,  85, 247,  76,  29, 149 },
	{ 1, _ff_fx_ring,       34, 197,  94,  20,  83,  45 },
	{ 1, _ff_fx_sparks,    251, 146,  60, 154,  52,  18 },
	{ 3, _ff_fx_mist,      224, 242, 254,  14, 165, 233 },
	{ 1, _ff_fx_spore,     163, 230,  53,  54,  83,  20 },
	{ 2, _ff_fx_confetti,  244, 114, 182, 253, 224,  71 },
	{ 2, _ff_fx_flame,     251, 146,  60, 220,  38,  38 },
	{ 2, _ff_fx_ring,      103, 232, 249,  37,  99, 235 },
	{ 1, _ff_fx_lightning,  56, 189, 248,  99, 102, 241 },
	{ 2, _ff_fx_flame,      96, 165, 250,  29,  78, 216 },
	{ 2, _ff_fx_ring,      103, 232, 249, 129, 140, 248 },
	{ 3, _ff_fx_lightning, 244, 114, 182,  56, 189, 248 }
};

static struct bitmap_data s_fx_glow_bitmap;
static IDirect3DDevice8 *s_fx_glow_device = NULL;

static struct bitmap_data *ff_get_armor_fx_glow_bitmap(void)
{
	pixel32 pixels[64 * 64];
	D3DLOCKED_RECT locked_rect;
	int y, x;

	if (!global_d3d_device)
		return NULL;
	if (s_fx_glow_device != global_d3d_device)
	{
		if (s_fx_glow_bitmap.hardware_format)
			IDirect3DTexture8_Release((IDirect3DTexture8 *)s_fx_glow_bitmap.hardware_format);
		csmemset(&s_fx_glow_bitmap, 0, sizeof(s_fx_glow_bitmap));
		s_fx_glow_device = global_d3d_device;
	}
	if (s_fx_glow_bitmap.hardware_format)
		return &s_fx_glow_bitmap;

	csmemset(&s_fx_glow_bitmap, 0, sizeof(s_fx_glow_bitmap));
	s_fx_glow_bitmap.signature = 'bitm';
	s_fx_glow_bitmap.width = 64;
	s_fx_glow_bitmap.height = 64;
	s_fx_glow_bitmap.depth = 1;
	s_fx_glow_bitmap.type = 0;
	s_fx_glow_bitmap.format = 11; /* _bitmap_format_a8r8g8b8 */
	s_fx_glow_bitmap.flags = 1;
	s_fx_glow_bitmap.mipmap_count = 0;
	s_fx_glow_bitmap.pixels_offset = 0;
	s_fx_glow_bitmap.pixels_size = 64 * 64 * 4;
	s_fx_glow_bitmap.tag_index = NONE;
	s_fx_glow_bitmap.cache_block_index = NONE;

	if (IDirect3DDevice8_CreateTexture(
			global_d3d_device, 64, 64, 1, 0, D3DFMT_A8R8G8B8, D3DPOOL_MANAGED,
			(IDirect3DTexture8 **)&s_fx_glow_bitmap.hardware_format) < 0)
	{
		s_fx_glow_bitmap.hardware_format = NULL;
		return NULL;
	}

	for (y = 0; y < 64; y++)
	{
		real dy = (((real)y + 0.5f) / 32.0f) - 1.0f;
		for (x = 0; x < 64; x++)
		{
			real dx = (((real)x + 0.5f) / 32.0f) - 1.0f;
			real r = square_root(dx * dx + dy * dy);
			real g = (r < 1.0f) ? (1.0f - r) : 0.0f;
			unsigned int a = (unsigned int)(g * g * 255.0f + 0.5f);
			if (a > 255u) a = 255u;
			pixels[y * 64 + x] = ((pixel32)a << 24) | 0x00FFFFFFUL;
		}
	}

	csmemset(&locked_rect, 0, sizeof(locked_rect));
	if (IDirect3DTexture8_LockRect(
			(IDirect3DTexture8 *)s_fx_glow_bitmap.hardware_format,
			0, &locked_rect, NULL, D3DLOCK_NOOVERWRITE) >= 0 && locked_rect.pBits)
	{
		rasterizer_xbox_bitmap_swizzle2d_long(locked_rect.pBits, pixels, 64, 64);
		IDirect3DTexture8_UnlockRect((IDirect3DTexture8 *)s_fx_glow_bitmap.hardware_format, 0);
	}
	return &s_fx_glow_bitmap;
}

void firefight_hud_draw_armor_fx(void)
{
	extern boolean cinematic_in_progress(void);
	short local_fx_id;
	struct bitmap_data *glow;
	struct data_iterator pit;
	struct player_datum *pd;
	unsigned long now_ms;
	real t_sec, vw, vh;
	short vx0, vy0, vx1, vy1;

	if (!global_d3d_device || !player_data || !firefight_stats_armor_fx_enabled() || cinematic_in_progress())
		return;

	local_fx_id = firefight_stats_get_armor_fx();
	glow = ff_get_armor_fx_glow_bitmap();
	if (!glow || !glow->hardware_format)
		return;

	vx0 = render.camera.viewport_bounds.x0;
	vy0 = render.camera.viewport_bounds.y0;
	vx1 = render.camera.viewport_bounds.x1;
	vy1 = render.camera.viewport_bounds.y1;
	vw = (real)(vx1 - vx0);
	vh = (real)(vy1 - vy0);
	if (vw <= 1.0f || vh <= 1.0f)
		return;

	now_ms = system_milliseconds();
	t_sec = (real)(now_ms % 600000UL) * 0.001f;

	data_iterator_new(&pit, player_data);
	while ((pd = (struct player_datum *)data_iterator_next(&pit)) != NULL)
	{
		short fx_id;
		struct ff_armor_fx_spec const *spec;
		struct unit_datum *ud;
		real_point3d origin, anchor;
		struct collision_result col;
		real dist;
		int i, pcount = 14;

		if (pd->quit_out_of_game || pd->unit_index == NONE)
			continue;
		fx_id = (pd->local_player_index != NONE)
			? local_fx_id
			: faber_armor_get_peer_armor_fx(pd->name);
		if (fx_id <= 0 || fx_id >= FABER_ARMOR_FX_COUNT)
			continue;

		ud = (struct unit_datum *)object_try_and_get_and_verify_type(pd->unit_index, _object_mask_unit);
		if (!ud || TEST_FLAG(ud->object.damage_flags, _object_dead_bit))
			continue;

		spec = &k_ff_armor_fx_specs[fx_id];
		object_get_origin(pd->unit_index, &origin);
		anchor = origin;
		anchor.z += (spec->anchor == 2) ? 0.58f : ((spec->anchor == 3) ? 0.42f : 0.36f);

		dist = distance3d(&render.camera.position, &anchor);
		if (dist < 0.45f || dist > 45.0f)
			continue;

		if (collision_test_line(_collision_test_for_line_of_sight_flags, &render.camera.position, &anchor, pd->unit_index, &col) &&
			col.t < 0.92f)
		{
			continue;
		}

		for (i = 0; i < pcount; i++)
		{
			real phase = t_sec * 1.65f + (real)i * 0.4487989f;
			real cyc = phase - (real)(int)phase;
			real ang = phase * 2.1f + (real)i * 1.0471975f;
			real_point3d wp = anchor;
			real_point3d vp;
			real_point2d sp;
			real sz_px, mix;
			unsigned char r, g, b, a;
			pixel32 col_argb;
			rectangle2d dst;

			if (spec->style == _ff_fx_flame)
			{
				real rad = 0.08f * (1.0f - cyc * 0.55f);
				wp.x += (real)cos((double)ang) * rad;
				wp.y += (real)sin((double)ang) * rad;
				wp.z += cyc * 0.24f - 0.04f;
			}
			else if (spec->style == _ff_fx_ring)
			{
				real rad = 0.21f;
				wp.x += (real)cos((double)ang) * rad;
				wp.y += (real)sin((double)ang) * rad;
				wp.z += (real)sin((double)(t_sec * 2.4f + (real)i * 0.4f)) * 0.03f;
			}
			else if (spec->style == _ff_fx_lightning)
			{
				real rad = 0.16f + 0.08f * (real)sin((double)(phase * 7.3f));
				wp.x += (real)cos((double)(ang * 2.7f)) * rad;
				wp.y += (real)sin((double)(ang * 2.7f)) * rad;
				wp.z += ((real)((i % 5) - 2)) * 0.08f;
			}
			else if (spec->style == _ff_fx_confetti)
			{
				real rad = 0.18f * cyc + 0.06f;
				wp.x += (real)cos((double)ang) * rad;
				wp.y += (real)sin((double)ang) * rad;
				wp.z += 0.22f - cyc * 0.36f;
			}
			else if (spec->style == _ff_fx_spore)
			{
				real rad = 0.22f + 0.08f * (real)sin((double)phase);
				wp.x += (real)cos((double)(ang * 0.7f)) * rad;
				wp.y += (real)sin((double)(ang * 0.7f)) * rad;
				wp.z += (cyc - 0.5f) * 0.28f;
			}
			else
			{
				real rad = 0.15f + 0.07f * cyc;
				wp.x += (real)cos((double)ang) * rad;
				wp.y += (real)sin((double)ang) * rad;
				wp.z += (cyc - 0.35f) * 0.24f;
			}

			matrix4x3_transform_point(&render.frustum.world_to_view, &wp, &vp);
			if (!render_camera_view_to_screen(&render.camera, &render.frustum, &vp, &sp))
				continue;

			sz_px = (vh * 0.14f) / (dist > 0.6f ? dist : 0.6f);
			if (spec->style == _ff_fx_flame) sz_px *= 1.25f;
			else if (spec->style == _ff_fx_ring) sz_px *= 0.85f;
			if (sz_px < 4.0f) sz_px = 4.0f;
			if (sz_px > 42.0f) sz_px = 42.0f;

			sp.x -= (real)render.camera.viewport_bounds.x0;
			sp.y -= (real)render.camera.viewport_bounds.y0;
			dst.x0 = (short)(sp.x - sz_px * 0.5f);
			dst.y0 = (short)(sp.y - sz_px * 0.5f);
			dst.x1 = (short)(sp.x + sz_px * 0.5f);
			dst.y1 = (short)(sp.y + sz_px * 0.5f);
			if (dst.x1 <= 0 || dst.x0 >= (short)(vx1 - vx0) || dst.y1 <= 0 || dst.y0 >= (short)(vy1 - vy0))
				continue;

			mix = (i & 1) ? 0.75f : 0.25f;
			if (spec->style == _ff_fx_confetti)
			{
				static unsigned char const k_conf[4][3] =
				{
					{ 244, 114, 182 }, { 253, 224, 71 }, { 56, 189, 248 }, { 52, 211, 153 }
				};
				r = k_conf[i & 3][0];
				g = k_conf[i & 3][1];
				b = k_conf[i & 3][2];
			}
			else
			{
				r = (unsigned char)((real)spec->lo_r + ((real)spec->hi_r - (real)spec->lo_r) * mix);
				g = (unsigned char)((real)spec->lo_g + ((real)spec->hi_g - (real)spec->lo_g) * mix);
				b = (unsigned char)((real)spec->lo_b + ((real)spec->hi_b - (real)spec->lo_b) * mix);
			}
			a = (unsigned char)(140.0f + 90.0f * (1.0f - cyc));
			col_argb = ((pixel32)a << 24) | ((pixel32)r << 16) | ((pixel32)g << 8) | (pixel32)b;
			draw_bitmap_in_rect(glow, &dst, NULL, NULL, col_argb, NULL, TRUE);
		}
	}
}

/* ---------- Client-Side Weapon Skins, Armor Skins & Visor Shader Pass (v4.4.0) */

struct ff_skin_spec
{
	short pattern; /* 0=stock, 1=matte, 2=camo, 3=alloy, 4=stripe, 5=hazard, 6=circuit, 7=mythic */
	unsigned char hi_r, hi_g, hi_b;
	unsigned char lo_r, lo_g, lo_b;
	unsigned char sp_r, sp_g, sp_b;
};

static struct ff_skin_spec const k_ff_visor_specs[16] = {
	{ 0, 250, 204,  21, 133,  77,  14, 254, 240, 138 },
	{ 3, 226, 232, 240,  71,  85, 105, 248, 250, 252 },
	{ 1, 132, 169, 108,  54,  77,  41, 163, 190, 140 },
	{ 3,  59, 130, 246,  30,  58, 138, 147, 197, 253 },
	{ 1,  71,  85, 105,   9,  13,  22, 148, 163, 184 },
	{ 3, 239,  68,  68, 127,  29,  29, 252, 165, 165 },
	{ 3,  34, 197,  94,  20,  83,  45, 134, 239, 172 },
	{ 6,  34, 211, 238,  14, 116, 144, 165, 243, 252 },
	{ 3, 168,  85, 247,  76,  29, 149, 216, 180, 254 },
	{ 3, 251, 146,  60, 124,  45,  18, 253, 186, 116 },
	{ 3, 248, 250, 252, 100, 116, 139, 255, 255, 255 },
	{ 5, 163, 230,  53,  54,  83,  20, 217, 249, 157 },
	{ 6,  96, 165, 250,  29,  78, 216, 191, 219, 254 },
	{ 6, 253, 224,  71, 234,  88,  12, 254, 249, 195 },
	{ 6, 103, 232, 249,  99, 102, 241, 224, 242, 254 },
	{ 7, 244, 114, 182,  56, 189, 248, 253, 224,  71 }
};

static struct ff_skin_spec const k_ff_weapon_skins[16] = {
	{ 0, 148, 163, 184,  51,  65,  85, 203, 213, 225 },
	{ 1, 132, 169, 108,  54,  77,  41, 163, 190, 140 },
	{ 2, 214, 180, 124, 120,  88,  48, 238, 214, 168 },
	{ 1, 100, 116, 139,  15,  23,  42, 148, 163, 184 },
	{ 3, 203, 213, 225,  71,  85, 105, 248, 250, 252 },
	{ 2, 234,  88,  12, 124,  45,  18, 251, 146,  60 },
	{ 4, 226, 232, 240,  56, 189, 248, 240, 249, 255 },
	{ 3, 168,  85, 247,  59,   7, 100, 216, 180, 254 },
	{ 6,  56, 189, 248,  12,  74, 110, 125, 211, 252 },
	{ 5, 163, 230,  53,  54,  83,  20, 190, 242, 100 },
	{ 5, 239,  68,  68, 127,  29,  29, 250, 204,  21 },
	{ 3, 250, 204,  21, 133,  77,  14, 254, 240, 138 },
	{ 6, 245, 158,  11,  69,  26,   3, 103, 232, 249 },
	{ 1,  99, 102, 241,  17,  24,  39, 165, 180, 252 },
	{ 6, 103, 232, 249,  49,  46, 129, 224, 242, 254 },
	{ 7, 244, 114, 182,  14, 116, 144, 253, 224,  71 }
};

static struct ff_skin_spec const k_ff_armor_skins[16] = {
	{ 0, 148, 163, 184,  51,  65,  85, 203, 213, 225 },
	{ 1, 101, 138,  76,  38,  56,  28, 163, 190, 140 },
	{ 2, 226, 232, 240, 100, 116, 139, 255, 255, 255 },
	{ 3,  59, 130, 246,  30,  58, 138, 147, 197, 253 },
	{ 3, 203, 213, 225,  51,  65,  85, 248, 250, 252 },
	{ 2, 217, 119,   6, 120,  53,  15, 253, 186, 116 },
	{ 4, 186, 230, 253,  30,  64, 175, 240, 249, 255 },
	{ 3, 168,  85, 247,  76,  29, 149, 233, 213, 255 },
	{ 2,  34, 197,  94,  20,  83,  45, 134, 239, 172 },
	{ 5, 163, 230,  53,  63,  98,  18, 217, 249, 157 },
	{ 4, 239,  68,  68, 127,  29,  29, 252, 165, 165 },
	{ 1,  71,  85, 105,   9,  13,  22, 148, 163, 184 },
	{ 3, 250, 204,  21, 113,  63,  18, 254, 249, 195 },
	{ 6,  96, 165, 250,  30,  58, 138, 191, 219, 254 },
	{ 6, 103, 232, 249,  49,  46, 129, 224, 242, 254 },
	{ 7, 244, 114, 182,  56, 189, 248, 253, 224,  71 }
};

static boolean s_fp_hands_draw = FALSE;

static real ff_clamp01(real v)
{
	if (v < 0.0f) return 0.0f;
	if (v > 1.0f) return 1.0f;
	return v;
}

void firefight_cosmetics_set_fp_hands_draw(boolean drawing_hands)
{
	s_fp_hands_draw = drawing_hands ? TRUE : FALSE;
}

void firefight_cosmetics_apply_model_skin(
	long unique_identifier,
	boolean is_first_person,
	short change_color_source,
	boolean has_reflection_cube,
	void *diffuse_change_color_rgb,
	void *self_illumination_rgb,
	void *perpendicular_argb,
	void *parallel_argb)
{
	real_rgb_color *diff = (real_rgb_color *)diffuse_change_color_rgb;
	real_rgb_color *self_illum = (real_rgb_color *)self_illumination_rgb;
	real_argb_color *perp = (real_argb_color *)perpendicular_argb;
	real_argb_color *para = (real_argb_color *)parallel_argb;
	struct ff_skin_spec const *spec = NULL;
	real hi_r, hi_g, hi_b, lo_r, lo_g, lo_b, sp_r, sp_g, sp_b;
	real w_diff = 0.0f, w_spec = 0.0f, glow = 0.0f;
	boolean is_visor = FALSE;

	if (!diff || !self_illum || !perp || !para)
		return;

	if (is_first_person)
	{
		if (!s_fp_hands_draw)
		{
			short ws = firefight_stats_get_weapon_skin();
			if (ws > 0 && ws < 16 && firefight_stats_weapon_skins_enabled())
				spec = &k_ff_weapon_skins[ws];
		}
		else
		{
			short as = firefight_stats_get_armor_skin();
			if (as > 0 && as < 16 && firefight_stats_armor_skins_enabled())
				spec = &k_ff_armor_skins[as];
		}
	}
	else if (unique_identifier != NONE && player_data)
	{
		struct data_iterator pit;
		struct player_datum *pd;
		long local_unit = NONE;
		long local_wpn = NONE;

		data_iterator_new(&pit, player_data);
		while ((pd = (struct player_datum *)data_iterator_next(&pit)) != NULL)
		{
			if (pd->local_player_index == 0 && pd->unit_index != NONE)
			{
				struct unit_datum *ud = (struct unit_datum *)object_try_and_get_and_verify_type(
					pd->unit_index, _object_mask_unit);
				local_unit = pd->unit_index;
				if (ud && ud->unit.current_weapon_index >= 0 &&
					ud->unit.current_weapon_index < MAXIMUM_WEAPONS_PER_UNIT)
				{
					local_wpn = ud->unit.weapon_object_indices[ud->unit.current_weapon_index];
				}
				break;
			}
		}

		if (unique_identifier == local_unit && local_unit != NONE)
		{
			if (has_reflection_cube && change_color_source == 0)
			{
				short vs = firefight_stats_get_visor_style();
				if (vs > 0 && vs < 16 && firefight_stats_visors_enabled())
				{
					spec = &k_ff_visor_specs[vs];
					is_visor = TRUE;
				}
			}
			else
			{
				short as = firefight_stats_get_armor_skin();
				if (as > 0 && as < 16 && firefight_stats_armor_skins_enabled())
					spec = &k_ff_armor_skins[as];
			}
		}
		else if (unique_identifier == local_wpn && local_wpn != NONE)
		{
			short ws = firefight_stats_get_weapon_skin();
			if (ws > 0 && ws < 16 && firefight_stats_weapon_skins_enabled())
				spec = &k_ff_weapon_skins[ws];
		}
	}

	if (!spec)
		return;

	hi_r = (real)spec->hi_r * (1.0f / 255.0f);
	hi_g = (real)spec->hi_g * (1.0f / 255.0f);
	hi_b = (real)spec->hi_b * (1.0f / 255.0f);
	lo_r = (real)spec->lo_r * (1.0f / 255.0f);
	lo_g = (real)spec->lo_g * (1.0f / 255.0f);
	lo_b = (real)spec->lo_b * (1.0f / 255.0f);
	sp_r = (real)spec->sp_r * (1.0f / 255.0f);
	sp_g = (real)spec->sp_g * (1.0f / 255.0f);
	sp_b = (real)spec->sp_b * (1.0f / 255.0f);

	if (spec->pattern == 7)
	{
		real ph = (real)(system_milliseconds() % 60000UL) * 0.0022f;
		real s_mix = 0.5f + 0.5f * (real)sin((double)ph);
		hi_r = ff_clamp01(hi_r * (1.0f - s_mix) + sp_r * s_mix);
		hi_g = ff_clamp01(hi_g * (1.0f - s_mix) + lo_g * s_mix);
		hi_b = ff_clamp01(hi_b * (1.0f - s_mix) + lo_b * s_mix);
	}

	if (is_visor)
	{
		w_diff = 0.0f;
		w_spec = 0.85f;
		glow = (spec->pattern >= 6) ? 0.14f : 0.04f;
	}
	else if (spec->pattern == 1)
	{
		w_diff = 0.62f; w_spec = 0.30f; glow = 0.0f;
	}
	else if (spec->pattern == 3)
	{
		w_diff = 0.52f; w_spec = 0.78f; glow = 0.02f;
	}
	else if (spec->pattern >= 6)
	{
		real pulse = 0.55f + 0.45f * (real)sin((double)(system_milliseconds() % 60000UL) * 0.0035);
		w_diff = 0.58f; w_spec = 0.82f; glow = 0.12f * pulse;
	}
	else
	{
		w_diff = 0.58f; w_spec = 0.55f; glow = (spec->pattern == 5) ? 0.06f : 0.0f;
	}

	if (w_diff > 0.0f && (change_color_source > 0 || is_first_person))
	{
		real dr = hi_r * 0.72f + lo_r * 0.28f;
		real dg = hi_g * 0.72f + lo_g * 0.28f;
		real db = hi_b * 0.72f + lo_b * 0.28f;
		diff->red   = ff_clamp01(diff->red   * (1.0f - w_diff) + dr * w_diff);
		diff->green = ff_clamp01(diff->green * (1.0f - w_diff) + dg * w_diff);
		diff->blue  = ff_clamp01(diff->blue  * (1.0f - w_diff) + db * w_diff);
	}

	if (has_reflection_cube && w_spec > 0.0f)
	{
		perp->red   = ff_clamp01(perp->red   * (1.0f - w_spec) + hi_r * w_spec);
		perp->green = ff_clamp01(perp->green * (1.0f - w_spec) + hi_g * w_spec);
		perp->blue  = ff_clamp01(perp->blue  * (1.0f - w_spec) + hi_b * w_spec);
		para->red   = ff_clamp01(para->red   * (1.0f - w_spec) + sp_r * w_spec);
		para->green = ff_clamp01(para->green * (1.0f - w_spec) + sp_g * w_spec);
		para->blue  = ff_clamp01(para->blue  * (1.0f - w_spec) + sp_b * w_spec);
		if (spec->pattern == 3 || is_visor)
		{
			perp->alpha = ff_clamp01(perp->alpha * 1.15f + 0.08f);
			para->alpha = ff_clamp01(para->alpha * 1.15f + 0.08f);
		}
	}

	if (glow > 0.0f)
	{
		self_illum->red   = ff_clamp01(self_illum->red   + sp_r * glow);
		self_illum->green = ff_clamp01(self_illum->green + sp_g * glow);
		self_illum->blue  = ff_clamp01(self_illum->blue  + sp_b * glow);
	}
}

/* ---------- Baked Social Menu & Service Record Forge UI Texture Renderers */

enum {
	_social_tex_panel_header = 0,
	_social_tex_panel_plain,
	_social_tex_drawer_right,
	_social_tex_side_tab_normal,
	_social_tex_side_tab_focus,
	_social_tex_pill_normal,
	_social_tex_pill_active,
	_social_tex_btn_normal,
	_social_tex_btn_focus,
	_social_tex_icons,
	_social_tex_count
};

static struct bitmap_data s_social_ui_bitmaps[_social_tex_count];
static IDirect3DDevice8 *s_social_ui_device = NULL;

static void ff_release_social_ui_textures(void)
{
	int i;
	for (i = 0; i < _social_tex_count; i++)
	{
		if (s_social_ui_bitmaps[i].hardware_format)
		{
			IDirect3DTexture8_Release((IDirect3DTexture8 *)s_social_ui_bitmaps[i].hardware_format);
		}
		csmemset(&s_social_ui_bitmaps[i], 0, sizeof(s_social_ui_bitmaps[i]));
	}
}

void firefight_social_reload_theme(void)
{
	ff_release_social_ui_textures();
}

static struct bitmap_data *ff_get_social_ui_bitmap(int tex_idx)
{
	static char const *const social_png_names[_social_tex_count] = {
		"social/panel_header.png",
		"social/panel_plain.png",
		"social/drawer_right.png",
		"social/side_tab_normal.png",
		"social/side_tab_focus.png",
		"social/pill_normal.png",
		"social/pill_active.png",
		"social/btn_normal.png",
		"social/btn_focus.png",
		"social/icons.png"
	};
	struct mcc_compressed_blob blob;
	short w = 0, h = 0;
	pixel32 *raw_pixels = NULL;
	D3DLOCKED_RECT locked_rect;
	unsigned long raw_size_bytes = 0;

	if (tex_idx < 0 || tex_idx >= _social_tex_count || !global_d3d_device)
		return NULL;

	if (s_social_ui_device != global_d3d_device)
	{
		ff_release_social_ui_textures();
		s_social_ui_device = global_d3d_device;
	}

	if (s_social_ui_bitmaps[tex_idx].hardware_format)
		return &s_social_ui_bitmaps[tex_idx];

	{
		static char const *const social_keys[_social_tex_count] = {
			"panel_header", "panel_plain", "drawer_right",
			"side_tab_normal", "side_tab_focus",
			"pill_normal", "pill_active",
			"btn_normal", "btn_focus", "icons"
		};
		char mapped_rel[256];
		unsigned long tsz = 0;
		unsigned char *tbytes = NULL;

		if (ui_theme_asset_map_lookup(UI_THEME_SECTION_SOCIAL, social_keys[tex_idx], mapped_rel, sizeof(mapped_rel)))
			tbytes = ui_theme_read_file(mapped_rel, &tsz);
		if (!tbytes || !tsz)
		{
			free(tbytes);
			snprintf(mapped_rel, sizeof(mapped_rel), "06_social_drawer/%s.png", social_keys[tex_idx]);
			tbytes = ui_theme_read_file(mapped_rel, &tsz);
		}
		if (!tbytes || !tsz)
		{
			free(tbytes);
			tbytes = ui_theme_read_file(social_png_names[tex_idx], &tsz);
		}

		if (tbytes && tsz)
		{
			unsigned long pw = 0, ph = 0;
			unsigned char *rgba = hud_hires_decode_png_rgba(tbytes, tsz, &pw, &ph);

			free(tbytes);
			if (rgba && pw > 0 && ph > 0 && pw <= 4096 && ph <= 4096)
			{
				unsigned long count = pw * ph;
				unsigned long p;

				raw_pixels = (pixel32 *)malloc(count * sizeof(pixel32));
				if (raw_pixels)
				{
					for (p = 0; p < count; p++)
					{
						unsigned char r = rgba[p * 4 + 0];
						unsigned char g = rgba[p * 4 + 1];
						unsigned char b = rgba[p * 4 + 2];
						unsigned char a = rgba[p * 4 + 3];
						raw_pixels[p] = ((pixel32)a << 24) | ((pixel32)r << 16) | ((pixel32)g << 8) | (pixel32)b;
					}
					w = (short)pw;
					h = (short)ph;
					raw_size_bytes = count * 4UL;
				}
				free(rgba);
			}
			else
			{
				free(rgba);
			}
		}
		else
		{
			free(tbytes);
		}
	}

	if (!raw_pixels)
	{
		switch (tex_idx)
		{
			case _social_tex_panel_header:
				w = SOCIAL_PANEL_W;
				h = SOCIAL_PANEL_H;
				blob.data = g_social_panel_header_z;
				blob.comp_size = G_SOCIAL_PANEL_HEADER_Z_SIZE;
				blob.raw_size = G_SOCIAL_PANEL_HEADER_RAW_SIZE;
				break;
			case _social_tex_panel_plain:
				w = SOCIAL_PANEL_W;
				h = SOCIAL_PANEL_H;
				blob.data = g_social_panel_plain_z;
				blob.comp_size = G_SOCIAL_PANEL_PLAIN_Z_SIZE;
				blob.raw_size = G_SOCIAL_PANEL_PLAIN_RAW_SIZE;
				break;
			case _social_tex_drawer_right:
				w = SOCIAL_PANEL_W;
				h = SOCIAL_PANEL_H;
				blob.data = g_social_drawer_right_z;
				blob.comp_size = G_SOCIAL_DRAWER_RIGHT_Z_SIZE;
				blob.raw_size = G_SOCIAL_DRAWER_RIGHT_RAW_SIZE;
				break;
			case _social_tex_side_tab_normal:
				w = SOCIAL_SIDE_TAB_W;
				h = SOCIAL_SIDE_TAB_H;
				blob.data = g_social_side_tab_normal_z;
				blob.comp_size = G_SOCIAL_SIDE_TAB_NORMAL_Z_SIZE;
				blob.raw_size = G_SOCIAL_SIDE_TAB_NORMAL_RAW_SIZE;
				break;
			case _social_tex_side_tab_focus:
				w = SOCIAL_SIDE_TAB_W;
				h = SOCIAL_SIDE_TAB_H;
				blob.data = g_social_side_tab_focus_z;
				blob.comp_size = G_SOCIAL_SIDE_TAB_FOCUS_Z_SIZE;
				blob.raw_size = G_SOCIAL_SIDE_TAB_FOCUS_RAW_SIZE;
				break;
			case _social_tex_pill_normal:
				w = SOCIAL_BAR_W;
				h = SOCIAL_BAR_H;
				blob.data = g_social_pill_normal_z;
				blob.comp_size = G_SOCIAL_PILL_NORMAL_Z_SIZE;
				blob.raw_size = G_SOCIAL_PILL_NORMAL_RAW_SIZE;
				break;
			case _social_tex_pill_active:
				w = SOCIAL_BAR_W;
				h = SOCIAL_BAR_H;
				blob.data = g_social_pill_active_z;
				blob.comp_size = G_SOCIAL_PILL_ACTIVE_Z_SIZE;
				blob.raw_size = G_SOCIAL_PILL_ACTIVE_RAW_SIZE;
				break;
			case _social_tex_btn_normal:
				w = SOCIAL_BAR_W;
				h = SOCIAL_BAR_H;
				blob.data = g_social_btn_normal_z;
				blob.comp_size = G_SOCIAL_BTN_NORMAL_Z_SIZE;
				blob.raw_size = G_SOCIAL_BTN_NORMAL_RAW_SIZE;
				break;
			case _social_tex_btn_focus:
				w = SOCIAL_BAR_W;
				h = SOCIAL_BAR_H;
				blob.data = g_social_btn_focus_z;
				blob.comp_size = G_SOCIAL_BTN_FOCUS_Z_SIZE;
				blob.raw_size = G_SOCIAL_BTN_FOCUS_RAW_SIZE;
				break;
			case _social_tex_icons:
			default:
				w = SOCIAL_ICON_ATLAS_W;
				h = SOCIAL_ICON_ATLAS_H;
				blob.data = g_social_icon_atlas_z;
				blob.comp_size = G_SOCIAL_ICON_ATLAS_Z_SIZE;
				blob.raw_size = G_SOCIAL_ICON_ATLAS_RAW_SIZE;
				break;
		}

		raw_pixels = (pixel32 *)malloc((size_t)blob.raw_size);
		if (!raw_pixels)
			return NULL;
		if (!ff_zlib_decompress(&blob, (unsigned char *)raw_pixels, blob.raw_size))
		{
			free(raw_pixels);
			return NULL;
		}
		raw_size_bytes = (unsigned long)blob.raw_size;
	}

	{
		struct bitmap_data *bmp = &s_social_ui_bitmaps[tex_idx];
		csmemset(bmp, 0, sizeof(*bmp));
		bmp->signature = 'bitm';
		bmp->width = w;
		bmp->height = h;
		bmp->depth = 1;
		bmp->type = 0; /* _bitmap_type_2d */
		bmp->format = 11; /* _bitmap_format_a8r8g8b8 */
		bmp->flags = 1; /* _bitmap_has_power_of_two_dimensions_bit */
		bmp->mipmap_count = 0;
		bmp->pixels_offset = 0;
		bmp->pixels_size = (long)raw_size_bytes;
		bmp->tag_index = NONE;
		bmp->cache_block_index = NONE;
		if (IDirect3DDevice8_CreateTexture(
				global_d3d_device,
				(UINT)w,
				(UINT)h,
				1,
				0,
				D3DFMT_A8R8G8B8,
				D3DPOOL_MANAGED,
				(IDirect3DTexture8 **)&bmp->hardware_format) < 0)
		{
			bmp->hardware_format = NULL;
			free(raw_pixels);
			return NULL;
		}
		csmemset(&locked_rect, 0, sizeof(locked_rect));
		if (IDirect3DTexture8_LockRect((IDirect3DTexture8 *)bmp->hardware_format, 0, &locked_rect, NULL, 0) >= 0 && locked_rect.pBits)
		{
			rasterizer_xbox_bitmap_swizzle2d_long(locked_rect.pBits, raw_pixels, w, h);
			IDirect3DTexture8_UnlockRect((IDirect3DTexture8 *)bmp->hardware_format, 0);
		}
		else
		{
			IDirect3DTexture8_Release((IDirect3DTexture8 *)bmp->hardware_format);
			bmp->hardware_format = NULL;
			free(raw_pixels);
			return NULL;
		}
	}
	free(raw_pixels);
	return &s_social_ui_bitmaps[tex_idx];
}

static void ff_draw_9slice(
	struct bitmap_data *bmp,
	short x, short y, short w, short h,
	short src_l, short src_r, short src_t, short src_b,
	short dst_l, short dst_r, short dst_t, short dst_b,
	pixel32 tint)
{
	short sx[4], sy[4], dx[4], dy[4];
	int r, c;

	if (!bmp || !bmp->hardware_format || bmp->width <= 0 || bmp->height <= 0 || w <= 2 || h <= 2)
		return;

	sx[0] = 0; sx[1] = src_l; sx[2] = (short)(bmp->width - src_r); sx[3] = bmp->width;
	sy[0] = 0; sy[1] = src_t; sy[2] = (short)(bmp->height - src_b); sy[3] = bmp->height;
	dx[0] = x; dx[1] = (short)(x + dst_l); dx[2] = (short)(x + w - dst_r); dx[3] = (short)(x + w);
	dy[0] = y; dy[1] = (short)(y + dst_t); dy[2] = (short)(y + h - dst_b); dy[3] = (short)(y + h);

	for (r = 0; r < 3; r++)
	{
		real v0, v1;
		if (dy[r + 1] <= dy[r] || sy[r + 1] <= sy[r])
			continue;
		v0 = (real)sy[r] / (real)bmp->height;
		v1 = (real)sy[r + 1] / (real)bmp->height;
		for (c = 0; c < 3; c++)
		{
			real u0, u1;
			if (dx[c + 1] <= dx[c] || sx[c + 1] <= sx[c])
				continue;
			u0 = (real)sx[c] / (real)bmp->width;
			u1 = (real)sx[c + 1] / (real)bmp->width;
			ff_draw_bitmap_uv(bmp, dx[c], dy[r], dx[c + 1], dy[r + 1], u0, v0, u1, v1, tint);
		}
	}
}

static void ff_draw_3slice(
	struct bitmap_data *bmp,
	short x, short y, short w, short h,
	short src_cap, short dst_cap,
	pixel32 tint)
{
	short sx[4], dx[4];
	int c;

	if (!bmp || !bmp->hardware_format || bmp->width <= 0 || bmp->height <= 0 || w <= 2 || h <= 2)
		return;

	sx[0] = 0; sx[1] = src_cap; sx[2] = (short)(bmp->width - src_cap); sx[3] = bmp->width;
	dx[0] = x; dx[1] = (short)(x + dst_cap); dx[2] = (short)(x + w - dst_cap); dx[3] = (short)(x + w);

	for (c = 0; c < 3; c++)
	{
		real u0, u1;
		if (dx[c + 1] <= dx[c] || sx[c + 1] <= sx[c])
			continue;
		u0 = (real)sx[c] / (real)bmp->width;
		u1 = (real)sx[c + 1] / (real)bmp->width;
		ff_draw_bitmap_uv(bmp, dx[c], y, dx[c + 1], (short)(y + h), u0, 0.0f, u1, 1.0f, tint);
	}
}

static void ff_draw_3slice_v(
	struct bitmap_data *bmp,
	short x, short y, short w, short h,
	short src_cap, short dst_cap,
	pixel32 tint)
{
	short sy[4], dy[4];
	int r;

	if (!bmp || !bmp->hardware_format || bmp->width <= 0 || bmp->height <= 0 || w <= 2 || h <= 2)
		return;

	sy[0] = 0; sy[1] = src_cap; sy[2] = (short)(bmp->height - src_cap); sy[3] = bmp->height;
	dy[0] = y; dy[1] = (short)(y + dst_cap); dy[2] = (short)(y + h - dst_cap); dy[3] = (short)(y + h);

	for (r = 0; r < 3; r++)
	{
		real v0, v1;
		if (dy[r + 1] <= dy[r] || sy[r + 1] <= sy[r])
			continue;
		v0 = (real)sy[r] / (real)bmp->height;
		v1 = (real)sy[r + 1] / (real)bmp->height;
		ff_draw_bitmap_uv(bmp, x, dy[r], (short)(x + w), dy[r + 1], 0.0f, v0, 1.0f, v1, tint);
	}
}

void firefight_draw_social_box(short x, short y, short w, short h, boolean with_header, real alpha)
{
	struct bitmap_data *bmp;
	real clamped_a = PIN(alpha, 0.0f, 1.0f);
	pixel32 tint;

	if (w <= 4 || h <= 4 || clamped_a <= 0.01f)
		return;

	tint = ff_apply_alpha(0xFFFFFFFFUL, clamped_a);
	bmp = ff_get_social_ui_bitmap(with_header ? _social_tex_panel_header : _social_tex_panel_plain);
	if (bmp)
	{
		if (with_header)
		{
			short dl = (short)MIN(16L, (long)(w / 3));
			short dr = dl;
			short dt = (short)MIN(30L, (long)(h / 2));
			short db = (short)MIN(14L, (long)((h - dt) / 2));
			ff_draw_9slice(bmp, x, y, w, h, 32, 32, 60, 28, dl, dr, dt, db, tint);
		}
		else
		{
			short dl = (short)MIN(14L, (long)(w / 3));
			short dr = dl;
			short dt = (short)MIN(14L, (long)(h / 3));
			short db = dt;
			ff_draw_9slice(bmp, x, y, w, h, 32, 32, 28, 28, dl, dr, dt, db, tint);
		}
		return;
	}

	/* Software / headless fallback matching Halo CE Objectives / Pause Box palette */
	{
		pixel32 fill = ff_apply_alpha(0xC00A2649UL, clamped_a);
		pixel32 border = ff_apply_alpha(0xFF2896FFUL, clamped_a);
		draw_screen_quad(x, y, (short)(x + w), (short)(y + h), fill);
		if (with_header && h > 30)
		{
			draw_screen_quad((short)(x + 1), (short)(y + 1), (short)(x + w - 1), (short)(y + 28),
				ff_apply_alpha(0xEE000000UL, clamped_a));
			draw_screen_quad(x, (short)(y + 28), (short)(x + w), (short)(y + 30), border);
		}
		draw_screen_quad(x, y, (short)(x + w), (short)(y + 1), border);
		draw_screen_quad(x, (short)(y + h - 1), (short)(x + w), (short)(y + h), border);
		draw_screen_quad(x, y, (short)(x + 1), (short)(y + h), border);
		draw_screen_quad((short)(x + w - 1), y, (short)(x + w), (short)(y + h), border);
	}
}

void firefight_draw_social_drawer_right(short x, short y, short w, short h, real alpha)
{
	struct bitmap_data *bmp;
	real clamped_a = PIN(alpha, 0.0f, 1.0f);
	pixel32 tint;

	if (w <= 4 || h <= 4 || clamped_a <= 0.01f)
		return;

	tint = ff_apply_alpha(0xFFFFFFFFUL, clamped_a);
	bmp = ff_get_social_ui_bitmap(_social_tex_drawer_right);
	if (bmp)
	{
		short dl = (short)MIN(16L, (long)(w / 3));
		short dt = (short)MIN(30L, (long)(h / 2));
		short db = (short)MIN(14L, (long)((h - dt) / 2));
		ff_draw_9slice(bmp, x, y, w, h, 32, 4, 60, 28, dl, 2, dt, db, tint);
		return;
	}

	{
		pixel32 fill = ff_apply_alpha(0xC00A2649UL, clamped_a);
		pixel32 border = ff_apply_alpha(0xFF2896FFUL, clamped_a);
		draw_screen_quad(x, y, (short)(x + w), (short)(y + h), fill);
		if (h > 30)
		{
			draw_screen_quad((short)(x + 1), (short)(y + 1), (short)(x + w), (short)(y + 28),
				ff_apply_alpha(0xEE000000UL, clamped_a));
			draw_screen_quad(x, (short)(y + 28), (short)(x + w), (short)(y + 30), border);
		}
		draw_screen_quad(x, y, (short)(x + w), (short)(y + 1), border);
		draw_screen_quad(x, (short)(y + h - 1), (short)(x + w), (short)(y + h), border);
		draw_screen_quad(x, y, (short)(x + 1), (short)(y + h), border);
	}
}

void firefight_draw_social_side_tab(short x, short y, short w, short h, boolean active, real alpha)
{
	struct bitmap_data *bmp;
	real clamped_a = PIN(alpha, 0.0f, 1.0f);
	pixel32 tint;

	if (w <= 2 || h <= 4 || clamped_a <= 0.01f)
		return;

	tint = ff_apply_alpha(0xFFFFFFFFUL, clamped_a);
	bmp = ff_get_social_ui_bitmap(active ? _social_tex_side_tab_focus : _social_tex_side_tab_normal);
	if (bmp)
	{
		short cap = (short)MIN(16L, (long)(h / 3));
		ff_draw_3slice_v(bmp, x, y, w, h, 32, cap, tint);
		return;
	}

	{
		pixel32 fill = ff_apply_alpha(active ? 0xE81C4775UL : 0xDF041E3AUL, clamped_a);
		pixel32 border = ff_apply_alpha(active ? 0xFF56C0FFUL : 0xFF2896FFUL, clamped_a);
		draw_screen_quad(x, y, (short)(x + w), (short)(y + h), fill);
		draw_screen_quad(x, y, (short)(x + w), (short)(y + 1), border);
		draw_screen_quad(x, (short)(y + h - 1), (short)(x + w), (short)(y + h), border);
		draw_screen_quad(x, y, (short)(x + 1), (short)(y + h), border);
	}
}

void firefight_draw_social_pill(short x, short y, short w, short h, boolean active, real alpha)
{
	struct bitmap_data *bmp;
	real clamped_a = PIN(alpha, 0.0f, 1.0f);
	pixel32 tint;

	if (w <= 4 || h <= 2 || clamped_a <= 0.01f)
		return;

	tint = ff_apply_alpha(0xFFFFFFFFUL, clamped_a);
	bmp = ff_get_social_ui_bitmap(active ? _social_tex_pill_active : _social_tex_pill_normal);
	if (bmp)
	{
		short cap = (short)MIN(10L, (long)(w / 3));
		ff_draw_3slice(bmp, x, y, w, h, 18, cap, tint);
		return;
	}

	{
		pixel32 fill = ff_apply_alpha(active ? 0xE8041A36UL : 0xCC4A5868UL, clamped_a);
		pixel32 border = ff_apply_alpha(active ? 0xFF2896FFUL : 0x883A5268UL, clamped_a);
		draw_screen_quad(x, y, (short)(x + w), (short)(y + h), fill);
		draw_screen_quad(x, y, (short)(x + w), (short)(y + 1), border);
		draw_screen_quad(x, (short)(y + h - 1), (short)(x + w), (short)(y + h), border);
		draw_screen_quad(x, y, (short)(x + 1), (short)(y + h), border);
		draw_screen_quad((short)(x + w - 1), y, (short)(x + w), (short)(y + h), border);
	}
}

void firefight_draw_social_button(short x, short y, short w, short h, boolean focused, real alpha)
{
	struct bitmap_data *bmp;
	real clamped_a = PIN(alpha, 0.0f, 1.0f);
	pixel32 tint;

	if (w <= 4 || h <= 2 || clamped_a <= 0.01f)
		return;

	tint = ff_apply_alpha(0xFFFFFFFFUL, clamped_a);
	bmp = ff_get_social_ui_bitmap(focused ? _social_tex_btn_focus : _social_tex_btn_normal);
	if (bmp)
	{
		short cap = (short)MIN(12L, (long)(w / 3));
		ff_draw_3slice(bmp, x, y, w, h, 26, cap, tint);
		return;
	}

	{
		pixel32 fill = ff_apply_alpha(focused ? 0xD8507AA0UL : 0xDF041E3AUL, clamped_a);
		pixel32 border = ff_apply_alpha(focused ? 0xFF56C0FFUL : 0xFF2896FFUL, clamped_a);
		draw_screen_quad(x, y, (short)(x + w), (short)(y + h), fill);
		draw_screen_quad(x, y, (short)(x + w), (short)(y + 1), border);
		draw_screen_quad(x, (short)(y + h - 1), (short)(x + w), (short)(y + h), border);
		draw_screen_quad(x, y, (short)(x + 1), (short)(y + h), border);
		draw_screen_quad((short)(x + w - 1), y, (short)(x + w), (short)(y + h), border);
	}
}

void firefight_draw_social_divider(short x0, short y0, short x1, short height, real alpha)
{
	real clamped_a = PIN(alpha, 0.0f, 1.0f);
	pixel32 col;
	short h = (height > 0) ? height : 1;

	if (x1 <= x0 || clamped_a <= 0.01f)
		return;
	col = ff_apply_alpha(0xFF2896FFUL, clamped_a);
	draw_screen_quad(x0, y0, x1, (short)(y0 + h), col);
}

void firefight_draw_social_panel(short x, short y, short w, short h, real alpha)
{
	firefight_draw_social_box(x, y, w, h, FALSE, alpha);
}

void firefight_draw_social_header(short x, short y, short w, short h, boolean gold_accent, real alpha)
{
	pixel32 fill = ff_apply_alpha(gold_accent ? 0xEA183B66UL : 0xE60B2038UL, alpha);
	pixel32 border = ff_apply_alpha(gold_accent ? 0xFF56D4FFUL : 0xFF2896FFUL, alpha);
	pixel32 accent_rule = ff_apply_alpha(gold_accent ? 0xFFFFD040UL : 0xFF2896FFUL, alpha);

	if (w <= 4 || h <= 2 || alpha <= 0.01f)
		return;

	draw_screen_quad(x, y, (short)(x + w), (short)(y + h), fill);
	draw_screen_quad(x, y, (short)(x + w), (short)(y + 1), border);
	draw_screen_quad(x, y, (short)(x + 1), (short)(y + h), border);
	draw_screen_quad((short)(x + w - 1), y, (short)(x + w), (short)(y + h), border);
	draw_screen_quad(x, (short)(y + h - 2), (short)(x + w), (short)(y + h), accent_rule);
}

void firefight_draw_social_icon(short icon_index, short x, short y, short size, pixel32 tint_argb)
{
	struct bitmap_data *bmp;
	real u0, v0, u1, v1;
	short col, row;

	if (icon_index < 0 || icon_index >= (SOCIAL_ICON_COLS * SOCIAL_ICON_ROWS) || size <= 1)
		return;
	bmp = ff_get_social_ui_bitmap(_social_tex_icons);
	if (!bmp || !bmp->hardware_format || bmp->width <= 0 || bmp->height <= 0)
		return;

	col = icon_index % SOCIAL_ICON_COLS;
	row = icon_index / SOCIAL_ICON_COLS;
	u0 = (real)(col * SOCIAL_ICON_CELL_SIZE) / (real)bmp->width;
	v0 = (real)(row * SOCIAL_ICON_CELL_SIZE) / (real)bmp->height;
	u1 = (real)((col + 1) * SOCIAL_ICON_CELL_SIZE) / (real)bmp->width;
	v1 = (real)((row + 1) * SOCIAL_ICON_CELL_SIZE) / (real)bmp->height;
	ff_draw_bitmap_uv(bmp, x, y, (short)(x + size), (short)(y + size), u0, v0, u1, v1, tint_argb);
}

void firefight_draw_edge_gradient_dim(short screen_w, short screen_h, short blade_edge_x, boolean from_left, real progress)
{
	real p = PIN(progress, 0.0f, 1.0f);
	short span_x0, span_x1, span_w, i;
	const short steps = 24;
	pixel32 acc = ui_theme_accent_color();
	pixel32 col_edge, col_far, seam_col, halo_col;

	if (p <= 0.01f || screen_w <= 0 || screen_h <= 0)
		return;

	col_edge = ff_apply_alpha(0xF202060EUL, p);
	col_far = ff_apply_alpha(0x7802060EUL, p);

	if (from_left)
	{
		span_x0 = (short)PIN(blade_edge_x, 0, screen_w);
		span_x1 = screen_w;
	}
	else
	{
		span_x0 = 0;
		span_x1 = (short)PIN(blade_edge_x, 0, screen_w);
	}
	span_w = (short)(span_x1 - span_x0);

	if (span_w > 2)
	{
		for (i = 0; i < steps; i++)
		{
			short sx0 = (short)(span_x0 + (long)i * span_w / steps);
			short sx1 = (short)(span_x0 + (long)(i + 1) * span_w / steps);
			real frac = ((real)i + 0.5f) / (real)steps;
			real t = from_left ? frac : (1.0f - frac);
			real ease = 1.0f - (1.0f - t) * (1.0f - t); /* darker near blade, gently transparent outward */
			pixel32 band_col;

			if (sx1 <= sx0)
				continue;
			band_col = ff_lerp_argb(col_edge, col_far, ease);
			draw_screen_quad(sx0, 0, sx1, screen_h, band_col);
		}
	}

	if (blade_edge_x > 2 && blade_edge_x < (short)(screen_w - 2))
	{
		halo_col = ff_apply_alpha(acc, p * 0.24f);
		seam_col = ff_apply_alpha(acc, p * 0.92f);
		if (from_left)
		{
			draw_screen_quad(blade_edge_x, 0, (short)MIN(screen_w, blade_edge_x + 6), screen_h, halo_col);
			draw_screen_quad(blade_edge_x, 0, (short)MIN(screen_w, blade_edge_x + 2), screen_h, seam_col);
		}
		else
		{
			draw_screen_quad((short)MAX(0, blade_edge_x - 6), 0, blade_edge_x, screen_h, halo_col);
			draw_screen_quad((short)MAX(0, blade_edge_x - 2), 0, blade_edge_x, screen_h, seam_col);
		}
	}
}


