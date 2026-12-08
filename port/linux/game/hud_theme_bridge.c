/*
HUD_THEME_BRIDGE.C

Per-frame HUD & overlay element tracking, anchor/offset/scale/tint/visibility
application from Faber_data/themes/<active>/hud/hud_layout.xml and
overlays/overlays.xml, and bounding-box recording for Live UI Forge Mode [F7].
*/

#include "hud_theme_bridge.h"
#include "halo_ui_theme.h"

#include <stdio.h>
#include <string.h>

#ifdef HALO_WINDOWS
#define BRIDGE_STRCASECMP _stricmp
#else
#include <strings.h>
#define BRIDGE_STRCASECMP strcasecmp
#endif

#define HUD_THEME_STACK_MAX 8
#define HUD_THEME_RECTS_MAX 48

struct hud_theme_rect_entry
{
	char id[64];
	int is_overlay;
	short x0, y0, x1, y1;
};

static char const *s_stack[HUD_THEME_STACK_MAX];
static int s_stack_depth = 0;

static struct hud_theme_rect_entry s_rects[HUD_THEME_RECTS_MAX];
static long s_rect_count = 0;

void hud_theme_frame_begin(void)
{
	s_stack_depth = 0;
	s_rect_count = 0;
}

void hud_theme_push(char const *element_id)
{
	if (s_stack_depth < HUD_THEME_STACK_MAX)
		s_stack[s_stack_depth++] = element_id;
}

void hud_theme_pop(void)
{
	if (s_stack_depth > 0)
		s_stack_depth--;
}

char const *hud_theme_current(void)
{
	return (s_stack_depth > 0) ? s_stack[s_stack_depth - 1] : NULL;
}

int hud_theme_apply_placement(short *anchor, point2d *offset)
{
	char const *id = hud_theme_current();
	struct ui_theme_hud_override const *ov;
	int overrode_anchor = 0;

	if (!id || !anchor || !offset)
		return 0;
	ov = ui_theme_hud_get(id);
	if (!ov)
		return 0;
	if (ov->anchor != UI_THEME_ANCHOR_UNCHANGED)
	{
		*anchor = (short)ov->anchor;
		overrode_anchor = 1;
	}
	if (ov->has_offset_x)
		offset->x = (short)(offset->x + ov->offset_x);
	if (ov->has_offset_y)
		offset->y = (short)(offset->y + ov->offset_y);
	return overrode_anchor;
}

short hud_theme_effective_corner(short corner)
{
	char const *id = hud_theme_current();
	struct ui_theme_hud_override const *ov;

	if (!id)
		return corner;
	ov = ui_theme_hud_get(id);
	if (ov && ov->anchor != UI_THEME_ANCHOR_UNCHANGED)
		return (short)ov->anchor;
	return corner;
}

void hud_theme_apply_scale(real_vector2d *xy_scale)
{
	char const *id = hud_theme_current();
	struct ui_theme_hud_override const *ov;

	if (!id || !xy_scale)
		return;
	ov = ui_theme_hud_get(id);
	if (!ov || !ov->has_scale)
		return;
	xy_scale->i *= ov->scale_x;
	xy_scale->j *= ov->scale_y;
}

boolean hud_theme_current_hidden(void)
{
	char const *id = hud_theme_current();
	struct ui_theme_hud_override const *ov;

	if (!id)
		return FALSE;
	ov = ui_theme_hud_get(id);
	return (ov && ov->hidden) ? TRUE : FALSE;
}

pixel32 hud_theme_apply_tint(pixel32 color)
{
	char const *id = hud_theme_current();
	struct ui_theme_hud_override const *ov;
	unsigned long a, r, g, b;
	unsigned long ta, tr, tg, tb;

	if (!id)
		return color;
	ov = ui_theme_hud_get(id);
	if (!ov || !ov->has_tint)
		return color;
	a = (color >> 24) & 0xFFu;
	r = (color >> 16) & 0xFFu;
	g = (color >> 8) & 0xFFu;
	b = color & 0xFFu;
	ta = (ov->tint_argb >> 24) & 0xFFu;
	tr = (ov->tint_argb >> 16) & 0xFFu;
	tg = (ov->tint_argb >> 8) & 0xFFu;
	tb = ov->tint_argb & 0xFFu;
	a = (a * ta) / 255u;
	r = (r * tr) / 255u;
	g = (g * tg) / 255u;
	b = (b * tb) / 255u;
	return (pixel32)((a << 24) | (r << 16) | (g << 8) | b);
}

void hud_theme_record_rect(char const *id, int is_overlay, short x0, short y0, short x1, short y1)
{
	long i;
	struct hud_theme_rect_entry *e = NULL;

	if (!id || !*id)
		return;
	if (x1 < x0) { short t = x0; x0 = x1; x1 = t; }
	if (y1 < y0) { short t = y0; y0 = y1; y1 = t; }
	for (i = 0; i < s_rect_count; i++)
	{
		if (!BRIDGE_STRCASECMP(s_rects[i].id, id))
		{
			e = &s_rects[i];
			if (x0 < e->x0) e->x0 = x0;
			if (y0 < e->y0) e->y0 = y0;
			if (x1 > e->x1) e->x1 = x1;
			if (y1 > e->y1) e->y1 = y1;
			return;
		}
	}
	if (s_rect_count >= HUD_THEME_RECTS_MAX)
		return;
	e = &s_rects[s_rect_count++];
	snprintf(e->id, sizeof(e->id), "%s", id);
	e->is_overlay = is_overlay;
	e->x0 = x0;
	e->y0 = y0;
	e->x1 = x1;
	e->y1 = y1;
}

void hud_theme_record_quad(real x0, real y0, real x1, real y1)
{
	char const *id = hud_theme_current();

	if (!id)
		return;
	hud_theme_record_rect(id, 0, (short)x0, (short)y0, (short)x1, (short)y1);
}

long hud_theme_recorded_count(void)
{
	return s_rect_count;
}

boolean hud_theme_recorded_get(long idx, char *id_out, unsigned long id_sz, int *is_overlay,
	short *x0, short *y0, short *x1, short *y1)
{
	struct hud_theme_rect_entry const *e;

	if (idx < 0 || idx >= s_rect_count)
		return FALSE;
	e = &s_rects[idx];
	if (id_out && id_sz)
		snprintf(id_out, (size_t)id_sz, "%s", e->id);
	if (is_overlay) *is_overlay = e->is_overlay;
	if (x0) *x0 = e->x0;
	if (y0) *y0 = e->y0;
	if (x1) *x1 = e->x1;
	if (y1) *y1 = e->y1;
	return TRUE;
}
