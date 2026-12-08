/*
HUD_THEME_BRIDGE.H

Runtime bridge between halo_ui_theme HUD/overlay XML layout overrides and
source/interface/hud_*.c + port/linux/game/ overlays.
*/

#ifndef HUD_THEME_BRIDGE_H
#define HUD_THEME_BRIDGE_H

#include "cseries.h"
#include "math/integer_math.h"
#include "math/real_math.h"

void hud_theme_frame_begin(void);
void hud_theme_push(char const *element_id);
void hud_theme_pop(void);
char const *hud_theme_current(void);

int hud_theme_apply_placement(short *anchor, point2d *offset);
short hud_theme_effective_corner(short corner);
void hud_theme_apply_scale(real_vector2d *xy_scale);
boolean hud_theme_current_hidden(void);
pixel32 hud_theme_apply_tint(pixel32 color);

void hud_theme_record_rect(char const *id, int is_overlay, short x0, short y0, short x1, short y1);
void hud_theme_record_quad(real x0, real y0, real x1, real y1);
long hud_theme_recorded_count(void);
boolean hud_theme_recorded_get(long idx, char *id_out, unsigned long id_sz, int *is_overlay,
	short *x0, short *y0, short *x1, short *y1);

#endif /* HUD_THEME_BRIDGE_H */
