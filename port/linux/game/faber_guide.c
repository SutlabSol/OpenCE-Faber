/*
 * FABER_GUIDE.C
 *
 * Xbox 360 Guide-style Halo CE in-game blade hosting an embedded Edge WebView2
 * overlay (HaloStats.cc Service Records, Leaderboards, Challenges, Events, Comms)
 * with directional edge-to-transparent background gradient dimming.
 */

#include <ctype.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "cseries/cseries.h"
#include "interface/player_ui.h"
#include "main/console.h"
#include "rasterizer/rasterizer.h"
#include "saved games/player_profile.h"
#include "tag_files/tag_groups.h"
#include "text/draw_string.h"
#include "text/font_group.h"

#include "faber_guide.h"
#include "faber_social.h"
#include "halo_firefight.h"
#include "halo_ui_theme.h"
#include "halo_ui_pointer.h"
#include "ui_live_editor.h"
#include "../src/platform.h"

unsigned long system_milliseconds(void);
long hud_get_font_index(void);
long ui_theme_font(boolean large);
pixel32 ui_theme_accent_color(void);
pixel32 ui_theme_panel_fill(void);
pixel32 ui_theme_panel_bottom(void);
long halo_screen_width(void);
long halo_screen_ui_offset_current(void);
void halo_screen_ui_offset(unsigned char centered);
extern void draw_quad(rectangle2d *rectangle, pixel32 color);
extern boolean network_chat_typing(void);

#define GUIDE_SLIDE_MS       170UL
#define GUIDE_ESC_GRACE_MS   220UL
#define GUIDE_TOP_Y          14
#define GUIDE_BOT_Y          466

/* ---------- state */

static boolean s_guide_open = FALSE;
static real s_guide_slide = 0.0f;
static unsigned long s_guide_anim_ms = 0;
static int s_guide_tab = _faber_guide_tab_profile;
static char s_guide_url[1024] = "";
static short s_hover_x = -32000;
static short s_hover_y = -32000;
static unsigned long s_esc_suppress_until_ms = 0;

/* ---------- text & geometry helpers */

static void guide_widen(wchar_t *dst, size_t cap, char const *src)
{
	size_t i = 0;
	if (!dst || cap == 0)
		return;
	if (src)
	{
		for (; src[i] && i + 1 < cap; i++)
			dst[i] = (wchar_t)(unsigned char)src[i];
	}
	dst[i] = 0;
}

static void guide_draw_text(
	short x0, short x1, real mid_y,
	long font_tag, real base_scale,
	short just, real_argb_color const *col,
	char const *ascii)
{
	wchar_t wide[256];
	rectangle2d measure_bounds, text_bounds, cursor_bounds, draw_bounds, clip_rect;
	real scale = base_scale;
	real avail_w = (real)(x1 - x0);
	real raw_w;
	short cap_mid, draw_y, draw_x;
	short screen_w = (short)halo_screen_width();

	if (font_tag == NONE || !ascii || !ascii[0] || x1 <= x0)
		return;
	guide_widen(wide, NUMBEROF(wide), ascii);
	measure_bounds.x0 = 0;
	measure_bounds.y0 = 0;
	measure_bounds.x1 = 2000;
	measure_bounds.y1 = 200;
	draw_string_set_draw_mode(font_tag, NONE, 0, 0, col);
	draw_unicode_string_compute_bounds(&measure_bounds, wide, &text_bounds, &cursor_bounds);
	raw_w = (real)(text_bounds.x1 - text_bounds.x0);
	if (raw_w * scale > avail_w && raw_w > 1.0f)
	{
		scale = avail_w / raw_w;
		if (scale < 0.45f)
			scale = 0.45f;
	}
	if (just == 2)
		draw_x = (short)MAX((real)x0, (real)x0 + (avail_w - raw_w * scale) * 0.5f);
	else if (just == 1)
		draw_x = (short)MAX((real)x0, (real)x1 - raw_w * scale);
	else
		draw_x = x0;
	cap_mid = draw_unicode_string_capital_middle(&measure_bounds, wide);
	if (cap_mid <= 0)
		cap_mid = 8;
	draw_y = (short)(mid_y - (real)cap_mid * scale + 0.5f);
	draw_bounds.x0 = (short)MAX(0, (int)draw_x - (text_bounds.x0 > 0 ? text_bounds.x0 : 0));
	draw_bounds.y0 = draw_y;
	draw_bounds.x1 = (short)(draw_bounds.x0 + MAX((short)(raw_w + 32.0f), (short)(avail_w / scale) + 32));
	draw_bounds.y1 = (short)(draw_y + 48);

	clip_rect.x0 = (short)MAX(0, (int)x0 - 2);
	clip_rect.y0 = (short)MAX(0, (int)draw_y - 4);
	clip_rect.x1 = (short)MIN((int)screen_w, (int)x1 + 2);
	clip_rect.y1 = (short)MIN(480, (int)draw_y + 48);
	if (clip_rect.x1 <= clip_rect.x0 || clip_rect.y1 <= clip_rect.y0)
		return;

	rasterizer_text_set_scale(scale, (real)draw_x, (real)draw_y);
	draw_string_set_draw_mode(font_tag, NONE, 0, 0, col);
	rasterizer_draw_unicode_string(&draw_bounds, &clip_rect, NULL, 0, wide);
	rasterizer_text_set_scale(1.0f, 0.0f, 0.0f);
}

static void guide_url_encode(char const *src, char *dst, size_t cap)
{
	static char const hex[] = "0123456789ABCDEF";
	size_t i = 0;

	if (!dst || cap == 0)
		return;
	if (!src)
	{
		dst[0] = '\0';
		return;
	}
	while (*src && i + 4 < cap)
	{
		unsigned char c = (unsigned char)*src++;
		if (isalnum(c) || c == '-' || c == '_' || c == '.' || c == '~')
		{
			dst[i++] = (char)c;
		}
		else if (c == ' ')
		{
			dst[i++] = '%';
			dst[i++] = '2';
			dst[i++] = '0';
		}
		else
		{
			dst[i++] = '%';
			dst[i++] = hex[(c >> 4) & 0xF];
			dst[i++] = hex[c & 0xF];
		}
	}
	dst[i] = '\0';
}

static void guide_get_local_gamertag(char *out_gt, size_t gt_sz)
{
	struct player_profile prof;
	long pidx;
	size_t i = 0;

	if (!out_gt || gt_sz == 0)
		return;
	out_gt[0] = '\0';

	pidx = player_ui_get_active_player_profile_index(0);
	if (pidx == NONE)
		pidx = player_ui_get_player1_last_used_profile_index();
	if (pidx != NONE && player_profile_get(pidx, &prof))
	{
		for (; i < MAXIMUM_PLAYER_PROFILE_NAME_LENGTH && prof.player_name[i] && i + 1 < gt_sz; i++)
		{
			wchar_t ch = prof.player_name[i];
			out_gt[i] = (ch >= 32 && ch < 127) ? (char)ch : '_';
		}
	}
	out_gt[i] = '\0';
}

static void guide_build_tab_url(int tab_index, char *out, size_t cap)
{
	if (!out || cap == 0)
		return;
	switch (tab_index)
	{
	case _faber_guide_tab_leaderboards:
		snprintf(out, cap, "https://halostats.cc/?view=directory");
		break;
	case _faber_guide_tab_challenges:
		snprintf(out, cap, "https://halostats.cc/?view=challenges");
		break;
	case _faber_guide_tab_events:
		snprintf(out, cap, "https://halostats.cc/?view=events");
		break;
	case _faber_guide_tab_comms:
		snprintf(out, cap, "https://halostats.cc/?view=comms");
		break;
	case _faber_guide_tab_profile:
	default:
	{
		char gt[32];
		char enc[96];
		guide_get_local_gamertag(gt, sizeof(gt));
		if (gt[0])
		{
			guide_url_encode(gt, enc, sizeof(enc));
			snprintf(out, cap, "https://halostats.cc/?player=%s", enc);
		}
		else
		{
			snprintf(out, cap, "https://halostats.cc/");
		}
		break;
	}
	}
}

static real guide_ease_out(real t)
{
	real inv;
	if (t <= 0.0f) return 0.0f;
	if (t >= 1.0f) return 1.0f;
	inv = 1.0f - t;
	return 1.0f - inv * inv * inv;
}

static void guide_get_layout(
	short *out_screen_w,
	boolean *out_on_left,
	short *out_bx0, short *out_by0, short *out_bx1, short *out_by1,
	short *out_vx0, short *out_vy0, short *out_vx1, short *out_vy1)
{
	struct ui_theme_overlay_override const *ov_tab = ui_theme_overlay_get("social_tab");
	short screen_w = (short)halo_screen_width();
	boolean on_left = (ov_tab && ov_tab->side == 1);
	short bw = (short)(screen_w * 0.62f);
	short slide_px;
	short bx0, bx1;
	real eased = guide_ease_out(s_guide_slide);

	if (bw < 410) bw = 410;
	if (bw > 560) bw = 560;
	if (bw > (short)(screen_w - 20)) bw = (short)(screen_w - 20);

	slide_px = (short)(eased * (real)bw + 0.5f);
	if (on_left)
	{
		bx1 = slide_px;
		bx0 = (short)(bx1 - bw);
	}
	else
	{
		bx0 = (short)(screen_w - slide_px);
		bx1 = (short)(bx0 + bw);
	}

	if (out_screen_w) *out_screen_w = screen_w;
	if (out_on_left) *out_on_left = on_left;
	if (out_bx0) *out_bx0 = bx0;
	if (out_by0) *out_by0 = GUIDE_TOP_Y;
	if (out_bx1) *out_bx1 = bx1;
	if (out_by1) *out_by1 = GUIDE_BOT_Y;
	if (out_vx0) *out_vx0 = (short)(bx0 + 8);
	if (out_vy0) *out_vy0 = (short)(GUIDE_TOP_Y + 60);
	if (out_vx1) *out_vx1 = (short)(bx1 - 8);
	if (out_vy1) *out_vy1 = (short)(GUIDE_BOT_Y - 8);
}

static void guide_sync_webview_bounds(void)
{
	short screen_w, vx0, vy0, vx1, vy1;
	int px = 0, py = 0, pw = 1, ph = 1;
	int visible;

	if (!platform_webview_is_open())
		return;

	guide_get_layout(&screen_w, NULL, NULL, NULL, NULL, NULL, &vx0, &vy0, &vx1, &vy1);
	if (!halo_ui_rect_to_window(vx0, vy0, vx1, vy1, &px, &py, &pw, &ph))
	{
		int ww = 0, wh = 0;
		platform_video_window_size(&ww, &wh);
		if (ww <= 0) ww = 1280;
		if (wh <= 0) wh = 720;
		if (screen_w <= 0) screen_w = 640;
		px = (vx0 * ww) / screen_w;
		py = (vy0 * wh) / 480;
		pw = ((vx1 - vx0) * ww) / screen_w;
		ph = ((vy1 - vy0) * wh) / 480;
		if (pw < 1) pw = 1;
		if (ph < 1) ph = 1;
	}

	visible = (s_guide_open && s_guide_slide >= 0.92f) ? 1 : 0;
	platform_webview_set_bounds(px, py, pw, ph, visible);
}

/* ---------- public API */

void faber_guide_open_url(char const *url, int tab_index)
{
	short vx0, vy0, vx1, vy1, screen_w;
	int px = 0, py = 0, pw = 640, ph = 420;
	pixel32 acc, pan, bot;

	if (!url || !url[0])
		return;
	if (tab_index >= 0 && tab_index < FABER_GUIDE_TAB_COUNT)
		s_guide_tab = tab_index;
	snprintf(s_guide_url, sizeof(s_guide_url), "%s", url);

	if (!platform_webview_available())
	{
		s_guide_open = FALSE;
		platform_open_web_overlay(url);
		return;
	}

	if (faber_social_is_drawer_open())
		faber_social_toggle_drawer();

	s_guide_open = TRUE;
	s_guide_anim_ms = system_milliseconds();

	guide_get_layout(&screen_w, NULL, NULL, NULL, NULL, NULL, &vx0, &vy0, &vx1, &vy1);
	if (!halo_ui_rect_to_window(vx0, vy0, vx1, vy1, &px, &py, &pw, &ph))
	{
		int ww = 0, wh = 0;
		platform_video_window_size(&ww, &wh);
		if (ww <= 0) ww = 1280;
		if (wh <= 0) wh = 720;
		if (screen_w <= 0) screen_w = 640;
		px = (vx0 * ww) / screen_w;
		py = (vy0 * wh) / 480;
		pw = ((vx1 - vx0) * ww) / screen_w;
		ph = ((vy1 - vy0) * wh) / 480;
	}

	acc = ui_theme_accent_color();
	pan = ui_theme_panel_fill();
	bot = ui_theme_panel_bottom();

	if (!platform_webview_open(s_guide_url, px, py, pw, ph, acc, pan, bot))
	{
		s_guide_open = FALSE;
		s_guide_slide = 0.0f;
		platform_open_web_overlay(s_guide_url);
		return;
	}
	guide_sync_webview_bounds();
}

void faber_guide_open_tab(int tab_index)
{
	char url[1024];

	if (tab_index < 0 || tab_index >= FABER_GUIDE_TAB_COUNT)
		tab_index = _faber_guide_tab_profile;
	guide_build_tab_url(tab_index, url, sizeof(url));
	faber_guide_open_url(url, tab_index);
}

void faber_guide_open_profile(char const *gamertag, char const *player_id)
{
	char url[1024];
	char enc[128];

	if (gamertag && gamertag[0])
	{
		guide_url_encode(gamertag, enc, sizeof(enc));
		snprintf(url, sizeof(url), "https://halostats.cc/?player=%s", enc);
	}
	else if (player_id && player_id[0])
	{
		guide_url_encode(player_id, enc, sizeof(enc));
		snprintf(url, sizeof(url), "https://halostats.cc/?id=%s", enc);
	}
	else
	{
		snprintf(url, sizeof(url), "https://halostats.cc/");
	}
	faber_guide_open_url(url, _faber_guide_tab_profile);
}

void faber_guide_toggle(void)
{
	if (s_guide_open)
		faber_guide_close();
	else
		faber_guide_open_tab(s_guide_tab);
}

void faber_guide_close(void)
{
	if (!s_guide_open && !platform_webview_is_open())
		return;
	s_guide_open = FALSE;
	s_guide_anim_ms = system_milliseconds();
	s_esc_suppress_until_ms = system_milliseconds() + GUIDE_ESC_GRACE_MS;
	platform_webview_close();
}

int faber_guide_is_open(void)
{
	if (s_guide_open || s_guide_slide > 0.01f)
		return 1;
	if (s_esc_suppress_until_ms && system_milliseconds() < s_esc_suppress_until_ms)
		return 1;
	return 0;
}

void faber_guide_update(void)
{
	unsigned long now_ms = system_milliseconds();
	unsigned int pressed = 0;
	unsigned int held = platform_guide_poll_keys(&pressed);
	boolean text_locked = (console_is_active() || network_chat_typing() || ui_live_editor_active()) ? TRUE : FALSE;

	if (s_guide_anim_ms == 0)
		s_guide_anim_ms = now_ms;
	if (now_ms > s_guide_anim_ms)
	{
		real dt = (real)(now_ms - s_guide_anim_ms) / (real)GUIDE_SLIDE_MS;
		if (dt > 0.25f)
			dt = 0.25f;
		s_guide_slide += s_guide_open ? dt : -dt;
		if (s_guide_slide < 0.0f) s_guide_slide = 0.0f;
		if (s_guide_slide > 1.0f) s_guide_slide = 1.0f;
		s_guide_anim_ms = now_ms;
	}

	if (s_guide_open)
	{
		if ((pressed & PLATFORM_UI_ED_KEY_ESC) || platform_webview_poll_close_requested())
		{
			faber_guide_close();
			return;
		}
		if (!text_locked && ((pressed & PLATFORM_UI_ED_KEY_F9) ||
			((held & PLATFORM_UI_ED_KEY_SHIFT) && (pressed & PLATFORM_UI_ED_KEY_TAB))))
		{
			faber_guide_close();
			return;
		}
		guide_sync_webview_bounds();
	}
	else if (!text_locked)
	{
		if ((pressed & PLATFORM_UI_ED_KEY_F9) && !faber_social_has_active_invite())
		{
			faber_guide_open_tab(s_guide_tab);
		}
		else if ((held & PLATFORM_UI_ED_KEY_SHIFT) && (pressed & PLATFORM_UI_ED_KEY_TAB))
		{
			faber_guide_open_tab(s_guide_tab);
		}
	}
}

void faber_guide_draw(boolean in_main_menu)
{
	static char const *const k_tabs[FABER_GUIDE_TAB_COUNT] = {
		"MY PROFILE", "LEADERBOARDS", "CHALLENGES", "EVENTS", "COMMS"
	};
	long prev_ui_off;
	short screen_w, bx0, by0, bx1, by1, vx0, vy0, vx1, vy1;
	boolean on_left;
	long large_font, small_font;
	real_argb_color white = { 1.0f, 0.96f, 0.98f, 1.0f };
	real_argb_color ice_cyan = { 1.0f, 0.64f, 0.88f, 1.0f };
	real_argb_color gold = { 1.0f, 1.00f, 0.84f, 0.36f };
	real_argb_color green = { 1.0f, 0.36f, 0.94f, 0.56f };
	real_argb_color muted = { 1.0f, 0.68f, 0.79f, 0.92f };
	short bw, bh, tab_w;
	short t;
	boolean loading;
	rectangle2d vp_rc;
	(void)in_main_menu;

	if (!s_guide_open && s_guide_slide <= 0.01f)
		return;

	large_font = ui_theme_font(TRUE);
	if (large_font == NONE) large_font = tag_loaded('font', "ui\\large_ui");
	if (large_font == NONE) large_font = hud_get_font_index();
	small_font = ui_theme_font(FALSE);
	if (small_font == NONE) small_font = tag_loaded('font', "ui\\small_ui");
	if (small_font == NONE) small_font = large_font;
	if (small_font == NONE)
		return;
	if (large_font == NONE)
		large_font = small_font;

	prev_ui_off = halo_screen_ui_offset_current();
	halo_screen_ui_offset(FALSE);

	guide_get_layout(&screen_w, &on_left, &bx0, &by0, &bx1, &by1, &vx0, &vy0, &vx1, &vy1);
	bw = (short)(bx1 - bx0);
	bh = (short)(by1 - by0);

	/* 1. Directional edge-to-transparent Halo CE dim behind the Guide blade */
	firefight_draw_edge_gradient_dim(screen_w, 480, on_left ? bx1 : bx0, on_left, s_guide_slide);

	/* 2. Outer Guide Blade frame */
	firefight_draw_social_drawer_right(bx0, by0, bw, bh, 0.99f);

	if (bw > 64)
	{
		short hdr_y = (short)(by0 + 5);
		short back_x0 = (short)(bx1 - 156);
		short rel_x0  = (short)(bx1 - 134);
		short web_x0  = (short)(bx1 - 112);
		short soc_x0  = (short)(bx1 - 76);
		short cls_x0  = (short)(bx1 - 27);
		boolean hov_back = (s_hover_x >= back_x0 && s_hover_x <= (short)(back_x0 + 19) && s_hover_y >= hdr_y && s_hover_y <= (short)(hdr_y + 19));
		boolean hov_rel  = (s_hover_x >= rel_x0  && s_hover_x <= (short)(rel_x0  + 19) && s_hover_y >= hdr_y && s_hover_y <= (short)(hdr_y + 19));
		boolean hov_web  = (s_hover_x >= web_x0  && s_hover_x <= (short)(web_x0  + 33) && s_hover_y >= hdr_y && s_hover_y <= (short)(hdr_y + 19));
		boolean hov_soc  = (s_hover_x >= soc_x0  && s_hover_x <= (short)(soc_x0  + 46) && s_hover_y >= hdr_y && s_hover_y <= (short)(hdr_y + 19));
		boolean hov_cls  = (s_hover_x >= cls_x0  && s_hover_x <= (short)(cls_x0  + 19) && s_hover_y >= hdr_y && s_hover_y <= (short)(hdr_y + 19));

		loading = platform_webview_is_loading() ? TRUE : FALSE;

		guide_draw_text((short)(bx0 + 12), (short)(bx0 + 165), (real)(by0 + 15),
			large_font, 0.78f, 0, &white, "FABER GUIDE");
		firefight_draw_social_pill((short)(bx0 + 170), (short)(by0 + 6), 74, 17, FALSE, 0.94f);
		guide_draw_text((short)(bx0 + 172), (short)(bx0 + 242), (real)(by0 + 14),
			small_font, 0.54f, 2, loading ? &gold : &green, loading ? "LOADING..." : "LIVE");

		firefight_draw_social_button(back_x0, hdr_y, 19, 19, hov_back, 1.0f);
		guide_draw_text(back_x0, (short)(back_x0 + 19), (real)(hdr_y + 9), small_font, 0.62f, 2, hov_back ? &white : &ice_cyan, "<");

		firefight_draw_social_button(rel_x0, hdr_y, 19, 19, hov_rel, 1.0f);
		guide_draw_text(rel_x0, (short)(rel_x0 + 19), (real)(hdr_y + 9), small_font, 0.60f, 2, hov_rel ? &white : &ice_cyan, "R");

		firefight_draw_social_button(web_x0, hdr_y, 33, 19, hov_web, 1.0f);
		guide_draw_text(web_x0, (short)(web_x0 + 33), (real)(hdr_y + 9), small_font, 0.54f, 2, hov_web ? &gold : &ice_cyan, "WEB");

		firefight_draw_social_button(soc_x0, hdr_y, 46, 19, hov_soc, 1.0f);
		guide_draw_text(soc_x0, (short)(soc_x0 + 46), (real)(hdr_y + 9), small_font, 0.54f, 2, hov_soc ? &white : &ice_cyan, "SOCIAL");

		firefight_draw_social_button(cls_x0, hdr_y, 19, 19, hov_cls, 1.0f);
		guide_draw_text(cls_x0, (short)(cls_x0 + 19), (real)(hdr_y + 9), small_font, 0.64f, 2, hov_cls ? &white : &ice_cyan, "X");

		/* 3. 5 Halo CE Guide navigation tabs */
		tab_w = (short)((bw - 24 - 4 * 4) / FABER_GUIDE_TAB_COUNT);
		for (t = 0; t < FABER_GUIDE_TAB_COUNT; t++)
		{
			short tx0 = (short)(bx0 + 12 + t * (tab_w + 4));
			short ty0 = (short)(by0 + 30);
			boolean act = (s_guide_tab == t);
			boolean thov = (s_hover_x >= tx0 && s_hover_x <= (short)(tx0 + tab_w) &&
				s_hover_y >= ty0 && s_hover_y <= (short)(ty0 + 21));
			firefight_draw_social_button(tx0, ty0, tab_w, 21, (act || thov), 1.0f);
			guide_draw_text((short)(tx0 + 2), (short)(tx0 + tab_w - 2), (real)(ty0 + 10),
				small_font, 0.54f, 2, act ? &white : (thov ? &gold : &ice_cyan), k_tabs[t]);
		}

		firefight_draw_social_divider((short)(bx0 + 10), (short)(by0 + 55), (short)(bx1 - 10), 2, 0.85f);

		/* 4. WebView2 host backing well & status caption (visible during slide or load) */
		vp_rc.x0 = vx0; vp_rc.y0 = vy0; vp_rc.x1 = vx1; vp_rc.y1 = vy1;
		draw_quad(&vp_rc, 0xFF071222UL);
		guide_draw_text(vx0, vx1, (real)((vy0 + vy1) * 0.5f - 10), small_font, 0.72f, 2, &ice_cyan,
			"CONNECTING TO HALOSTATS.CC...");
		if (s_guide_url[0])
			guide_draw_text((short)(vx0 + 16), (short)(vx1 - 16), (real)((vy0 + vy1) * 0.5f + 12),
				small_font, 0.52f, 2, &muted, s_guide_url);
		guide_draw_text(vx0, vx1, (real)(vy1 - 14), small_font, 0.50f, 2, &muted,
			"[F9] or [SHIFT+TAB] or [ESC] to close   |   [WEB] opens in desktop browser");
	}

	halo_screen_ui_offset(prev_ui_off ? TRUE : FALSE);
}

boolean faber_guide_handle_pointer(struct halo_ui_pointer const *pointer)
{
	short screen_w, bx0, by0, bx1, by1, px, py;
	short half_extra;
	short bw, tab_w;
	short hdr_y, back_x0, rel_x0, web_x0, soc_x0, cls_x0;
	short t;

	if (!s_guide_open && s_guide_slide <= 0.01f)
		return FALSE;
	if (!pointer)
		return TRUE;

	guide_get_layout(&screen_w, NULL, &bx0, &by0, &bx1, &by1, NULL, NULL, NULL, NULL);
	half_extra = (short)((screen_w - 640) / 2);
	px = (short)(pointer->x + half_extra);
	py = pointer->y;
	s_hover_x = px;
	s_hover_y = py;

	if (pointer->left_clicks == 0)
		return TRUE;

	/* Left-click outside the blade on the directional gradient backdrop dismisses the Guide */
	if (px < bx0 || px > bx1 || py < by0 || py > by1)
	{
		faber_guide_close();
		return TRUE;
	}

	bw = (short)(bx1 - bx0);
	hdr_y = (short)(by0 + 5);
	back_x0 = (short)(bx1 - 156);
	rel_x0  = (short)(bx1 - 134);
	web_x0  = (short)(bx1 - 112);
	soc_x0  = (short)(bx1 - 76);
	cls_x0  = (short)(bx1 - 27);

	if (py >= hdr_y && py <= (short)(hdr_y + 19))
	{
		if (px >= back_x0 && px <= (short)(back_x0 + 19))
		{
			platform_webview_go_back();
			return TRUE;
		}
		if (px >= rel_x0 && px <= (short)(rel_x0 + 19))
		{
			platform_webview_reload();
			return TRUE;
		}
		if (px >= web_x0 && px <= (short)(web_x0 + 33))
		{
			char cur[1024];
			platform_webview_get_url(cur, sizeof(cur));
			platform_open_web_overlay(cur[0] ? cur : s_guide_url);
			return TRUE;
		}
		if (px >= soc_x0 && px <= (short)(soc_x0 + 46))
		{
			faber_guide_close();
			if (!faber_social_is_drawer_open())
				faber_social_toggle_drawer();
			return TRUE;
		}
		if (px >= cls_x0 && px <= (short)(cls_x0 + 19))
		{
			faber_guide_close();
			return TRUE;
		}
	}

	tab_w = (short)((bw - 24 - 4 * 4) / FABER_GUIDE_TAB_COUNT);
	if (py >= (short)(by0 + 30) && py <= (short)(by0 + 51))
	{
		for (t = 0; t < FABER_GUIDE_TAB_COUNT; t++)
		{
			short tx0 = (short)(bx0 + 12 + t * (tab_w + 4));
			if (px >= tx0 && px <= (short)(tx0 + tab_w))
			{
				faber_guide_open_tab(t);
				return TRUE;
			}
		}
	}

	return TRUE;
}
