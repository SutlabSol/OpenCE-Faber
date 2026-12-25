/*
 * FORGE_MONITOR_HUD.C
 *
 * Halo 3-style Monitor / Sentinel curved optical visor HUD overlay for FaberCE.
 */

#include "forge_monitor_hud.h"

#ifndef FORGE_MONITOR_HUD_STANDALONE_TEST

#include "cseries.h"
#include "forge_engine.h"
#include "bitmaps/bitmap_group.h"
#include "bitmaps/bitmaps.h"
#include "rasterizer/rasterizer.h"
#include "halo_menus.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define OF_MON_HUD_FALLBACK_W 512
#define OF_MON_HUD_FALLBACK_H 288

#ifdef _WIN32
__declspec(dllimport) unsigned long __stdcall GetModuleFileNameA(void *hModule, char *lpFilename, unsigned long nSize);
#endif

extern boolean rasterizer_bitmap_new(struct bitmap_data *bitmap);
extern void rasterizer_set_stencil_mode(long stencil_mode);
extern int forge_is_main_menu_active(void);
extern boolean ui_widgets_active(void);
extern unsigned char *hud_hires_decode_png_rgba(const unsigned char *data, unsigned long size,
	unsigned long *out_w, unsigned long *out_h);

static unsigned char *s_hud_rgba = NULL;
static unsigned long s_hud_tex_w = 0;
static unsigned long s_hud_tex_h = 0;
static int s_hud_rgba_theme = -1;
static struct bitmap_data s_hud_bmp;
static unsigned char s_hud_dummy[16];
static int s_hud_bmp_init = 0;
static unsigned long s_hud_forget_gen = 0xFFFFFFFFu;
static int s_hud_uploaded_theme = -1;

#endif /* !FORGE_MONITOR_HUD_STANDALONE_TEST */

static float hud_clamp01(float v)
{
	if (v < 0.0f) return 0.0f;
	if (v > 1.0f) return 1.0f;
	return v;
}

static float hud_smoothstep(float edge0, float edge1, float x)
{
	float t;
	if (edge1 <= edge0)
		return (x >= edge1) ? 1.0f : 0.0f;
	t = hud_clamp01((x - edge0) / (edge1 - edge0));
	return t * t * (3.0f - 2.0f * t);
}

static float hud_absf(float x)
{
	return (x < 0.0f) ? -x : x;
}

static float hud_sqrtf(float x)
{
	float s;
	int i;
	if (x <= 0.0f)
		return 0.0f;
	s = (x > 1.0f) ? x : 1.0f;
	for (i = 0; i < 8; i++)
		s = 0.5f * (s + x / s);
	return s;
}

int openforge_monitor_hud_resolve_theme(
	int session_enabled,
	int editor_mode,
	int main_menu_active,
	int ui_widgets_active_flag,
	int monitor_avatar,
	int hud_mode)
{
	if (!session_enabled)
		return OF_MON_HUD_THEME_OFF;
	if (editor_mode != 1) /* _forge_mode_3d_monitor */
		return OF_MON_HUD_THEME_OFF;
	if (main_menu_active || ui_widgets_active_flag)
		return OF_MON_HUD_THEME_OFF;
	if (hud_mode == 3) /* _forge_monitor_hud_off */
		return OF_MON_HUD_THEME_OFF;
	if (hud_mode == 1) /* _forge_monitor_hud_blue */
		return OF_MON_HUD_THEME_BLUE;
	if (hud_mode == 2) /* _forge_monitor_hud_yellow */
		return OF_MON_HUD_THEME_YELLOW;

	/* _forge_monitor_hud_auto: Blue for 343 Guilty Spark (0), Yellow for Sentinel (1) */
	return (monitor_avatar == 0) ? OF_MON_HUD_THEME_BLUE : OF_MON_HUD_THEME_YELLOW;
}

void openforge_monitor_hud_generate_rgba(
	unsigned char *rgba_out,
	int width,
	int height,
	int theme)
{
	float core_r, core_g, core_b;
	float haze_r, haze_g, haze_b;
	float aspect;
	float r_inner = 0.600f;
	float r_outer = 0.650f;
	float alpha_scale = 0.72f;
	float r_corner;
	float px_unit;
	int x, y;

	if (!rgba_out || width <= 0 || height <= 0)
		return;

	if (theme == OF_MON_HUD_THEME_YELLOW)
	{
		core_r = 255.0f; core_g = 236.0f; core_b = 138.0f;
		haze_r = 235.0f; haze_g = 165.0f; haze_b = 24.0f;
	}
	else if (theme == OF_MON_HUD_THEME_BLUE)
	{
		core_r = 185.0f; core_g = 240.0f; core_b = 255.0f;
		haze_r = 34.0f;  haze_g = 148.0f; haze_b = 245.0f;
	}
	else
	{
		memset(rgba_out, 0, (size_t)width * (size_t)height * 4u);
		return;
	}

	aspect = (float)width / (float)height;
	r_corner = hud_sqrtf((aspect * 0.5f) * (aspect * 0.5f) + 0.25f);
	px_unit = 1.0f / (float)height;

	for (y = 0; y < height; y++)
	{
		float dy = ((float)y + 0.5f) / (float)height - 0.5f;
		float ady = hud_absf(dy);

		for (x = 0; x < width; x++)
		{
			float dx = (((float)x + 0.5f) / (float)width - 0.5f) * aspect;
			float adx = hud_absf(dx);
			float r = hud_sqrtf(dx * dx + dy * dy);
			float tan_ang = ady / (adx > 0.0001f ? adx : 0.0001f);
			/* tan(54 deg) ~= 1.3764, tan(72 deg) ~= 3.0777 */
			float arc_env = 1.0f - hud_smoothstep(1.3764f, 3.0777f, tan_ang);
			float d_in = hud_absf(r - r_inner);
			float d_out = hud_absf(r - r_outer);
			float d_arc = (d_in < d_out) ? d_in : d_out;
			float line_core = (1.0f - hud_smoothstep(1.0f * px_unit, 2.6f * px_unit, d_arc)) * arc_env;
			float line_glow = (1.0f - hud_smoothstep(1.8f * px_unit, 10.5f * px_unit, d_arc)) * 0.40f * arc_env;
			float between_a = 0.0f;
			float outer_wash_a = 0.0f;
			float total_a, r_col, g_col, b_col, line_mix;
			unsigned char *px = rgba_out + ((size_t)y * (size_t)width + (size_t)x) * 4u;

			/* Keep center interior completely transparent; extend soft veil to corners (Option B) */
			if (r < r_inner - 0.025f)
			{
				px[0] = 0; px[1] = 0; px[2] = 0; px[3] = 0;
				continue;
			}

			if (r >= r_inner && r <= r_outer)
			{
				float span_t = (r - r_inner) / (r_outer - r_inner);
				float bevel = hud_absf(span_t * 2.0f - 1.0f) * 0.50f + 0.50f;
				between_a = 0.145f * bevel * arc_env;
			}

			if (r > r_outer)
			{
				float t = hud_clamp01((r - r_outer) / (r_corner - r_outer));
				float f = 1.0f - hud_smoothstep(0.0f, 1.0f, t);
				float veil = 0.42f + 0.58f * f * hud_sqrtf(f); /* f^1.5 matches f^1.45 within <0.5% */
				outer_wash_a = 0.22f * veil * arc_env;
			}

			line_mix = hud_clamp01(line_core * 0.85f + line_glow * 0.45f);
			total_a = hud_clamp01((between_a + outer_wash_a + line_core * 0.62f + line_glow * 0.26f) * alpha_scale);

			if (total_a <= 0.001f)
			{
				px[0] = 0; px[1] = 0; px[2] = 0; px[3] = 0;
				continue;
			}

			r_col = haze_r + (core_r - haze_r) * line_mix;
			g_col = haze_g + (core_g - haze_g) * line_mix;
			b_col = haze_b + (core_b - haze_b) * line_mix;

			{
				int ri = (int)(r_col + 0.5f);
				int gi = (int)(g_col + 0.5f);
				int bi = (int)(b_col + 0.5f);
				int ai = (int)(total_a * 255.0f + 0.5f);
				px[0] = (unsigned char)((ri < 0) ? 0 : (ri > 255 ? 255 : ri));
				px[1] = (unsigned char)((gi < 0) ? 0 : (gi > 255 ? 255 : gi));
				px[2] = (unsigned char)((bi < 0) ? 0 : (bi > 255 ? 255 : bi));
				px[3] = (unsigned char)((ai < 0) ? 0 : (ai > 255 ? 255 : ai));
			}
		}
	}
}

#ifndef FORGE_MONITOR_HUD_STANDALONE_TEST

static int of_mon_hud_ensure_bitmap_slot(void)
{
	if (s_hud_bmp_init)
		return s_hud_bmp.hardware_format != NULL;
	memset(&s_hud_bmp, 0, sizeof(s_hud_bmp));
	memset(s_hud_dummy, 0xFF, sizeof(s_hud_dummy));
	s_hud_bmp.signature = 'bitm';
	s_hud_bmp.width = 2;
	s_hud_bmp.height = 2;
	s_hud_bmp.depth = 1;
	s_hud_bmp.type = 0;
	s_hud_bmp.format = 11;
	s_hud_bmp.flags = 1;
	s_hud_bmp.base_address = s_hud_dummy;
	if (rasterizer_bitmap_new(&s_hud_bmp) && s_hud_bmp.hardware_format)
	{
		s_hud_bmp_init = 1;
		return 1;
	}
	return 0;
}

static unsigned char *of_mon_hud_decode_png_file(char const *path, unsigned long *out_w, unsigned long *out_h)
{
	FILE *f;
	long sz;
	unsigned char *buf;
	unsigned char *rgba;

	if (out_w) *out_w = 0;
	if (out_h) *out_h = 0;
	if (!path || !path[0])
		return NULL;
	f = fopen(path, "rb");
	if (!f)
		return NULL;
	if (fseek(f, 0, SEEK_END) != 0)
	{
		fclose(f);
		return NULL;
	}
	sz = ftell(f);
	if (sz <= 0L || sz > 16L * 1024L * 1024L || fseek(f, 0, SEEK_SET) != 0)
	{
		fclose(f);
		return NULL;
	}
	buf = (unsigned char *)malloc((size_t)sz);
	if (!buf)
	{
		fclose(f);
		return NULL;
	}
	if (fread(buf, 1, (size_t)sz, f) != (size_t)sz)
	{
		free(buf);
		fclose(f);
		return NULL;
	}
	fclose(f);
	rgba = hud_hires_decode_png_rgba(buf, (unsigned long)sz, out_w, out_h);
	free(buf);
	return rgba;
}

static unsigned char *of_mon_hud_load_png(int theme, unsigned long *out_w, unsigned long *out_h)
{
	char const *fname = (theme == OF_MON_HUD_THEME_YELLOW) ? "monitor_hud_yellow.png" : "monitor_hud_blue.png";
	char path[512];
	unsigned char *rgba;

	if (out_w) *out_w = 0;
	if (out_h) *out_h = 0;

	snprintf(path, sizeof(path), "Faber_data/ui/%s", fname);
	rgba = of_mon_hud_decode_png_file(path, out_w, out_h);
	if (rgba)
		return rgba;

#ifdef _WIN32
	{
		char exe[512];
		unsigned long len = GetModuleFileNameA(NULL, exe, sizeof(exe));
		if (len > 0 && len < sizeof(exe))
		{
			char *slash = strrchr(exe, '\\');
			if (!slash)
				slash = strrchr(exe, '/');
			if (slash)
			{
				*slash = '\0';
				snprintf(path, sizeof(path), "%s/Faber_data/ui/%s", exe, fname);
				rgba = of_mon_hud_decode_png_file(path, out_w, out_h);
				if (rgba)
					return rgba;
			}
		}
	}
#endif

	snprintf(path, sizeof(path), "port/forge/assets/ui/%s", fname);
	return of_mon_hud_decode_png_file(path, out_w, out_h);
}

void openforge_monitor_hud_render(short width, short height)
{
	int theme;
	unsigned long forget_gen;
	struct dynamic_screen_vertex vertices[4];
	struct rasterizer_dynamic_screen_geometry_parameters parameters;
	int v;

	if (!g_forge.initialized || width <= 0 || height <= 0)
		return;
	if (g_forge.no_hud_mode || g_forge.preview_capture_stage != 0)
		return;

	{
		int effective_avatar = g_forge.monitor_avatar;
		if (effective_avatar != _forge_avatar_guilty_spark &&
			!forge_monitor_avatar_is_available(effective_avatar))
		{
			effective_avatar = _forge_avatar_guilty_spark;
		}
		theme = openforge_monitor_hud_resolve_theme(
			g_forge_session_enabled,
			(int)g_forge.mode,
			forge_is_main_menu_active(),
			ui_widgets_active() ? 1 : 0,
			effective_avatar,
			g_forge.monitor_hud_mode);
	}
	if (theme == OF_MON_HUD_THEME_OFF)
		return;

	if (!s_hud_rgba || s_hud_rgba_theme != theme)
	{
		unsigned char *next_rgba = NULL;
		unsigned long nw = 0, nh = 0;

		next_rgba = of_mon_hud_load_png(theme, &nw, &nh);
		if (!next_rgba || nw == 0 || nh == 0)
		{
			nw = OF_MON_HUD_FALLBACK_W;
			nh = OF_MON_HUD_FALLBACK_H;
			next_rgba = (unsigned char *)malloc((size_t)nw * (size_t)nh * 4u);
			if (!next_rgba)
				return;
			openforge_monitor_hud_generate_rgba(next_rgba, (int)nw, (int)nh, theme);
		}
		if (s_hud_rgba)
			free(s_hud_rgba);
		s_hud_rgba = next_rgba;
		s_hud_tex_w = nw;
		s_hud_tex_h = nh;
		s_hud_rgba_theme = theme;
		s_hud_uploaded_theme = -1;
	}

	forget_gen = halo_menus_art_forget_generation();
	if (!s_hud_bmp_init || !s_hud_bmp.hardware_format || s_hud_forget_gen != forget_gen || s_hud_uploaded_theme != theme)
	{
		if (!of_mon_hud_ensure_bitmap_slot())
			return;
		halo_menus_art_register_rgba(s_hud_bmp.hardware_format, s_hud_rgba, s_hud_tex_w, s_hud_tex_h);
		s_hud_forget_gen = forget_gen;
		s_hud_uploaded_theme = theme;
	}

	rasterizer_set_stencil_mode(0);
	for (v = 0; v < 4; v++)
	{
		vertices[v].position.x = (v % 3) ? (float)width : 0.0f;
		vertices[v].position.y = (v > 1) ? (float)height : 0.0f;
		vertices[v].texture_coordinates.x = (v % 3) ? 1.0f : 0.0f;
		vertices[v].texture_coordinates.y = (v > 1) ? 1.0f : 0.0f;
		vertices[v].color = 0xFFFFFFFFu;
	}

	memset(&parameters, 0, sizeof(parameters));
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
	parameters.map[0] = &s_hud_bmp;
	parameters.map[1] = NULL;
	parameters.map[2] = NULL;

	rasterizer_psuedo_dynamic_screen_quad_draw(&parameters, vertices);
}

void openforge_monitor_hud_dispose(void)
{
	if (s_hud_rgba)
	{
		free(s_hud_rgba);
		s_hud_rgba = NULL;
	}
	s_hud_tex_w = 0;
	s_hud_tex_h = 0;
	s_hud_rgba_theme = -1;
	s_hud_uploaded_theme = -1;
	if (s_hud_bmp_init && s_hud_bmp.hardware_format)
		halo_menus_art_unregister(s_hud_bmp.hardware_format);
}

#endif /* !FORGE_MONITOR_HUD_STANDALONE_TEST */
