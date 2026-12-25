/*
 * OpenCE : Faber ("OpenCE - Faber.exe")
 * Mode 2: 3D In-Engine Mode (Single-Player & Online Multiplayer / Co-op)
 * - 6DOF 343 Guilty Spark Monitor flight with native Mouse Look
 * - 3rd-Person Monitor View toggle (F4 or console `third_person`)
 * - Physics Beam / Raycast Object Grab, Move, Rotate (15/45/90 deg snap) & Ground Snap
 * - Halo 3-Style Left-Aligned Compact Forge Menu & Object Properties using small terminal font
 * - Interactive AI Unit Placement (Friendly vs. Enemy)
 * - "Inject Custom Tags" UI Modal & "Save Copy As..." Standalone Map Export Modal
 * Strictly modular inside FORGE CODE/ with zero modifications to source/ or port/.
 */

#include "cseries.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <math.h>
#include "game/game.h"
#include "game/game_engine.h"
#include "game/players.h"
#include "tag_files/tag_files.h"
#include "tag_files/tag_groups.h"
#include "cache/cache_files.h"
#include "camera/director.h"
#include "camera/observer.h"
#include "objects/object_types.h"
#include "objects/objects.h"
#include "units/units.h"
#include "units/vehicle_datum.h"
#include "items/items.h"
#include "physics/collisions.h"
#include "interface/interface.h"
#include "interface/ui_widget.h"
#include "scenario/scenario.h"
#include "scenario/scenario_definitions.h"
#include "structures/structure_bsp_definitions.h"
#include "bitmaps/bitmap_group.h"
#include "bitmaps/bitmaps.h"
#include "rasterizer/rasterizer.h"
#include "render/render.h"
#include "render/render_cameras.h"
#include "text/draw_string.h"
#include "text/font_group.h"
#include "items/item_definitions.h"

#include "objects/object_lights.h"
#include "objects/widgets/widgets.h"
#include "devices/devices.h"
#include "devices/device_light_fixtures.h"
#include "game/cheats.h"
#include "hs/hs.h"
#include "ai/ai.h"
#include "ai/ai_globals.h"
#include "ai/actors.h"
#include "interface/hud.h"
#include "main/main.h"
#include "main/console.h"
#include "halo_ui_theme.h"
#include "rasterizer/rasterizer_console_vars.h"
#include "structures/structure_visibility.h"
#include "units/bipeds.h"
#include "forge_engine.h"
#include "recast_halo.h"
#include "ui_maps.h"

extern boolean debug_structure;
extern boolean debug_objects;
extern boolean orig_network_chat_typing(void);
extern unsigned char ui_live_editor_active(void);
extern unsigned char faber_guide_is_open(void);
extern unsigned char faber_social_is_typing(void);
extern unsigned char faber_credits_is_blocking_input(void);
extern void platform_screenshot_request_preview(char const *optional_bmp_path);

extern unsigned long system_milliseconds(void);
extern void halo_linux_mouse_look(short controller_index, float *yaw_delta, float *pitch_delta);
extern int platform_scoreboard_scroll(int active, int *wheel_notches, float *touch_dy);
extern boolean render_camera_world_to_screen(
	const struct render_camera *camera,
	const struct render_frustum *frustum,
	const real_point3d *world_point,
	real_point2d *screen_point);
extern boolean rasterizer_bitmap_new(struct bitmap_data *bitmap);
extern void halo_menus_art_register(void const *texture, char const *png);
extern long hud_hires_asset_count(void);
extern char const *hud_hires_asset_tag(long asset);
extern void hud_hires_register_placeholder(long asset, unsigned long const *texture);
extern int config_boolean(char const *name);
extern char const *config_string(char const *name);
extern void hud_unit_set_hide_vitals(boolean hide);

typedef uint32_t forge_sdl_joystick_id;
typedef struct SDL_Gamepad forge_sdl_gamepad;
extern forge_sdl_joystick_id *SDL_GetGamepads(int *count);
extern forge_sdl_gamepad *SDL_GetGamepadFromID(forge_sdl_joystick_id instance_id);
extern unsigned char SDL_GetGamepadButton(forge_sdl_gamepad *gamepad, int button);
extern int16_t SDL_GetGamepadAxis(forge_sdl_gamepad *gamepad, int axis);
extern void SDL_free(void *mem);

struct forge_font_char_metric
{
	word character;
	short character_width;
	short bitmap_width;
	short bitmap_height;
	short bitmap_origin_x;
	short bitmap_origin_y;
	short hardware_character_index;
	word pad;
	long pixels_offset;
};

static int s_gp_btn_down[17];
static float s_gp_lx = 0.0f, s_gp_ly = 0.0f, s_gp_rx = 0.0f, s_gp_ry = 0.0f, s_gp_lt = 0.0f, s_gp_rt = 0.0f;

/* Monitor Avatar & Optical Visor HUD defaults (config.toml forge.monitor_model / forge.monitor_hud_overlay) */
static int forge_parse_monitor_model_str(char const *s, int fallback)
{
	if (!s || !s[0])
		return fallback;
	if (_stricmp(s, "sentinel") == 0 || _stricmp(s, "forerunner_sentinel") == 0 || strcmp(s, "1") == 0)
		return _forge_avatar_sentinel;
	if (_stricmp(s, "guilty_spark") == 0 || _stricmp(s, "monitor") == 0 || _stricmp(s, "343") == 0 || strcmp(s, "0") == 0)
		return _forge_avatar_guilty_spark;
	return fallback;
}

static int forge_parse_monitor_hud_str(char const *s, int fallback)
{
	if (!s || !s[0])
		return fallback;
	if (_stricmp(s, "auto") == 0 || strcmp(s, "0") == 0)
		return _forge_monitor_hud_auto;
	if (_stricmp(s, "blue") == 0 || strcmp(s, "1") == 0)
		return _forge_monitor_hud_blue;
	if (_stricmp(s, "yellow") == 0 || strcmp(s, "2") == 0)
		return _forge_monitor_hud_yellow;
	if (_stricmp(s, "off") == 0 || strcmp(s, "3") == 0)
		return _forge_monitor_hud_off;
	return fallback;
}

static void forge_monitor_appearance_defaults(void)
{
	g_forge.monitor_avatar = forge_parse_monitor_model_str(config_string("forge.monitor_model"), _forge_avatar_guilty_spark);
	g_forge.monitor_hud_mode = forge_parse_monitor_hud_str(config_string("forge.monitor_hud_overlay"), _forge_monitor_hud_auto);
	g_forge.avatar_modal_cursor = g_forge.monitor_avatar;
	g_forge.avatar_modal_return_modal = _forge_modal_none;
}

static void forge_monitor_appearance_env_overrides(void)
{
	char const *env_m = getenv("HALO_FORGE_MONITOR_MODEL");
	char const *env_h = getenv("HALO_FORGE_MONITOR_HUD");
	if (env_m && env_m[0])
		g_forge.monitor_avatar = forge_parse_monitor_model_str(env_m, g_forge.monitor_avatar);
	if (env_h && env_h[0])
		g_forge.monitor_hud_mode = forge_parse_monitor_hud_str(env_h, g_forge.monitor_hud_mode);
	if (g_forge.monitor_avatar < 0 || g_forge.monitor_avatar >= NUMBER_OF_FORGE_MONITOR_AVATARS)
		g_forge.monitor_avatar = _forge_avatar_guilty_spark;
	if (g_forge.monitor_hud_mode < 0 || g_forge.monitor_hud_mode >= NUMBER_OF_FORGE_MONITOR_HUD_MODES)
		g_forge.monitor_hud_mode = _forge_monitor_hud_auto;
	g_forge.avatar_modal_cursor = g_forge.monitor_avatar;
}

/* Immediately sync the local Monitor avatar to co-op peers via !FT: (8th field) */
static void forge_broadcast_local_monitor_avatar(void)
{
	int local_p_abs = forge_get_local_player_abs_index();
	if (local_p_abs >= 0 && local_p_abs < 128)
		g_forge.player_monitor_avatar[local_p_abs] = (uint8_t)g_forge.monitor_avatar;
	if (g_forge.mode == _forge_mode_3d_monitor)
		forge_network_send_monitor_mode(1, g_forge.cam_x, g_forge.cam_y, g_forge.cam_z, g_forge.cam_yaw, g_forge.cam_pitch);
}

void forge_controls_init_defaults(void)
{
	g_forge.bind_vk[FORGE_BIND_TOGGLE_MODE]    = 0x70; /* VK_F1 */
	g_forge.bind_vk[FORGE_BIND_PALETTE]        = 0x71; /* VK_F2 */
	g_forge.bind_vk[FORGE_BIND_THIRD_PERSON]   = 0x73; /* VK_F4 */
	g_forge.bind_vk[FORGE_BIND_QUICK_SAVE]     = 0x74; /* VK_F5 */
	g_forge.bind_vk[FORGE_BIND_ROTATE_HOLD]    = 0xA4; /* VK_LMENU (Left Alt) */
	g_forge.bind_vk[FORGE_BIND_SNAP_FLOOR]     = 'Z';
	g_forge.bind_vk[FORGE_BIND_SNAP_SURFACE]   = 'F';
	g_forge.bind_vk[FORGE_BIND_ROT_SNAP]       = 'G';
	g_forge.bind_vk[FORGE_BIND_OBJECT_OPTIONS] = 'V';
	g_forge.bind_vk[FORGE_BIND_DELETE_OBJECT]  = 0x2E; /* VK_DELETE */
	g_forge.bind_vk[FORGE_BIND_COPY_OBJECT]    = 'C';
	g_forge.bind_vk[FORGE_BIND_RADIAL_HOLD]    = 'B';
	g_forge.bind_vk[FORGE_BIND_NO_HUD]         = VK_F6;

	g_forge.bind_gp[FORGE_BIND_TOGGLE_MODE]    = FORGE_GP_DPAD_UP;
	g_forge.bind_gp[FORGE_BIND_PALETTE]        = FORGE_GP_X;
	g_forge.bind_gp[FORGE_BIND_THIRD_PERSON]   = FORGE_GP_BACK;
	g_forge.bind_gp[FORGE_BIND_QUICK_SAVE]     = FORGE_GP_DPAD_DOWN;
	g_forge.bind_gp[FORGE_BIND_ROTATE_HOLD]    = FORGE_GP_RTRIGGER;
	g_forge.bind_gp[FORGE_BIND_SNAP_FLOOR]     = FORGE_GP_DPAD_LEFT;
	g_forge.bind_gp[FORGE_BIND_SNAP_SURFACE]   = FORGE_GP_RTHUMB;
	g_forge.bind_gp[FORGE_BIND_ROT_SNAP]       = FORGE_GP_LTHUMB;
	g_forge.bind_gp[FORGE_BIND_OBJECT_OPTIONS] = FORGE_GP_X;
	g_forge.bind_gp[FORGE_BIND_DELETE_OBJECT]  = FORGE_GP_Y;
	g_forge.bind_gp[FORGE_BIND_COPY_OBJECT]    = FORGE_GP_DPAD_RIGHT;
	g_forge.bind_gp[FORGE_BIND_RADIAL_HOLD]    = FORGE_GP_LTRIGGER;
	g_forge.bind_gp[FORGE_BIND_NO_HUD]         = FORGE_GP_NONE;

	g_forge.controller_look_sens = 1.0f;
	g_forge.controller_fly_speed = 1.0f;
	g_forge.held_facing_mode = 0; /* World Locked default (per user preference) */
	g_forge.hold_to_delete_enabled = 1;
	g_forge.grab_min_distance = 1.5f;
	g_forge.grab_max_distance = 25.0f;
	g_forge.grab_default_distance = 4.5f;
	g_forge.nudge_step_index = 1;     /* 0.05u default */
	g_forge.nudge_rot_step_index = 0; /* 1 deg default */
	g_forge.nudge_use_camera_axes = 0; /* World axes default */
	g_forge.active_weld_group = 1;
	forge_monitor_appearance_defaults();
}

void forge_controls_load(void)
{
	FILE *fp;
	char line[256];
	int saw_copy_bind = 0;
	int migrated_options_vk = 0;

	forge_controls_init_defaults();
	g_forge.controls_loaded = 1;

	fp = fopen("Faber_data/forge_controls.ini", "r");
	if (!fp)
	{
		forge_monitor_appearance_env_overrides();
		return;
	}
	while (fgets(line, sizeof(line), fp))
	{
		int idx = -1, vk = 0, gp = 0;
		int ival = 0;
		float fval = 1.0f;
		if (sscanf(line, "bind_%d=%d,%d", &idx, &vk, &gp) == 3)
		{
			if (idx >= 0 && idx < FORGE_BIND_COUNT)
			{
				if (idx == FORGE_BIND_ROTATE_HOLD && vk == 'R')
					vk = 0xA4; /* Upgrade legacy 'R' default to Left Alt (VK_LMENU) */
				if (idx == FORGE_BIND_OBJECT_OPTIONS && vk == 'X')
				{
					vk = 'V'; /* Upgrade legacy 'X' keyboard default to 'V' */
					migrated_options_vk = 1;
				}
				if (idx == FORGE_BIND_COPY_OBJECT)
					saw_copy_bind = 1;
				g_forge.bind_vk[idx] = vk;
				g_forge.bind_gp[idx] = gp;
			}
		}
		else if (sscanf(line, "controller_look_sens=%f", &fval) == 1)
		{
			if (fval >= 0.2f && fval <= 4.0f)
				g_forge.controller_look_sens = fval;
		}
		else if (sscanf(line, "controller_fly_speed=%f", &fval) == 1)
		{
			if (fval >= 0.2f && fval <= 4.0f)
				g_forge.controller_fly_speed = fval;
		}
		else if (sscanf(line, "held_facing=%d", &ival) == 1)
		{
			g_forge.held_facing_mode = ival ? 1 : 0;
		}
		else if (sscanf(line, "hold_to_delete=%d", &ival) == 1)
		{
			g_forge.hold_to_delete_enabled = ival ? 1 : 0;
		}
		else if (sscanf(line, "grab_min_distance=%f", &fval) == 1)
		{
			if (fval >= 0.5f && fval <= 8.0f)
				g_forge.grab_min_distance = fval;
		}
		else if (sscanf(line, "grab_max_distance=%f", &fval) == 1)
		{
			if (fval >= 6.0f && fval <= 60.0f)
				g_forge.grab_max_distance = fval;
		}
		else if (sscanf(line, "nudge_use_camera_axes=%d", &ival) == 1)
		{
			g_forge.nudge_use_camera_axes = ival ? 1 : 0;
		}
		else if (sscanf(line, "nudge_step_index=%d", &ival) == 1)
		{
			g_forge.nudge_step_index = ival & 3;
		}
		else if (sscanf(line, "monitor_model=%d", &ival) == 1)
		{
			if (ival >= 0 && ival < NUMBER_OF_FORGE_MONITOR_AVATARS)
				g_forge.monitor_avatar = ival;
		}
		else if (sscanf(line, "monitor_hud_overlay=%d", &ival) == 1)
		{
			if (ival >= 0 && ival < NUMBER_OF_FORGE_MONITOR_HUD_MODES)
				g_forge.monitor_hud_mode = ival;
		}
	}
	if (g_forge.grab_max_distance < g_forge.grab_min_distance + 1.0f)
		g_forge.grab_max_distance = g_forge.grab_min_distance + 1.0f;
	fclose(fp);
	forge_monitor_appearance_env_overrides();

	{
		int i, any_bound = 0;
		for (i = 0; i < FORGE_BIND_COUNT; i++)
		{
			if (g_forge.bind_vk[i] > 0 || g_forge.bind_gp[i] > 0)
			{
				any_bound = 1;
				break;
			}
		}
		if (!any_bound)
		{
			forge_controls_init_defaults();
			migrated_options_vk = 1;
		}
	}

	/* Migrate pre-v2.1.2 controller default binds when loading an older 10-bind INI */
	if (!saw_copy_bind &&
		g_forge.bind_gp[FORGE_BIND_PALETTE] == FORGE_GP_B &&
		g_forge.bind_gp[FORGE_BIND_ROTATE_HOLD] == FORGE_GP_LTRIGGER &&
		g_forge.bind_gp[FORGE_BIND_DELETE_OBJECT] == FORGE_GP_BLACK)
	{
		g_forge.bind_gp[FORGE_BIND_PALETTE]        = FORGE_GP_X;
		g_forge.bind_gp[FORGE_BIND_ROTATE_HOLD]    = FORGE_GP_RTRIGGER;
		g_forge.bind_gp[FORGE_BIND_SNAP_FLOOR]     = FORGE_GP_DPAD_LEFT;
		g_forge.bind_gp[FORGE_BIND_SNAP_SURFACE]   = FORGE_GP_RTHUMB;
		g_forge.bind_gp[FORGE_BIND_ROT_SNAP]       = FORGE_GP_LTHUMB;
		g_forge.bind_gp[FORGE_BIND_OBJECT_OPTIONS] = FORGE_GP_X;
		g_forge.bind_gp[FORGE_BIND_DELETE_OBJECT]  = FORGE_GP_Y;
		g_forge.bind_gp[FORGE_BIND_COPY_OBJECT]    = FORGE_GP_DPAD_RIGHT;
		migrated_options_vk = 1;
	}
	if (migrated_options_vk)
		forge_controls_save();
}

void forge_controls_save(void)
{
	FILE *fp = fopen("Faber_data/forge_controls.ini", "w");
	int i;
	if (!fp)
		return;
	for (i = 0; i < FORGE_BIND_COUNT; i++)
		fprintf(fp, "bind_%d=%d,%d\n", i, g_forge.bind_vk[i], g_forge.bind_gp[i]);
	fprintf(fp, "controller_look_sens=%.2f\n", g_forge.controller_look_sens);
	fprintf(fp, "controller_fly_speed=%.2f\n", g_forge.controller_fly_speed);
	fprintf(fp, "held_facing=%d\n", g_forge.held_facing_mode ? 1 : 0);
	fprintf(fp, "hold_to_delete=%d\n", g_forge.hold_to_delete_enabled ? 1 : 0);
	fprintf(fp, "grab_min_distance=%.2f\n", g_forge.grab_min_distance);
	fprintf(fp, "grab_max_distance=%.2f\n", g_forge.grab_max_distance);
	fprintf(fp, "nudge_use_camera_axes=%d\n", g_forge.nudge_use_camera_axes ? 1 : 0);
	fprintf(fp, "nudge_step_index=%d\n", g_forge.nudge_step_index & 3);
	fprintf(fp, "monitor_model=%d\n", g_forge.monitor_avatar);
	fprintf(fp, "monitor_hud_overlay=%d\n", g_forge.monitor_hud_mode);
	fclose(fp);
}

char const *forge_vk_display_name(int vk)
{
	static char s_buf[24];
	if (vk <= 0) return "-";
	if (vk >= 'A' && vk <= 'Z') { s_buf[0] = (char)vk; s_buf[1] = 0; return s_buf; }
	if (vk >= '0' && vk <= '9') { s_buf[0] = (char)vk; s_buf[1] = 0; return s_buf; }
	if (vk >= 0x70 && vk <= 0x7B) { snprintf(s_buf, sizeof(s_buf), "F%d", vk - 0x70 + 1); return s_buf; }
	switch (vk)
	{
	case 0x01: return "LMB";
	case 0x02: return "RMB";
	case 0x04: return "MMB";
	case 0x08: return "BKSP";
	case 0x09: return "TAB";
	case 0x0D: return "ENTER";
	case 0x10: case 0xA0: case 0xA1: return "SHIFT";
	case 0x11: case 0xA2: case 0xA3: return "CTRL";
	case 0xA4: return "L-ALT";
	case 0xA5: return "R-ALT";
	case 0x12: return "ALT";
	case 0x1B: return "ESC";
	case 0x20: return "SPACE";
	case 0x21: return "PGUP";
	case 0x22: return "PGDN";
	case 0x23: return "END";
	case 0x24: return "HOME";
	case 0x25: return "LEFT";
	case 0x26: return "UP";
	case 0x27: return "RIGHT";
	case 0x28: return "DOWN";
	case 0x2D: return "INS";
	case 0x2E: return "DEL";
	case 0xBD: return "-";
	case 0xBB: return "=";
	case 0xDB: return "[";
	case 0xDD: return "]";
	default:
		snprintf(s_buf, sizeof(s_buf), "KEY %02X", vk & 0xFF);
		return s_buf;
	}
}

char const *forge_gp_display_name(int gp)
{
	switch (gp)
	{
	case FORGE_GP_A:          return "A BUTTON";
	case FORGE_GP_B:          return "B BUTTON";
	case FORGE_GP_X:          return "X BUTTON";
	case FORGE_GP_Y:          return "Y BUTTON";
	case FORGE_GP_BLACK:      return "BLACK / RB";
	case FORGE_GP_WHITE:      return "WHITE / LB";
	case FORGE_GP_LTRIGGER:   return "L TRIGGER";
	case FORGE_GP_RTRIGGER:   return "R TRIGGER";
	case FORGE_GP_DPAD_UP:    return "D-PAD UP";
	case FORGE_GP_DPAD_DOWN:  return "D-PAD DOWN";
	case FORGE_GP_DPAD_LEFT:  return "D-PAD LEFT";
	case FORGE_GP_DPAD_RIGHT: return "D-PAD RIGHT";
	case FORGE_GP_START:      return "START";
	case FORGE_GP_BACK:       return "BACK";
	case FORGE_GP_LTHUMB:     return "L THUMB";
	case FORGE_GP_RTHUMB:     return "R THUMB";
	default:                  return "-";
	}
}

char const *forge_gp_icon_token(int gp)
{
	switch (gp)
	{
	case FORGE_GP_A:          return "{A}";
	case FORGE_GP_B:          return "{B}";
	case FORGE_GP_X:          return "{X}";
	case FORGE_GP_Y:          return "{Y}";
	case FORGE_GP_BLACK:      return "{BL}";
	case FORGE_GP_WHITE:      return "{WH}";
	case FORGE_GP_LTRIGGER:   return "{LT}";
	case FORGE_GP_RTRIGGER:   return "{RT}";
	case FORGE_GP_DPAD_UP:    return "{DU}";
	case FORGE_GP_DPAD_DOWN:  return "{DD}";
	case FORGE_GP_DPAD_LEFT:  return "{DL}";
	case FORGE_GP_DPAD_RIGHT: return "{DR}";
	case FORGE_GP_START:      return "{ST}";
	case FORGE_GP_BACK:       return "{BK}";
	case FORGE_GP_LTHUMB:     return "{LS}";
	case FORGE_GP_RTHUMB:     return "{RS}";
	default:                  return "[-]";
	}
}

char const *forge_action_prompt(int action)
{
	static char s_pbuf[16][24];
	static int s_pidx = 0;
	char *dst;

	if (!g_forge.controls_loaded)
		forge_controls_load();
	if (action < 0 || action >= FORGE_BIND_COUNT)
		return "";
	if (g_forge.using_controller && g_forge.bind_gp[action] > 0)
		return forge_gp_icon_token(g_forge.bind_gp[action]);

	dst = s_pbuf[s_pidx++ & 15];
	snprintf(dst, 24, "[%s]", forge_vk_display_name(g_forge.bind_vk[action]));
	return dst;
}

void forge_poll_controller_state(float *out_lx, float *out_ly, float *out_rx, float *out_ry, float *out_lt, float *out_rt)
{
	int count = 0;
	forge_sdl_joystick_id *ids;
	forge_sdl_gamepad *pad = NULL;
	int any_gp_activity = 0;
	int i;

	if (!g_forge.controls_loaded)
		forge_controls_load();

	memset(s_gp_btn_down, 0, sizeof(s_gp_btn_down));
	s_gp_lx = s_gp_ly = s_gp_rx = s_gp_ry = s_gp_lt = s_gp_rt = 0.0f;

	if (forge_window_is_focused())
	{
		ids = SDL_GetGamepads(&count);
		if (ids)
		{
			if (count > 0)
				pad = SDL_GetGamepadFromID(ids[0]);
			SDL_free(ids);
		}
	}

	if (pad)
	{
		int16_t raw_lx = SDL_GetGamepadAxis(pad, 0);
		int16_t raw_ly = SDL_GetGamepadAxis(pad, 1);
		int16_t raw_rx = SDL_GetGamepadAxis(pad, 2);
		int16_t raw_ry = SDL_GetGamepadAxis(pad, 3);
		int16_t raw_lt = SDL_GetGamepadAxis(pad, 4);
		int16_t raw_rt = SDL_GetGamepadAxis(pad, 5);
		int const deadzone = 6200;

		s_gp_btn_down[FORGE_GP_A]          = SDL_GetGamepadButton(pad, 0) != 0;
		s_gp_btn_down[FORGE_GP_B]          = SDL_GetGamepadButton(pad, 1) != 0;
		s_gp_btn_down[FORGE_GP_X]          = SDL_GetGamepadButton(pad, 2) != 0;
		s_gp_btn_down[FORGE_GP_Y]          = SDL_GetGamepadButton(pad, 3) != 0;
		s_gp_btn_down[FORGE_GP_BACK]       = SDL_GetGamepadButton(pad, 4) != 0;
		s_gp_btn_down[FORGE_GP_START]      = SDL_GetGamepadButton(pad, 6) != 0;
		s_gp_btn_down[FORGE_GP_LTHUMB]     = SDL_GetGamepadButton(pad, 7) != 0;
		s_gp_btn_down[FORGE_GP_RTHUMB]     = SDL_GetGamepadButton(pad, 8) != 0;
		s_gp_btn_down[FORGE_GP_WHITE]      = SDL_GetGamepadButton(pad, 9) != 0;
		s_gp_btn_down[FORGE_GP_BLACK]      = SDL_GetGamepadButton(pad, 10) != 0;
		s_gp_btn_down[FORGE_GP_DPAD_UP]    = SDL_GetGamepadButton(pad, 11) != 0;
		s_gp_btn_down[FORGE_GP_DPAD_DOWN]  = SDL_GetGamepadButton(pad, 12) != 0;
		s_gp_btn_down[FORGE_GP_DPAD_LEFT]  = SDL_GetGamepadButton(pad, 13) != 0;
		s_gp_btn_down[FORGE_GP_DPAD_RIGHT] = SDL_GetGamepadButton(pad, 14) != 0;

		if (raw_lt > 8000) s_gp_btn_down[FORGE_GP_LTRIGGER] = 1;
		if (raw_rt > 8000) s_gp_btn_down[FORGE_GP_RTRIGGER] = 1;

		if (raw_lt > 2000) s_gp_lt = (float)(raw_lt - 2000) / (float)(32767 - 2000);
		if (raw_rt > 2000) s_gp_rt = (float)(raw_rt - 2000) / (float)(32767 - 2000);

		if (abs((int)raw_lx) > deadzone)
			s_gp_lx = (float)(raw_lx > 0 ? (raw_lx - deadzone) : (raw_lx + deadzone)) / (float)(32767 - deadzone);
		if (abs((int)raw_ly) > deadzone)
			s_gp_ly = -(float)(raw_ly > 0 ? (raw_ly - deadzone) : (raw_ly + deadzone)) / (float)(32767 - deadzone);
		if (abs((int)raw_rx) > deadzone)
			s_gp_rx = (float)(raw_rx > 0 ? (raw_rx - deadzone) : (raw_rx + deadzone)) / (float)(32767 - deadzone);
		if (abs((int)raw_ry) > deadzone)
			s_gp_ry = -(float)(raw_ry > 0 ? (raw_ry - deadzone) : (raw_ry + deadzone)) / (float)(32767 - deadzone);

		for (i = 1; i <= 16; i++)
		{
			if (s_gp_btn_down[i])
				any_gp_activity = 1;
		}
		if ((float)fabs((double)s_gp_lx) > 0.12f || (float)fabs((double)s_gp_ly) > 0.12f ||
			(float)fabs((double)s_gp_rx) > 0.12f || (float)fabs((double)s_gp_ry) > 0.12f ||
			s_gp_lt > 0.15f || s_gp_rt > 0.15f)
		{
			any_gp_activity = 1;
		}
	}

	if (any_gp_activity)
	{
		g_forge.using_controller = 1;
	}
	else if (forge_window_is_focused())
	{
		static int const kbm_watch[] = {
			'W', 'A', 'S', 'D', 'Q', 'E', 'R', 'F', 'G', 'Z', 'X', 'C', 'V',
			0x01, 0x02, 0x0D, 0x12, 0x1B, 0x20, 0x25, 0x26, 0x27, 0x28, 0x70, 0x71, 0x73, 0x74, 0xA4
		};
		for (i = 0; i < (int)(sizeof(kbm_watch) / sizeof(kbm_watch[0])); i++)
		{
			if (GetAsyncKeyState(kbm_watch[i]) & 0x8000)
			{
				g_forge.using_controller = 0;
				break;
			}
		}
	}

	if (out_lx) *out_lx = s_gp_lx;
	if (out_ly) *out_ly = s_gp_ly;
	if (out_rx) *out_rx = s_gp_rx;
	if (out_ry) *out_ry = s_gp_ry;
	if (out_lt) *out_lt = s_gp_lt;
	if (out_rt) *out_rt = s_gp_rt;
}

int forge_gp_button_down(int gp)
{
	if (gp <= 0 || gp > 16)
		return 0;
	return s_gp_btn_down[gp];
}

int forge_action_down(int action)
{
	int vk, gp;
	if (!g_forge.controls_loaded)
		forge_controls_load();
	if (action < 0 || action >= FORGE_BIND_COUNT)
		return 0;
	vk = g_forge.bind_vk[action];
	gp = g_forge.bind_gp[action];
	if (action == FORGE_BIND_ROTATE_HOLD)
	{
		if ((GetAsyncKeyState(0xA4) & 0x8000) ||
			(GetAsyncKeyState(0x12) & 0x8000) ||
			(GetAsyncKeyState('R') & 0x8000))
		{
			return 1;
		}
	}
	if (vk > 0 && (GetAsyncKeyState(vk) & 0x8000))
		return 1;
	if (gp > 0 && forge_gp_button_down(gp))
		return 1;
	return 0;
}

int forge_get_local_player_abs_index(void)
{
	long unit_idx = player_control_get_unit_index(0);
	if (unit_idx != NONE)
	{
		struct unit_datum *u = (struct unit_datum *)object_try_and_get_and_verify_type(unit_idx, _object_mask_unit);
		if (u && u->unit.player_index != NONE)
			return (int)((uint32_t)u->unit.player_index & 0xFFFFu);
	}
	if (player_data)
	{
		long p_idx;
		for (p_idx = data_next_index(player_data, NONE); p_idx != NONE; p_idx = data_next_index(player_data, p_idx))
		{
			struct player_datum *pl = player_get(p_idx);
			if (pl && pl->local_player_index == 0)
				return (int)((uint32_t)p_idx & 0xFFFFu);
		}
	}
	return 0;
}

int forge_is_unit_in_monitor_mode(long unit_index)
{
	struct unit_datum *u;
	int p_abs;

	if (!g_forge_session_enabled || !g_forge.initialized || unit_index == NONE)
		return 0;
	u = (struct unit_datum *)object_try_and_get_and_verify_type(unit_index, _object_mask_biped);
	if (!u || u->object.type != _object_type_biped || u->unit.player_index == NONE)
		return 0;
	if (unit_index == player_control_get_unit_index(0))
		return (g_forge.mode == _forge_mode_3d_monitor) ? 1 : 0;
	p_abs = (int)((uint32_t)u->unit.player_index & 0xFFFFu);
	if (p_abs >= 0 && p_abs < 128)
		return g_forge.player_is_monitor[p_abs] ? 1 : 0;
	return 0;
}

static void forge_hide_spartan_linked_attachments_and_children(long unit_idx, int hide_linked)
{
	struct unit_datum *u;
	struct object_definition *def;
	long child_idx;
	short a;

	u = (struct unit_datum *)object_try_and_get_and_verify_type(unit_idx, _object_mask_unit);
	if (!u)
		return;

	/* Never set u->unit.active_camouflage = 1.0f during simulation ticks!
	 * Setting active_camouflage > 0.0f during simulation causes network_distributed.c on the host
	 * to broadcast _distributed_unit_camouflaged_bit to all clients. Instead, active_camouflage
	 * is applied only around the local render pass in forge_render_begin/end_monitor_visibility(). */
	if (!hide_linked)
	{
		u->unit.active_camouflage = 0.0f;
		SET_FLAG(u->unit.flags, _unit_active_camouflaged_bit, FALSE);
	}

	if (hide_linked && u->definition_index != NONE)
	{
		def = object_definition_get(u->definition_index);
		if (def)
		{
			for (a = 0; a < def->object.attachments.count; a++)
			{
				struct object_attachment_definition *att = TAG_BLOCK_GET_ELEMENT(
					&def->object.attachments, a, struct object_attachment_definition);
				if (att && att->type.group_tag == 'ligh' && att->type.index != NONE)
				{
					/* Clear _light_definition_dont_fade_active_camouflage_bit (bit 5) so helmet lights fade out completely */
					uint32_t *lflags = (uint32_t *)tag_get('ligh', att->type.index);
					if (lflags)
						*lflags &= ~(1u << 5);
				}
			}
		}
	}

	for (child_idx = u->object.first_child_object_index; child_idx != NONE; )
	{
		struct object_datum *c_obj = (struct object_datum *)object_try_and_get_and_verify_type(child_idx, (unsigned long)-1);
		if (!c_obj)
			break;
		SET_FLAG(c_obj->object.flags, _object_invisible_bit, hide_linked ? TRUE : FALSE);
		child_idx = c_obj->object.next_object_index;
	}
}

static float s_saved_render_camo[128];
static uint8_t s_saved_render_camo_valid[128];

void forge_render_begin_monitor_visibility(void)
{
	long p_idx;
	if (!g_forge_session_enabled || !g_forge.initialized || !player_data)
		return;
	for (p_idx = data_next_index(player_data, NONE); p_idx != NONE; p_idx = data_next_index(player_data, p_idx))
	{
		struct player_datum *pl = player_get(p_idx);
		int p_abs = (int)((uint32_t)p_idx & 0xFFFFu);
		if (!pl || pl->unit_index == NONE || p_abs < 0 || p_abs >= 128)
			continue;
		if (forge_is_unit_in_monitor_mode(pl->unit_index))
		{
			struct unit_datum *u = (struct unit_datum *)object_try_and_get_and_verify_type(pl->unit_index, _object_mask_unit);
			forge_hide_spartan_linked_attachments_and_children(pl->unit_index, 1);
			if (u)
			{
				s_saved_render_camo[p_abs] = u->unit.active_camouflage;
				s_saved_render_camo_valid[p_abs] = 1;
				u->unit.active_camouflage = 1.0f;
			}
		}
		else
		{
			s_saved_render_camo_valid[p_abs] = 0;
			forge_hide_spartan_linked_attachments_and_children(pl->unit_index, 0);
		}
	}
}

void forge_render_end_monitor_visibility(void)
{
	long p_idx;
	if (!g_forge_session_enabled || !g_forge.initialized || !player_data)
		return;
	for (p_idx = data_next_index(player_data, NONE); p_idx != NONE; p_idx = data_next_index(player_data, p_idx))
	{
		struct player_datum *pl = player_get(p_idx);
		int p_abs = (int)((uint32_t)p_idx & 0xFFFFu);
		if (!pl || pl->unit_index == NONE || p_abs < 0 || p_abs >= 128)
			continue;
		if (s_saved_render_camo_valid[p_abs])
		{
			struct unit_datum *u = (struct unit_datum *)object_try_and_get_and_verify_type(pl->unit_index, _object_mask_unit);
			if (u)
			{
				u->unit.active_camouflage = s_saved_render_camo[p_abs];
				SET_FLAG(u->unit.flags, _unit_active_camouflaged_bit, FALSE);
			}
			s_saved_render_camo_valid[p_abs] = 0;
		}
	}
}

#define FORGE_IN_MATCH_HUD_SCALE 0.75f
#define FORGE_COUNTER_HUD_SCALE (FORGE_IN_MATCH_HUD_SCALE * 0.5f)

static float s_hud_ui_scale = 1.0f;
static float s_hud_ui_origin_x = 0.0f;
static float s_hud_ui_origin_y = 0.0f;

static void set_forge_hud_ui_scale(float scale, float origin_x, float origin_y)
{
	s_hud_ui_scale = (scale > 0.05f) ? scale : 1.0f;
	s_hud_ui_origin_x = origin_x;
	s_hud_ui_origin_y = origin_y;
}

static void draw_quad(rectangle2d const *r, uint32_t argb)
{
	short x0, y0, x1, y1;
	if (!r || r->x1 <= r->x0 || r->y1 <= r->y0 || ((argb >> 24) & 0xFFu) == 0)
		return;
	if (s_hud_ui_scale != 1.0f)
	{
		x0 = (short)(s_hud_ui_origin_x + ((float)r->x0 - s_hud_ui_origin_x) * s_hud_ui_scale + 0.5f);
		y0 = (short)(s_hud_ui_origin_y + ((float)r->y0 - s_hud_ui_origin_y) * s_hud_ui_scale + 0.5f);
		x1 = (short)(s_hud_ui_origin_x + ((float)r->x1 - s_hud_ui_origin_x) * s_hud_ui_scale + 0.5f);
		y1 = (short)(s_hud_ui_origin_y + ((float)r->y1 - s_hud_ui_origin_y) * s_hud_ui_scale + 0.5f);
		if (x1 <= x0) x1 = (short)(x0 + 1);
		if (y1 <= y0) y1 = (short)(y0 + 1);
	}
	else
	{
		x0 = r->x0;
		y0 = r->y0;
		x1 = r->x1;
		y1 = r->y1;
	}
	forge_draw_screen_rect(x0, y0, x1, y1, argb);
}

static void draw_box_border(short x0, short y0, short x1, short y1, short thick, uint32_t argb)
{
	rectangle2d r;
	if (((argb >> 24) & 0xFFu) == 0 || thick <= 0)
		return;
	r.x0 = x0; r.y0 = y0; r.x1 = x1; r.y1 = (short)(y0 + thick); draw_quad(&r, argb);
	r.x0 = x0; r.y0 = (short)(y1 - thick); r.x1 = x1; r.y1 = y1; draw_quad(&r, argb);
	r.x0 = x0; r.y0 = y0; r.x1 = (short)(x0 + thick); r.y1 = y1; draw_quad(&r, argb);
	r.x0 = (short)(x1 - thick); r.y0 = y0; r.x1 = x1; r.y1 = y1; draw_quad(&r, argb);
}

static long get_small_forge_font(long fallback_font)
{
	long f = ui_theme_font(FALSE);
	if (f == NONE)
		f = interface_get_tag_index(_interface_font_system);
	if (f == NONE)
		f = fallback_font;
	return f;
}

static long get_large_forge_font(long fallback_font)
{
	long f = ui_theme_font(TRUE);
	if (f == NONE)
		f = interface_get_tag_index(_interface_font_system);
	if (f == NONE)
		f = fallback_font;
	return f;
}

/* ---------- Editable Forge UI theme system (Faber_data/ui/forge_ui.xml) */

enum forge_ui_area_id
{
	_forge_ui_area_spawn_menu = 0,
	_forge_ui_area_preview_panel,
	_forge_ui_area_properties_menu,
	_forge_ui_area_top_bar,
	_forge_ui_area_bottom_bar,
	_forge_ui_area_save_modal,
	_forge_ui_area_maps_modal,
	_forge_ui_area_toast_bar,
	_forge_ui_area_markers,
	NUMBER_OF_FORGE_UI_AREAS
};

struct forge_ui_area_style
{
	char font_name[64];
	short font_style; /* -1=plain, 0=bold, 1=italic, 2=condense, 3=underline */
	float font_scale;
	uint32_t title_color;
	uint32_t text_color;
	uint32_t selected_color;
	uint32_t bg_color;
	uint32_t header_color;
	uint32_t highlight_color;
	uint32_t border_color;
	uint32_t image_tint;
	char bg_image[64];
	int use_image;
	int visible;
	int has_x, has_y, has_width, has_height;
	short x, y, width, height;
	char anchor[32];
	struct bitmap_data bitmap;
	uint8_t dummy_pixels[16];
	int bitmap_initialized;
	int bitmap_valid;
};

static struct
{
	int initialized;
	int reload_rev;
	char registered_map[128];
	struct forge_ui_area_style areas[NUMBER_OF_FORGE_UI_AREAS];
} s_ui_theme;

static uint32_t parse_hex_color_attr(char const *str, uint32_t fallback)
{
	unsigned long val = 0;
	char const *p = str;
	size_t len;

	if (!p || !p[0])
		return fallback;
	if (*p == '#')
		p++;
	else if (p[0] == '0' && (p[1] == 'x' || p[1] == 'X'))
		p += 2;
	len = strlen(p);
	if (len != 6 && len != 8)
		return fallback;
	val = strtoul(p, NULL, 16);
	if (len == 6)
		val |= 0xFF000000ul;
	return (uint32_t)val;
}

static short parse_font_style_attr(char const *str)
{
	if (!str || !str[0])
		return NONE;
	if (_stricmp(str, "bold") == 0)
		return 0; /* _text_style_bold */
	if (_stricmp(str, "italic") == 0)
		return 1; /* _text_style_italic */
	if (_stricmp(str, "condense") == 0 || _stricmp(str, "condensed") == 0)
		return 2; /* _text_style_condense */
	if (_stricmp(str, "underline") == 0)
		return 3; /* _text_style_underline */
	return NONE; /* plain */
}

static int extract_xml_attr(char const *tag_start, char const *tag_end, char const *attr_name, char *out_val, size_t out_sz)
{
	size_t nlen = strlen(attr_name);
	char const *p = tag_start;

	while (p && p + nlen + 2 < tag_end)
	{
		if (_strnicmp(p, attr_name, nlen) == 0 &&
			(p == tag_start || p[-1] == ' ' || p[-1] == '\t' || p[-1] == '\r' || p[-1] == '\n'))
		{
			char const *eq = p + nlen;
			while (eq < tag_end && (*eq == ' ' || *eq == '\t'))
				eq++;
			if (eq < tag_end && *eq == '=')
			{
				char quote;
				char const *val_start;
				char const *val_end;
				size_t copy_len;
				eq++;
				while (eq < tag_end && (*eq == ' ' || *eq == '\t'))
					eq++;
				if (eq < tag_end && (*eq == '"' || *eq == '\''))
				{
					quote = *eq++;
					val_start = eq;
					val_end = memchr(val_start, quote, (size_t)(tag_end - val_start));
					if (val_end)
					{
						copy_len = (size_t)(val_end - val_start);
						if (copy_len >= out_sz)
							copy_len = out_sz - 1;
						memcpy(out_val, val_start, copy_len);
						out_val[copy_len] = 0;
						return 1;
					}
				}
			}
		}
		p++;
	}
	return 0;
}

struct forge_radial_png_slot
{
	struct bitmap_data bitmap;
	uint32_t dummy_pixels[4];
	int initialized;
	int valid;
};

static struct forge_radial_png_slot s_radial_icon_slots[NUMBER_OF_FORGE_PALETTE_CATEGORIES];
static struct forge_radial_png_slot s_radial_ring_slots[2];
static struct forge_radial_png_slot s_radial_wedge9_slots[9];
static struct forge_radial_png_slot s_radial_wedge11_slots[11];

static char const *const s_radial_icon_files[NUMBER_OF_FORGE_PALETTE_CATEGORIES] = {
	"radial/icon_weapons.png",
	"radial/icon_equipment.png",
	"radial/icon_vehicles.png",
	"radial/icon_bipeds.png",
	"radial/icon_scenery.png",
	"radial/icon_doors.png",
	"radial/icon_lights.png",
	"radial/icon_spawns.png",
	"radial/icon_objectives.png",
	"radial/icon_ai_squads.png",
	"radial/icon_firefight.png"
};

static int forge_resolve_ui_asset(char const *subpath, char *out_path, size_t out_sz)
{
	char rel[256];

	if (ui_theme_asset_map_lookup(UI_THEME_SECTION_FORGE, subpath, rel, sizeof(rel)) &&
		ui_theme_resolve_file(rel, out_path, (unsigned long)out_sz))
		return 1;
	snprintf(rel, sizeof(rel), "07_forge_ui/%s", subpath);
	if (ui_theme_resolve_file(rel, out_path, (unsigned long)out_sz))
		return 1;
	snprintf(rel, sizeof(rel), "forge/%s", subpath);
	if (ui_theme_resolve_file(rel, out_path, (unsigned long)out_sz))
		return 1;
	snprintf(rel, sizeof(rel), "ui/%s", subpath);
	if (ui_theme_resolve_file(rel, out_path, (unsigned long)out_sz))
		return 1;
	snprintf(out_path, out_sz, "Faber_data/ui/%s", subpath);
	return 0;
}

static void register_radial_png_slot(struct forge_radial_png_slot *slot, char const *subpath)
{
	char src_path[512];
	char rel_png[128];
	FILE *in_f;

	slot->valid = 0;
	forge_resolve_ui_asset(subpath, src_path, sizeof(src_path));
	in_f = fopen(src_path, "rb");
	if (!in_f)
		return;
	fclose(in_f);

	snprintf(rel_png, sizeof(rel_png), "ui/%s", subpath);
	if (!slot->initialized)
	{
		memset(&slot->bitmap, 0, sizeof(slot->bitmap));
		memset(slot->dummy_pixels, 0xFF, sizeof(slot->dummy_pixels));
		slot->bitmap.signature = 'bitm';
		slot->bitmap.width = 2;
		slot->bitmap.height = 2;
		slot->bitmap.depth = 1;
		slot->bitmap.type = 0;
		slot->bitmap.format = 11;
		slot->bitmap.flags = 1;
		slot->bitmap.base_address = slot->dummy_pixels;
		if (rasterizer_bitmap_new(&slot->bitmap) && slot->bitmap.hardware_format)
			slot->initialized = 1;
	}
	if (slot->initialized && slot->bitmap.hardware_format)
	{
		halo_menus_art_register(slot->bitmap.hardware_format, rel_png);
		slot->valid = 1;
	}
}

static void forge_radial_register_all_pngs(void)
{
	int i;
	char sub[64];

	for (i = 0; i < NUMBER_OF_FORGE_PALETTE_CATEGORIES; i++)
		register_radial_png_slot(&s_radial_icon_slots[i], s_radial_icon_files[i]);
	register_radial_png_slot(&s_radial_ring_slots[0], "radial/radial_ring_9.png");
	register_radial_png_slot(&s_radial_ring_slots[1], "radial/radial_ring_11.png");
	for (i = 0; i < 9; i++)
	{
		snprintf(sub, sizeof(sub), "radial/radial_wedge_9_%d.png", i);
		register_radial_png_slot(&s_radial_wedge9_slots[i], sub);
	}
	for (i = 0; i < 11; i++)
	{
		snprintf(sub, sizeof(sub), "radial/radial_wedge_11_%d.png", i);
		register_radial_png_slot(&s_radial_wedge11_slots[i], sub);
	}
}

static void init_default_area_style(struct forge_ui_area_style *st, char const *default_png)
{
	snprintf(st->font_name, sizeof(st->font_name), "large");
	st->font_style = NONE;
	st->font_scale = 1.0f;
	st->title_color = 0xFFFFFFFFu;
	st->text_color = ui_theme_accent_color();
	st->selected_color = 0xFFFFFFFFu;
	st->bg_color = ui_theme_panel_fill();
	st->header_color = 0x00000000u;
	st->highlight_color = 0xD8225C9Cu;
	st->border_color = ui_theme_accent_color();
	st->image_tint = 0xFFFFFFFFu;
	snprintf(st->bg_image, sizeof(st->bg_image), "%s", default_png ? default_png : "none");
	st->use_image = (default_png && default_png[0] && _stricmp(default_png, "none") != 0) ? 1 : 0;
	st->visible = 1;
	st->has_x = 0;
	st->has_y = 0;
	st->has_width = 0;
	st->has_height = 0;
	st->x = 0;
	st->y = 0;
	st->width = 0;
	st->height = 0;
	st->anchor[0] = 0;
}

static void sync_and_register_area_png(struct forge_ui_area_style *st, int area_idx)
{
	char src_path[512];
	char rel_png[128];
	FILE *in_f;

	(void)area_idx;
	st->bitmap_valid = 0;
	if (!st->use_image || !st->bg_image[0] || _stricmp(st->bg_image, "none") == 0)
		return;

	forge_resolve_ui_asset(st->bg_image, src_path, sizeof(src_path));
	in_f = fopen(src_path, "rb");
	if (!in_f)
		return;
	fclose(in_f);

	snprintf(rel_png, sizeof(rel_png), "ui/%s", st->bg_image);

	if (!st->bitmap_initialized)
	{
		memset(&st->bitmap, 0, sizeof(st->bitmap));
		memset(st->dummy_pixels, 0xFF, sizeof(st->dummy_pixels));
		st->bitmap.signature = 'bitm';
		st->bitmap.width = 2;
		st->bitmap.height = 2;
		st->bitmap.depth = 1;
		st->bitmap.type = 0;   /* _bitmap_type_2d_texture */
		st->bitmap.format = 11; /* _bitmap_format_a8r8g8b8 */
		st->bitmap.flags = 1;  /* _bitmap_has_power_of_two_dimensions_bit */
		st->bitmap.base_address = st->dummy_pixels;
		if (rasterizer_bitmap_new(&st->bitmap) && st->bitmap.hardware_format)
			st->bitmap_initialized = 1;
	}

	if (st->bitmap_initialized && st->bitmap.hardware_format)
	{
		halo_menus_art_register(st->bitmap.hardware_format, rel_png);
		st->bitmap_valid = 1;
	}
}

static void parse_area_xml_node(char const *xml_text, char const *node_name, struct forge_ui_area_style *st)
{
	char open_pat[80];
	char const *p;
	char const *end;
	char val[128];

	snprintf(open_pat, sizeof(open_pat), "<%s", node_name);
	p = strstr(xml_text, open_pat);
	if (!p)
		return;
	end = strchr(p, '>');
	if (!end)
		return;

	if (extract_xml_attr(p, end, "font", val, sizeof(val)))
		snprintf(st->font_name, sizeof(st->font_name), "%s", val);
	if (extract_xml_attr(p, end, "style", val, sizeof(val)))
		st->font_style = parse_font_style_attr(val);
	if (extract_xml_attr(p, end, "size", val, sizeof(val)) || extract_xml_attr(p, end, "scale", val, sizeof(val)))
	{
		float sc = (float)atof(val);
		if (sc >= 0.25f && sc <= 4.0f)
			st->font_scale = sc;
	}
	if (extract_xml_attr(p, end, "title_color", val, sizeof(val)))
		st->title_color = parse_hex_color_attr(val, st->title_color);
	if (extract_xml_attr(p, end, "text_color", val, sizeof(val)) || extract_xml_attr(p, end, "color", val, sizeof(val)))
		st->text_color = parse_hex_color_attr(val, st->text_color);
	if (extract_xml_attr(p, end, "selected_color", val, sizeof(val)))
		st->selected_color = parse_hex_color_attr(val, st->selected_color);
	if (extract_xml_attr(p, end, "bg_color", val, sizeof(val)))
		st->bg_color = parse_hex_color_attr(val, st->bg_color);
	if (extract_xml_attr(p, end, "header_color", val, sizeof(val)))
		st->header_color = parse_hex_color_attr(val, st->header_color);
	if (extract_xml_attr(p, end, "highlight_color", val, sizeof(val)))
		st->highlight_color = parse_hex_color_attr(val, st->highlight_color);
	if (extract_xml_attr(p, end, "border_color", val, sizeof(val)))
		st->border_color = parse_hex_color_attr(val, st->border_color);
	if (extract_xml_attr(p, end, "image_tint", val, sizeof(val)))
		st->image_tint = parse_hex_color_attr(val, st->image_tint);
	if (extract_xml_attr(p, end, "background", val, sizeof(val)))
		snprintf(st->bg_image, sizeof(st->bg_image), "%s", val);
	if (extract_xml_attr(p, end, "use_image", val, sizeof(val)))
		st->use_image = (_stricmp(val, "true") == 0 || strcmp(val, "1") == 0 || _stricmp(val, "yes") == 0) ? 1 : 0;
	if (extract_xml_attr(p, end, "visible", val, sizeof(val)))
		st->visible = (_stricmp(val, "false") == 0 || strcmp(val, "0") == 0 || _stricmp(val, "no") == 0) ? 0 : 1;
	if (extract_xml_attr(p, end, "anchor", val, sizeof(val)))
		snprintf(st->anchor, sizeof(st->anchor), "%s", val);
	if (extract_xml_attr(p, end, "x", val, sizeof(val)))
	{
		st->has_x = 1;
		st->x = (short)strtol(val, NULL, 10);
	}
	if (extract_xml_attr(p, end, "y", val, sizeof(val)))
	{
		st->has_y = 1;
		st->y = (short)strtol(val, NULL, 10);
	}
	if (extract_xml_attr(p, end, "width", val, sizeof(val)))
	{
		st->has_width = 1;
		st->width = (short)strtol(val, NULL, 10);
	}
	if (extract_xml_attr(p, end, "height", val, sizeof(val)))
	{
		st->has_height = 1;
		st->height = (short)strtol(val, NULL, 10);
	}
}

static void forge_ui_theme_load(int is_hot_reload)
{
	static char const *const area_nodes[NUMBER_OF_FORGE_UI_AREAS] = {
		"spawn_menu",
		"preview_panel",
		"properties_menu",
		"top_bar",
		"bottom_bar",
		"save_modal",
		"maps_modal",
		"toast_bar",
		"markers"
	};
	static char const *const area_default_pngs[NUMBER_OF_FORGE_UI_AREAS] = {
		"panel_spawn_menu.png",
		"panel_preview.png",
		"panel_modal.png",
		"panel_top_bar.png",
		"panel_bottom_bar.png",
		"escape_menu_background.png",
		"panel_modal.png",
		"panel_bottom_bar.png",
		"none"
	};
	FILE *f;
	int i;

	if (is_hot_reload)
		s_ui_theme.reload_rev++;

	for (i = 0; i < NUMBER_OF_FORGE_UI_AREAS; i++)
		init_default_area_style(&s_ui_theme.areas[i], area_default_pngs[i]);

	/* Specific default font/color tuning per area matching base game menu UI styling */
	snprintf(s_ui_theme.areas[_forge_ui_area_top_bar].font_name, sizeof(s_ui_theme.areas[_forge_ui_area_top_bar].font_name), "small");
	snprintf(s_ui_theme.areas[_forge_ui_area_bottom_bar].font_name, sizeof(s_ui_theme.areas[_forge_ui_area_bottom_bar].font_name), "small");
	snprintf(s_ui_theme.areas[_forge_ui_area_toast_bar].font_name, sizeof(s_ui_theme.areas[_forge_ui_area_toast_bar].font_name), "small");
	snprintf(s_ui_theme.areas[_forge_ui_area_markers].font_name, sizeof(s_ui_theme.areas[_forge_ui_area_markers].font_name), "small");
	s_ui_theme.areas[_forge_ui_area_toast_bar].text_color = 0xFFFFFFFFu;
	s_ui_theme.areas[_forge_ui_area_markers].title_color = 0xFFFFFFFFu;
	s_ui_theme.areas[_forge_ui_area_markers].text_color = 0xFF2896FFu;
	s_ui_theme.areas[_forge_ui_area_markers].selected_color = 0xFFFFFFFFu;

	{
		char xml_path[512];
		forge_resolve_ui_asset("forge_ui.xml", xml_path, sizeof(xml_path));
		f = fopen(xml_path, "rb");
	}
	if (f)
	{
		long sz;
		if (fseek(f, 0, SEEK_END) == 0 && (sz = ftell(f)) > 0 && sz < 262144 && fseek(f, 0, SEEK_SET) == 0)
		{
			char *xml_buf = (char *)malloc((size_t)sz + 1);
			if (xml_buf)
			{
				size_t rd = fread(xml_buf, 1, (size_t)sz, f);
				xml_buf[rd] = 0;
				for (i = 0; i < NUMBER_OF_FORGE_UI_AREAS; i++)
					parse_area_xml_node(xml_buf, area_nodes[i], &s_ui_theme.areas[i]);
				free(xml_buf);
			}
		}
		fclose(f);
	}

	for (i = 0; i < NUMBER_OF_FORGE_UI_AREAS; i++)
		sync_and_register_area_png(&s_ui_theme.areas[i], i);
	forge_radial_register_all_pngs();

	snprintf(s_ui_theme.registered_map, sizeof(s_ui_theme.registered_map), "%s",
		forge_get_active_map_name() ? forge_get_active_map_name() : "");
	s_ui_theme.initialized = 1;
}

static void forge_ui_theme_ensure_loaded(void)
{
	char const *cur_map = forge_get_active_map_name();
	if (!s_ui_theme.initialized)
	{
		forge_ui_theme_load(0);
	}
	else if (cur_map && strcmp(s_ui_theme.registered_map, cur_map) != 0)
	{
		/* Re-register PNG textures after map transitions because menu_tags_unloaded() clears menu art */
		int i;
		for (i = 0; i < NUMBER_OF_FORGE_UI_AREAS; i++)
			sync_and_register_area_png(&s_ui_theme.areas[i], i);
		forge_radial_register_all_pngs();
		snprintf(s_ui_theme.registered_map, sizeof(s_ui_theme.registered_map), "%s", cur_map);
	}
}

void forge_ui_theme_reload(void)
{
	forge_ui_theme_load(1);
}

static int get_filtered_catalog_indices_for_cat(enum forge_palette_category cat, int *out_indices, int max_out);

static int forge_radial_selection_enabled(void)
{
	char const *mode = config_string("forge.selection_mode");
	return (mode && strcmp(mode, "radial") == 0) ? 1 : 0;
}

static int forge_radial_sector_list(int *out_cats)
{
	int has_ai = (get_filtered_catalog_indices_for_cat(_forge_cat_bipeds, NULL, 1) > 0 ||
				  get_filtered_catalog_indices_for_cat(_forge_cat_ai_squads, NULL, 1) > 0);
	if (has_ai)
	{
		int i;
		if (out_cats)
		{
			for (i = 0; i < 11; i++)
				out_cats[i] = i;
		}
		return 11;
	}
	else
	{
		static int const mp_cats[9] = {
			_forge_cat_weapons,
			_forge_cat_equipment,
			_forge_cat_vehicles,
			_forge_cat_scenery,
			_forge_cat_barriers_devices,
			_forge_cat_lights,
			_forge_cat_spawns_teleporters,
			_forge_cat_objectives,
			_forge_cat_firefight
		};
		if (out_cats)
			memcpy(out_cats, mp_cats, sizeof(mp_cats));
		return 9;
	}
}

static int forge_radial_hold_is_down(void)
{
	char const *bind = config_string("forge.radial_bind");
	if (g_forge.mode == _forge_mode_3d_monitor &&
		g_forge.active_modal == _forge_modal_none &&
		g_forge.grabbed_live_index >= 0 &&
		g_forge.nudge_mode_active &&
		!g_forge.koth_group_placing)
	{
		return 0;
	}
	if (bind && strcmp(bind, "f2_x") == 0)
		return forge_action_down(FORGE_BIND_PALETTE);
	if (bind && strcmp(bind, "custom") == 0)
		return forge_action_down(FORGE_BIND_RADIAL_HOLD);
	return ((GetAsyncKeyState('B') & 0x8000) != 0) || forge_gp_button_down(FORGE_GP_LTRIGGER);
}

static char const *forge_radial_prompt_str(void)
{
	char const *bind = config_string("forge.radial_bind");
	if (bind && strcmp(bind, "f2_x") == 0)
		return forge_action_prompt(FORGE_BIND_PALETTE);
	if (bind && strcmp(bind, "custom") == 0)
		return forge_action_prompt(FORGE_BIND_RADIAL_HOLD);
	return g_forge.using_controller ? "{LT}" : "[B]";
}

char const *forge_version_string(void)
{
	return FORGE_VERSION_STRING;
}

void forge_set_no_hud_mode(int enabled, int announce)
{
	int want = enabled ? 1 : 0;
	if (want == g_forge.no_hud_mode)
		return;
	if (want)
	{
		g_forge.no_hud_saved_show_hud = hud_scripted_globals ? (hud_scripted_globals->show_hud ? 1 : 0) : 1;
		if (hud_scripted_globals)
			hud_scripted_globals->show_hud = FALSE;
		g_forge.no_hud_mode = 1;
	}
	else
	{
		if (hud_scripted_globals)
			hud_scripted_globals->show_hud = (boolean)(g_forge.no_hud_saved_show_hud != 0);
		g_forge.no_hud_mode = 0;
		if (announce)
			forge_set_status("Clean Screenshot Mode: OFF");
	}
}

void forge_request_map_preview_capture(int write_custom_bmp)
{
	char const *raw_name = (g_forge.has_saved_map_once && g_forge.save_map_name[0])
		? g_forge.save_map_name
		: forge_get_active_map_name();
	char leaf[96];
	char const *slash;
	char *dot;

	if (!raw_name || !raw_name[0])
		raw_name = "forge_map";
	slash = strrchr(raw_name, '\\');
	{
		char const *fslash = strrchr(raw_name, '/');
		if (fslash && (!slash || fslash > slash))
			slash = fslash;
	}
	snprintf(leaf, sizeof(leaf), "%s", slash ? (slash + 1) : raw_name);
	leaf[sizeof(leaf) - 1] = 0;
	dot = strrchr(leaf, '.');
	if (dot && _stricmp(dot, ".map") == 0)
		*dot = 0;
	if (!leaf[0])
		snprintf(leaf, sizeof(leaf), "forge_map");

	g_forge.preview_capture_bmp_path[0] = 0;
	if (write_custom_bmp)
	{
		snprintf(g_forge.preview_capture_bmp_path, sizeof(g_forge.preview_capture_bmp_path),
			"Faber_data/forge_maps/%s/custom.bmp", leaf);
	}
	g_forge.preview_capture_write_bmp = write_custom_bmp ? 1 : 0;
	g_forge.preview_capture_prev_no_hud = g_forge.no_hud_mode;
	g_forge.active_modal = _forge_modal_none;
	g_forge.preview_capture_stage = 1;
}

int forge_spartan_third_person_active(void)
{
	long unit_idx;
	struct unit_datum *u;

	if (!g_forge_session_enabled || !g_forge.initialized || forge_is_main_menu_active())
		return 0;
	if (g_forge.mode != _forge_mode_play || !g_forge.third_person_view)
		return 0;

	unit_idx = player_control_get_unit_index(0);
	if (unit_idx == NONE)
		return 0;
	u = (struct unit_datum *)object_try_and_get_and_verify_type(unit_idx, _object_mask_biped);
	if (!u)
		return 0;
	if (TEST_FLAG(u->object.damage_flags, _object_dead_bit))
		return 0;
	if (u->object.parent_object_index != NONE || u->unit.parent_seat_index != NONE)
		return 0;
	if (u->unit.current_zoom_level != NONE || u->unit.desired_zoom_level != NONE)
		return 0;
	return 1;
}

#define DEV_CUSTOM_MAX 64
static struct
{
	char label[48];
	char command[192];
} s_dev_custom_cmds[DEV_CUSTOM_MAX];
static int s_dev_custom_count = 0;

#define DEV_BOX_W 392
#define DEV_BOX_H 336
#define DEV_VISIBLE_ROWS 10

static float s_dev_cursor_lx = 196.0f;
static float s_dev_cursor_ly = 168.0f;
static int s_dev_cursor_moved = 0;
static int s_dev_modal_just_opened = 0;

static int dev_tab_row_count(int tab)
{
	switch (tab)
	{
	case 0: return 10; /* Camera & Visuals */
	case 1: return 11; /* Player & Cheats */
	case 2: return 6;  /* World & AI */
	case 3: return 6;  /* Mapper Debug */
	case 4: return s_dev_custom_count > 0 ? s_dev_custom_count : 1; /* Custom */
	default: return 0;
	}
}

static void euler_to_forward_up(float yaw, float pitch, float roll, real_vector3d *forward, real_vector3d *up);
static void forge_compute_safe_spartan_stand_pos(float cam_x, float cam_y, float cam_z, real_point3d *out_pos);

static void dev_teleport_spartan_to_camera(void)
{
	long unit_idx = player_control_get_unit_index(0);
	if (g_forge_session_enabled && g_forge.mode == _forge_mode_3d_monitor && unit_idx != NONE)
	{
		struct unit_datum *u = (struct unit_datum *)object_try_and_get_and_verify_type(unit_idx, _object_mask_unit);
		if (u)
		{
			real_point3d sp_pos;
			real_vector3d fwd, up;
			forge_compute_safe_spartan_stand_pos(g_forge.cam_x, g_forge.cam_y, g_forge.cam_z, &sp_pos);
			euler_to_forward_up(g_forge.cam_yaw, 0.0f, 0.0f, &fwd, &up);
			object_set_position(unit_idx, &sp_pos, &fwd, &up);
			u->object.translational_velocity.i = 0.0f;
			u->object.translational_velocity.j = 0.0f;
			u->object.translational_velocity.k = 0.0f;
			object_activate(unit_idx);
			forge_set_status("Teleported Spartan to Monitor Camera");
			return;
		}
	}
	hs_compile_and_evaluate("cheat_teleport_to_camera");
	forge_set_status("Teleported to Camera");
}

static void dev_kill_all_enemies(void)
{
	long a_idx;
	int killed = 0;
	if (!actor_data)
	{
		forge_set_status("No active AI units");
		return;
	}
	for (a_idx = data_next_index(actor_data, NONE);
		 a_idx != NONE;
		 a_idx = data_next_index(actor_data, a_idx))
	{
		struct actor_datum *act = actor_try_and_get(a_idx);
		if (act && act->meta.unit_index != NONE &&
			act->meta.team_index != 0 /* _game_team_player */ &&
			act->meta.team_index != 1 /* _game_team_human */)
		{
			struct unit_datum *u = (struct unit_datum *)object_try_and_get_and_verify_type(act->meta.unit_index, _object_mask_unit);
			if (u && !TEST_FLAG(u->object.damage_flags, _object_dead_bit))
			{
				unit_kill(act->meta.unit_index);
				killed++;
			}
		}
	}
	forge_set_status("Killed %d enemy AI", killed);
}

static void dev_row_label_and_value(int tab, int row, char *label_out, size_t label_sz, char *val_out, size_t val_sz, int *out_is_on)
{
	int is_on = -1; /* -1 = neutral/value, 0 = OFF, 1 = ON */
	label_out[0] = 0;
	val_out[0] = 0;

	if (tab == 0)
	{
		switch (row)
		{
		case 0:
			snprintf(label_out, label_sz, "CLEAN SCREENSHOT / NO-HUD (F6)");
			is_on = g_forge.no_hud_mode ? 1 : 0;
			break;
		case 1:
			snprintf(label_out, label_sz, "3RD-PERSON VIEW (F4)");
			is_on = g_forge.third_person_view ? 1 : 0;
			break;
		case 2:
			snprintf(label_out, label_sz, "FORGE AVATAR");
			snprintf(val_out, val_sz, "%s",
				(g_forge.monitor_avatar_mode == 1) ? "MASTER CHIEF" :
				(g_forge.monitor_avatar_mode == 2) ? "HIDDEN" : "343 MONITOR");
			break;
		case 3:
			snprintf(label_out, label_sz, "HIDE AVATAR IN NO-HUD");
			is_on = g_forge.hide_avatar_in_no_hud ? 1 : 0;
			break;
		case 4:
			snprintf(label_out, label_sz, "CAPTURE MAP PREVIEW");
			snprintf(val_out, val_sz, "PNG+BMP");
			break;
		case 5:
			snprintf(label_out, label_sz, "CAPTURE CLEAN SCREENSHOT");
			snprintf(val_out, val_sz, "PNG");
			break;
		case 6:
			snprintf(label_out, label_sz, "PHOTO FOV ([ / ])");
			if (g_forge.photo_fov_deg >= 25.0f)
				snprintf(val_out, val_sz, "%.0f DEG", g_forge.photo_fov_deg);
			else
				snprintf(val_out, val_sz, "DEFAULT");
			break;
		case 7:
			{
				real spd = game_time_get_speed();
				snprintf(label_out, label_sz, "TIME SCALE");
				if (spd < 0.05f)
					snprintf(val_out, val_sz, "0.0x FREEZE");
				else
					snprintf(val_out, val_sz, "%.2fx", (double)spd);
			}
			break;
		case 8:
			snprintf(label_out, label_sz, "SAVE DEBUG CAMERA");
			snprintf(val_out, val_sz, "RUN");
			break;
		case 9:
			snprintf(label_out, label_sz, "LOAD DEBUG CAMERA");
			snprintf(val_out, val_sz, "RUN");
			break;
		}
	}
	else if (tab == 1)
	{
		switch (row)
		{
		case 0: snprintf(label_out, label_sz, "DEATHLESS PLAYER"); is_on = cheat.deathless_player ? 1 : 0; break;
		case 1: snprintf(label_out, label_sz, "INFINITE AMMO");    is_on = cheat.infinite_ammo ? 1 : 0; break;
		case 2: snprintf(label_out, label_sz, "BOTTOMLESS CLIP");  is_on = cheat.bottomless_clip ? 1 : 0; break;
		case 3: snprintf(label_out, label_sz, "SUPER JUMP");       is_on = cheat.super_jump ? 1 : 0; break;
		case 4: snprintf(label_out, label_sz, "JETPACK");          is_on = cheat.jetpack ? 1 : 0; break;
		case 5: snprintf(label_out, label_sz, "BUMP POSSESSION");  is_on = cheat.bump_possession ? 1 : 0; break;
		case 6: snprintf(label_out, label_sz, "SPAWN ALL WEAPONS");  snprintf(val_out, val_sz, "RUN"); break;
		case 7: snprintf(label_out, label_sz, "SPAWN ALL VEHICLES"); snprintf(val_out, val_sz, "RUN"); break;
		case 8: snprintf(label_out, label_sz, "GRANT ACTIVE CAMO");  snprintf(val_out, val_sz, "RUN"); break;
		case 9: snprintf(label_out, label_sz, "GRANT OVERSHIELD");   snprintf(val_out, val_sz, "RUN"); break;
		case 10: snprintf(label_out, label_sz, "TELEPORT TO CAMERA"); snprintf(val_out, val_sz, "RUN"); break;
		}
	}
	else if (tab == 2)
	{
		switch (row)
		{
		case 0:
			snprintf(label_out, label_sz, "AI ENABLED");
			is_on = (ai_globals && ai_globals->ai_active) ? 1 : 0;
			break;
		case 1: snprintf(label_out, label_sz, "ERASE ALL AI");     snprintf(val_out, val_sz, "RUN"); break;
		case 2: snprintf(label_out, label_sz, "KILL ALL ENEMIES"); snprintf(val_out, val_sz, "RUN"); break;
		case 3: snprintf(label_out, label_sz, "RESTART LEVEL");    snprintf(val_out, val_sz, "RUN"); break;
		case 4:
			snprintf(label_out, label_sz, "RECAST NAVMESH OVERLAY");
			is_on = recast_halo_debug_draw_get() ? 1 : 0;
			break;
		case 5:
			snprintf(label_out, label_sz, "REBUILD RECAST NAVMESH");
			snprintf(val_out, val_sz, "RUN");
			break;
		}
	}
	else if (tab == 3)
	{
		switch (row)
		{
		case 0: snprintf(label_out, label_sz, "WIREFRAME");       is_on = rasterizer_debug_options.wireframe_enabled ? 1 : 0; break;
		case 1: snprintf(label_out, label_sz, "COLLISION BSP");   is_on = debug_structure ? 1 : 0; break;
		case 2: snprintf(label_out, label_sz, "PORTALS");         is_on = debug_portals ? 1 : 0; break;
		case 3: snprintf(label_out, label_sz, "TRIGGER VOLUMES"); is_on = debug_trigger_volumes ? 1 : 0; break;
		case 4: snprintf(label_out, label_sz, "OBJECT BOUNDS");   is_on = debug_objects ? 1 : 0; break;
		case 5: snprintf(label_out, label_sz, "FPS COUNTER");     is_on = display_framerate ? 1 : 0; break;
		}
	}
	else if (tab == 4)
	{
		if (s_dev_custom_count <= 0)
		{
			snprintf(label_out, label_sz, "CREATE FABER_DATA\\DEV_COMMANDS.INI");
			snprintf(val_out, val_sz, "LABEL=CMD");
		}
		else if (row >= 0 && row < s_dev_custom_count)
		{
			snprintf(label_out, label_sz, "%s", s_dev_custom_cmds[row].label);
			snprintf(val_out, val_sz, "RUN");
		}
	}

	if (is_on == 1)
		snprintf(val_out, val_sz, "ON");
	else if (is_on == 0)
		snprintf(val_out, val_sz, "OFF");

	if (out_is_on)
		*out_is_on = is_on;
}

static void dev_execute_row(int tab, int row, int dir)
{
	if (tab == 0)
	{
		switch (row)
		{
		case 0:
			forge_set_no_hud_mode(!g_forge.no_hud_mode, 1);
			forge_set_status("No-HUD Mode: %s", g_forge.no_hud_mode ? "ON" : "OFF");
			break;
		case 1:
			if (!g_forge_session_enabled)
			{
				forge_set_status("3rd-Person View available in Forge sessions");
				break;
			}
			g_forge.third_person_view = !g_forge.third_person_view;
			forge_set_status("3rd-Person View: %s", g_forge.third_person_view ? "ON" : "OFF");
			break;
		case 2:
			if (!g_forge_session_enabled)
			{
				forge_set_status("Forge Avatar available in Forge sessions");
				break;
			}
			g_forge.monitor_avatar_mode = (g_forge.monitor_avatar_mode + 3 + (dir < 0 ? -1 : 1)) % 3;
			forge_set_status("Forge Avatar: %s",
				(g_forge.monitor_avatar_mode == 1) ? "Master Chief" :
				(g_forge.monitor_avatar_mode == 2) ? "Hidden" : "343 Monitor");
			break;
		case 3:
			g_forge.hide_avatar_in_no_hud = !g_forge.hide_avatar_in_no_hud;
			forge_set_status("Hide Avatar in No-HUD: %s", g_forge.hide_avatar_in_no_hud ? "ON" : "OFF");
			break;
		case 4:
			forge_request_map_preview_capture(1);
			break;
		case 5:
			forge_request_map_preview_capture(0);
			break;
		case 6:
			if (dir == 0)
			{
				g_forge.photo_fov_deg = (g_forge.photo_fov_deg >= 25.0f) ? 0.0f : 80.0f;
			}
			else
			{
				float cur = (g_forge.photo_fov_deg >= 25.0f) ? g_forge.photo_fov_deg : 80.0f;
				cur += (float)dir * 5.0f;
				if (cur < 30.0f) cur = 30.0f;
				if (cur > 120.0f) cur = 120.0f;
				g_forge.photo_fov_deg = cur;
			}
			if (g_forge.photo_fov_deg >= 25.0f)
				forge_set_status("Photo FOV: %.0f deg", g_forge.photo_fov_deg);
			else
				forge_set_status("Photo FOV: Default");
			break;
		case 7:
			{
				static float const s_speeds[5] = { 0.0f, 0.25f, 0.5f, 1.0f, 2.0f };
				static char const *const s_cmds[5] = {
					"game_speed 0", "game_speed 0.25", "game_speed 0.5", "game_speed 1", "game_speed 2"
				};
				real cur = game_time_get_speed();
				int best = 3, i, nxt;
				float best_d = 999.0f;
				for (i = 0; i < 5; i++)
				{
					float d = (float)fabs((double)(cur - s_speeds[i]));
					if (d < best_d) { best_d = d; best = i; }
				}
				nxt = (best + 5 + (dir < 0 ? -1 : 1)) % 5;
				hs_compile_and_evaluate(s_cmds[nxt]);
				forge_set_status("Time Scale: %.2fx", (double)s_speeds[nxt]);
			}
			break;
		case 8:
			hs_compile_and_evaluate("debug_camera_save");
			forge_set_status("Saved Debug Camera");
			break;
		case 9:
			hs_compile_and_evaluate("debug_camera_load");
			forge_set_status("Loaded Debug Camera");
			break;
		}
	}
	else if (tab == 1)
	{
		switch (row)
		{
		case 0:
			hs_compile_and_evaluate(cheat.deathless_player ? "cheat_deathless_player false" : "cheat_deathless_player true");
			forge_set_status("Deathless Player: %s", cheat.deathless_player ? "ON" : "OFF");
			break;
		case 1:
			hs_compile_and_evaluate(cheat.infinite_ammo ? "cheat_infinite_ammo false" : "cheat_infinite_ammo true");
			forge_set_status("Infinite Ammo: %s", cheat.infinite_ammo ? "ON" : "OFF");
			break;
		case 2:
			hs_compile_and_evaluate(cheat.bottomless_clip ? "cheat_bottomless_clip false" : "cheat_bottomless_clip true");
			forge_set_status("Bottomless Clip: %s", cheat.bottomless_clip ? "ON" : "OFF");
			break;
		case 3:
			hs_compile_and_evaluate(cheat.super_jump ? "cheat_super_jump false" : "cheat_super_jump true");
			forge_set_status("Super Jump: %s", cheat.super_jump ? "ON" : "OFF");
			break;
		case 4:
			hs_compile_and_evaluate(cheat.jetpack ? "cheat_jetpack false" : "cheat_jetpack true");
			forge_set_status("Jetpack: %s", cheat.jetpack ? "ON" : "OFF");
			break;
		case 5:
			hs_compile_and_evaluate(cheat.bump_possession ? "cheat_bump_possession false" : "cheat_bump_possession true");
			forge_set_status("Bump Possession: %s", cheat.bump_possession ? "ON" : "OFF");
			break;
		case 6:
			hs_compile_and_evaluate("cheat_all_weapons");
			forge_set_status("Spawned All Weapons");
			break;
		case 7:
			hs_compile_and_evaluate("cheat_all_vehicles");
			forge_set_status("Spawned All Vehicles");
			break;
		case 8:
			{
				long unit_idx = player_control_get_unit_index(0);
				struct unit_datum *u = (unit_idx != NONE)
					? (struct unit_datum *)object_try_and_get_and_verify_type(unit_idx, _object_mask_unit)
					: NULL;
				if (u)
				{
					u->unit.active_camouflage = 1.0f;
					SET_FLAG(u->unit.flags, _unit_active_camouflaged_bit, TRUE);
				}
				cheat_active_camouflage_local_player(0);
				forge_set_status("Granted Active Camo");
			}
			break;
		case 9:
			{
				long unit_idx = player_control_get_unit_index(0);
				struct unit_datum *u = (unit_idx != NONE)
					? (struct unit_datum *)object_try_and_get_and_verify_type(unit_idx, _object_mask_unit)
					: NULL;
				if (u)
				{
					u->object.body_vitality = 1.0f;
					u->object.shield_vitality = 3.0f;
					SET_FLAG(u->object.damage_flags, _object_shield_depleted_bit, FALSE);
					forge_set_status("Granted Overshield");
				}
				else
				{
					hs_compile_and_evaluate("cheat_all_powerups");
					forge_set_status("Spawned Powerups");
				}
			}
			break;
		case 10:
			dev_teleport_spartan_to_camera();
			break;
		}
	}
	else if (tab == 2)
	{
		switch (row)
		{
		case 0:
			{
				boolean cur = (ai_globals && ai_globals->ai_active) ? TRUE : FALSE;
				ai_globals_ai_active(!cur);
				forge_set_status("AI Enabled: %s", !cur ? "ON" : "OFF");
			}
			break;
		case 1:
			hs_compile_and_evaluate("ai_erase_all");
			forge_set_status("Erased All AI");
			break;
		case 2:
			dev_kill_all_enemies();
			break;
		case 3:
			g_forge.active_modal = _forge_modal_none;
			hs_compile_and_evaluate("map_reset");
			break;
		case 4:
			recast_halo_debug_draw_set(!recast_halo_debug_draw_get());
			forge_set_status("Recast NavMesh Overlay: %s", recast_halo_debug_draw_get() ? "ON" : "OFF");
			break;
		case 5:
			if (recast_halo_rebuild_now())
			{
				struct recast_nav_stats st;
				recast_halo_get_stats(RECAST_MESH_INFANTRY, &st);
				forge_set_status("Recast NavMesh: %d/%d tiles, %d polys (%d Forge)",
					st.baked_tiles, st.total_tiles, st.poly_count, st.forge_poly_count);
			}
			else
			{
				forge_set_status("Recast NavMesh rebuild unavailable here");
			}
			break;
		}
	}
	else if (tab == 3)
	{
		switch (row)
		{
		case 0:
			hs_compile_and_evaluate(rasterizer_debug_options.wireframe_enabled ? "rasterizer_wireframe false" : "rasterizer_wireframe true");
			forge_set_status("Wireframe: %s", rasterizer_debug_options.wireframe_enabled ? "ON" : "OFF");
			break;
		case 1:
			hs_compile_and_evaluate(debug_structure ? "debug_structure false" : "debug_structure true");
			forge_set_status("Collision BSP: %s", debug_structure ? "ON" : "OFF");
			break;
		case 2:
			hs_compile_and_evaluate(debug_portals ? "debug_portals false" : "debug_portals true");
			forge_set_status("Portals: %s", debug_portals ? "ON" : "OFF");
			break;
		case 3:
			hs_compile_and_evaluate(debug_trigger_volumes ? "debug_trigger_volumes false" : "debug_trigger_volumes true");
			forge_set_status("Trigger Volumes: %s", debug_trigger_volumes ? "ON" : "OFF");
			break;
		case 4:
			hs_compile_and_evaluate(debug_objects ? "debug_objects false" : "debug_objects true");
			forge_set_status("Object Bounds: %s", debug_objects ? "ON" : "OFF");
			break;
		case 5:
			hs_compile_and_evaluate(display_framerate ? "display_framerate false" : "display_framerate true");
			forge_set_status("FPS Counter: %s", display_framerate ? "ON" : "OFF");
			break;
		}
	}
	else if (tab == 4 && s_dev_custom_count > 0 && row >= 0 && row < s_dev_custom_count)
	{
		hs_compile_and_evaluate(s_dev_custom_cmds[row].command);
		forge_set_status("Ran: %s", s_dev_custom_cmds[row].label);
	}
}

void forge_dev_commands_reload_ini(void)
{
	FILE *fp;
	char line[256];

	s_dev_custom_count = 0;
	fp = fopen("Faber_data/dev_commands.ini", "r");
	if (!fp)
		return;
	while (fgets(line, sizeof(line), fp) && s_dev_custom_count < DEV_CUSTOM_MAX)
	{
		char *p = line;
		char *eq;
		char *lbl;
		char *cmd;
		size_t len = strlen(line);
		while (len > 0 && (line[len - 1] == '\n' || line[len - 1] == '\r' || line[len - 1] == ' ' || line[len - 1] == '\t'))
			line[--len] = 0;
		while (*p == ' ' || *p == '\t')
			p++;
		if (!*p || *p == '#' || *p == ';' || *p == '[')
			continue;
		eq = strchr(p, '=');
		if (!eq)
			continue;
		*eq = 0;
		lbl = p;
		cmd = eq + 1;
		while (*lbl && (lbl[strlen(lbl) - 1] == ' ' || lbl[strlen(lbl) - 1] == '\t'))
			lbl[strlen(lbl) - 1] = 0;
		while (*cmd == ' ' || *cmd == '\t')
			cmd++;
		if (!lbl[0] || !cmd[0])
			continue;
		snprintf(s_dev_custom_cmds[s_dev_custom_count].label,
			sizeof(s_dev_custom_cmds[0].label), "%s", lbl);
		snprintf(s_dev_custom_cmds[s_dev_custom_count].command,
			sizeof(s_dev_custom_cmds[0].command), "%s", cmd);
		s_dev_custom_count++;
	}
	fclose(fp);
}

int forge_radial_look_locked(void)
{
	return (g_forge_session_enabled &&
			g_forge.initialized &&
			g_forge.mode == _forge_mode_3d_monitor &&
			g_forge.active_modal == _forge_modal_none &&
			g_forge.radial_active != 0) ? 1 : 0;
}

static void forge_compute_ui_anchor(
	short box_w, short box_h,
	short win_x0, short win_y0,
	short win_x1, short win_y1,
	short bar_top_y,
	short *out_x0, short *out_y0)
{
	char const *pos = config_string("forge.ui_position");
	int is_right = (pos && (strcmp(pos, "upper_right") == 0 || strcmp(pos, "lower_right") == 0));
	int is_lower = (pos && (strcmp(pos, "lower_left") == 0 || strcmp(pos, "lower_right") == 0));
	short margin_x = 16;
	short top_y = is_right ? (short)(win_y0 + 54) : (short)(win_y0 + 14);
	short bottom_safe_y = (short)(bar_top_y - 10);
	short radar_safe_y = (short)(win_y1 - 120);
	short x0, y0;

	x0 = is_right ? (short)(win_x1 - margin_x - box_w) : (short)(win_x0 + margin_x);
	if (is_lower)
	{
		short max_y1 = (!is_right && radar_safe_y < bottom_safe_y) ? radar_safe_y : bottom_safe_y;
		y0 = (short)(max_y1 - box_h);
		if (y0 < top_y)
			y0 = top_y;
	}
	else
	{
		y0 = top_y;
	}

	if (x0 < win_x0 + 8)
		x0 = (short)(win_x0 + 8);
	if (x0 + box_w > win_x1 - 8)
		x0 = (short)(win_x1 - 8 - box_w);
	if (y0 < win_y0 + 12)
		y0 = (short)(win_y0 + 12);
	if (y0 + box_h > bottom_safe_y && bottom_safe_y > win_y0 + 12 + box_h)
		y0 = (short)(bottom_safe_y - box_h);

	*out_x0 = x0;
	*out_y0 = y0;
}

static void draw_ui_png_quad_uv(
	struct bitmap_data *bitmap,
	short x0, short y0,
	short x1, short y1,
	float u0, float v0,
	float u1, float v1,
	uint32_t tint_argb)
{
	struct dynamic_screen_vertex vertices[4];
	struct rasterizer_dynamic_screen_geometry_parameters parameters;
	int v;

	if (!bitmap || !bitmap->hardware_format || x1 <= x0 || y1 <= y0)
		return;

	for (v = 0; v < 4; v++)
	{
		real vx = (v % 3) ? (real)x1 : (real)x0;
		real vy = (v > 1) ? (real)y1 : (real)y0;
		if (s_hud_ui_scale != 1.0f)
		{
			vx = s_hud_ui_origin_x + (vx - s_hud_ui_origin_x) * s_hud_ui_scale;
			vy = s_hud_ui_origin_y + (vy - s_hud_ui_origin_y) * s_hud_ui_scale;
		}
		vertices[v].position.x = vx;
		vertices[v].position.y = vy;
		vertices[v].texture_coordinates.x = (v % 3) ? u1 : u0;
		vertices[v].texture_coordinates.y = (v > 1) ? v1 : v0;
		vertices[v].color = tint_argb;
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
	parameters.map[0] = bitmap;
	parameters.map[1] = NULL;
	parameters.map[2] = NULL;

	rasterizer_psuedo_dynamic_screen_quad_draw(&parameters, vertices);
}

static void draw_ui_png_quad(struct bitmap_data *bitmap, short x0, short y0, short x1, short y1, uint32_t tint_argb)
{
	draw_ui_png_quad_uv(bitmap, x0, y0, x1, y1, 0.0f, 0.0f, 1.0f, 1.0f, tint_argb);
}

/* ---------- Base game menu bitmap and font rendering helpers */

static int draw_ce_menu_bitmap_uv(
	char const *tag_name,
	short frame_idx,
	short x0, short y0,
	short x1, short y1,
	float u0, float v0,
	float u1, float v1,
	uint32_t tint_argb)
{
	long tag_idx;
	struct bitmap_data *bmp;

	if (!tag_name || !tag_name[0] || x1 <= x0 || y1 <= y0)
		return 0;

	tag_idx = tag_loaded('bitm', tag_name);
	if (tag_idx == NONE)
		return 0;

	bmp = bitmap_group_get_bitmap_from_sequence(tag_idx, 0, frame_idx);
	if (!bmp && frame_idx != 0)
		bmp = bitmap_group_get_bitmap_from_sequence(tag_idx, 0, 0);
	if (!bmp || !bmp->hardware_format || bmp->width <= 0 || bmp->height <= 0)
		return 0;

	draw_ui_png_quad_uv(bmp, x0, y0, x1, y1, u0, v0, u1, v1, tint_argb);
	return 1;
}

static int draw_ce_menu_bitmap_cropped(
	char const *tag_name,
	short frame_idx,
	short x0, short y0,
	short x1, short y1,
	short crop_w, short crop_h,
	uint32_t tint_argb)
{
	long tag_idx;
	struct bitmap_data *bmp;
	float u1 = 1.0f, v1 = 1.0f;

	if (!tag_name || !tag_name[0] || x1 <= x0 || y1 <= y0)
		return 0;

	tag_idx = tag_loaded('bitm', tag_name);
	if (tag_idx == NONE)
		return 0;

	bmp = bitmap_group_get_bitmap_from_sequence(tag_idx, 0, frame_idx);
	if (!bmp && frame_idx != 0)
		bmp = bitmap_group_get_bitmap_from_sequence(tag_idx, 0, 0);
	if (!bmp || !bmp->hardware_format || bmp->width <= 0 || bmp->height <= 0)
		return 0;

	if (crop_w > 0 && crop_w < bmp->width)
		u1 = (float)crop_w / (float)bmp->width;
	if (crop_h > 0 && crop_h < bmp->height)
		v1 = (float)crop_h / (float)bmp->height;

	draw_ui_png_quad_uv(bmp, x0, y0, x1, y1, 0.0f, 0.0f, u1, v1, tint_argb);
	return 1;
}

/* Draws a 3-slice horizontally rounded Halo CE option/row highlight bar
 * using pc\bitmaps\option_bkds_sm so both left and right ends have crisp rounded caps. */
static int draw_ce_rounded_row_bar(
	short frame_idx,
	short x0, short y0,
	short x1, short y1)
{
	short w = (short)(x1 - x0);
	short cap = 16;
	float v1 = 28.0f / 32.0f;
	float u_cap = 16.0f / 256.0f;

	if (w <= 0 || y1 <= y0)
		return 0;
	if (w <= cap * 2)
		return draw_ce_menu_bitmap_cropped("pc\\bitmaps\\option_bkds_sm", frame_idx, x0, y0, x1, y1, 256, 28, 0xFFFFFFFFu);

	if (draw_ce_menu_bitmap_uv("pc\\bitmaps\\option_bkds_sm", frame_idx, x0, y0, (short)(x0 + cap), y1, 0.0f, 0.0f, u_cap, v1, 0xFFFFFFFFu) &&
		draw_ce_menu_bitmap_uv("pc\\bitmaps\\option_bkds_sm", frame_idx, (short)(x0 + cap), y0, (short)(x1 - cap), y1, u_cap, 0.0f, 1.0f - u_cap, v1, 0xFFFFFFFFu) &&
		draw_ce_menu_bitmap_uv("pc\\bitmaps\\option_bkds_sm", frame_idx, (short)(x1 - cap), y0, x1, y1, 1.0f - u_cap, 0.0f, 1.0f, v1, 0xFFFFFFFFu))
	{
		return 1;
	}
	return 0;
}

/* Draws the authentic 9-slice Halo CE pause/objectives container box with 1:1 rounded corners */
static void draw_ce_pause_box(short x0, short y0, short width, short height, int with_header)
{
	short x1 = (short)(x0 + width);
	short y1 = (short)(y0 + height);
	char const *top_left   = with_header ? "pc\\pause\\objectives_left"   : "pc\\pause\\pausebox_left";
	char const *top_center = with_header ? "pc\\pause\\objectives_center" : "pc\\pause\\pausebox_center";
	char const *top_right  = with_header ? "pc\\pause\\objectives_right"  : "pc\\pause\\pausebox_right";
	char const *obj_left   = "pc\\pause\\objectives_left";
	char const *obj_center = "pc\\pause\\objectives_center";
	char const *obj_right  = "pc\\pause\\objectives_right";
	short frame_idx = 1;
	short top_h = with_header ? 30 : 14;
	short bot_h = 14;
	float v_top_end = (float)top_h / 256.0f;
	float v_body_start = 32.0f / 256.0f;
	float v_body_end = 211.0f / 256.0f;
	float v_bot_end = 225.0f / 256.0f;

	if (width <= 32 || height <= 28)
		return;

	/* Top slice (rounded top corners; includes 29px dark header bar when with_header != 0,
	 * or clean blue rounded top cap from pausebox when with_header == 0) */
	if (draw_ce_menu_bitmap_uv(top_left, frame_idx, x0, y0, (short)(x0 + 16), (short)(y0 + top_h), 0.0f, 0.0f, 1.0f, v_top_end, 0xFFFFFFFFu) &&
		draw_ce_menu_bitmap_uv(top_center, frame_idx, (short)(x0 + 16), y0, (short)(x1 - 16), (short)(y0 + top_h), 0.0f, 0.0f, 1.0f, v_top_end, 0xFFFFFFFFu) &&
		draw_ce_menu_bitmap_uv(top_right, frame_idx, (short)(x1 - 16), y0, x1, (short)(y0 + top_h), 0.0f, 0.0f, 1.0f, v_top_end, 0xFFFFFFFFu) &&
		/* Middle body slice (clean translucent blue gradient from objectives_left/center/right) */
		draw_ce_menu_bitmap_uv(obj_left, frame_idx, x0, (short)(y0 + top_h), (short)(x0 + 16), (short)(y1 - bot_h), 0.0f, v_body_start, 1.0f, v_body_end, 0xFFFFFFFFu) &&
		draw_ce_menu_bitmap_uv(obj_center, frame_idx, (short)(x0 + 16), (short)(y0 + top_h), (short)(x1 - 16), (short)(y1 - bot_h), 0.0f, v_body_start, 1.0f, v_body_end, 0xFFFFFFFFu) &&
		draw_ce_menu_bitmap_uv(obj_right, frame_idx, (short)(x1 - 16), (short)(y0 + top_h), x1, (short)(y1 - bot_h), 0.0f, v_body_start, 1.0f, v_body_end, 0xFFFFFFFFu) &&
		/* Bottom slice (1:1 unstretched rounded bottom corners from objectives_left/center/right, no footer line) */
		draw_ce_menu_bitmap_uv(obj_left, frame_idx, x0, (short)(y1 - bot_h), (short)(x0 + 16), y1, 0.0f, v_body_end, 1.0f, v_bot_end, 0xFFFFFFFFu) &&
		draw_ce_menu_bitmap_uv(obj_center, frame_idx, (short)(x0 + 16), (short)(y1 - bot_h), (short)(x1 - 16), y1, 0.0f, v_body_end, 1.0f, v_bot_end, 0xFFFFFFFFu) &&
		draw_ce_menu_bitmap_uv(obj_right, frame_idx, (short)(x1 - 16), (short)(y1 - bot_h), x1, y1, 0.0f, v_body_end, 1.0f, v_bot_end, 0xFFFFFFFFu))
	{
		return;
	}

	/* Fallback if menu tags are not present */
	{
		uint32_t acc = ui_theme_accent_color();
		rectangle2d body, hdr;
		body.x0 = x0; body.y0 = y0; body.x1 = x1; body.y1 = y1;
		draw_quad(&body, ui_theme_panel_fill());
		if (with_header)
		{
			hdr.x0 = (short)(x0 + 2); hdr.y0 = (short)(y0 + 2); hdr.x1 = (short)(x1 - 2); hdr.y1 = (short)(y0 + 28);
			draw_quad(&hdr, 0xE0000000u);
			hdr.y0 = (short)(y0 + 28); hdr.y1 = (short)(y0 + 29);
			draw_quad(&hdr, acc);
		}
		draw_box_border(x0, y0, x1, y1, 2, acc);
	}
}

static void draw_ce_pause_box_with_viewport(
	short x0, short y0, short width, short height,
	short pv_x0, short pv_y0, short pv_x1, short pv_y1)
{
	short x1 = (short)(x0 + width);
	short y1 = (short)(y0 + height);
	char const *obj_left   = "pc\\pause\\objectives_left";
	char const *obj_center = "pc\\pause\\objectives_center";
	char const *obj_right  = "pc\\pause\\objectives_right";
	short frame_idx = 1;
	short top_h = 30;
	short bot_h = 14;
	short body_y0 = (short)(y0 + top_h);
	short body_y1 = (short)(y1 - bot_h);
	short cy0 = (pv_y0 < body_y0) ? body_y0 : ((pv_y0 > body_y1) ? body_y1 : pv_y0);
	short cy1 = (pv_y1 < cy0) ? cy0 : ((pv_y1 > body_y1) ? body_y1 : pv_y1);
	float v_top_end = 30.0f / 256.0f;
	float v_b0 = 32.0f / 256.0f;
	float v_b1 = 211.0f / 256.0f;
	float v_bot_end = 225.0f / 256.0f;
	float body_span;
	float v_c0, v_c1;
	int ok = 1;

	if (width <= 32 || height <= 48 || body_y1 <= body_y0)
	{
		draw_ce_pause_box(x0, y0, width, height, 1);
		return;
	}

	body_span = (float)(body_y1 - body_y0);
	v_c0 = v_b0 + (v_b1 - v_b0) * ((float)(cy0 - body_y0) / body_span);
	v_c1 = v_b0 + (v_b1 - v_b0) * ((float)(cy1 - body_y0) / body_span);

	ok &= draw_ce_menu_bitmap_uv(obj_left, frame_idx, x0, y0, (short)(x0 + 16), body_y0, 0.0f, 0.0f, 1.0f, v_top_end, 0xFFFFFFFFu);
	ok &= draw_ce_menu_bitmap_uv(obj_center, frame_idx, (short)(x0 + 16), y0, (short)(x1 - 16), body_y0, 0.0f, 0.0f, 1.0f, v_top_end, 0xFFFFFFFFu);
	ok &= draw_ce_menu_bitmap_uv(obj_right, frame_idx, (short)(x1 - 16), y0, x1, body_y0, 0.0f, 0.0f, 1.0f, v_top_end, 0xFFFFFFFFu);

	if (ok && cy0 > body_y0)
	{
		ok &= draw_ce_menu_bitmap_uv(obj_left, frame_idx, x0, body_y0, (short)(x0 + 16), cy0, 0.0f, v_b0, 1.0f, v_c0, 0xFFFFFFFFu);
		ok &= draw_ce_menu_bitmap_uv(obj_center, frame_idx, (short)(x0 + 16), body_y0, (short)(x1 - 16), cy0, 0.0f, v_b0, 1.0f, v_c0, 0xFFFFFFFFu);
		ok &= draw_ce_menu_bitmap_uv(obj_right, frame_idx, (short)(x1 - 16), body_y0, x1, cy0, 0.0f, v_b0, 1.0f, v_c0, 0xFFFFFFFFu);
	}
	if (ok && cy1 > cy0)
	{
		if (pv_x0 > x0)
		{
			short lx1 = (pv_x0 < (short)(x0 + 16)) ? pv_x0 : (short)(x0 + 16);
			ok &= draw_ce_menu_bitmap_uv(obj_left, frame_idx, x0, cy0, lx1, cy1, 0.0f, v_c0, 1.0f, v_c1, 0xFFFFFFFFu);
			if (pv_x0 > (short)(x0 + 16))
				ok &= draw_ce_menu_bitmap_uv(obj_center, frame_idx, (short)(x0 + 16), cy0, pv_x0, cy1, 0.0f, v_c0, 1.0f, v_c1, 0xFFFFFFFFu);
		}
		if (pv_x1 < x1)
		{
			short rx0_edge = (pv_x1 > (short)(x1 - 16)) ? pv_x1 : (short)(x1 - 16);
			if (pv_x1 < (short)(x1 - 16))
				ok &= draw_ce_menu_bitmap_uv(obj_center, frame_idx, pv_x1, cy0, (short)(x1 - 16), cy1, 0.0f, v_c0, 1.0f, v_c1, 0xFFFFFFFFu);
			ok &= draw_ce_menu_bitmap_uv(obj_right, frame_idx, rx0_edge, cy0, x1, cy1, 0.0f, v_c0, 1.0f, v_c1, 0xFFFFFFFFu);
		}
	}
	if (ok && body_y1 > cy1)
	{
		ok &= draw_ce_menu_bitmap_uv(obj_left, frame_idx, x0, cy1, (short)(x0 + 16), body_y1, 0.0f, v_c1, 1.0f, v_b1, 0xFFFFFFFFu);
		ok &= draw_ce_menu_bitmap_uv(obj_center, frame_idx, (short)(x0 + 16), cy1, (short)(x1 - 16), body_y1, 0.0f, v_c1, 1.0f, v_b1, 0xFFFFFFFFu);
		ok &= draw_ce_menu_bitmap_uv(obj_right, frame_idx, (short)(x1 - 16), cy1, x1, body_y1, 0.0f, v_c1, 1.0f, v_b1, 0xFFFFFFFFu);
	}
	if (ok)
	{
		ok &= draw_ce_menu_bitmap_uv(obj_left, frame_idx, x0, body_y1, (short)(x0 + 16), y1, 0.0f, v_b1, 1.0f, v_bot_end, 0xFFFFFFFFu);
		ok &= draw_ce_menu_bitmap_uv(obj_center, frame_idx, (short)(x0 + 16), body_y1, (short)(x1 - 16), y1, 0.0f, v_b1, 1.0f, v_bot_end, 0xFFFFFFFFu);
		ok &= draw_ce_menu_bitmap_uv(obj_right, frame_idx, (short)(x1 - 16), body_y1, x1, y1, 0.0f, v_b1, 1.0f, v_bot_end, 0xFFFFFFFFu);
	}
	if (ok)
		return;

	{
		uint32_t acc = ui_theme_accent_color();
		uint32_t fill = ui_theme_panel_fill();
		rectangle2d ftop, fleft, fright, fbot, hdr;
		ftop.x0 = x0; ftop.y0 = y0; ftop.x1 = x1; ftop.y1 = pv_y0;
		fleft.x0 = x0; fleft.y0 = pv_y0; fleft.x1 = pv_x0; fleft.y1 = pv_y1;
		fright.x0 = pv_x1; fright.y0 = pv_y0; fright.x1 = x1; fright.y1 = pv_y1;
		fbot.x0 = x0; fbot.y0 = pv_y1; fbot.x1 = x1; fbot.y1 = y1;
		draw_quad(&ftop, fill);
		draw_quad(&fleft, fill);
		draw_quad(&fright, fill);
		draw_quad(&fbot, fill);
		hdr.x0 = (short)(x0 + 2); hdr.y0 = (short)(y0 + 2); hdr.x1 = (short)(x1 - 2); hdr.y1 = (short)(y0 + 28);
		draw_quad(&hdr, 0xE0000000u);
		draw_box_border(x0, y0, x1, y1, 2, acc);
	}
}

static void draw_ce_blue_line(short x0, short y0, short x1, short height)
{
	if (height <= 0)
		height = 1;
	if (!draw_ce_menu_bitmap_cropped("pc\\bitmaps\\blue", 0, x0, y0, x1, (short)(y0 + height), 4, 4, 0xFFFFFFFFu))
	{
		rectangle2d r;
		r.x0 = x0; r.y0 = y0; r.x1 = x1; r.y1 = (short)(y0 + height);
		draw_quad(&r, ui_theme_accent_color());
	}
}

static struct
{
	struct bitmap_data *bmp;
	long asset;
	int init;
} s_xbox_btn_cache[10];

static struct bitmap_data *get_xbox_hires_button_bmp(int slot, char const *asset_tag_name, short tex_size)
{
	long a, count;
	if (slot < 0 || slot >= 10)
		return NULL;
	if (!s_xbox_btn_cache[slot].init)
	{
		s_xbox_btn_cache[slot].init = 1;
		s_xbox_btn_cache[slot].asset = -1;
		count = hud_hires_asset_count();
		for (a = 0; a < count; a++)
		{
			char const *t = hud_hires_asset_tag(a);
			if (t && strcmp(t, asset_tag_name) == 0)
			{
				struct bitmap_data *b = bitmap_2d_new(tex_size, tex_size, 0, 11);
				if (b && rasterizer_bitmap_new(b))
				{
					s_xbox_btn_cache[slot].bmp = b;
					s_xbox_btn_cache[slot].asset = a;
				}
				else if (b)
				{
					bitmap_delete(b);
				}
				break;
			}
		}
	}
	if (s_xbox_btn_cache[slot].bmp && s_xbox_btn_cache[slot].asset >= 0)
	{
		hud_hires_register_placeholder(
			s_xbox_btn_cache[slot].asset,
			(unsigned long const *)s_xbox_btn_cache[slot].bmp->hardware_format);
		return s_xbox_btn_cache[slot].bmp;
	}
	return NULL;
}

static int parse_xbox_icon_token(char const *p, int *out_len, int *out_icon)
{
	static struct
	{
		char const *tok;
		int len;
		int icon;
	} const tbl[] = {
		{ "{A}",     3, FORGE_GP_A },
		{ "{B}",     3, FORGE_GP_B },
		{ "{X}",     3, FORGE_GP_X },
		{ "{Y}",     3, FORGE_GP_Y },
		{ "{BL}",    4, FORGE_GP_BLACK },
		{ "{RB}",    4, FORGE_GP_BLACK },
		{ "{WH}",    4, FORGE_GP_WHITE },
		{ "{LB}",    4, FORGE_GP_WHITE },
		{ "{LT}",    4, FORGE_GP_LTRIGGER },
		{ "{RT}",    4, FORGE_GP_RTRIGGER },
		{ "{DU}",    4, FORGE_GP_DPAD_UP },
		{ "{DD}",    4, FORGE_GP_DPAD_DOWN },
		{ "{DL}",    4, FORGE_GP_DPAD_LEFT },
		{ "{DR}",    4, FORGE_GP_DPAD_RIGHT },
		{ "{ST}",    4, FORGE_GP_START },
		{ "{START}", 7, FORGE_GP_START },
		{ "{BK}",    4, FORGE_GP_BACK },
		{ "{BACK}",  6, FORGE_GP_BACK },
		{ "{LS}",    4, FORGE_GP_LTHUMB },
		{ "{RS}",    4, FORGE_GP_RTHUMB },
		{ "{DPAD}",  6, 17 }
	};
	int i;
	if (!p || p[0] != '{')
		return 0;
	for (i = 0; i < (int)(sizeof(tbl) / sizeof(tbl[0])); i++)
	{
		if (strncmp(p, tbl[i].tok, (size_t)tbl[i].len) == 0)
		{
			if (out_len) *out_len = tbl[i].len;
			if (out_icon) *out_icon = tbl[i].icon;
			return 1;
		}
	}
	return 0;
}

static short xbox_icon_advance_px(int icon_id, int use_large_font)
{
	short base = use_large_font ? 20 : 17;
	if (icon_id == FORGE_GP_LTRIGGER || icon_id == FORGE_GP_RTRIGGER)
		return (short)(base + 5);
	if (icon_id == FORGE_GP_LTHUMB || icon_id == FORGE_GP_RTHUMB)
		return (short)(base + 2);
	return base;
}

static void draw_xbox_button_icon(int icon_id, short x0, short y0, short height, float fit_scale)
{
	static char const *const face_assets[6] = {
		"ui\\hud\\buttons\\classic_a",
		"ui\\hud\\buttons\\classic_b",
		"ui\\hud\\buttons\\classic_x",
		"ui\\hud\\buttons\\classic_y",
		"ui\\hud\\buttons\\classic_black",
		"ui\\hud\\buttons\\classic_white"
	};
	short h = (short)((float)height * fit_scale + 0.5f);
	if (h < 10) h = 10;

	if (icon_id >= FORGE_GP_A && icon_id <= FORGE_GP_WHITE)
	{
		int slot = icon_id - FORGE_GP_A;
		struct bitmap_data *bmp = get_xbox_hires_button_bmp(slot, face_assets[slot], 32);
		short w = (short)((float)h * (21.0f / 22.0f) + 0.5f);
		short iy0 = (short)(y0 - 1);
		if (bmp)
		{
			draw_ui_png_quad_uv(bmp, x0, iy0, (short)(x0 + w), (short)(iy0 + h + 2),
				0.0f, 0.0f, 21.0f / 32.0f, 26.0f / 32.0f, 0xFFFFFFFFu);
			return;
		}
	}
	else if (icon_id == FORGE_GP_LTRIGGER || icon_id == FORGE_GP_RTRIGGER)
	{
		int slot = (icon_id == FORGE_GP_LTRIGGER) ? 6 : 7;
		char const *tname = (icon_id == FORGE_GP_LTRIGGER)
			? "ui\\hud\\buttons\\trigger_left"
			: "ui\\hud\\buttons\\trigger_right";
		struct bitmap_data *bmp = get_xbox_hires_button_bmp(slot, tname, 64);
		short w = (short)((float)h * 1.25f + 0.5f);
		short iy0 = (short)(y0 - 1);
		if (bmp)
		{
			draw_ui_png_quad_uv(bmp, x0, iy0, (short)(x0 + w), (short)(iy0 + h + 2),
				0.0f, 0.0f, 50.0f / 64.0f, 35.0f / 64.0f, 0xFF66CCFFu);
			return;
		}
	}
	else if (icon_id == FORGE_GP_LTHUMB || icon_id == FORGE_GP_RTHUMB)
	{
		int slot = (icon_id == FORGE_GP_LTHUMB) ? 8 : 9;
		char const *tname = (icon_id == FORGE_GP_LTHUMB)
			? "ui\\hud\\buttons\\thumbstick_left"
			: "ui\\hud\\buttons\\thumbstick_right";
		struct bitmap_data *bmp = get_xbox_hires_button_bmp(slot, tname, 64);
		short w = (short)((float)h * 1.05f + 0.5f);
		short iy0 = (short)(y0 - 1);
		if (bmp)
		{
			draw_ui_png_quad_uv(bmp, x0, iy0, (short)(x0 + w), (short)(iy0 + h + 2),
				0.0f, 0.0f, 36.0f / 64.0f, 40.0f / 64.0f, 0xFF66CCFFu);
			return;
		}
	}
	else if ((icon_id >= FORGE_GP_DPAD_UP && icon_id <= FORGE_GP_DPAD_RIGHT) || icon_id == 17)
	{
		/* Authentic Original Xbox D-Pad cross with the active direction highlighted in bright white/cyan */
		short sz = (short)(h - 1);
		short arm = (short)(sz / 3);
		short cx, cy;
		rectangle2d r;
		if (arm < 3) arm = 3;
		sz = (short)(arm * 3);
		cx = (short)(x0 + 1);
		cy = (short)(y0 + 1);
		/* Outer cross shadow */
		r.x0 = (short)(cx + arm - 1); r.y0 = (short)(cy - 1); r.x1 = (short)(cx + arm * 2 + 1); r.y1 = (short)(cy + sz + 1);
		draw_quad(&r, 0xD0061224u);
		r.x0 = (short)(cx - 1); r.y0 = (short)(cy + arm - 1); r.x1 = (short)(cx + sz + 1); r.y1 = (short)(cy + arm * 2 + 1);
		draw_quad(&r, 0xD0061224u);
		/* Base cross in Xbox HUD cyan */
		r.x0 = (short)(cx + arm); r.y0 = cy; r.x1 = (short)(cx + arm * 2); r.y1 = (short)(cy + sz);
		draw_quad(&r, 0xFF1E6BB8u);
		r.x0 = cx; r.y0 = (short)(cy + arm); r.x1 = (short)(cx + sz); r.y1 = (short)(cy + arm * 2);
		draw_quad(&r, 0xFF1E6BB8u);
		/* Highlighted direction arm */
		if (icon_id == FORGE_GP_DPAD_UP)
		{
			r.x0 = (short)(cx + arm); r.y0 = cy; r.x1 = (short)(cx + arm * 2); r.y1 = (short)(cy + arm);
			draw_quad(&r, 0xFFFFFFFFu);
		}
		else if (icon_id == FORGE_GP_DPAD_DOWN)
		{
			r.x0 = (short)(cx + arm); r.y0 = (short)(cy + arm * 2); r.x1 = (short)(cx + arm * 2); r.y1 = (short)(cy + sz);
			draw_quad(&r, 0xFFFFFFFFu);
		}
		else if (icon_id == FORGE_GP_DPAD_LEFT)
		{
			r.x0 = cx; r.y0 = (short)(cy + arm); r.x1 = (short)(cx + arm); r.y1 = (short)(cy + arm * 2);
			draw_quad(&r, 0xFFFFFFFFu);
		}
		else if (icon_id == FORGE_GP_DPAD_RIGHT)
		{
			r.x0 = (short)(cx + arm * 2); r.y0 = (short)(cy + arm); r.x1 = (short)(cx + sz); r.y1 = (short)(cy + arm * 2);
			draw_quad(&r, 0xFFFFFFFFu);
		}
		else
		{
			r.x0 = (short)(cx + arm); r.y0 = (short)(cy + arm); r.x1 = (short)(cx + arm * 2); r.y1 = (short)(cy + arm * 2);
			draw_quad(&r, 0xFF66CCFFu);
		}
		return;
	}
	else if (icon_id == FORGE_GP_START || icon_id == FORGE_GP_BACK)
	{
		/* Original Xbox oval Start / Back pill button */
		short w = (short)(h + 2);
		short bh = (short)(h - 4);
		rectangle2d r;
		if (bh < 8) bh = 8;
		r.x0 = x0; r.y0 = (short)(y0 + 2); r.x1 = (short)(x0 + w); r.y1 = (short)(y0 + 2 + bh);
		draw_quad(&r, 0xE00A2240u);
		draw_box_border(r.x0, r.y0, r.x1, r.y1, 1, 0xFF66CCFFu);
		/* Inner arrow / pause bars */
		if (icon_id == FORGE_GP_START)
		{
			r.x0 = (short)(x0 + w / 2 - 2); r.y0 = (short)(y0 + 5); r.x1 = (short)(x0 + w / 2 + 3); r.y1 = (short)(y0 + bh);
			draw_quad(&r, 0xFFFFFFFFu);
		}
		else
		{
			r.x0 = (short)(x0 + 4); r.y0 = (short)(y0 + 5); r.x1 = (short)(x0 + w - 4); r.y1 = (short)(y0 + bh);
			draw_quad(&r, 0xFF66CCFFu);
		}
		return;
	}
}

static short measure_ce_menu_str_pixels(int use_large_font, long fallback_font, char const *ascii)
{
	long font_idx;
	struct font_header *fhdr;
	short total = 0;
	int i = 0;

	if (!ascii || !ascii[0])
		return 0;

	font_idx = use_large_font ? get_large_forge_font(fallback_font) : get_small_forge_font(fallback_font);
	fhdr = (font_idx != NONE) ? font_definition_get(font_idx) : NULL;

	while (ascii[i])
	{
		int tok_len = 0, icon_id = 0;
		if (ascii[i] == '{' && parse_xbox_icon_token(ascii + i, &tok_len, &icon_id))
		{
			total = (short)(total + xbox_icon_advance_px(icon_id, use_large_font));
			i += tok_len;
			continue;
		}
		if (fhdr)
		{
			unsigned char ch = (unsigned char)ascii[i];
			struct forge_font_char_metric *cm;
			if (ch == '|')
				ch = '/';
			cm = (struct forge_font_char_metric *)font_get_character_by_ascii_code(fhdr, (word)ch);
			if (cm)
				total = (short)(total + cm->character_width);
			else
				total = (short)(total + (use_large_font ? 8 : 6));
		}
		else
		{
			total = (short)(total + (use_large_font ? 8 : 6));
		}
		i++;
	}
	return total;
}

static int str_has_xbox_icon_tokens(char const *ascii)
{
	int i = 0;
	if (!ascii)
		return 0;
	while (ascii[i])
	{
		int tok_len = 0, icon_id = 0;
		if (ascii[i] == '{' && parse_xbox_icon_token(ascii + i, &tok_len, &icon_id))
			return 1;
		i++;
	}
	return 0;
}

static void draw_ce_menu_str_box(
	int use_large_font,
	long fallback_font,
	short x0, short y0,
	short x1, short y1,
	short justification,
	char const *ascii,
	uint32_t argb_col)
{
	real_argb_color col;
	long font_idx;
	struct font_header *fhdr;
	short box_w = (short)(x1 - x0);
	short total_w, scaled_total_w, cur_x;
	float fit_scale = 1.0f;
	short icon_h = use_large_font ? 18 : 15;
	int i = 0;

	if (!ascii || !ascii[0] || x1 <= x0 || y1 <= y0)
		return;

	total_w = measure_ce_menu_str_pixels(use_large_font, fallback_font, ascii);
	if (total_w <= 0)
		return;

	/* Keep font size 100% consistent across all buttons and UI rows; only scale down if a full-width
	 * HUD bar line exceeds the safezone width (box_w >= 480). */
	if (box_w >= 480 && total_w > box_w - 8)
	{
		fit_scale = (float)(box_w - 8) / (float)total_w;
		if (fit_scale < 0.65f)
			fit_scale = 0.65f;
	}

	col.alpha = (real)((argb_col >> 24) & 0xFFu) / 255.0f;
	col.red   = (real)((argb_col >> 16) & 0xFFu) / 255.0f;
	col.green = (real)((argb_col >> 8)  & 0xFFu) / 255.0f;
	col.blue  = (real)(argb_col         & 0xFFu) / 255.0f;

	font_idx = use_large_font ? get_large_forge_font(fallback_font) : get_small_forge_font(fallback_font);
	fhdr = (font_idx != NONE) ? font_definition_get(font_idx) : NULL;

	/* Fast path when no {ICON} tokens are present: use Halo's native text justification over wide symmetric bounds
	 * so centering, right-alignment, and left-alignment are pixel-exact and never wrap or vary in size. */
	if (!str_has_xbox_icon_tokens(ascii))
	{
		wchar_t wbuf[256];
		int wlen = 0;
		rectangle2d bounds;
		float S = s_hud_ui_scale;
		float eff_scale = S * fit_scale;
		float eff_ox = s_hud_ui_origin_x;
		float eff_oy = s_hud_ui_origin_y;
		float pivot_x = (justification == 2) ? ((float)(x0 + x1) * 0.5f) : ((justification == 1) ? (float)x1 : (float)x0);

		while (ascii[i] && wlen < 254)
		{
			unsigned char ch = (unsigned char)ascii[i++];
			if (ch == '|')
				ch = '/';
			wbuf[wlen++] = (wchar_t)ch;
		}
		wbuf[wlen] = 0;

		if (fit_scale != 1.0f && (float)fabs((double)(1.0f - eff_scale)) > 0.001f)
		{
			eff_ox = (s_hud_ui_origin_x * (1.0f - S) + pivot_x * S * (1.0f - fit_scale)) / (1.0f - eff_scale);
			eff_oy = (s_hud_ui_origin_y * (1.0f - S) + (float)y0 * S * (1.0f - fit_scale)) / (1.0f - eff_scale);
		}

		if (justification == 2 /* center */)
		{
			short mid_x = (short)((x0 + x1) / 2);
			bounds.x0 = (short)(mid_x - 1024);
			bounds.x1 = (short)(mid_x + 1024);
		}
		else if (justification == 1 /* right */)
		{
			bounds.x0 = (short)(x1 - 2048);
			bounds.x1 = x1;
		}
		else
		{
			bounds.x0 = x0;
			bounds.x1 = (short)(x0 + 2048);
		}
		bounds.y0 = y0;
		bounds.y1 = (short)(y0 + 128);

		if (eff_scale != 1.0f)
			rasterizer_text_set_scale(eff_scale, eff_ox, eff_oy);
		draw_string_set_draw_mode(font_idx, NONE, justification, 0, &col);
		rasterizer_draw_unicode_string(&bounds, NULL, NULL, 0, wbuf);
		if (eff_scale != 1.0f)
			rasterizer_text_set_scale(1.0f, 0.0f, 0.0f);
		return;
	}

	scaled_total_w = (short)((float)total_w * fit_scale + 0.5f);
	if (justification == 2 /* center */)
		cur_x = (short)(x0 + (box_w - scaled_total_w) / 2);
	else if (justification == 1 /* right */)
		cur_x = (short)(x1 - scaled_total_w);
	else
		cur_x = x0;

	while (ascii[i])
	{
		int tok_len = 0, icon_id = 0;
		wchar_t wbuf[256];
		int wlen = 0;
		short run_unscaled_w = 0;

		if (ascii[i] == '{' && parse_xbox_icon_token(ascii + i, &tok_len, &icon_id))
		{
			short adv = (short)((float)xbox_icon_advance_px(icon_id, use_large_font) * fit_scale + 0.5f);
			draw_xbox_button_icon(icon_id, cur_x, (short)(y0 + 1), icon_h, fit_scale);
			cur_x = (short)(cur_x + adv);
			i += tok_len;
			continue;
		}

		while (ascii[i] && wlen < 254)
		{
			unsigned char ch;
			if (ascii[i] == '{' && parse_xbox_icon_token(ascii + i, &tok_len, &icon_id))
				break;
			ch = (unsigned char)ascii[i++];
			if (ch == '|')
				ch = '/';
			wbuf[wlen++] = (wchar_t)ch;
			if (fhdr)
			{
				struct forge_font_char_metric *cm =
					(struct forge_font_char_metric *)font_get_character_by_ascii_code(fhdr, (word)ch);
				run_unscaled_w = (short)(run_unscaled_w + (cm ? cm->character_width : (use_large_font ? 8 : 6)));
			}
			else
			{
				run_unscaled_w = (short)(run_unscaled_w + (use_large_font ? 8 : 6));
			}
		}
		wbuf[wlen] = 0;

		if (wlen > 0)
		{
			rectangle2d bounds;
			short lead = fhdr ? fhdr->leading_width : 0;
			float S = s_hud_ui_scale;
			float eff_scale = S * fit_scale;
			float eff_ox = s_hud_ui_origin_x;
			float eff_oy = s_hud_ui_origin_y;

			if (fit_scale != 1.0f && (float)fabs((double)(1.0f - eff_scale)) > 0.001f)
			{
				eff_ox = (s_hud_ui_origin_x * (1.0f - S) + (float)cur_x * S * (1.0f - fit_scale)) / (1.0f - eff_scale);
				eff_oy = (s_hud_ui_origin_y * (1.0f - S) + (float)y0 * S * (1.0f - fit_scale)) / (1.0f - eff_scale);
			}

			/* Offset x0 by -leading_width because draw_unicode_string_partial adds font->leading_width once at line start */
			bounds.x0 = (short)(cur_x - lead);
			bounds.y0 = y0;
			bounds.x1 = (short)(cur_x + run_unscaled_w + 1024);
			bounds.y1 = (short)(y0 + 128);

			if (eff_scale != 1.0f)
				rasterizer_text_set_scale(eff_scale, eff_ox, eff_oy);
			draw_string_set_draw_mode(font_idx, NONE, 0 /* left */, 0, &col);
			rasterizer_draw_unicode_string(&bounds, NULL, NULL, 0, wbuf);
			if (eff_scale != 1.0f)
				rasterizer_text_set_scale(1.0f, 0.0f, 0.0f);

			cur_x = (short)(cur_x + (short)((float)run_unscaled_w * fit_scale + 0.5f));
		}
	}
}

static void draw_ce_menu_str(
	int use_large_font,
	long fallback_font,
	short x,
	short y,
	char const *ascii,
	uint32_t argb_col)
{
	draw_ce_menu_str_box(use_large_font, fallback_font, x, y, (short)(x + 2048), (short)(y + 128), 0, ascii, argb_col);
}

static void draw_themed_panel(enum forge_ui_area_id area_id, rectangle2d const *r, short header_height);

static void draw_sized_bottom_pill_bar(
	long fallback_font,
	short safe_x0,
	short safe_x1,
	short y_bottom,
	char const *line1,
	char const *line2,
	short frame_idx,
	enum forge_ui_area_id fallback_area,
	uint32_t text_col,
	short *out_top_y)
{
	short safe_w = (short)(safe_x1 - safe_x0);
	short w1 = measure_ce_menu_str_pixels(0, fallback_font, line1);
	short w2 = (line2 && line2[0]) ? measure_ce_menu_str_pixels(0, fallback_font, line2) : 0;
	short content_w = (w1 > w2) ? w1 : w2;
	short bar_w = (short)(content_w + 34);
	short bx0, bx1, by0, by1;

	if (bar_w < 140)
		bar_w = 140;
	if (bar_w > safe_w)
		bar_w = safe_w;

	bx0 = (short)(safe_x0 + (safe_w - bar_w) / 2);
	bx1 = (short)(bx0 + bar_w);

	if (line2 && line2[0])
	{
		short row1_y0 = (short)(y_bottom - 44);
		short row1_y1 = (short)(y_bottom - 22);
		short row2_y0 = (short)(y_bottom - 22);
		short row2_y1 = y_bottom;

		if (out_top_y)
			*out_top_y = row1_y0;
		set_forge_hud_ui_scale(FORGE_IN_MATCH_HUD_SCALE, (float)(safe_x0 + safe_x1) * 0.5f, (float)y_bottom);
		if (!draw_ce_rounded_row_bar(frame_idx, bx0, row1_y0, bx1, row1_y1))
		{
			rectangle2d r1 = { row1_y0, bx0, row1_y1, bx1 };
			draw_themed_panel(fallback_area, &r1, 0);
		}
		if (!draw_ce_rounded_row_bar(frame_idx, bx0, row2_y0, bx1, row2_y1))
		{
			rectangle2d r2 = { row2_y0, bx0, row2_y1, bx1 };
			draw_themed_panel(fallback_area, &r2, 0);
		}
		draw_ce_menu_str_box(0, fallback_font, bx0, (short)(row1_y0 + 2), bx1, row1_y1, 2 /* center */, line1, text_col);
		draw_ce_menu_str_box(0, fallback_font, bx0, (short)(row2_y0 + 2), bx1, row2_y1, 2 /* center */, line2, text_col);
	}
	else
	{
		by0 = (short)(y_bottom - 24);
		by1 = y_bottom;
		if (out_top_y)
			*out_top_y = by0;
		set_forge_hud_ui_scale(FORGE_IN_MATCH_HUD_SCALE, (float)(safe_x0 + safe_x1) * 0.5f, (float)y_bottom);
		if (!draw_ce_rounded_row_bar(frame_idx, bx0, by0, bx1, by1))
		{
			rectangle2d bbar = { by0, bx0, by1, bx1 };
			draw_themed_panel(fallback_area, &bbar, 0);
		}
		draw_ce_menu_str_box(0, fallback_font, bx0, (short)(by0 + 2), bx1, by1, 2 /* center */, line1, text_col);
	}
}

static void draw_ce_text_button(
	long fallback_font,
	short x0, short y0,
	short width, short height,
	int focused,
	char const *label)
{
	short x1 = (short)(x0 + width);
	short y1 = (short)(y0 + height);
	short text_y = (short)(y0 + (height - 18) / 2);
	uint32_t text_col = focused ? 0xFFFFFFFFu : ui_theme_accent_color();

	if (!draw_ce_menu_bitmap_cropped("pc\\bitmaps\\text_button_background", (short)(focused ? 1 : 0), x0, y0, x1, y1, 128, 21, 0xFFFFFFFFu))
	{
		rectangle2d r;
		r.x0 = x0; r.y0 = y0; r.x1 = x1; r.y1 = y1;
		draw_quad(&r, focused ? 0xD8143C70u : ui_theme_panel_bottom());
		draw_box_border(x0, y0, x1, y1, 1, ui_theme_accent_color());
	}
	draw_ce_menu_str_box(0, fallback_font, x0, text_y, x1, (short)(y1 + 4), 2 /* center */, label, text_col);
}

static void draw_themed_panel(enum forge_ui_area_id area_id, rectangle2d const *r, short header_height)
{
	struct forge_ui_area_style *st = &s_ui_theme.areas[area_id];
	if (!r || r->x1 <= r->x0 || r->y1 <= r->y0 || !st->visible)
		return;

	if (st->use_image && st->bitmap_valid && st->bitmap.hardware_format)
	{
		draw_ui_png_quad(&st->bitmap, r->x0, r->y0, r->x1, r->y1, st->image_tint);
	}
	else
	{
		draw_quad(r, st->bg_color);
	}

	if (header_height > 0 && ((st->header_color >> 24) & 0xFFu) != 0)
	{
		rectangle2d hdr;
		hdr.x0 = r->x0;
		hdr.y0 = r->y0;
		hdr.x1 = r->x1;
		hdr.y1 = (short)(r->y0 + header_height);
		draw_quad(&hdr, st->header_color);
	}

	if (((st->border_color >> 24) & 0xFFu) != 0)
	{
		draw_box_border(r->x0, r->y0, r->x1, r->y1, 1, st->border_color);
	}
}

static float snap_angle_rad(float angle_rad, enum forge_snap_angle_mode mode)
{
	float step_deg = 0.0f;
	float step_rad;
	if (mode == _forge_snap_15_deg) step_deg = 15.0f;
	else if (mode == _forge_snap_45_deg) step_deg = 45.0f;
	else if (mode == _forge_snap_90_deg) step_deg = 90.0f;
	else return angle_rad;

	step_rad = step_deg * (3.1415926535f / 180.0f);
	return (float)floor((double)(angle_rad / step_rad) + 0.5) * step_rad;
}

static struct object_datum *forge_valid_object_get(long object_index)
{
	if (object_index == NONE)
		return NULL;
	return (struct object_datum *)object_try_and_get_and_verify_type(object_index, (unsigned long)-1);
}

#define FORGE_MAX_WELD_FOLLOWERS 128

struct forge_weld_follower_state
{
	int32_t live_idx;
	float orig_x, orig_y, orig_z;
	float orig_yaw, orig_pitch, orig_roll;
	float rel_pos_f, rel_pos_l, rel_pos_u;
	float rel_fwd_f, rel_fwd_l, rel_fwd_u;
	float rel_up_f, rel_up_l, rel_up_u;
};

static struct forge_weld_follower_state s_weld_followers[FORGE_MAX_WELD_FOLLOWERS];
static int s_weld_follower_count = 0;
static unsigned long s_last_weld_net_send_ms = 0;

static void forward_up_to_euler(
	real_vector3d const *forward,
	real_vector3d const *up,
	float *out_yaw,
	float *out_pitch,
	float *out_roll);

void forge_apply_physics_mode_flags(unsigned long *io_flags, uint8_t physics_mode, int is_held)
{
	int is_phased;

	if (!io_flags)
		return;
	is_phased = (physics_mode == _forge_physics_phased) ? 1 : 0;
	SET_FLAG(*io_flags, _object_no_collisions_bit, (is_held || is_phased) ? TRUE : FALSE);
	SET_FLAG(*io_flags, _object_forge_phased_bit, is_phased ? TRUE : FALSE);
}

static float forge_clamp_grab_distance(float dist, float min_d, float max_d)
{
	if (min_d < 0.5f)
		min_d = 0.5f;
	if (max_d < min_d + 0.5f)
		max_d = min_d + 0.5f;
	if (dist < min_d)
		return min_d;
	if (dist > max_d)
		return max_d;
	return dist;
}

static int forge_item_unbury_decide_pass(
	int has_back_hit,
	float back_t,
	float back_z,
	int has_front_hit,
	float front_t,
	float *out_next_z)
{
	if (!has_back_hit || back_t < 0.0f || back_t > 1.0f)
		return 0;
	/* A closer front-facing surface means origin is outside under an overhang, not buried inside a solid. */
	if (has_front_hit && front_t >= 0.0f && front_t < back_t - 0.0005f)
		return 0;
	if (out_next_z)
		*out_next_z = back_z + 0.05f;
	return 1;
}

static void forge_item_unbury(long object_index)
{
	struct object_datum *obj;
	unsigned long base_flags;
	int pass;

	if (object_index == NONE)
		return;
	obj = forge_valid_object_get(object_index);
	if (!obj)
		return;
	if (obj->object.type != _object_type_weapon && obj->object.type != _object_type_equipment)
		return;

	base_flags = FLAG(_collision_test_objects_bit) |
		FLAG(_collision_test_objects_scenery_bit) |
		FLAG(_collision_test_objects_machines_bit) |
		FLAG(_collision_test_objects_controls_bit);

	for (pass = 0; pass < 8; pass++)
	{
		real_point3d orig;
		real_vector3d vec;
		struct collision_result bcoll, fcoll;
		boolean bhit, fhit;
		float next_z = obj->object.position.z;

		orig = obj->object.position;
		vec.i = 0.0f;
		vec.j = 0.0f;
		vec.k = 4.0f;
		memset(&bcoll, 0, sizeof(bcoll));
		memset(&fcoll, 0, sizeof(fcoll));
		bhit = collision_test_vector(
			base_flags | FLAG(_collision_test_back_facing_surfaces_bit),
			&orig, &vec, object_index, &bcoll);
		if (!bhit)
			break;
		fhit = collision_test_vector(
			base_flags | FLAG(_collision_test_front_facing_surfaces_bit),
			&orig, &vec, object_index, &fcoll);
		if (!forge_item_unbury_decide_pass(
			bhit ? 1 : 0, bcoll.t, bcoll.point.z,
			fhit ? 1 : 0, fcoll.t, &next_z))
		{
			break;
		}
		orig.z = next_z;
		object_set_position(object_index, &orig, NULL, NULL);
	}
}

static void forge_compute_nudge_delta(
	int axis_x,
	int axis_y,
	int axis_z,
	float step_size,
	int use_camera_axes,
	float cam_yaw,
	float *out_dx,
	float *out_dy,
	float *out_dz)
{
	float dx = 0.0f, dy = 0.0f, dz = (float)axis_z * step_size;
	if (use_camera_axes)
	{
		float fy = (float)cos((double)cam_yaw);
		float sy = (float)sin((double)cam_yaw);
		/* Forward XY = (fy, sy), Right XY = (sy, -fy) matching Halo XY plane conventions. */
		dx = ((float)axis_y * fy + (float)axis_x * sy) * step_size;
		dy = ((float)axis_y * sy - (float)axis_x * fy) * step_size;
	}
	else
	{
		dx = (float)axis_x * step_size;
		dy = (float)axis_y * step_size;
	}
	if (out_dx) *out_dx = dx;
	if (out_dy) *out_dy = dy;
	if (out_dz) *out_dz = dz;
}

static float forge_compute_nudge_angle_step(int sign, int rot_step_idx)
{
	float deg = (rot_step_idx == 1) ? 5.0f : 1.0f;
	return (float)sign * deg * (3.1415926535f / 180.0f);
}

static float forge_vehicle_min_separation(float bounding_radius)
{
	float r = bounding_radius;
	float min_vehi_dist;
	if (!(r > 0.1f))
		r = 1.8f;
	if (r < 1.2f)
		r = 1.2f;
	if (r > 4.0f)
		r = 4.0f;
	min_vehi_dist = r * 1.85f;
	if (min_vehi_dist < 2.4f)
		min_vehi_dist = 2.4f;
	return min_vehi_dist;
}

static int forge_spheres_overlap_3d(
	float ax, float ay, float az,
	float bx, float by, float bz,
	float min_dist)
{
	float dx = ax - bx;
	float dy = ay - by;
	float dz = az - bz;
	return (dx * dx + dy * dy + dz * dz < min_dist * min_dist) ? 1 : 0;
}

#define FORGE_VEHICLE_COPY_COOLDOWN_MS 1000u

static int forge_vehicle_copy_cooldown_ready(
	int has_last,
	uint32_t now_ms,
	uint32_t last_ms,
	uint32_t cooldown_ms)
{
	if (!has_last || cooldown_ms == 0u)
		return 1;
	return ((uint32_t)(now_ms - last_ms) >= cooldown_ms) ? 1 : 0;
}

static int forge_copy_action_mode(int grabbed_live_idx, int active_modal, int rot_holding, int koth_placing)
{
	if (active_modal != 0 || rot_holding || koth_placing)
		return 0;
	return (grabbed_live_idx >= 0) ? 2 : 1;
}

static int forge_should_follow_camera_yaw(int grabbed_live_idx, int held_facing_mode, int nudge_mode_active)
{
	return (grabbed_live_idx >= 0 && held_facing_mode != 0 && !nudge_mode_active) ? 1 : 0;
}

static int forge_should_mouse_rotate_held(int rot_holding, int grabbed_live_idx, int nudge_mode_active)
{
	(void)grabbed_live_idx;
	(void)nudge_mode_active;
	return rot_holding ? 1 : 0;
}

static int forge_hold_to_delete_tick(
	int enabled,
	int held,
	int just_pressed,
	float dt,
	float *io_timer,
	int *io_fired)
{
	if (!io_timer || !io_fired)
		return 0;
	if (!held)
	{
		*io_timer = 0.0f;
		*io_fired = 0;
		return 0;
	}
	if (!enabled)
	{
		if (just_pressed && !*io_fired)
		{
			*io_fired = 1;
			return 1;
		}
		return 0;
	}
	if (*io_fired)
		return 0;
	*io_timer += (dt > 0.0f) ? dt : 0.0f;
	if (*io_timer >= 0.5f)
	{
		*io_fired = 1;
		return 1;
	}
	return 0;
}

static int forge_should_suppress_editor_input(
	int ui_active,
	int chat_typing,
	int console_active)
{
	return (ui_active || chat_typing || console_active) ? 1 : 0;
}

static void forge_damp_nearby_vehicle_impulses(
	float x, float y, float z,
	float radius,
	long placed_obj_idx)
{
	struct object_iterator viter;
	struct object_datum *vobj;
	float damp_d = forge_vehicle_min_separation(radius) * 1.5f;

	object_iterator_new(&viter, _object_mask_vehicle, 0);
	while ((vobj = (struct object_datum *)object_iterator_next(&viter)) != NULL)
	{
		if (viter.index == placed_obj_idx ||
			forge_spheres_overlap_3d(
				vobj->object.position.x,
				vobj->object.position.y,
				vobj->object.position.z,
				x, y, z, damp_d))
		{
			struct vehicle_datum *vdat = (struct vehicle_datum *)vobj;
			vdat->vehicle.collision_force.i = 0.0f;
			vdat->vehicle.collision_force.j = 0.0f;
			vdat->vehicle.collision_force.k = 0.0f;
			vdat->vehicle.collision_torque.i = 0.0f;
			vdat->vehicle.collision_torque.j = 0.0f;
			vdat->vehicle.collision_torque.k = 0.0f;
			if (viter.index == placed_obj_idx)
			{
				vobj->object.translational_velocity.i = 0.0f;
				vobj->object.translational_velocity.j = 0.0f;
				vobj->object.translational_velocity.k = 0.0f;
				vobj->object.angular_velocity.i = 0.0f;
				vobj->object.angular_velocity.j = 0.0f;
				vobj->object.angular_velocity.k = 0.0f;
			}
		}
	}
}

static void euler_to_forward_up(float yaw, float pitch, float roll, real_vector3d *forward, real_vector3d *up)
{
	float cy = (float)cos((double)yaw);
	float sy = (float)sin((double)yaw);
	float cp = (float)cos((double)pitch);
	float sp = (float)sin((double)pitch);
	float cr = (float)cos((double)roll);
	float sr = (float)sin((double)roll);

	forward->i = cy * cp;
	forward->j = sy * cp;
	forward->k = sp;

	up->i = -cy * sp * cr + sy * sr;
	up->j = -sy * sp * cr - cy * sr;
	up->k = cp * cr;
}

static void euler_to_basis_vectors(
	float yaw,
	float pitch,
	float roll,
	real_vector3d *forward,
	real_vector3d *left,
	real_vector3d *up)
{
	euler_to_forward_up(yaw, pitch, roll, forward, up);
	/* Right-handed basis: left = up x forward */
	left->i = up->j * forward->k - up->k * forward->j;
	left->j = up->k * forward->i - up->i * forward->k;
	left->k = up->i * forward->j - up->j * forward->i;
}

static void forge_eval_magnetic_snap_for_held_instance(
	int32_t held_live_idx,
	float *io_x,
	float *io_y,
	float *io_z,
	float *io_yaw,
	float pitch,
	float roll)
{
	struct forge_live_instance const *held;
	struct forge_tag_snap_config const *held_cfg;
	real_vector3d hfwd, hleft, hup;
	float best_dist = 1.25f; /* magnetic capture radius in world units */
	float best_tw_x = 0.0f, best_tw_y = 0.0f, best_tw_z = 0.0f;
	float best_tn_x = 0.0f, best_tn_y = 0.0f, best_tn_z = 0.0f;
	int best_hp_idx = -1;
	int best_tp_idx = -1;
	int i, h, t;

	g_forge.snap_point_locked = 0;
	g_forge.snap_lock_label[0] = '\0';

	if (held_live_idx < 0 || held_live_idx >= g_forge.live_instance_count || !io_x || !io_y || !io_z || !io_yaw)
		return;

	/* Holding Alt or Ctrl temporarily suppresses magnetic snapping for free placement */
	if ((GetAsyncKeyState(0x12) & 0x8000) ||
		(GetAsyncKeyState(0xA4) & 0x8000) ||
		(GetAsyncKeyState(0x11) & 0x8000))
	{
		return;
	}

	held = &g_forge.live_instances[held_live_idx];
	if (!held->active || !held->tag_path[0])
		return;

	held_cfg = forge_snap_points_get_for_tag(held->group_tag, held->tag_path, 0);
	if (!held_cfg || held_cfg->point_count <= 0)
		return;

	euler_to_basis_vectors(*io_yaw, pitch, roll, &hfwd, &hleft, &hup);

	for (i = 0; i < g_forge.live_instance_count; i++)
	{
		struct forge_live_instance const *target = &g_forge.live_instances[i];
		struct forge_tag_snap_config const *target_cfg;
		real_vector3d tfwd, tleft, tup;
		float dx, dy, dz;

		if (i == held_live_idx || !target->active || !target->tag_path[0])
			continue;

		dx = target->x - *io_x;
		dy = target->y - *io_y;
		dz = target->z - *io_z;
		if (dx * dx + dy * dy + dz * dz > 35.0f * 35.0f)
			continue;

		target_cfg = forge_snap_points_get_for_tag(target->group_tag, target->tag_path, 0);
		if (!target_cfg || target_cfg->point_count <= 0)
			continue;

		euler_to_basis_vectors(target->yaw, target->pitch, target->roll, &tfwd, &tleft, &tup);

		for (t = 0; t < target_cfg->point_count; t++)
		{
			struct forge_snap_point const *tp = &target_cfg->points[t];
			float tw_x, tw_y, tw_z;
			float tn_x, tn_y, tn_z;

			tw_x = target->x + tp->x * tfwd.i + tp->y * tleft.i + tp->z * tup.i;
			tw_y = target->y + tp->x * tfwd.j + tp->y * tleft.j + tp->z * tup.j;
			tw_z = target->z + tp->x * tfwd.k + tp->y * tleft.k + tp->z * tup.k;

			tn_x = tp->nx * tfwd.i + tp->ny * tleft.i + tp->nz * tup.i;
			tn_y = tp->nx * tfwd.j + tp->ny * tleft.j + tp->nz * tup.j;
			tn_z = tp->nx * tfwd.k + tp->ny * tleft.k + tp->nz * tup.k;

			for (h = 0; h < held_cfg->point_count; h++)
			{
				struct forge_snap_point const *hp = &held_cfg->points[h];
				float hw_x, hw_y, hw_z;
				float hn_x, hn_y, hn_z;
				float pdx, pdy, pdz, dist, ndot;

				hw_x = *io_x + hp->x * hfwd.i + hp->y * hleft.i + hp->z * hup.i;
				hw_y = *io_y + hp->x * hfwd.j + hp->y * hleft.j + hp->z * hup.j;
				hw_z = *io_z + hp->x * hfwd.k + hp->y * hleft.k + hp->z * hup.k;

				pdx = hw_x - tw_x;
				pdy = hw_y - tw_y;
				pdz = hw_z - tw_z;
				dist = (float)sqrt((double)(pdx * pdx + pdy * pdy + pdz * pdz));
				if (dist >= best_dist)
					continue;

				hn_x = hp->nx * hfwd.i + hp->ny * hleft.i + hp->nz * hup.i;
				hn_y = hp->nx * hfwd.j + hp->ny * hleft.j + hp->nz * hup.j;
				hn_z = hp->nx * hfwd.k + hp->ny * hleft.k + hp->nz * hup.k;

				ndot = hn_x * tn_x + hn_y * tn_y + hn_z * tn_z;
				/* Require opposing or perpendicular normals (reject two faces pointing the same way) */
				if (ndot > 0.35f)
					continue;

				best_dist = dist;
				best_tw_x = tw_x;
				best_tw_y = tw_y;
				best_tw_z = tw_z;
				best_tn_x = tn_x;
				best_tn_y = tn_y;
				best_tn_z = tn_z;
				best_hp_idx = h;
				best_tp_idx = t;
			}
		}
	}

	if (best_hp_idx >= 0)
	{
		struct forge_snap_point const *hp = &held_cfg->points[best_hp_idx];
		float hn_x = hp->nx * hfwd.i + hp->ny * hleft.i + hp->nz * hup.i;
		float hn_y = hp->nx * hfwd.j + hp->ny * hleft.j + hp->nz * hup.j;
		float hn_z = hp->nx * hfwd.k + hp->ny * hleft.k + hp->nz * hup.k;
		float ho_x, ho_y, ho_z;

		/* If both normals are mostly horizontal and within ~38 deg of opposing, align yaw flush */
		if ((float)fabs((double)hn_z) < 0.5f && (float)fabs((double)best_tn_z) < 0.5f)
		{
			float h_len = (float)sqrt((double)(hn_x * hn_x + hn_y * hn_y));
			float t_len = (float)sqrt((double)(best_tn_x * best_tn_x + best_tn_y * best_tn_y));
			if (h_len > 0.4f && t_len > 0.4f)
			{
				float hnx = hn_x / h_len, hny = hn_y / h_len;
				float tnx = best_tn_x / t_len, tny = best_tn_y / t_len;
				float hdot = hnx * tnx + hny * tny;
				if (hdot <= -0.78f)
				{
					float cur_ang = (float)atan2((double)hny, (double)hnx);
					float des_ang = (float)atan2((double)(-tny), (double)(-tnx));
					*io_yaw += (des_ang - cur_ang);
					euler_to_basis_vectors(*io_yaw, pitch, roll, &hfwd, &hleft, &hup);
				}
			}
		}

		ho_x = hp->x * hfwd.i + hp->y * hleft.i + hp->z * hup.i;
		ho_y = hp->x * hfwd.j + hp->y * hleft.j + hp->z * hup.j;
		ho_z = hp->x * hfwd.k + hp->y * hleft.k + hp->z * hup.k;

		*io_x = best_tw_x - ho_x;
		*io_y = best_tw_y - ho_y;
		*io_z = best_tw_z - ho_z;

		g_forge.snap_point_locked = 1;
		g_forge.snap_lock_world_x = best_tw_x;
		g_forge.snap_lock_world_y = best_tw_y;
		g_forge.snap_lock_world_z = best_tw_z;
		snprintf(
			g_forge.snap_lock_label,
			sizeof(g_forge.snap_lock_label),
			"SNAP LOCKED [PT #%d <-> PT #%d]",
			best_hp_idx + 1,
			best_tp_idx + 1);
	}
}

static void forward_up_to_euler(
	real_vector3d const *forward,
	real_vector3d const *up,
	float *out_yaw,
	float *out_pitch,
	float *out_roll)
{
	float fk = forward->k;
	float yaw, pitch, roll, cy, sy, cp, sp;

	if (fk > 1.0f) fk = 1.0f;
	if (fk < -1.0f) fk = -1.0f;
	pitch = (float)asin((double)fk);
	if (fk > 0.9995f)
	{
		yaw = (float)atan2((double)(-up->j), (double)(-up->i));
		roll = 0.0f;
	}
	else if (fk < -0.9995f)
	{
		yaw = (float)atan2((double)up->j, (double)up->i);
		roll = 0.0f;
	}
	else
	{
		yaw = (float)atan2((double)forward->j, (double)forward->i);
		cy = (float)cos((double)yaw);
		sy = (float)sin((double)yaw);
		cp = (float)cos((double)pitch);
		sp = (float)sin((double)pitch);
		roll = (float)atan2(
			(double)(sy * up->i - cy * up->j),
			(double)(-cy * sp * up->i - sy * sp * up->j + cp * up->k));
	}

	*out_yaw = yaw;
	*out_pitch = pitch;
	*out_roll = roll;
}

int forge_object_is_network_shared(uint32_t group_tag)
{
	return (group_tag == 'vehi' || group_tag == 'weap' || group_tag == 'eqip' ||
			group_tag == 'garb' || group_tag == 'bipd' || group_tag == 'actv');
}

static int count_active_live_instances(void)
{
	int i, active_count = 0;
	for (i = 0; i < g_forge.live_instance_count; i++)
	{
		if (!g_forge.live_instances[i].active)
			continue;
		if (g_forge.live_instances[i].is_default_scenario_object &&
			g_forge.live_instances[i].edit_entry_index < 0)
			continue;
		active_count++;
	}
	return active_count;
}

static void forge_ensure_default_object_edit_entry(struct forge_live_instance *inst)
{
	int32_t i;
	struct forge_default_object_edit *de;

	if (!inst || !inst->is_default_scenario_object)
		return;
	if (inst->edit_entry_index >= 0 &&
		inst->edit_entry_index < (int32_t)g_forge.edit_state.default_edit_count)
		return;

	for (i = 0; i < (int32_t)g_forge.edit_state.default_edit_count; i++)
	{
		float dx, dy, dz;
		de = &g_forge.edit_state.default_edits[i];
		if (!de->active || de->group_tag != inst->group_tag)
			continue;
		dx = de->orig_x - inst->orig_x;
		dy = de->orig_y - inst->orig_y;
		dz = de->orig_z - inst->orig_z;
		if (dx * dx + dy * dy < 9.0f && (float)fabs((double)dz) < 5.0f &&
			_stricmp(de->tag_path, inst->tag_path) == 0)
		{
			inst->edit_entry_index = i;
			return;
		}
	}

	if (g_forge.edit_state.default_edit_count < FORGE_MAX_DEFAULT_OBJECT_EDITS)
	{
		de = &g_forge.edit_state.default_edits[g_forge.edit_state.default_edit_count];
		inst->edit_entry_index = g_forge.edit_state.default_edit_count++;
		memset(de, 0, sizeof(*de));
		de->active = 1;
		de->deleted = 0;
		de->group_tag = inst->group_tag;
		snprintf(de->tag_path, sizeof(de->tag_path), "%s", inst->tag_path);
		de->orig_x = inst->orig_x;
		de->orig_y = inst->orig_y;
		de->orig_z = inst->orig_z;
		de->new_x = inst->x;
		de->new_y = inst->y;
		de->new_z = inst->z;
		de->new_yaw = inst->yaw;
		de->new_pitch = inst->pitch;
		de->new_roll = inst->roll;
		de->gametype_flags = inst->gametype_flags;
		de->respawn_timer_sec = inst->respawn_timer_sec;
		de->physics_mode = inst->physics_mode;
		de->group_id = inst->group_id;
		de->scenario_category = inst->scenario_category;
		de->scenario_block_index = inst->scenario_block_index;
	}
}

void forge_resolve_scenario_block_index_from_origin(
	uint32_t group_tag,
	char const *tag_path,
	float ox,
	float oy,
	float oz,
	int16_t *out_cat,
	int16_t *out_block_idx)
{
	static struct
	{
		short obj_type;
		int16_t scen_cat;
	} const s_cats[5] = {
		{ _object_type_scenery, FORGE_SCEN_CAT_SCENERY },
		{ _object_type_vehicle, FORGE_SCEN_CAT_VEHICLE },
		{ _object_type_machine, FORGE_SCEN_CAT_MACHINE },
		{ _object_type_control, FORGE_SCEN_CAT_CONTROL },
		{ _object_type_light_fixture, FORGE_SCEN_CAT_LIGHT_FIXTURE }
	};
	struct scenario *scen;
	int m_i;

	if (out_cat) *out_cat = FORGE_SCEN_CAT_NONE;
	if (out_block_idx) *out_block_idx = -1;
	scen = global_scenario_try_and_get();
	if (!scen)
		return;

	if (group_tag == 'weap' || group_tag == 'eqip')
	{
		long si, best_si = -1;
		float best_d2 = 4.0f;
		for (si = 0; si < scen->netgame_equipment.count; si++)
		{
			struct scenario_netgame_equipment const *eq = TAG_BLOCK_GET_ELEMENT(
				&scen->netgame_equipment, si, struct scenario_netgame_equipment);
			float dx = eq->position.x - ox;
			float dy = eq->position.y - oy;
			float dz = eq->position.z - oz;
			float d2 = dx * dx + dy * dy + dz * dz;
			if (d2 < best_d2)
			{
				best_d2 = d2;
				best_si = si;
			}
		}
		if (best_si >= 0)
		{
			if (out_cat) *out_cat = FORGE_SCEN_CAT_NETGAME_EQUIPMENT;
			if (out_block_idx) *out_block_idx = (int16_t)best_si;
		}
		return;
	}

	for (m_i = 0; m_i < 5; m_i++)
	{
		struct object_type_definition *def = object_type_definition_get(s_cats[m_i].obj_type);
		struct tag_block *datums, *palette;
		long elem_size = 0, i, best_i = -1;
		float best_d2 = 0.25f;

		if (!def || (uint32_t)def->group_tag != group_tag)
			continue;
		datums = scenario_get_object_type_scenario_datums(scen, s_cats[m_i].obj_type, &elem_size);
		palette = scenario_get_object_type_scenario_palette(scen, s_cats[m_i].obj_type);
		if (!datums || !palette || elem_size < (long)sizeof(struct scenario_object_datum))
			continue;
		for (i = 0; i < datums->count; i++)
		{
			struct scenario_object_datum const *so =
				(struct scenario_object_datum const *)tag_block_get_element_with_size(datums, i, elem_size);
			float dx, dy, dz, d2;
			if (!so || so->palette_entry_index < 0 || so->palette_entry_index >= palette->count)
				continue;
			if (tag_path && tag_path[0])
			{
				long ref_idx = TAG_BLOCK_GET_ELEMENT(
					palette, so->palette_entry_index, struct scenario_object_palette_entry)->reference.index;
				char const *rname = (ref_idx != NONE) ? tag_get_name(ref_idx) : NULL;
				if (rname && _stricmp(rname, tag_path) != 0)
					continue;
			}
			dx = so->position.x - ox;
			dy = so->position.y - oy;
			dz = so->position.z - oz;
			d2 = dx * dx + dy * dy + dz * dz;
			if (d2 < best_d2)
			{
				best_d2 = d2;
				best_i = i;
			}
		}
		if (best_i >= 0)
		{
			if (out_cat) *out_cat = s_cats[m_i].scen_cat;
			if (out_block_idx) *out_block_idx = (int16_t)best_i;
			return;
		}
	}
}

static int forge_is_non_editable_player_or_dropped_object(long object_index)
{
	struct object_datum *obj;
	struct unit_datum *unit;
	struct item_datum *item;
	int32_t i;

	obj = forge_valid_object_get(object_index);
	if (!obj)
		return 1;

	/* Player-controlled bipeds are never editable */
	unit = (struct unit_datum *)object_try_and_get_and_verify_type(object_index, _object_mask_biped);
	if (unit && unit->unit.player_index != NONE)
		return 1;

	/* Weapons or grenades dropped by a player or unit cannot be picked up in Monitor mode */
	item = (struct item_datum *)object_try_and_get_and_verify_type(object_index, _object_mask_item);
	if (item && (TEST_FLAG(item->item.flags, _item_belongs_to_player_bit) ||
				 item->item.ignore_object_index != NONE ||
				 item->object.owner_player_index != NONE))
		return 1;

	/* Garbage chunks and projectiles cannot be picked up */
	if (obj->object.type == _object_type_garbage || obj->object.type == _object_type_projectile)
		return 1;

	/* Check if already a Forge-managed live instance (e.g. a Forge-spawned AI biped) */
	for (i = 0; i < g_forge.live_instance_count; i++)
	{
		if (g_forge.live_instances[i].active &&
			g_forge.live_instances[i].object_index == object_index)
		{
			return 0;
		}
	}

	/* Dead player corpses / unattached dead unit corpses cannot be picked up or adopted */
	if (unit != NULL)
		return 1;

	return 0;
}

static void forge_ensure_object_connected_to_bsp(long object_index, float x, float y, float z)
{
	struct object_datum *obj = forge_valid_object_get(object_index);
	if (!obj)
		return;

	SET_FLAG(obj->object.flags, _object_cannot_be_garbage_bit, TRUE);
	SET_FLAG(obj->object.flags, _object_deleted_when_deactivated_bit, FALSE);
	SET_FLAG(obj->object.flags, _object_outside_of_map_bit, FALSE);
	if (TEST_FLAG(obj->object.flags, _object_garbage_bit))
		object_set_garbage(object_index, FALSE);

	if (obj->object.type == _object_type_weapon ||
		obj->object.type == _object_type_equipment ||
		obj->object.type == _object_type_garbage)
	{
		struct item_datum *it = (struct item_datum *)obj;
		it->item.detonation_ticks = 0;
		it->item.last_owned_time = game_time_get();
	}

	if (obj->object.parent_object_index == NONE &&
		(obj->object.first_cluster_reference_index == NONE ||
		 obj->object.location.cluster_index == NONE ||
		 TEST_FLAG(obj->object.flags, _object_outside_of_map_bit)))
	{
		static float const s_Offsets[10][3] = {
			{  0.00f,  0.00f,  0.08f },
			{  0.00f,  0.00f,  0.25f },
			{  0.00f,  0.00f,  0.60f },
			{  0.00f,  0.00f,  1.10f },
			{  0.00f,  0.00f, -0.20f },
			{  0.25f,  0.00f,  0.15f },
			{ -0.25f,  0.00f,  0.15f },
			{  0.00f,  0.25f,  0.15f },
			{  0.00f, -0.25f,  0.15f },
			{  0.00f,  0.00f,  2.00f }
		};
		struct location loc;
		real_point3d probe_pt;
		int k;
		int found = 0;

		for (k = 0; k < 10; k++)
		{
			probe_pt.x = x + s_Offsets[k][0];
			probe_pt.y = y + s_Offsets[k][1];
			probe_pt.z = z + s_Offsets[k][2];
			memset(&loc, 0, sizeof(loc));
			loc.cluster_index = NONE;
			scenario_location_from_point(&loc, &probe_pt);
			if (loc.cluster_index != NONE)
			{
				found = 1;
				break;
			}
		}
		if (!found)
		{
			probe_pt.x = g_forge.cam_x;
			probe_pt.y = g_forge.cam_y;
			probe_pt.z = g_forge.cam_z;
			memset(&loc, 0, sizeof(loc));
			loc.cluster_index = NONE;
			scenario_location_from_point(&loc, &probe_pt);
			if (loc.cluster_index != NONE)
				found = 1;
		}
		if (found)
		{
			object_disconnect_from_map(object_index);
			object_reconnect_to_map(object_index, &loc);
			SET_FLAG(obj->object.flags, _object_outside_of_map_bit, FALSE);
			object_set_automatic_deactivation(object_index, FALSE);
			object_activate(object_index);
		}
	}
}

static long forge_create_configured_engine_object(
	long def_idx,
	uint32_t group_tag,
	float x, float y, float z,
	float yaw, float pitch, float roll)
{
	struct object_placement_data placement;
	long obj_idx;
	struct object_datum *obj;

	if (def_idx == NONE || !forge_validate_safe_object_tag(def_idx))
		return NONE;
	if (!object_header_data || !object_header_data->valid ||
		object_header_data->actual_count >= object_header_data->maximum_count - 64)
	{
		forge_set_status("Object limit reached (pool headroom reserved)");
		return NONE;
	}

	object_placement_data_new(&placement, def_idx, NONE);
	SET_FLAG(placement.flags, _new_object_never_automatically_delete_bit, TRUE);
	placement.position.x = x;
	placement.position.y = y;
	placement.position.z = z;
	euler_to_forward_up(yaw, pitch, roll, &placement.forward, &placement.up);

	obj_idx = object_new(&placement);
	obj = forge_valid_object_get(obj_idx);
	if (!obj)
		return NONE;

	SET_FLAG(obj->object.flags, _object_cannot_be_garbage_bit, TRUE);
	SET_FLAG(obj->object.flags, _object_deleted_when_deactivated_bit, FALSE);
	SET_FLAG(obj->object.flags, _object_outside_of_map_bit, FALSE);
	if (group_tag == 'vehi')
	{
		SET_FLAG(obj->object.flags, _object_at_rest_bit, FALSE);
		unit_set_enterable_by_player(obj_idx, TRUE);
		unit_set_controllable(obj_idx, TRUE);
	}
	else if (obj->object.type == _object_type_machine ||
			 obj->object.type == _object_type_light_fixture ||
			 obj->object.type == _object_type_control)
	{
		struct scenario_device_datum scen_dev;
		memset(&scen_dev, 0, sizeof(scen_dev));
		scen_dev.power_group_index = NONE;
		scen_dev.position_group_index = NONE;
		scen_dev.flags = 0;
		device_add_scenario_information(obj_idx, &scen_dev);
		if (obj->object.type == _object_type_light_fixture)
		{
			struct light_fixture_datum *lf = (struct light_fixture_datum *)obj;
			lf->light_fixture.color.red = 1.0f;
			lf->light_fixture.color.green = 1.0f;
			lf->light_fixture.color.blue = 1.0f;
			lf->light_fixture.intensity = 1.0f;
			lf->light_fixture.falloff_angle = 1.0f;
			lf->light_fixture.cutoff_angle = 1.2f;
		}
	}
	object_set_automatic_deactivation(obj_idx, FALSE);
	object_activate(obj_idx);
	forge_ensure_object_connected_to_bsp(obj_idx, x, y, z);
	return obj_idx;
}

static int32_t allocate_live_instance_slot(void)
{
	int32_t i;
	for (i = 0; i < g_forge.live_instance_count; i++)
	{
		if (!g_forge.live_instances[i].active)
			return i;
	}
	if (g_forge.live_instance_count >= FORGE_MAX_LIVE_INSTANCES)
		return -1;
	return g_forge.live_instance_count++;
}

static int32_t adopt_default_scenario_object(long object_index)
{
	struct object_datum *obj;
	long def_idx;
	uint32_t grp;
	char const *tname;
	int32_t i, live_idx;
	struct forge_live_instance *inst;

	obj = forge_valid_object_get(object_index);
	if (!obj)
		return -1;

	/* Never adopt a player's controlled biped, dead body, or player-dropped weapon/grenade */
	if (forge_is_non_editable_player_or_dropped_object(object_index))
		return -1;

	/* Check if already in live_instances */
	for (i = 0; i < g_forge.live_instance_count; i++)
	{
		if (g_forge.live_instances[i].active &&
			g_forge.live_instances[i].object_index == object_index)
		{
			return i;
		}
	}

	live_idx = allocate_live_instance_slot();
	if (live_idx < 0)
		return -1;

	def_idx = obj->definition_index;
	grp = (def_idx != NONE) ? (uint32_t)tag_get_group_tag(def_idx) : 'scen';
	tname = (def_idx != NONE) ? tag_get_name(def_idx) : "scenario_object";
	if (!tname || !tname[0])
		tname = "scenario_object";

	if (obj->object.parent_object_index != NONE)
		object_detach(object_index);
	SET_FLAG(obj->object.flags, _object_cannot_be_garbage_bit, TRUE);
	SET_FLAG(obj->object.flags, _object_deleted_when_deactivated_bit, FALSE);
	object_set_automatic_deactivation(object_index, FALSE);

	inst = &g_forge.live_instances[live_idx];
	memset(inst, 0, sizeof(*inst));
	inst->active = 1;
	inst->object_index = object_index;
	inst->actor_index = NONE;
	inst->edit_entry_index = -1;
	inst->group_tag = grp;
	inst->source_cache_id = 0;
	inst->is_default_scenario_object = 1;
	inst->spawned_once = 1;
	inst->death_tick = -1;
	inst->cached_def_index = obj->definition_index;
	inst->scenario_category = FORGE_SCEN_CAT_NONE;
	inst->scenario_block_index = -1;
	inst->orig_x = obj->object.position.x;
	inst->orig_y = obj->object.position.y;
	inst->orig_z = obj->object.position.z;
	inst->x = obj->object.position.x;
	inst->y = obj->object.position.y;
	inst->z = obj->object.position.z;
	forward_up_to_euler(&obj->object.forward, &obj->object.up, &inst->yaw, &inst->pitch, &inst->roll);
	snprintf(inst->tag_path, sizeof(inst->tag_path), "%s", tname);
	forge_snap_to_scenario_placement_origin(inst->group_tag, inst->tag_path, &inst->orig_x, &inst->orig_y, &inst->orig_z);
	forge_resolve_scenario_block_index_from_origin(
		inst->group_tag, inst->tag_path,
		inst->orig_x, inst->orig_y, inst->orig_z,
		&inst->scenario_category, &inst->scenario_block_index);

	/* Check if an existing default_edit already tracks this default scenario object (e.g. from a loaded saved map) */
	for (i = 0; i < (int32_t)g_forge.edit_state.default_edit_count; i++)
	{
		struct forge_default_object_edit *de = &g_forge.edit_state.default_edits[i];
		float dx, dy, dz;
		if (!de->active || de->deleted || de->group_tag != grp)
			continue;
		dx = de->new_x - inst->x;
		dy = de->new_y - inst->y;
		dz = de->new_z - inst->z;
		if (dx * dx + dy * dy < 9.0f && (float)fabs((double)dz) < 5.0f &&
			_stricmp(de->tag_path, tname) == 0)
		{
			inst->edit_entry_index = i;
			inst->orig_x = de->orig_x;
			inst->orig_y = de->orig_y;
			inst->orig_z = de->orig_z;
			inst->physics_mode = de->physics_mode;
			inst->group_id = de->group_id;
			inst->respawn_timer_sec = de->respawn_timer_sec;
			if (de->scenario_category >= 0 && de->scenario_block_index >= 0)
			{
				inst->scenario_category = de->scenario_category;
				inst->scenario_block_index = de->scenario_block_index;
			}
			return live_idx;
		}
	}

	return live_idx;
}

int32_t forge_3d_adopt_or_find_object_instance(long object_index)
{
	return adopt_default_scenario_object(object_index);
}

/* Syncs all active 'spwn' live_instances into the in-memory scenario->players
 * AND into g_forge.edit_state.player_spawns so Red/Blue/FFA player spawns work live and save cleanly. */
static uint8_t *s_live_sp_buf = NULL;
static struct scenario *s_orig_sp_scen = NULL;
static void *s_orig_sp_addr = NULL;
static int s_orig_sp_count = 0;

static void sync_live_player_spawns_to_scenario(void)
{
	struct scenario *scen = global_scenario_try_and_get();
	int i, out_count = 0;

	if (!g_forge_session_enabled)
		return;

	g_forge.edit_state.replace_player_spawns = 1;
	for (i = 0; i < g_forge.live_instance_count && out_count < FORGE_MAX_PLAYER_SPAWNS; i++)
	{
		struct forge_live_instance *inst = &g_forge.live_instances[i];
		struct forge_player_spawn_entry *sp;
		int16_t mode_type = 12; /* _game_engine_all */

		if (!inst->active || inst->group_tag != 'spwn')
			continue;

		if (inst->gametype_flags == 0x0001u) mode_type = 1;      /* CTF Only */
		else if (inst->gametype_flags == 0x0002u) mode_type = 2; /* Slayer Only */
		else if (inst->gametype_flags == 0x0004u) mode_type = 3; /* Oddball Only */
		else if (inst->gametype_flags == 0x0008u) mode_type = 4; /* KOTH Only */
		else if (inst->gametype_flags == 0x0010u) mode_type = 5; /* Race Only */

		sp = &g_forge.edit_state.player_spawns[out_count];
		memset(sp, 0, sizeof(*sp));
		sp->x = inst->x;
		sp->y = inst->y;
		sp->z = inst->z;
		sp->yaw = inst->yaw;
		sp->bsp_index = (int16_t)(inst->pad_inst & 0x7Fu);

		if (inst->has_orig_spawn_data &&
			inst->team_designator == inst->orig_team_designator &&
			inst->gametype_flags == inst->orig_gametype_flags)
		{
			/* Preserve stock/imported spawn team and all four game_types[] slots verbatim. */
			sp->team_index = inst->orig_spawn_team;
			sp->type0 = inst->orig_spawn_types[0];
			sp->type1 = inst->orig_spawn_types[1];
			sp->type2 = inst->orig_spawn_types[2];
			sp->type3 = inst->orig_spawn_types[3];
			if (inst->team_designator == 2)
				snprintf(inst->tag_path, sizeof(inst->tag_path), "spawn\\player_ffa");
			else if (inst->team_designator == 1)
				snprintf(inst->tag_path, sizeof(inst->tag_path), "spawn\\player_blue");
			else
				snprintf(inst->tag_path, sizeof(inst->tag_path), "spawn\\player_red");
		}
		else if (inst->team_designator == 2 || inst->team_designator < 0 || inst->team_designator > 1)
		{
			/* FFA Spawn (Yellow): _game_engine_all_non_team excludes CTF. */
			inst->team_designator = 2;
			sp->team_index = 0;
			sp->type0 = (mode_type != 12) ? mode_type : 13;
			sp->type1 = 0;
			sp->type2 = 0;
			sp->type3 = 0;
			snprintf(inst->tag_path, sizeof(inst->tag_path), "spawn\\player_ffa");
		}
		else if (inst->team_designator == 1)
		{
			/* Blue Team Spawn (Blue) */
			sp->team_index = 1;
			sp->type0 = (mode_type != 12) ? mode_type : 12;
			sp->type1 = 0;
			sp->type2 = 0;
			sp->type3 = 0;
			snprintf(inst->tag_path, sizeof(inst->tag_path), "spawn\\player_blue");
		}
		else
		{
			/* Red Team Spawn (Red) */
			inst->team_designator = 0;
			sp->team_index = 0;
			sp->type0 = (mode_type != 12) ? mode_type : 12;
			sp->type1 = 0;
			sp->type2 = 0;
			sp->type3 = 0;
			snprintf(inst->tag_path, sizeof(inst->tag_path), "spawn\\player_red");
		}

		inst->edit_entry_index = out_count;
		out_count++;
	}
	g_forge.edit_state.player_spawn_count = out_count;

	if (scen && out_count <= FORGE_MAX_PLAYER_SPAWNS)
	{
		if (!s_live_sp_buf)
		{
			s_live_sp_buf = (uint8_t *)calloc(FORGE_MAX_PLAYER_SPAWNS, 52u);
		}
		if (scen->players.address && scen->players.address != s_live_sp_buf)
		{
			s_orig_sp_scen = scen;
			s_orig_sp_addr = scen->players.address;
			s_orig_sp_count = scen->players.count;
		}
		if (s_live_sp_buf)
		{
			memset(s_live_sp_buf, 0, (size_t)out_count * 52u);
			for (i = 0; i < out_count; i++)
			{
				struct forge_player_spawn_entry const *sp = &g_forge.edit_state.player_spawns[i];
				uint8_t *dst = s_live_sp_buf + (size_t)i * 52u;
				*(float *)(dst + 0x00) = sp->x;
				*(float *)(dst + 0x04) = sp->y;
				*(float *)(dst + 0x08) = sp->z;
				*(float *)(dst + 0x0C) = sp->yaw;
				*(int16_t *)(dst + 0x10) = sp->team_index;
				*(int16_t *)(dst + 0x12) = sp->bsp_index;
				*(int16_t *)(dst + 0x14) = sp->type0;
				*(int16_t *)(dst + 0x16) = sp->type1;
				*(int16_t *)(dst + 0x18) = sp->type2;
				*(int16_t *)(dst + 0x1A) = sp->type3;
			}
			scen->players.address = s_live_sp_buf;
			scen->players.count = out_count;
		}
	}
}

static char const *forge_ff_spawn_type_label(int type)
{
	switch (type)
	{
	case _forge_ff_spawn_ai_infantry_only:   return "AI INFANTRY";
	case _forge_ff_spawn_ai_and_vehicles:    return "AI + VEHICLES";
	case _forge_ff_spawn_enemy_vehicle_only: return "ENEMY VEHICLE";
	case _forge_ff_spawn_enemy_ghost_only:   return "ENEMY GHOST";
	case _forge_ff_spawn_enemy_heavy_veh:    return "ENEMY HEAVY VEH";
	case _forge_ff_spawn_dropship_zone:      return "DROPSHIP ZONE";
	case _forge_ff_spawn_player_vehicle:     return "PLAYER VEH PAD";
	case _forge_ff_spawn_player_spawn:       return "PLAYER SPAWN";
	case _forge_ff_spawn_ordnance:           return "ORDNANCE DROP";
	case _forge_ff_spawn_koth_hill:          return "FF KOTH HILL";
	case _forge_ff_spawn_hvt_boss:           return "HVT BOSS SPAWN";
	case _forge_ff_spawn_generator:          return "GENERATOR PAD";
	case _forge_ff_spawn_req_terminal:       return "REQ TERMINAL";
	case _forge_ff_spawn_ally_reinforce:     return "ALLY REINFORCE";
	case _forge_ff_spawn_trigger_zone:       return "TRIGGER ZONE";
	case _forge_ff_spawn_director_excl:      return "DIRECTOR EXCL.";
	default:                                 return "AI INFANTRY";
	}
}

static char const *forge_ff_trig_cond_label(int cond)
{
	static char const *const s_conds[8] = {
		"NONE", "ON WAVE START", "ON ROUND START", "ON BOSS WAVE",
		"ON HVT SLAIN", "ON HILL CAP", "ENTER ZONE", "GEN DESTROYED"
	};
	return (cond >= 0 && cond < 8) ? s_conds[cond] : "NONE";
}

static char const *forge_ff_trig_act_label(int act)
{
	static char const *const s_acts[8] = {
		"NONE", "ORDNANCE DROP", "SPAWN SQUAD", "SPAWN HVT BOSS",
		"WAVE TWIST", "BONUS LIFE", "GRANT REQ CR", "BANNER ALERT"
	};
	return (act >= 0 && act < 8) ? s_acts[act] : "NONE";
}

static char const *forge_ff_round_filter_label(int rnd)
{
	switch (rnd)
	{
	case _forge_ff_round_all:       return "ALL ROUNDS";
	case _forge_ff_round_1_only:    return "ROUND 1";
	case _forge_ff_round_2_only:    return "ROUND 2";
	case _forge_ff_round_3_only:    return "ROUND 3";
	case _forge_ff_round_4_only:    return "ROUND 4";
	case _forge_ff_round_5_only:    return "ROUND 5";
	case _forge_ff_round_early_1_3: return "ROUNDS 1-3";
	case _forge_ff_round_late_4_5:  return "ROUNDS 4-5";
	case _forge_ff_round_bonus:     return "BONUS ROUND";
	default:                        return "ALL ROUNDS";
	}
}

static char const *forge_ff_wave_filter_label(int wav)
{
	switch (wav)
	{
	case _forge_ff_wave_all:    return "ALL WAVES";
	case _forge_ff_wave_1_only: return "WAVE 1";
	case _forge_ff_wave_2_only: return "WAVE 2";
	case _forge_ff_wave_3_boss: return "WAVE 3 (BOSS)";
	default:                    return "ALL WAVES";
	}
}

static uint8_t *s_live_nf_buf = NULL;
static struct scenario *s_orig_nf_scen = NULL;
static uint8_t *s_orig_nf_addr = NULL;
static int s_orig_nf_count = 0;

/* Syncs all active 'tele', 'flag', and 'ffsp' live_instances into the in-memory scenario->netgame_flags
 * AND into g_forge.edit_state.netgame_flags so teleporters, objectives, and Firefight spawns work live and save cleanly. */
static void sync_live_netgame_flags_to_scenario(void)
{
	struct scenario *scen = global_scenario_try_and_get();
	int i, out_count = 0;

	if (!g_forge_session_enabled)
	{
		/* Outside Forge mode, NEVER overwrite stock teleporters/CTF/KOTH/Oddball/Race flags.
		 * Preserve all existing scenario netgame_flags and only append 'ffsp' markers loaded from [ForgeState]. */
		if (!scen)
			return;
		if (!s_live_nf_buf)
			s_live_nf_buf = (uint8_t *)calloc(FORGE_MAX_NETGAME_FLAGS, 148u);
		if (!s_live_nf_buf)
			return;
		if (scen->netgame_flags.address && scen->netgame_flags.address != s_live_nf_buf)
		{
			s_orig_nf_scen = scen;
			s_orig_nf_addr = (uint8_t *)scen->netgame_flags.address;
			s_orig_nf_count = scen->netgame_flags.count;
		}
		if (s_orig_nf_addr && s_orig_nf_count > 0)
		{
			int orig_n = s_orig_nf_count;
			if (orig_n > FORGE_MAX_NETGAME_FLAGS)
				orig_n = FORGE_MAX_NETGAME_FLAGS;
			for (i = 0; i < orig_n; i++)
			{
				uint8_t const *src_f = s_orig_nf_addr + (size_t)i * 148u;
				int16_t ftype = *(int16_t const *)(src_f + 0x10);
				if (ftype == FORGE_NETGAME_FLAG_FIREFIGHT_SPAWN)
					continue;
				memcpy(s_live_nf_buf + (size_t)out_count * 148u, src_f, 148u);
				out_count++;
			}
		}
		for (i = 0; i < g_forge.live_instance_count && out_count < FORGE_MAX_NETGAME_FLAGS; i++)
		{
			struct forge_live_instance *inst = &g_forge.live_instances[i];
			uint8_t *dst;
			if (!inst->active || inst->group_tag != 'ffsp')
				continue;
			inst->netgame_flag_type = FORGE_NETGAME_FLAG_FIREFIGHT_SPAWN;
			dst = s_live_nf_buf + (size_t)out_count * 148u;
			memset(dst, 0, 148u);
			*(float *)(dst + 0x00) = inst->x;
			*(float *)(dst + 0x04) = inst->y;
			*(float *)(dst + 0x08) = inst->z;
			*(float *)(dst + 0x0C) = inst->yaw;
			*(int16_t *)(dst + 0x10) = FORGE_NETGAME_FLAG_FIREFIGHT_SPAWN;
			*(int16_t *)(dst + 0x12) = inst->team_designator;
			*(int32_t *)(dst + 0x1C) = NONE;
			out_count++;
		}
		scen->netgame_flags.address = s_live_nf_buf;
		scen->netgame_flags.count = out_count;
		return;
	}

	g_forge.edit_state.replace_netgame_flags = 1;
	for (i = 0; i < g_forge.live_instance_count && out_count < FORGE_MAX_NETGAME_FLAGS; i++)
	{
		struct forge_live_instance *inst = &g_forge.live_instances[i];
		struct forge_netgame_flag_entry *nf;
		if (!inst->active || (inst->group_tag != 'tele' && inst->group_tag != 'flag' && inst->group_tag != 'ffsp'))
			continue;

		if (inst->group_tag == 'ffsp')
			inst->netgame_flag_type = FORGE_NETGAME_FLAG_FIREFIGHT_SPAWN;

		if (inst->group_tag == 'flag' && inst->netgame_flag_type == _netgame_flag_ctf_flag)
		{
			inst->team_designator = (inst->team_designator == 1) ? 1 : 0;
			snprintf(inst->tag_path, sizeof(inst->tag_path), "%s",
				inst->team_designator == 1 ? "objective\\ctf_flag_blue" : "objective\\ctf_flag_red");
		}

		nf = &g_forge.edit_state.netgame_flags[out_count];
		memset(nf, 0, sizeof(*nf));
		nf->x = inst->x;
		nf->y = inst->y;
		nf->z = inst->z;
		nf->yaw = inst->yaw;
		nf->type = inst->netgame_flag_type;
		nf->usage_id = inst->team_designator;
		nf->ff_radius = (inst->ff_radius >= 1.5f) ? inst->ff_radius : 6.0f;
		nf->ff_trigger_cond = inst->ff_trigger_cond;
		nf->ff_trigger_action = inst->ff_trigger_action;
		nf->ff_trigger_channel = inst->ff_trigger_channel;
		inst->edit_entry_index = out_count;
		out_count++;
	}
	g_forge.edit_state.netgame_flag_count = out_count;

	if (scen && out_count <= FORGE_MAX_NETGAME_FLAGS)
	{
		/* Reallocate scenario->netgame_flags in memory if needed so newly added teleporters/hills work live */
		if (!s_live_nf_buf)
		{
			s_live_nf_buf = (uint8_t *)calloc(FORGE_MAX_NETGAME_FLAGS, 148u);
		}
		if (scen->netgame_flags.address && scen->netgame_flags.address != s_live_nf_buf)
		{
			s_orig_nf_scen = scen;
			s_orig_nf_addr = (uint8_t *)scen->netgame_flags.address;
			s_orig_nf_count = scen->netgame_flags.count;
		}
		if (s_live_nf_buf)
		{
			memset(s_live_nf_buf, 0, (size_t)out_count * 148u);
			for (i = 0; i < out_count; i++)
			{
				uint8_t *dst = s_live_nf_buf + (size_t)i * 148u;
				*(float *)(dst + 0x00) = g_forge.edit_state.netgame_flags[i].x;
				*(float *)(dst + 0x04) = g_forge.edit_state.netgame_flags[i].y;
				*(float *)(dst + 0x08) = g_forge.edit_state.netgame_flags[i].z;
				*(float *)(dst + 0x0C) = g_forge.edit_state.netgame_flags[i].yaw;
				*(int16_t *)(dst + 0x10) = g_forge.edit_state.netgame_flags[i].type;
				*(int16_t *)(dst + 0x12) = g_forge.edit_state.netgame_flags[i].usage_id;
				*(int32_t *)(dst + 0x1C) = NONE; /* weapon_group.index = NONE */
			}
			/* Also update CTF flag base positions in s_orig_nf_addr if ctf_globals cached a pointer to it */
			if (s_orig_nf_addr && s_orig_nf_count > 0)
			{
				int j;
				for (j = 0; j < s_orig_nf_count; j++)
				{
					uint8_t *orig_f = s_orig_nf_addr + (size_t)j * 148u;
					int16_t otype = *(int16_t const *)(orig_f + 0x10);
					int16_t oteam = *(int16_t const *)(orig_f + 0x12);
					if (otype == _netgame_flag_ctf_flag)
					{
						for (i = 0; i < out_count; i++)
						{
							if (g_forge.edit_state.netgame_flags[i].type == _netgame_flag_ctf_flag &&
								g_forge.edit_state.netgame_flags[i].usage_id == oteam)
							{
								*(float *)(orig_f + 0x00) = g_forge.edit_state.netgame_flags[i].x;
								*(float *)(orig_f + 0x04) = g_forge.edit_state.netgame_flags[i].y;
								*(float *)(orig_f + 0x08) = g_forge.edit_state.netgame_flags[i].z;
								*(float *)(orig_f + 0x0C) = g_forge.edit_state.netgame_flags[i].yaw;
								break;
							}
						}
					}
				}
			}
			scen->netgame_flags.address = s_live_nf_buf;
			scen->netgame_flags.count = out_count;
		}
		if (player_data)
		{
			long p_idx;
			for (p_idx = data_next_index(player_data, NONE); p_idx != NONE; p_idx = data_next_index(player_data, p_idx))
			{
				struct player_datum *pl = player_get(p_idx);
				if (pl && (pl->teleporter_index < 0 || pl->teleporter_index >= out_count))
					pl->teleporter_index = NONE;
			}
		}
	}
}

void forge_sync_instance_extended_props_to_edit_state(int32_t live_idx)
{
	struct forge_live_instance *inst;

	if (live_idx < 0 || live_idx >= g_forge.live_instance_count)
		return;
	inst = &g_forge.live_instances[live_idx];
	if (!inst->active)
		return;

	if (inst->group_tag == 'spwn')
	{
		if (inst->is_default_scenario_object && inst->edit_entry_index < 0)
			inst->edit_entry_index = 0;
		sync_live_player_spawns_to_scenario();
		return;
	}
	if (inst->group_tag == 'tele' || inst->group_tag == 'flag' || inst->group_tag == 'ffsp')
	{
		if (inst->is_default_scenario_object && inst->edit_entry_index < 0)
			inst->edit_entry_index = 0;
		sync_live_netgame_flags_to_scenario();
		return;
	}

	if (inst->is_default_scenario_object)
	{
		forge_ensure_default_object_edit_entry(inst);
		if (inst->edit_entry_index >= 0 &&
			inst->edit_entry_index < (int32_t)g_forge.edit_state.default_edit_count)
		{
			struct forge_default_object_edit *de = &g_forge.edit_state.default_edits[inst->edit_entry_index];
			de->new_x = inst->x;
			de->new_y = inst->y;
			de->new_z = inst->z;
			de->new_yaw = inst->yaw;
			de->new_pitch = inst->pitch;
			de->new_roll = inst->roll;
			de->gametype_flags = inst->gametype_flags;
			de->respawn_timer_sec = inst->respawn_timer_sec;
			de->physics_mode = inst->physics_mode;
			de->group_id = inst->group_id;
			if (inst->scenario_category >= 0 && inst->scenario_block_index >= 0)
			{
				de->scenario_category = inst->scenario_category;
				de->scenario_block_index = inst->scenario_block_index;
			}
		}
	}
	else if (!inst->is_ai_unit)
	{
		if (inst->edit_entry_index >= 0 &&
			inst->edit_entry_index < (int32_t)g_forge.edit_state.placed_object_count)
		{
			struct forge_placed_object_entry *po = &g_forge.edit_state.placed_objects[inst->edit_entry_index];
			po->x = inst->x;
			po->y = inst->y;
			po->z = inst->z;
			po->yaw = inst->yaw;
			po->pitch = inst->pitch;
			po->roll = inst->roll;
			po->team_index = inst->team_designator;
			po->gametype_flags = inst->gametype_flags;
			po->respawn_timer_sec = inst->respawn_timer_sec;
			po->physics_mode = inst->physics_mode;
			po->group_id = inst->group_id;
		}
	}
}

int32_t forge_3d_spawn_object_at_slot(
	int32_t forced_slot,
	uint32_t group_tag,
	char const *tag_path,
	uint8_t source_cache_id,
	float x, float y, float z,
	float yaw, float pitch, float roll,
	int16_t team_designator,
	int broadcast_net)
{
	int32_t live_idx = -1;
	struct forge_live_instance *inst;

	if (!tag_path || !tag_path[0])
		return -1;

	if (forced_slot >= 0 && forced_slot < FORGE_MAX_LIVE_INSTANCES)
	{
		live_idx = forced_slot;
		if (live_idx >= g_forge.live_instance_count)
		{
			int old_cnt = g_forge.live_instance_count;
			memset(&g_forge.live_instances[old_cnt], 0,
				(size_t)(live_idx - old_cnt + 1) * sizeof(g_forge.live_instances[0]));
			g_forge.live_instance_count = live_idx + 1;
		}
	}
	else
	{
		live_idx = allocate_live_instance_slot();
	}
	if (live_idx < 0)
	{
		forge_set_status("Forge Object Budget Reached (%d/%d)!", count_active_live_instances(), FORGE_MAX_LIVE_INSTANCES);
		return -1;
	}

	inst = &g_forge.live_instances[live_idx];
	if (inst->active && inst->object_index != NONE && forge_valid_object_get(inst->object_index))
		object_delete(inst->object_index);
	memset(inst, 0, sizeof(*inst));
	inst->active = 1;
	inst->object_index = NONE;
	inst->actor_index = NONE;
	inst->edit_entry_index = -1;
	inst->group_tag = group_tag;
	inst->source_cache_id = source_cache_id;
	inst->gametype_flags = 0; /* 0 = All Modes */
	inst->physics_mode = _forge_physics_normal;
	inst->group_id = 0;
	inst->spawned_once = 0;
	inst->respawn_timer_sec = 0;
	inst->scenario_category = FORGE_SCEN_CAT_NONE;
	inst->scenario_block_index = -1;
	inst->death_tick = -1;
	inst->cached_def_index = NONE;
	if (game_connection() == _game_connection_network_client && broadcast_net)
		inst->pad_inst |= 0x80u;
	inst->netgame_flag_type = -1;
	inst->team_designator = team_designator;
	inst->x = x;
	inst->y = y;
	inst->z = z;
	inst->yaw = yaw;
	inst->pitch = pitch;
	inst->roll = roll;
	snprintf(inst->tag_path, sizeof(inst->tag_path), "%s", tag_path);

	if (group_tag == 'spwn')
	{
		inst->team_designator = strstr(tag_path, "blue") ? 1 : strstr(tag_path, "ffa") ? 2 : 0;
		inst->netgame_flag_type = (inst->team_designator == 2) ? 13 : 12;
		sync_live_player_spawns_to_scenario();
		forge_set_status("Placed %s Player Spawn at (%.1f, %.1f, %.1f) [R Rotate Arrow / X Change Team]",
			inst->team_designator == 1 ? "Blue Team" : (inst->team_designator == 2 ? "FFA (Yellow)" : "Red Team"),
			x, y, z);
	}
	else if (group_tag == 'ffsp')
	{
		int16_t resolved_td = team_designator;
		if (resolved_td <= 0 && tag_path && strstr(tag_path, "ff_") != NULL)
		{
			int ff_t = 0;
			if (strstr(tag_path, "ff_ai_vehicles")) ff_t = _forge_ff_spawn_ai_and_vehicles;
			else if (strstr(tag_path, "ff_enemy_vehicle")) ff_t = _forge_ff_spawn_enemy_vehicle_only;
			else if (strstr(tag_path, "ff_enemy_ghost")) ff_t = _forge_ff_spawn_enemy_ghost_only;
			else if (strstr(tag_path, "ff_enemy_heavy")) ff_t = _forge_ff_spawn_enemy_heavy_veh;
			else if (strstr(tag_path, "ff_dropship")) ff_t = _forge_ff_spawn_dropship_zone;
			else if (strstr(tag_path, "ff_player_veh")) ff_t = _forge_ff_spawn_player_vehicle;
			else if (strstr(tag_path, "ff_player_spawn")) ff_t = _forge_ff_spawn_player_spawn;
			else if (strstr(tag_path, "ff_ordnance")) ff_t = _forge_ff_spawn_ordnance;
			else if (strstr(tag_path, "ff_koth_hill")) ff_t = _forge_ff_spawn_koth_hill;
			else if (strstr(tag_path, "ff_hvt_boss")) ff_t = _forge_ff_spawn_hvt_boss;
			else if (strstr(tag_path, "ff_generator")) ff_t = _forge_ff_spawn_generator;
			else if (strstr(tag_path, "ff_req_terminal")) ff_t = _forge_ff_spawn_req_terminal;
			else if (strstr(tag_path, "ff_ally_reinforce")) ff_t = _forge_ff_spawn_ally_reinforce;
			else if (strstr(tag_path, "ff_trigger_zone")) ff_t = _forge_ff_spawn_trigger_zone;
			else if (strstr(tag_path, "ff_director_excl")) ff_t = _forge_ff_spawn_director_excl;
			resolved_td = FORGE_FF_PACK_USAGE(ff_t, 0, 0);
		}
		inst->netgame_flag_type = FORGE_NETGAME_FLAG_FIREFIGHT_SPAWN;
		inst->team_designator = (resolved_td >= 0) ? resolved_td : 0;
		if (inst->ff_radius < 1.5f)
			inst->ff_radius = 6.0f;
		sync_live_netgame_flags_to_scenario();
		forge_set_status("Placed FF: %s (Hold+X to configure Type/Radius/Trigger)",
			forge_ff_spawn_type_label(FORGE_FF_UNPACK_TYPE(inst->team_designator)));
	}
	else if (group_tag == 'tele')
	{
		/* _netgame_flag_teleport_from = 6, _netgame_flag_teleport_to = 7 */
		inst->netgame_flag_type = strstr(tag_path, "destination") ? 7 : 6;
		inst->team_designator = (team_designator >= 0 && team_designator < 16) ? team_designator : 0;
		sync_live_netgame_flags_to_scenario();
		forge_set_status("Placed Teleporter %s [Ref #%d] (Press X while holding to change Reference ID)",
			inst->netgame_flag_type == 6 ? "IN (Origin)" : "OUT (Destination)",
			(int)inst->team_designator);
	}
	else if (group_tag == 'flag')
	{
		/* _netgame_flag_ctf_flag = 0, _netgame_flag_oddball_ball_spawn = 2, _netgame_flag_race_track = 3, _netgame_flag_hill_flag = 8 */
		inst->netgame_flag_type =
			strstr(tag_path, "oddball") ? 2 :
			strstr(tag_path, "koth") ? 8 :
			strstr(tag_path, "race") ? 3 : 0;
		if (inst->netgame_flag_type == 0)
		{
			inst->team_designator = strstr(tag_path, "blue") ? 1 : 0;
		}
		else if (inst->netgame_flag_type == 2 && team_designator == 0)
		{
			/* Auto-assign next unused Oddball spawn ID (0..15) so multiple ball spawns each have a valid ID */
			int cand, j, used;
			int16_t chosen_id = 0;
			for (cand = 0; cand < 16; cand++)
			{
				used = 0;
				for (j = 0; j < live_idx; j++)
				{
					if (g_forge.live_instances[j].active &&
						g_forge.live_instances[j].group_tag == 'flag' &&
						g_forge.live_instances[j].netgame_flag_type == 2 &&
						g_forge.live_instances[j].team_designator == cand)
					{
						used = 1;
						break;
					}
				}
				if (!used)
				{
					chosen_id = (int16_t)cand;
					break;
				}
			}
			inst->team_designator = chosen_id;
		}
		else
		{
			inst->team_designator = (team_designator >= 0) ? team_designator : 0;
		}
		sync_live_netgame_flags_to_scenario();
		forge_set_status("Placed Objective '%s' [Ref/Team #%d] at (%.1f, %.1f, %.1f)",
			tag_path, (int)inst->team_designator, x, y, z);
	}
	else if (group_tag == 'actv')
	{
		int32_t spawned_unit = NONE;
		inst->is_ai_unit = 1;
		inst->actor_index = forge_ai_spawn_unit_live(tag_path, x, y, z, yaw, team_designator, &spawned_unit);
		inst->object_index = spawned_unit;
		forge_set_status("Placed AI '%s' at (%.1f, %.1f, %.1f)", tag_path, x, y, z);
		if (broadcast_net && forge_is_multiplayer_session())
		{
			forge_network_send_spawn_ext(
				live_idx,
				group_tag,
				tag_path,
				source_cache_id,
				x, y, z,
				yaw, pitch, roll,
				team_designator,
				inst->object_index,
				NONE);
		}
		return live_idx;
	}
	else
	{
		uint32_t actual_grp = group_tag;
		long def_idx = forge_resolve_engine_tag(group_tag, tag_path, &actual_grp);
		int is_net_obj_type = forge_object_is_network_shared(group_tag);
		int skip_local_obj_new_on_client = (game_connection() == _game_connection_network_client && is_net_obj_type);

		inst->cached_def_index = def_idx;
		if (def_idx != NONE && forge_validate_safe_object_tag(def_idx) && !skip_local_obj_new_on_client)
		{
			inst->object_index = forge_create_configured_engine_object(
				def_idx, group_tag, x, y, z, yaw, pitch, roll);
			if (inst->object_index != NONE)
			{
				struct object_datum *obj = forge_valid_object_get(inst->object_index);
				inst->spawned_once = 1;
				if (obj)
					forge_apply_physics_mode_flags(&obj->object.flags, inst->physics_mode, 0);
			}
		}

		if (g_forge.edit_state.placed_object_count < FORGE_MAX_PLACED_OBJECTS)
		{
			struct forge_placed_object_entry *po = &g_forge.edit_state.placed_objects[g_forge.edit_state.placed_object_count];
			inst->edit_entry_index = g_forge.edit_state.placed_object_count++;
			memset(po, 0, sizeof(*po));
			po->active = 1;
			po->source_cache_id = source_cache_id;
			po->group_tag = group_tag;
			po->gametype_flags = inst->gametype_flags;
			po->team_index = inst->team_designator;
			po->physics_mode = inst->physics_mode;
			po->group_id = inst->group_id;
			po->respawn_timer_sec = inst->respawn_timer_sec;
			po->category = (group_tag == 'vehi') ? _forge_object_vehicle :
				(group_tag == 'weap') ? _forge_object_weapon :
				(group_tag == 'bipd') ? _forge_object_biped :
				(group_tag == 'eqip') ? _forge_object_equipment : _forge_object_scenery;
			snprintf(po->tag_path, sizeof(po->tag_path), "%s", tag_path);
			po->x = x;
			po->y = y;
			po->z = z;
			po->yaw = yaw;
			po->pitch = pitch;
			po->roll = roll;
		}
		forge_set_status("Placed '%s' at (%.1f, %.1f, %.1f)", tag_path, x, y, z);

		if (broadcast_net && forge_is_multiplayer_session())
		{
			forge_network_send_spawn_ext(
				live_idx,
				group_tag,
				tag_path,
				source_cache_id,
				x, y, z,
				yaw, pitch, roll,
				team_designator,
				inst->object_index,
				def_idx);
		}
		return live_idx;
	}

	if (broadcast_net && forge_is_multiplayer_session())
	{
		forge_network_send_spawn_ext(
			live_idx,
			group_tag,
			tag_path,
			source_cache_id,
			x, y, z,
			yaw, pitch, roll,
			inst->team_designator,
			inst->object_index,
			NONE);
	}

	return live_idx;
}

int32_t forge_3d_spawn_object_at(
	uint32_t group_tag,
	char const *tag_path,
	uint8_t source_cache_id,
	float x, float y, float z,
	float yaw, float pitch, float roll,
	int16_t team_designator,
	int broadcast_net)
{
	return forge_3d_spawn_object_at_slot(
		-1,
		group_tag,
		tag_path,
		source_cache_id,
		x, y, z,
		yaw, pitch, roll,
		team_designator,
		broadcast_net);
}

static void forge_eject_all_passengers_from_vehicle(long vehicle_index)
{
	struct object_iterator u_iter;
	struct unit_datum *u;

	if (vehicle_index == NONE)
		return;

	object_iterator_new(&u_iter, _object_mask_unit, 0);
	while ((u = (struct unit_datum *)object_iterator_next(&u_iter)) != NULL)
	{
		long u_idx = u_iter.index;
		if (u_idx == vehicle_index)
			continue;
		if (u->object.parent_object_index == vehicle_index && u->unit.parent_seat_index != NONE)
		{
			unit_exit_seat_end(u_idx);
			SET_FLAG(u->object.flags, _object_at_rest_bit, FALSE);
			object_activate(u_idx);
		}
	}
}

void forge_3d_move_instance_ext(
	int32_t live_idx,
	float x, float y, float z,
	float yaw, float pitch, float roll,
	int is_held,
	int broadcast_net)
{
	struct forge_live_instance *inst;

	if (live_idx < 0 || live_idx >= g_forge.live_instance_count)
		return;
	inst = &g_forge.live_instances[live_idx];
	if (!inst->active)
		return;

	inst->x = x;
	inst->y = y;
	inst->z = z;
	inst->yaw = yaw;
	inst->pitch = pitch;
	inst->roll = roll;

	if (inst->object_index != NONE)
	{
		struct object_datum *obj = forge_valid_object_get(inst->object_index);
		if (obj)
		{
			real_point3d pos;
			real_vector3d fwd, up;
			pos.x = x;
			pos.y = y;
			pos.z = z;
			euler_to_forward_up(yaw, pitch, roll, &fwd, &up);
			if ((obj->object.type == _object_type_weapon ||
				 obj->object.type == _object_type_equipment ||
				 obj->object.type == _object_type_garbage) &&
				obj->definition_index != NONE)
			{
				struct item_definition *idef = item_definition_get(obj->definition_index);
				if (idef)
					idef->item.flags &= ~1UL; /* Clear _item_definition_always_maintains_z_up_bit so pitched/rolled items stay oriented */
			}
			if (obj->object.type == _object_type_vehicle)
			{
				unit_set_enterable_by_player(inst->object_index, TRUE);
				unit_set_controllable(inst->object_index, TRUE);
				if (is_held)
					forge_eject_all_passengers_from_vehicle(inst->object_index);
			}
			SET_FLAG(obj->object.flags, _object_outside_of_map_bit, FALSE);
			forge_apply_physics_mode_flags(&obj->object.flags, inst->physics_mode, is_held);
			if (!is_held && inst->physics_mode == _forge_physics_normal && obj->object.type == _object_type_vehicle)
			{
				/* Placed/released Normal vehicle: wake physics on BOTH Host and Clients so it falls to ground and is immediately drivable! */
				SET_FLAG(obj->object.flags, _object_at_rest_bit, FALSE);
				object_set_position(inst->object_index, &pos, &fwd, &up);
				object_set_automatic_deactivation(inst->object_index, FALSE);
				object_activate(inst->object_index);
				obj->object.translational_velocity.i = 0.0f;
				obj->object.translational_velocity.j = 0.0f;
				obj->object.translational_velocity.k = -0.02f;
				obj->object.angular_velocity.i = 0.0f;
				obj->object.angular_velocity.j = 0.0f;
				obj->object.angular_velocity.k = 0.0f;
			}
			else if (!is_held && inst->physics_mode == _forge_physics_normal &&
				(obj->object.type == _object_type_weapon || obj->object.type == _object_type_equipment))
			{
				/* Placed Normal weapon/equipment drops naturally under gravity unless held or Fixed/Phased */
				SET_FLAG(obj->object.flags, _object_at_rest_bit, FALSE);
				object_set_position(inst->object_index, &pos, &fwd, &up);
				object_set_automatic_deactivation(inst->object_index, FALSE);
				object_activate(inst->object_index);
				obj->object.translational_velocity.i = 0.0f;
				obj->object.translational_velocity.j = 0.0f;
				obj->object.translational_velocity.k = 0.0f;
				obj->object.angular_velocity.i = 0.0f;
				obj->object.angular_velocity.j = 0.0f;
				obj->object.angular_velocity.k = 0.0f;
			}
			else
			{
				SET_FLAG(obj->object.flags, _object_at_rest_bit, TRUE);
				object_set_position(inst->object_index, &pos, &fwd, &up);
				object_set_automatic_deactivation(inst->object_index, FALSE);
				if ((is_held || inst->physics_mode != _forge_physics_normal) &&
					(obj->object.type == _object_type_vehicle ||
					 obj->object.type == _object_type_weapon ||
					 obj->object.type == _object_type_equipment))
				{
					object_deactivate(inst->object_index);
				}
				else
				{
					object_activate(inst->object_index);
				}
				obj->object.translational_velocity.i = 0.0f;
				obj->object.translational_velocity.j = 0.0f;
				obj->object.translational_velocity.k = 0.0f;
				obj->object.angular_velocity.i = 0.0f;
				obj->object.angular_velocity.j = 0.0f;
				obj->object.angular_velocity.k = 0.0f;
			}
		}
		else
		{
			inst->object_index = NONE;
		}
	}

	if (inst->group_tag == 'tele' || inst->group_tag == 'flag' || inst->group_tag == 'ffsp')
	{
		sync_live_netgame_flags_to_scenario();
	}
	else if (inst->group_tag == 'spwn')
	{
		sync_live_player_spawns_to_scenario();
	}
	else if (inst->is_default_scenario_object)
	{
		forge_ensure_default_object_edit_entry(inst);
		if (inst->edit_entry_index >= 0 && inst->edit_entry_index < g_forge.edit_state.default_edit_count)
		{
			struct forge_default_object_edit *de = &g_forge.edit_state.default_edits[inst->edit_entry_index];
			de->new_x = x;
			de->new_y = y;
			de->new_z = z;
			de->new_yaw = yaw;
			de->new_pitch = pitch;
			de->new_roll = roll;
			de->gametype_flags = inst->gametype_flags;
			de->physics_mode = inst->physics_mode;
			de->group_id = inst->group_id;
			de->respawn_timer_sec = inst->respawn_timer_sec;
		}
	}
	else if (!inst->is_ai_unit && inst->edit_entry_index >= 0 &&
		inst->edit_entry_index < g_forge.edit_state.placed_object_count)
	{
		struct forge_placed_object_entry *po = &g_forge.edit_state.placed_objects[inst->edit_entry_index];
		po->x = x;
		po->y = y;
		po->z = z;
		po->yaw = yaw;
		po->pitch = pitch;
		po->roll = roll;
		po->gametype_flags = inst->gametype_flags;
		po->physics_mode = inst->physics_mode;
		po->group_id = inst->group_id;
		po->respawn_timer_sec = inst->respawn_timer_sec;
	}

	if (broadcast_net && forge_is_multiplayer_session())
	{
		forge_network_send_transform_ext(live_idx, inst->object_index, x, y, z, yaw, pitch, roll, is_held ? 1 : 0, 0);
	}
}

void forge_3d_move_instance(
	int32_t live_idx,
	float x, float y, float z,
	float yaw, float pitch, float roll,
	int broadcast_net)
{
	int is_held = (live_idx >= 0 && live_idx == g_forge.grabbed_live_index) ? 1 : 0;
	forge_3d_move_instance_ext(live_idx, x, y, z, yaw, pitch, roll, is_held, broadcast_net);
}

void forge_3d_delete_instance(int32_t live_idx, int broadcast_net)
{
	struct forge_live_instance *inst;
	long old_obj_idx;

	if (live_idx < 0 || live_idx >= g_forge.live_instance_count)
		return;
	inst = &g_forge.live_instances[live_idx];
	if (!inst->active)
		return;

	old_obj_idx = inst->object_index;
	if (inst->object_index != NONE)
	{
		if (forge_valid_object_get(inst->object_index))
			object_delete(inst->object_index);
		inst->object_index = NONE;
	}
	inst->active = 0;

	if (inst->group_tag == 'tele' || inst->group_tag == 'flag' || inst->group_tag == 'ffsp')
	{
		sync_live_netgame_flags_to_scenario();
	}
	else if (inst->group_tag == 'spwn')
	{
		sync_live_player_spawns_to_scenario();
	}
	else if (inst->is_default_scenario_object)
	{
		forge_ensure_default_object_edit_entry(inst);
		if (inst->edit_entry_index >= 0 && inst->edit_entry_index < g_forge.edit_state.default_edit_count)
		{
			g_forge.edit_state.default_edits[inst->edit_entry_index].deleted = 1;
		}
	}
	else if (!inst->is_ai_unit && inst->edit_entry_index >= 0 &&
		inst->edit_entry_index < g_forge.edit_state.placed_object_count)
	{
		g_forge.edit_state.placed_objects[inst->edit_entry_index].active = 0;
		g_forge.edit_state.placed_objects[inst->edit_entry_index].x = -99999.0f;
	}

	forge_set_status("Deleted '%s'", inst->tag_path);

	if (broadcast_net && forge_is_multiplayer_session())
	{
		forge_network_send_delete_ext(live_idx, old_obj_idx);
	}
}

static int get_filtered_catalog_indices_for_cat(enum forge_palette_category cat, int *out_indices, int max_out)
{
	int i, count = 0;
	for (i = 0; i < g_forge.catalog_count && count < max_out; i++)
	{
		if (g_forge.catalog[i].category == (uint8_t)cat &&
			forge_catalog_entry_allowed(&g_forge.catalog[i]))
		{
			if (out_indices)
				out_indices[count] = i;
			count++;
		}
	}
	return count;
}

static int get_filtered_catalog_indices(int *out_indices, int max_out)
{
	return get_filtered_catalog_indices_for_cat(g_forge.current_category, out_indices, max_out);
}

static int s_save_modal_just_opened = 0;

static void update_save_modal_input(void)
{
	static int prev_key[256];
	static int prev_gp_a = 0, prev_gp_b = 0;
	int vk;

	director_inhibit_input(0);
	director_inhibit_facing(0);

	if (s_save_modal_just_opened)
	{
		for (vk = 0; vk < 256; vk++)
			prev_key[vk] = (GetAsyncKeyState(vk) & 0x8000) != 0;
		prev_gp_a = forge_gp_button_down(FORGE_GP_A);
		prev_gp_b = forge_gp_button_down(FORGE_GP_B);
		s_save_modal_just_opened = 0;
		return;
	}

	for (vk = 'A'; vk <= 'Z'; vk++)
	{
		int down = (GetAsyncKeyState(vk) & 0x8000) != 0;
		if (down && !prev_key[vk] && g_forge.save_map_name_len < 48)
		{
			g_forge.save_map_name[g_forge.save_map_name_len++] = (char)(vk - 'A' + 'a');
			g_forge.save_map_name[g_forge.save_map_name_len] = 0;
		}
		prev_key[vk] = down;
	}
	for (vk = '0'; vk <= '9'; vk++)
	{
		int down = (GetAsyncKeyState(vk) & 0x8000) != 0;
		if (down && !prev_key[vk] && g_forge.save_map_name_len < 48)
		{
			g_forge.save_map_name[g_forge.save_map_name_len++] = (char)vk;
			g_forge.save_map_name[g_forge.save_map_name_len] = 0;
		}
		prev_key[vk] = down;
	}
	{
		int minus_down = (GetAsyncKeyState(VK_OEM_MINUS) & 0x8000) != 0;
		if (minus_down && !prev_key[VK_OEM_MINUS] && g_forge.save_map_name_len < 48)
		{
			g_forge.save_map_name[g_forge.save_map_name_len++] = '_';
			g_forge.save_map_name[g_forge.save_map_name_len] = 0;
		}
		prev_key[VK_OEM_MINUS] = minus_down;
	}
	{
		int bk_down = (GetAsyncKeyState(VK_BACK) & 0x8000) != 0;
		if (bk_down && !prev_key[VK_BACK] && g_forge.save_map_name_len > 0)
		{
			g_forge.save_map_name[--g_forge.save_map_name_len] = 0;
		}
		prev_key[VK_BACK] = bk_down;
	}
	{
		int esc_down = (GetAsyncKeyState(VK_ESCAPE) & 0x8000) != 0;
		int gp_b_down = forge_gp_button_down(FORGE_GP_B);
		if ((esc_down && !prev_key[VK_ESCAPE]) || (gp_b_down && !prev_gp_b))
		{
			g_forge.active_modal = _forge_modal_none;
			prev_key[VK_ESCAPE] = esc_down;
			prev_gp_b = gp_b_down;
			return;
		}
		prev_key[VK_ESCAPE] = esc_down;
		prev_gp_b = gp_b_down;
	}
	{
		int ent_down = (GetAsyncKeyState(VK_RETURN) & 0x8000) != 0;
		int gp_a_down = forge_gp_button_down(FORGE_GP_A);
		if ((ent_down && !prev_key[VK_RETURN]) || (gp_a_down && !prev_gp_a))
		{
			forge_ui_save_copy_as(g_forge.save_map_name);
			g_forge.active_modal = _forge_modal_none;
		}
		prev_key[VK_RETURN] = ent_down;
		prev_gp_a = gp_a_down;
	}
}

static int find_valid_bsp_spawn_point(real_point3d *out_pos, float *out_yaw)
{
	struct scenario *scen = global_scenario_try_and_get();
	long i;

	if (!scen)
		return 0;

	/* Scenario player starting locations inside active BSP */
	for (i = 0; i < scen->players.count; i++)
	{
		struct encounter_player_starting_location *loc = TAG_BLOCK_GET_ELEMENT(
			&scen->players, i, struct encounter_player_starting_location);
		real_point3d test_pt = loc->position;
		test_pt.z += 0.3f;
		if (scenario_leaf_index_from_point(&test_pt) != NONE)
		{
			*out_pos = loc->position;
			*out_yaw = loc->facing;
			return 1;
		}
	}

	/* Scenario cutscene flags inside active BSP (fallback when start BSP has no player spawn) */
	for (i = 0; i < scen->cutscene_flags.count; i++)
	{
		struct scenario_cutscene_flag *flg = TAG_BLOCK_GET_ELEMENT(
			&scen->cutscene_flags, i, struct scenario_cutscene_flag);
		real_point3d test_pt = flg->position;
		test_pt.z += 0.3f;
		if (scenario_leaf_index_from_point(&test_pt) != NONE)
		{
			*out_pos = flg->position;
			*out_yaw = flg->facing.yaw;
			return 1;
		}
	}

	/* Any placed object inside active BSP */
	{
		struct object_iterator iter;
		struct object_datum *obj;
		object_iterator_new(&iter, (unsigned long)-1, 0);
		while ((obj = object_iterator_next(&iter)) != NULL)
		{
			real_point3d test_pt = obj->object.position;
			test_pt.z += 0.5f;
			if (scenario_leaf_index_from_point(&test_pt) != NONE)
			{
				*out_pos = test_pt;
				*out_yaw = 0.0f;
				return 1;
			}
		}
	}

	/* Fallback to first player starting location even if leaf test failed */
	if (scen->players.count > 0)
	{
		struct encounter_player_starting_location *loc = TAG_BLOCK_GET_ELEMENT(
			&scen->players, 0, struct encounter_player_starting_location);
		*out_pos = loc->position;
		*out_yaw = loc->facing;
		return 1;
	}
	return 0;
}

static void forge_init_map_scenario_entities(void)
{
	struct scenario *scen = global_scenario_try_and_get();
	long i;

	if (!scen)
		return;

	if (scen == s_orig_sp_scen && s_orig_sp_addr && scen->players.address == s_live_sp_buf)
	{
		scen->players.address = s_orig_sp_addr;
		scen->players.count = s_orig_sp_count;
	}
	else
	{
		s_orig_sp_scen = scen;
		s_orig_sp_addr = scen->players.address;
		s_orig_sp_count = scen->players.count;
	}

	if (scen == s_orig_nf_scen && s_orig_nf_addr && scen->netgame_flags.address == s_live_nf_buf)
	{
		scen->netgame_flags.address = s_orig_nf_addr;
		scen->netgame_flags.count = s_orig_nf_count;
	}
	else
	{
		s_orig_nf_scen = scen;
		s_orig_nf_addr = (uint8_t *)scen->netgame_flags.address;
		s_orig_nf_count = scen->netgame_flags.count;
	}

	/* Load scenario player starting locations as colored ground-circle + arrow instances */
	for (i = 0; i < scen->players.count && g_forge.live_instance_count < FORGE_MAX_LIVE_INSTANCES; i++)
	{
		struct player_starting_location *loc = TAG_BLOCK_GET_ELEMENT(
			&scen->players, i, struct player_starting_location);
		struct forge_live_instance *inst;
		int16_t t0 = loc->game_types[0];
		int16_t t1 = loc->game_types[1];
		int16_t t2 = loc->game_types[2];
		int16_t t3 = loc->game_types[3];
		int16_t team_desig;
		char const *label_path;

		if (t0 == 13 /* _game_engine_all_non_team (FFA) */ ||
			(t0 == 0 && t1 == 0 && t2 == 0 && t3 == 0) ||
			(loc->team_index < 0 || loc->team_index >= 2))
		{
			team_desig = 2; /* FFA Spawn - Yellow */
			label_path = "spawn\\player_ffa";
		}
		else if (loc->team_index == 1)
		{
			team_desig = 1; /* Blue Team Spawn - Blue */
			label_path = "spawn\\player_blue";
		}
		else
		{
			team_desig = 0; /* Red Team Spawn - Red */
			label_path = "spawn\\player_red";
		}

		inst = &g_forge.live_instances[g_forge.live_instance_count++];
		memset(inst, 0, sizeof(*inst));
		inst->active = 1;
		inst->group_tag = 'spwn';
		inst->source_cache_id = 0;
		inst->is_default_scenario_object = 1;
		inst->pad_inst = (uint8_t)(loc->structure_bsp_reference_index >= 0 ? loc->structure_bsp_reference_index : 0);
		inst->edit_entry_index = -1;
		inst->netgame_flag_type = t0;
		inst->team_designator = team_desig;
		inst->gametype_flags = 0x0FFFu;
		inst->orig_spawn_types[0] = t0;
		inst->orig_spawn_types[1] = t1;
		inst->orig_spawn_types[2] = t2;
		inst->orig_spawn_types[3] = t3;
		inst->orig_spawn_team = loc->team_index;
		inst->orig_team_designator = team_desig;
		inst->orig_gametype_flags = inst->gametype_flags;
		inst->has_orig_spawn_data = 1;
		snprintf(inst->tag_path, sizeof(inst->tag_path), "%s", label_path);
		inst->orig_x = loc->position.x;
		inst->orig_y = loc->position.y;
		inst->orig_z = loc->position.z;
		inst->x = loc->position.x;
		inst->y = loc->position.y;
		inst->z = loc->position.z;
		inst->yaw = loc->facing;
		inst->object_index = NONE;
	}
	sync_live_player_spawns_to_scenario();

	/* Load scenario netgame_flags so teleporters, hills, oddballs, flags, and race nodes are editable */
	for (i = 0; i < scen->netgame_flags.count && g_forge.live_instance_count < FORGE_MAX_LIVE_INSTANCES; i++)
	{
		struct scenario_netgame_flag *flg = TAG_BLOCK_GET_ELEMENT(
			&scen->netgame_flags, i, struct scenario_netgame_flag);
		struct forge_live_instance *inst;
		char const *label_path = NULL;
		uint32_t grp = 'flag';

		if (flg->type == _netgame_flag_teleporter_source)
		{
			grp = 'tele';
			label_path = "teleporter\\origin";
		}
		else if (flg->type == _netgame_flag_teleporter_target)
		{
			grp = 'tele';
			label_path = "teleporter\\destination";
		}
		else if (flg->type == _netgame_flag_hill)
		{
			grp = 'flag';
			label_path = "objective\\koth_hill";
		}
		else if (flg->type == _netgame_flag_oddball_ball_spawn)
		{
			grp = 'flag';
			label_path = "objective\\oddball_spawn";
		}
		else if (flg->type == _netgame_flag_ctf_flag)
		{
			grp = 'flag';
			label_path = (flg->team_index == 1) ? "objective\\ctf_flag_blue" : "objective\\ctf_flag_red";
		}
		else if (flg->type == _netgame_flag_ctf_vehicle)
		{
			grp = 'flag';
			label_path = (flg->team_index == 1) ? "objective\\ctf_vehicle_blue" : "objective\\ctf_vehicle_red";
		}
		else if (flg->type == _netgame_flag_race_track)
		{
			grp = 'flag';
			label_path = "objective\\race_track";
		}
		else if (flg->type == _netgame_flag_race_vehicle)
		{
			grp = 'flag';
			label_path = "objective\\race_vehicle";
		}
		else if (flg->type == FORGE_NETGAME_FLAG_FIREFIGHT_SPAWN)
		{
			grp = 'ffsp';
			label_path = "spawn\\firefight_spawn";
		}
		else
		{
			grp = 'flag';
			label_path = "objective\\netgame_flag";
		}

		inst = &g_forge.live_instances[g_forge.live_instance_count++];
		memset(inst, 0, sizeof(*inst));
		inst->active = 1;
		inst->group_tag = grp;
		inst->source_cache_id = 0;
		inst->is_default_scenario_object = 1;
		inst->edit_entry_index = -1;
		inst->netgame_flag_type = flg->type;
		inst->team_designator = flg->team_index;
		inst->gametype_flags = 0x0FFFu;
		snprintf(inst->tag_path, sizeof(inst->tag_path), "%s", label_path);
		inst->orig_x = flg->position.x;
		inst->orig_y = flg->position.y;
		inst->orig_z = flg->position.z;
		inst->x = flg->position.x;
		inst->y = flg->position.y;
		inst->z = flg->position.z;
		inst->yaw = flg->facing;
		inst->object_index = NONE;
	}
	sync_live_netgame_flags_to_scenario();

	/* Deterministically register all default in-map scenery, machines, controls, and light fixtures
	 * at map load so Host and Client build identical live_idx tables before any objects are grabbed or spawned! */
	{
		struct object_iterator obj_iter;
		struct object_datum *dobj;
		unsigned long default_mask = _object_mask_scenery | _object_mask_machine |
									 _object_mask_control | _object_mask_light_fixture;
		object_iterator_new(&obj_iter, default_mask, 0);
		while ((dobj = object_iterator_next(&obj_iter)) != NULL)
		{
			if (dobj->object.parent_object_index != NONE)
				continue;
			adopt_default_scenario_object(obj_iter.index);
		}
	}

	/* In Single Player (!game_engine_running()), force netgame_equipment and MP vehicles to spawn. */
	if (g_forge_session_enabled && !game_engine_running())
	{
		for (i = 0; i < scen->netgame_equipment.count; i++)
		{
			struct scenario_netgame_equipment *eq = TAG_BLOCK_GET_ELEMENT(
				&scen->netgame_equipment, i, struct scenario_netgame_equipment);
			long item_def_idx = NONE;

			if (eq->item_collection.index != NONE)
			{
				uint8_t const *itmc = (uint8_t const *)tag_get('itmc', eq->item_collection.index);
				if (itmc)
				{
					int32_t perm_count = *(int32_t const *)(itmc + 0x00);
					uint8_t const *perms = *(uint8_t const *const *)(itmc + 0x04);
					if (perm_count > 0 && perms)
					{
						/* item_permutation is 84 bytes; item tag_reference is at +0x24 (index at +0x30) */
						item_def_idx = *(int32_t const *)(perms + 0x30);
					}
				}
			}

			if (item_def_idx != NONE)
			{
				struct object_placement_data pdata;
				long oidx;
				object_placement_data_new(&pdata, item_def_idx, NONE);
				pdata.position = eq->position;
				pdata.position.z += 0.08f;
				euler_to_forward_up(eq->facing, 0.0f, 0.0f, &pdata.forward, &pdata.up);
				oidx = object_new(&pdata);
				if (oidx != NONE)
				{
					object_set_automatic_deactivation(oidx, FALSE);
					object_activate(oidx);
				}
			}
		}

		/* Also ensure all scenario vehicles are spawned if the single-player game skipped any MP-flagged ones */
		for (i = 0; i < scen->vehicles.count; i++)
		{
			struct scenario_placeholder_datum *sv = TAG_BLOCK_GET_ELEMENT(
				&scen->vehicles, i, struct scenario_placeholder_datum);
			if (sv->object.palette_entry_index >= 0 && sv->object.palette_entry_index < scen->vehicle_palette.count)
			{
				struct scenario_object_palette_entry *pal = TAG_BLOCK_GET_ELEMENT(
					&scen->vehicle_palette, sv->object.palette_entry_index, struct scenario_object_palette_entry);
				if (pal->reference.index != NONE)
				{
					/* Check if a vehicle already exists within 1.5 world units of this scenario spawn */
					struct object_iterator viter;
					struct object_datum *vobj;
					int already_spawned = 0;
					object_iterator_new(&viter, _object_mask_vehicle, 0);
					while ((vobj = object_iterator_next(&viter)) != NULL)
					{
						float dx = vobj->object.position.x - sv->object.position.x;
						float dy = vobj->object.position.y - sv->object.position.y;
						float dz = vobj->object.position.z - sv->object.position.z;
						if (dx * dx + dy * dy + dz * dz < 2.25f)
						{
							already_spawned = 1;
							break;
						}
					}
					if (!already_spawned)
					{
						struct object_placement_data pdata;
						long v_idx;
						object_placement_data_new(&pdata, pal->reference.index, NONE);
						pdata.position = sv->object.position;
						pdata.position.z += 0.12f;
						euler_to_forward_up(sv->object.rotation.yaw, sv->object.rotation.pitch, sv->object.rotation.roll, &pdata.forward, &pdata.up);
						v_idx = object_new(&pdata);
						if (v_idx != NONE)
						{
							object_set_automatic_deactivation(v_idx, FALSE);
							object_activate(v_idx);
						}
					}
				}
			}
		}
	}
}

static int count_active_instances_for_catalog_entry(struct forge_catalog_entry const *ce)
{
	int i, count = 0;
	if (!ce || !ce->tag_path[0])
		return 0;
	for (i = 0; i < g_forge.live_instance_count; i++)
	{
		if (g_forge.live_instances[i].active &&
			g_forge.live_instances[i].group_tag == ce->group_tag &&
			_stricmp(g_forge.live_instances[i].tag_path, ce->tag_path) == 0)
		{
			count++;
		}
	}
	return count;
}

static void format_clean_uppercase_item_name(char const *display_name, char *out_buf, size_t out_sz)
{
	char const *p = display_name ? display_name : "";
	size_t i = 0;
	if (!out_buf || out_sz == 0)
		return;
	/* Preserve "[c] " custom .ocetags badge and "[MAP] " local map badge while stripping generic "[WEAP] ", "[VEHI] ", etc. */
	if (_strnicmp(p, "[c]", 3) == 0)
	{
		p += 3;
		while (*p == ' ')
			p++;
		if (out_sz >= 5)
		{
			out_buf[0] = '[';
			out_buf[1] = 'C';
			out_buf[2] = ']';
			out_buf[3] = ' ';
			i = 4;
		}
	}
	else if (_strnicmp(p, "[map]", 5) == 0)
	{
		p += 5;
		while (*p == ' ')
			p++;
		if (out_sz >= 7)
		{
			out_buf[0] = '[';
			out_buf[1] = 'M';
			out_buf[2] = 'A';
			out_buf[3] = 'P';
			out_buf[4] = ']';
			out_buf[5] = ' ';
			i = 6;
		}
	}
	else if (p[0] == '[')
	{
		char const *rb = strchr(p, ']');
		if (rb)
		{
			p = rb + 1;
			while (*p == ' ')
				p++;
		}
	}
	while (*p && i + 1 < out_sz)
	{
		char ch = *p++;
		if (ch >= 'a' && ch <= 'z')
			ch = (char)(ch - 'a' + 'A');
		out_buf[i++] = ch;
	}
	out_buf[i] = '\0';
}

static char const *gametype_flags_label(uint16_t flags)
{
	if (flags == 0x0001u) return "CTF Only";
	if (flags == 0x0002u) return "Slayer Only";
	if (flags == 0x0004u) return "Oddball Only";
	if (flags == 0x0008u) return "King of the Hill";
	if (flags == 0x0010u) return "Race Only";
	return "All Modes (Default)";
}

static uint16_t cycle_gametype_flags(uint16_t flags, int dir)
{
	static uint16_t const modes[6] = { 0x0FFFu, 0x0001u, 0x0002u, 0x0004u, 0x0008u, 0x0010u };
	int i, cur = 0;
	for (i = 0; i < 6; i++)
	{
		if (modes[i] == flags)
		{
			cur = i;
			break;
		}
	}
	cur = (cur + 6 + dir) % 6;
	return modes[cur];
}

static void forge_sync_live_instance_from_engine_object(struct forge_live_instance *inst)
{
	struct object_datum *obj;
	real_vector3d efwd, eup;
	float df, du;

	if (!inst || inst->object_index == NONE)
		return;
	obj = forge_valid_object_get(inst->object_index);
	if (!obj)
		return;
	inst->x = obj->object.position.x;
	inst->y = obj->object.position.y;
	inst->z = obj->object.position.z;
	euler_to_forward_up(inst->yaw, inst->pitch, inst->roll, &efwd, &eup);
	df = (efwd.i - obj->object.forward.i) * (efwd.i - obj->object.forward.i) +
		(efwd.j - obj->object.forward.j) * (efwd.j - obj->object.forward.j) +
		(efwd.k - obj->object.forward.k) * (efwd.k - obj->object.forward.k);
	du = (eup.i - obj->object.up.i) * (eup.i - obj->object.up.i) +
		(eup.j - obj->object.up.j) * (eup.j - obj->object.up.j) +
		(eup.k - obj->object.up.k) * (eup.k - obj->object.up.k);
	if (df > 0.0004f || du > 0.0004f)
		forward_up_to_euler(&obj->object.forward, &obj->object.up, &inst->yaw, &inst->pitch, &inst->roll);
}

static void forge_weld_clear_followers(void)
{
	s_weld_follower_count = 0;
}

static int forge_weld_count_group_members(uint8_t gid)
{
	int i, cnt = 0;
	if (gid == 0 || gid > FORGE_MAX_WELD_GROUPS)
		return 0;
	for (i = 0; i < g_forge.live_instance_count; i++)
	{
		if (g_forge.live_instances[i].active && g_forge.live_instances[i].group_id == gid)
			cnt++;
	}
	return cnt;
}

static uint8_t forge_weld_find_unused_group_id(uint8_t fallback_gid)
{
	uint8_t cand;
	for (cand = 1; cand <= FORGE_MAX_WELD_GROUPS; cand++)
	{
		if (forge_weld_count_group_members(cand) == 0)
			return cand;
	}
	return (fallback_gid >= 1 && fallback_gid <= FORGE_MAX_WELD_GROUPS) ? fallback_gid : 1;
}

static void forge_weld_capture_followers(int32_t pivot_live_idx)
{
	struct forge_live_instance *piv;
	real_vector3d pf, pu, pl;
	int i;

	s_weld_follower_count = 0;
	if (pivot_live_idx < 0 || pivot_live_idx >= g_forge.live_instance_count)
		return;
	piv = &g_forge.live_instances[pivot_live_idx];
	if (!piv->active || piv->group_id == 0 || piv->group_id > FORGE_MAX_WELD_GROUPS)
		return;

	euler_to_forward_up(piv->yaw, piv->pitch, piv->roll, &pf, &pu);
	pl.i = pu.j * pf.k - pu.k * pf.j;
	pl.j = pu.k * pf.i - pu.i * pf.k;
	pl.k = pu.i * pf.j - pu.j * pf.i;

	for (i = 0; i < g_forge.live_instance_count && s_weld_follower_count < FORGE_MAX_WELD_FOLLOWERS; i++)
	{
		struct forge_live_instance *ch;
		struct forge_weld_follower_state *wf;
		struct object_datum *cobj;
		real_vector3d cf, cu;
		float dx, dy, dz;

		if (i == pivot_live_idx)
			continue;
		ch = &g_forge.live_instances[i];
		if (!ch->active || ch->group_id != piv->group_id)
			continue;

		forge_sync_live_instance_from_engine_object(ch);
		cobj = forge_valid_object_get(ch->object_index);
		if (cobj && cobj->object.type == _object_type_vehicle)
			forge_eject_all_passengers_from_vehicle(ch->object_index);

		euler_to_forward_up(ch->yaw, ch->pitch, ch->roll, &cf, &cu);
		dx = ch->x - piv->x;
		dy = ch->y - piv->y;
		dz = ch->z - piv->z;

		wf = &s_weld_followers[s_weld_follower_count++];
		wf->live_idx = i;
		wf->orig_x = ch->x;
		wf->orig_y = ch->y;
		wf->orig_z = ch->z;
		wf->orig_yaw = ch->yaw;
		wf->orig_pitch = ch->pitch;
		wf->orig_roll = ch->roll;

		wf->rel_pos_f = dx * pf.i + dy * pf.j + dz * pf.k;
		wf->rel_pos_l = dx * pl.i + dy * pl.j + dz * pl.k;
		wf->rel_pos_u = dx * pu.i + dy * pu.j + dz * pu.k;

		wf->rel_fwd_f = cf.i * pf.i + cf.j * pf.j + cf.k * pf.k;
		wf->rel_fwd_l = cf.i * pl.i + cf.j * pl.j + cf.k * pl.k;
		wf->rel_fwd_u = cf.i * pu.i + cf.j * pu.j + cf.k * pu.k;

		wf->rel_up_f = cu.i * pf.i + cu.j * pf.j + cu.k * pf.k;
		wf->rel_up_l = cu.i * pl.i + cu.j * pl.j + cu.k * pl.k;
		wf->rel_up_u = cu.i * pu.i + cu.j * pu.j + cu.k * pu.k;
	}
}

static void forge_weld_update_followers(
	int32_t pivot_live_idx,
	int is_held,
	int broadcast_net,
	int force_immediate_net)
{
	struct forge_live_instance const *piv;
	real_vector3d pf, pu, pl;
	unsigned long now_ms;
	int send_net_now = 0;
	int w;

	if (s_weld_follower_count <= 0 ||
		pivot_live_idx < 0 || pivot_live_idx >= g_forge.live_instance_count)
		return;
	piv = &g_forge.live_instances[pivot_live_idx];
	if (!piv->active)
		return;

	euler_to_forward_up(piv->yaw, piv->pitch, piv->roll, &pf, &pu);
	pl.i = pu.j * pf.k - pu.k * pf.j;
	pl.j = pu.k * pf.i - pu.i * pf.k;
	pl.k = pu.i * pf.j - pu.j * pf.i;

	if (broadcast_net && forge_is_multiplayer_session())
	{
		now_ms = system_milliseconds();
		if (force_immediate_net || !is_held || (now_ms - s_last_weld_net_send_ms >= 100u))
		{
			send_net_now = 1;
			s_last_weld_net_send_ms = now_ms;
		}
	}

	for (w = 0; w < s_weld_follower_count; w++)
	{
		struct forge_weld_follower_state const *wf = &s_weld_followers[w];
		struct forge_live_instance *ch;
		real_vector3d nfwd, nup;
		float nx, ny, nz, nyaw, npitch, nroll;

		if (wf->live_idx < 0 || wf->live_idx >= g_forge.live_instance_count)
			continue;
		ch = &g_forge.live_instances[wf->live_idx];
		if (!ch->active)
			continue;

		nx = piv->x + wf->rel_pos_f * pf.i + wf->rel_pos_l * pl.i + wf->rel_pos_u * pu.i;
		ny = piv->y + wf->rel_pos_f * pf.j + wf->rel_pos_l * pl.j + wf->rel_pos_u * pu.j;
		nz = piv->z + wf->rel_pos_f * pf.k + wf->rel_pos_l * pl.k + wf->rel_pos_u * pu.k;

		nfwd.i = wf->rel_fwd_f * pf.i + wf->rel_fwd_l * pl.i + wf->rel_fwd_u * pu.i;
		nfwd.j = wf->rel_fwd_f * pf.j + wf->rel_fwd_l * pl.j + wf->rel_fwd_u * pu.j;
		nfwd.k = wf->rel_fwd_f * pf.k + wf->rel_fwd_l * pl.k + wf->rel_fwd_u * pu.k;

		nup.i = wf->rel_up_f * pf.i + wf->rel_up_l * pl.i + wf->rel_up_u * pu.i;
		nup.j = wf->rel_up_f * pf.j + wf->rel_up_l * pl.j + wf->rel_up_u * pu.j;
		nup.k = wf->rel_up_f * pf.k + wf->rel_up_l * pl.k + wf->rel_up_u * pu.k;

		forward_up_to_euler(&nfwd, &nup, &nyaw, &npitch, &nroll);
		if (ch->group_tag == 'spwn' || ch->group_tag == 'tele' || ch->group_tag == 'flag' || ch->group_tag == 'ffsp')
		{
			npitch = 0.0f;
			nroll = 0.0f;
		}

		forge_3d_move_instance_ext(wf->live_idx, nx, ny, nz, nyaw, npitch, nroll, is_held, 0);
		if (send_net_now)
		{
			forge_network_send_transform_ext(
				wf->live_idx, ch->object_index,
				nx, ny, nz, nyaw, npitch, nroll,
				is_held ? 1 : 0, 1);
		}
	}
}

static void forge_weld_restore_followers_orig(void)
{
	int w;
	int send_net = forge_is_multiplayer_session();
	for (w = 0; w < s_weld_follower_count; w++)
	{
		struct forge_weld_follower_state const *wf = &s_weld_followers[w];
		if (wf->live_idx >= 0 && wf->live_idx < g_forge.live_instance_count &&
			g_forge.live_instances[wf->live_idx].active)
		{
			struct forge_live_instance *ch = &g_forge.live_instances[wf->live_idx];
			forge_3d_move_instance_ext(
				wf->live_idx,
				wf->orig_x, wf->orig_y, wf->orig_z,
				wf->orig_yaw, wf->orig_pitch, wf->orig_roll,
				0, 0);
			if (send_net)
			{
				forge_network_send_transform_ext(
					wf->live_idx, ch->object_index,
					wf->orig_x, wf->orig_y, wf->orig_z,
					wf->orig_yaw, wf->orig_pitch, wf->orig_roll,
					0, 1);
			}
		}
	}
	s_weld_follower_count = 0;
}

#define FORGE_UNDO_MAX_RECORDS 128

enum forge_undo_op_type
{
	_undo_op_spawn = 1,
	_undo_op_delete = 2,
	_undo_op_transform = 3,
	_undo_op_props = 4
};

struct forge_undo_record
{
	uint32_t tx_id;
	uint8_t op_type;
	uint8_t pad[3];
	int32_t slot_idx;
	struct forge_live_instance before_snap;
	struct forge_live_instance after_snap;
};

static struct forge_undo_record s_undo_records[FORGE_UNDO_MAX_RECORDS];
static int s_undo_count = 0;
static int s_undo_top = 0;
static uint32_t s_undo_next_tx = 1;

void forge_undo_clear(void)
{
	s_undo_count = 0;
	s_undo_top = 0;
	s_undo_next_tx = 1;
	s_weld_follower_count = 0;
}

static uint32_t forge_undo_begin_tx(void)
{
	uint32_t id = s_undo_next_tx++;
	if (s_undo_next_tx == 0)
		s_undo_next_tx = 1;
	return id;
}

static void forge_undo_push_record(
	uint32_t tx_id,
	uint8_t op_type,
	int32_t slot_idx,
	struct forge_live_instance const *before_s,
	struct forge_live_instance const *after_s)
{
	struct forge_undo_record *rec;

	if (slot_idx < 0 || slot_idx >= FORGE_MAX_LIVE_INSTANCES)
		return;

	if (s_undo_top < s_undo_count)
		s_undo_count = s_undo_top;

	if (s_undo_count >= FORGE_UNDO_MAX_RECORDS)
	{
		uint32_t drop_tx = s_undo_records[0].tx_id;
		int drop_n = 1;
		while (drop_n < s_undo_count && s_undo_records[drop_n].tx_id == drop_tx)
			drop_n++;
		if (drop_n < s_undo_count)
		{
			memmove(&s_undo_records[0], &s_undo_records[drop_n],
				(size_t)(s_undo_count - drop_n) * sizeof(struct forge_undo_record));
		}
		s_undo_count -= drop_n;
		s_undo_top = s_undo_count;
	}

	rec = &s_undo_records[s_undo_count++];
	s_undo_top = s_undo_count;
	memset(rec, 0, sizeof(*rec));
	rec->tx_id = tx_id;
	rec->op_type = op_type;
	rec->slot_idx = slot_idx;
	if (before_s)
		rec->before_snap = *before_s;
	if (after_s)
		rec->after_snap = *after_s;
}

static void forge_copy_extended_props_between_instances(
	struct forge_live_instance *dst,
	struct forge_live_instance const *src)
{
	if (!dst || !src)
		return;
	dst->gametype_flags = src->gametype_flags;
	dst->team_designator = src->team_designator;
	if (src->netgame_flag_type >= 0)
		dst->netgame_flag_type = src->netgame_flag_type;
	dst->physics_mode = src->physics_mode;
	dst->group_id = src->group_id;
	dst->respawn_timer_sec = src->respawn_timer_sec;
	dst->ff_radius = src->ff_radius;
	dst->ff_trigger_cond = src->ff_trigger_cond;
	dst->ff_trigger_action = src->ff_trigger_action;
	dst->ff_trigger_channel = src->ff_trigger_channel;
}

static void forge_apply_props_and_transform_snapshot(
	int32_t slot_idx,
	struct forge_live_instance const *snap)
{
	struct forge_live_instance *inst;

	if (!snap || slot_idx < 0 || slot_idx >= g_forge.live_instance_count)
		return;
	inst = &g_forge.live_instances[slot_idx];
	if (!inst->active)
		return;

	forge_copy_extended_props_between_instances(inst, snap);
	inst->death_tick = -1;
	forge_3d_move_instance_ext(
		slot_idx,
		snap->x, snap->y, snap->z,
		snap->yaw, snap->pitch, snap->roll,
		0, 0);
	if (inst->physics_mode == _forge_physics_normal && inst->object_index != NONE)
	{
		struct object_datum *uobj;
		forge_item_unbury(inst->object_index);
		uobj = forge_valid_object_get(inst->object_index);
		if (uobj)
			inst->z = uobj->object.position.z;
	}
	forge_sync_instance_extended_props_to_edit_state(slot_idx);
	if (forge_is_multiplayer_session())
	{
		forge_network_send_transform_ext(
			slot_idx, inst->object_index,
			inst->x, inst->y, inst->z,
			inst->yaw, inst->pitch, inst->roll,
			0, 1);
		forge_network_send_object_props(slot_idx);
	}
}

static void forge_restore_snapshot_at_slot(
	int32_t slot_idx,
	struct forge_live_instance const *snap)
{
	struct forge_live_instance *inst;

	if (!snap || slot_idx < 0 || slot_idx >= FORGE_MAX_LIVE_INSTANCES)
		return;

	if (snap->is_default_scenario_object &&
		snap->group_tag != 'spwn' &&
		snap->group_tag != 'tele' &&
		snap->group_tag != 'flag' &&
		snap->group_tag != 'ffsp' &&
		snap->edit_entry_index >= 0 &&
		snap->edit_entry_index < (int32_t)g_forge.edit_state.default_edit_count)
	{
		uint32_t actual_grp = snap->group_tag;
		long def_idx = forge_resolve_engine_tag(snap->group_tag, snap->tag_path, &actual_grp);
		int is_net_obj_type = forge_object_is_network_shared(snap->group_tag) ||
			forge_object_is_network_shared(actual_grp);
		if (slot_idx >= g_forge.live_instance_count)
		{
			memset(&g_forge.live_instances[g_forge.live_instance_count], 0,
				(size_t)(slot_idx - g_forge.live_instance_count + 1) * sizeof(struct forge_live_instance));
			g_forge.live_instance_count = slot_idx + 1;
		}
		inst = &g_forge.live_instances[slot_idx];
		if (inst->active && inst->object_index != NONE && forge_valid_object_get(inst->object_index))
			object_delete(inst->object_index);
		*inst = *snap;
		inst->active = 1;
		inst->object_index = NONE;
		inst->death_tick = -1;
		inst->spawned_once = 0;
		g_forge.edit_state.default_edits[inst->edit_entry_index].deleted = 0;
		if (def_idx != NONE && !(game_connection() == _game_connection_network_client && is_net_obj_type))
		{
			inst->object_index = forge_create_configured_engine_object(
				def_idx, inst->group_tag,
				inst->x, inst->y, inst->z,
				inst->yaw, inst->pitch, inst->roll);
			if (inst->object_index != NONE)
				inst->spawned_once = 1;
		}
		forge_3d_move_instance_ext(
			slot_idx, inst->x, inst->y, inst->z, inst->yaw, inst->pitch, inst->roll, 0, 0);
		forge_sync_instance_extended_props_to_edit_state(slot_idx);
		if (forge_is_multiplayer_session())
		{
			forge_network_send_spawn_ext(
				slot_idx, inst->group_tag, inst->tag_path, inst->source_cache_id,
				inst->x, inst->y, inst->z, inst->yaw, inst->pitch, inst->roll,
				inst->team_designator, inst->object_index, def_idx);
			forge_network_send_object_props(slot_idx);
		}
		return;
	}

	forge_3d_spawn_object_at_slot(
		slot_idx,
		snap->group_tag,
		snap->tag_path,
		snap->source_cache_id,
		snap->x, snap->y, snap->z,
		snap->yaw, snap->pitch, snap->roll,
		snap->team_designator,
		1);
	if (slot_idx < g_forge.live_instance_count && g_forge.live_instances[slot_idx].active)
	{
		inst = &g_forge.live_instances[slot_idx];
		if (snap->is_default_scenario_object)
		{
			inst->is_default_scenario_object = 1;
			inst->orig_x = snap->orig_x;
			inst->orig_y = snap->orig_y;
			inst->orig_z = snap->orig_z;
		}
		if (snap->has_orig_spawn_data)
		{
			int ti;
			inst->has_orig_spawn_data = 1;
			for (ti = 0; ti < 4; ti++)
				inst->orig_spawn_types[ti] = snap->orig_spawn_types[ti];
			inst->orig_spawn_team = snap->orig_spawn_team;
			inst->orig_team_designator = snap->orig_team_designator;
			inst->orig_gametype_flags = snap->orig_gametype_flags;
			inst->pad_inst = (uint8_t)(snap->pad_inst & 0x7Fu);
		}
		forge_apply_props_and_transform_snapshot(slot_idx, snap);
	}
}

static void forge_undo_step(void)
{
	uint32_t target_tx;
	int steps = 0;

	if (s_undo_top <= 0)
	{
		forge_set_status("Nothing to Undo");
		return;
	}

	target_tx = s_undo_records[s_undo_top - 1].tx_id;
	while (s_undo_top > 0 && s_undo_records[s_undo_top - 1].tx_id == target_tx)
	{
		struct forge_undo_record const *rec = &s_undo_records[--s_undo_top];
		switch (rec->op_type)
		{
			case _undo_op_spawn:
				forge_3d_delete_instance(rec->slot_idx, 1);
				break;
			case _undo_op_delete:
				forge_restore_snapshot_at_slot(rec->slot_idx, &rec->before_snap);
				break;
			case _undo_op_transform:
			case _undo_op_props:
				forge_apply_props_and_transform_snapshot(rec->slot_idx, &rec->before_snap);
				break;
			default:
				break;
		}
		steps++;
	}
	forge_server_mark_dirty();
	forge_set_status("Undo (%d item%s)", steps, steps == 1 ? "" : "s");
}

static void forge_redo_step(void)
{
	uint32_t target_tx;
	int steps = 0;

	if (s_undo_top >= s_undo_count)
	{
		forge_set_status("Nothing to Redo");
		return;
	}

	target_tx = s_undo_records[s_undo_top].tx_id;
	while (s_undo_top < s_undo_count && s_undo_records[s_undo_top].tx_id == target_tx)
	{
		struct forge_undo_record const *rec = &s_undo_records[s_undo_top++];
		switch (rec->op_type)
		{
			case _undo_op_spawn:
				forge_restore_snapshot_at_slot(rec->slot_idx, &rec->after_snap);
				break;
			case _undo_op_delete:
				forge_3d_delete_instance(rec->slot_idx, 1);
				break;
			case _undo_op_transform:
			case _undo_op_props:
				forge_apply_props_and_transform_snapshot(rec->slot_idx, &rec->after_snap);
				break;
			default:
				break;
		}
		steps++;
	}
	forge_server_mark_dirty();
	forge_set_status("Redo (%d item%s)", steps, steps == 1 ? "" : "s");
}

static void forge_prepare_delete_snapshot(int32_t slot_idx, struct forge_live_instance *out_snap)
{
	struct forge_live_instance *inst;
	if (!out_snap || slot_idx < 0 || slot_idx >= g_forge.live_instance_count)
		return;
	inst = &g_forge.live_instances[slot_idx];
	if (inst->is_default_scenario_object &&
		inst->group_tag != 'spwn' &&
		inst->group_tag != 'tele' &&
		inst->group_tag != 'flag' &&
		inst->group_tag != 'ffsp')
	{
		forge_ensure_default_object_edit_entry(inst);
	}
	*out_snap = *inst;
}

static void forge_delete_instance_or_weld_group_with_undo(int32_t target_idx, int record_undo)
{
	struct forge_live_instance *inst;
	uint8_t gid;
	uint32_t tx_id = 0;

	if (target_idx < 0 || target_idx >= g_forge.live_instance_count)
		return;
	inst = &g_forge.live_instances[target_idx];
	if (!inst->active)
		return;

	gid = inst->group_id;
	if (record_undo)
		tx_id = forge_undo_begin_tx();

	if (gid >= 1 && gid <= FORGE_MAX_WELD_GROUPS)
	{
		int i, del_cnt = 0;
		for (i = 0; i < g_forge.live_instance_count; i++)
		{
			if (g_forge.live_instances[i].active && g_forge.live_instances[i].group_id == gid)
			{
				if (record_undo)
				{
					struct forge_live_instance snap;
					forge_prepare_delete_snapshot(i, &snap);
					if (i == g_forge.grabbed_live_index && !g_forge.grabbed_is_new_spawn)
					{
						snap.x = g_forge.grabbed_orig_x;
						snap.y = g_forge.grabbed_orig_y;
						snap.z = g_forge.grabbed_orig_z;
						snap.yaw = g_forge.grabbed_orig_yaw;
						snap.pitch = g_forge.grabbed_orig_pitch;
						snap.roll = g_forge.grabbed_orig_roll;
					}
					else if (s_weld_follower_count > 0)
					{
						int w;
						for (w = 0; w < s_weld_follower_count; w++)
						{
							if (s_weld_followers[w].live_idx == i)
							{
								snap.x = s_weld_followers[w].orig_x;
								snap.y = s_weld_followers[w].orig_y;
								snap.z = s_weld_followers[w].orig_z;
								snap.yaw = s_weld_followers[w].orig_yaw;
								snap.pitch = s_weld_followers[w].orig_pitch;
								snap.roll = s_weld_followers[w].orig_roll;
								break;
							}
						}
					}
					forge_undo_push_record(tx_id, _undo_op_delete, i, &snap, NULL);
				}
				forge_3d_delete_instance(i, 1);
				del_cnt++;
			}
		}
		forge_set_status("Deleted Group %d (%d items)", (int)gid, del_cnt);
	}
	else
	{
		if (record_undo)
		{
			struct forge_live_instance snap;
			forge_prepare_delete_snapshot(target_idx, &snap);
			if (target_idx == g_forge.grabbed_live_index && !g_forge.grabbed_is_new_spawn)
			{
				snap.x = g_forge.grabbed_orig_x;
				snap.y = g_forge.grabbed_orig_y;
				snap.z = g_forge.grabbed_orig_z;
				snap.yaw = g_forge.grabbed_orig_yaw;
				snap.pitch = g_forge.grabbed_orig_pitch;
				snap.roll = g_forge.grabbed_orig_roll;
			}
			forge_undo_push_record(tx_id, _undo_op_delete, target_idx, &snap, NULL);
		}
		forge_3d_delete_instance(target_idx, 1);
	}
	forge_server_mark_dirty();
	recast_halo_notify_forge_dirty();
}

static void forge_delete_held_item_or_group(void)
{
	int record_undo = !g_forge.grabbed_is_new_spawn;

	if (g_forge.koth_group_placing)
	{
		int k;
		uint32_t tx_id = record_undo ? forge_undo_begin_tx() : 0;
		for (k = 0; k < 10; k++)
		{
			int32_t nidx = g_forge.koth_group_live_indices[k];
			if (nidx >= 0 && nidx < g_forge.live_instance_count && g_forge.live_instances[nidx].active)
			{
				if (record_undo)
				{
					struct forge_live_instance snap;
					forge_prepare_delete_snapshot(nidx, &snap);
					forge_undo_push_record(tx_id, _undo_op_delete, nidx, &snap, NULL);
				}
				forge_3d_delete_instance(nidx, 1);
			}
		}
		g_forge.koth_group_placing = 0;
		forge_server_mark_dirty();
	}
	else if (g_forge.grabbed_live_index >= 0 && g_forge.grabbed_live_index < g_forge.live_instance_count)
	{
		forge_delete_instance_or_weld_group_with_undo(g_forge.grabbed_live_index, record_undo);
	}
	forge_weld_clear_followers();
	g_forge.grabbed_live_index = -1;
	g_forge.grabbed_object_index = NONE;
	g_forge.grabbed_is_new_spawn = 0;
	g_forge.nudge_mode_active = 0;
	recast_halo_notify_forge_dirty();
}

static int32_t s_props_target_live_idx = -1;

static int32_t forge_get_active_props_live_index(void)
{
	if (g_forge.grabbed_live_index >= 0 &&
		g_forge.grabbed_live_index < g_forge.live_instance_count &&
		g_forge.live_instances[g_forge.grabbed_live_index].active)
	{
		return g_forge.grabbed_live_index;
	}
	if (s_props_target_live_idx >= 0 &&
		s_props_target_live_idx < g_forge.live_instance_count &&
		g_forge.live_instances[s_props_target_live_idx].active)
	{
		return s_props_target_live_idx;
	}
	return -1;
}

static boolean forge_collision_test_vector(
	unsigned long flags,
	real_point3d const *point,
	real_vector3d const *vector,
	long ignore_object_index,
	struct collision_result *collision);

static int forge_has_line_of_sight_to_point(float tx, float ty, float tz, long target_obj_idx)
{
	real_point3d orig;
	real_vector3d vec;
	struct collision_result coll;
	unsigned long cflags = FLAG(_collision_test_structure_bit) |
						   FLAG(_collision_test_front_facing_surfaces_bit);
	float dx = tx - g_forge.cam_x;
	float dy = ty - g_forge.cam_y;
	float dz = tz - g_forge.cam_z;
	float total_d2 = dx * dx + dy * dy + dz * dz;

	if (total_d2 < 0.04f)
		return 1;

	orig.x = g_forge.cam_x;
	orig.y = g_forge.cam_y;
	orig.z = g_forge.cam_z;
	vec.i = dx;
	vec.j = dy;
	vec.k = dz;
	memset(&coll, 0, sizeof(coll));
	if (forge_collision_test_vector(cflags, &orig, &vec, target_obj_idx, &coll))
	{
		float hx = coll.point.x - tx;
		float hy = coll.point.y - ty;
		float hz = coll.point.z - tz;
		float hit_dx = coll.point.x - g_forge.cam_x;
		float hit_dy = coll.point.y - g_forge.cam_y;
		float hit_dz = coll.point.z - g_forge.cam_z;
		if ((hit_dx * hit_dx + hit_dy * hit_dy + hit_dz * hit_dz) < total_d2 * 0.92f &&
			(hx * hx + hy * hy + hz * hz) > 0.1225f)
		{
			return 0;
		}
	}
	return 1;
}

static int32_t forge_pick_aimed_live_instance(real_vector3d const *fwd)
{
	int i, best = -1;
	real_vector3d local_fwd, local_up;

	if (g_forge.hovered_live_index >= 0 &&
		g_forge.hovered_live_index < g_forge.live_instance_count &&
		g_forge.live_instances[g_forge.hovered_live_index].active)
	{
		return g_forge.hovered_live_index;
	}
	if (g_forge.hovered_object_index != NONE)
	{
		best = adopt_default_scenario_object(g_forge.hovered_object_index);
		if (best >= 0)
			return best;
	}
	if (!fwd)
	{
		euler_to_forward_up(g_forge.cam_yaw, g_forge.cam_pitch, g_forge.cam_roll, &local_fwd, &local_up);
		fwd = &local_fwd;
	}
	if (fwd)
	{
		float best_ray_perp = 0.45f;
		for (i = 0; i < g_forge.live_instance_count; i++)
		{
			struct forge_live_instance const *inst = &g_forge.live_instances[i];
			float vx, vy, vz, dist_along, px, py, pz, perp_d2;
			if (!inst->active)
				continue;
			vx = inst->x - g_forge.cam_x;
			vy = inst->y - g_forge.cam_y;
			vz = (inst->z + 0.15f) - g_forge.cam_z;
			if (vx * vx + vy * vy + vz * vz > 400.0f)
				continue;
			dist_along = vx * fwd->i + vy * fwd->j + vz * fwd->k;
			if (dist_along > 0.4f && dist_along <= 20.0f)
			{
				px = vx - fwd->i * dist_along;
				py = vy - fwd->j * dist_along;
				pz = vz - fwd->k * dist_along;
				perp_d2 = px * px + py * py + pz * pz;
				if (perp_d2 < best_ray_perp &&
					forge_has_line_of_sight_to_point(inst->x, inst->y, inst->z + 0.15f, inst->object_index))
				{
					best_ray_perp = perp_d2;
					best = i;
				}
			}
		}
	}
	return best;
}

int forge_has_held_item_to_cancel(void)
{
	return (g_forge_session_enabled &&
			g_forge.mode == _forge_mode_3d_monitor &&
			(g_forge.active_modal != _forge_modal_none ||
			 (g_forge.grabbed_live_index >= 0 &&
			  g_forge.grabbed_live_index < g_forge.live_instance_count &&
			  g_forge.live_instances[g_forge.grabbed_live_index].active)));
}

void forge_cancel_or_release_held_item(void)
{
	if (g_forge.grabbed_live_index >= 0 && g_forge.grabbed_live_index < g_forge.live_instance_count)
	{
		if (g_forge.grabbed_is_new_spawn)
		{
			forge_delete_held_item_or_group();
			forge_set_status("Cancelled Item Spawn");
			return;
		}
		else
		{
			int32_t restore_live = g_forge.grabbed_live_index;
			long restore_obj = g_forge.grabbed_object_index;
			g_forge.grabbed_live_index = -1;
			g_forge.grabbed_object_index = NONE;
			g_forge.nudge_mode_active = 0;
			forge_3d_move_instance_ext(
				restore_live,
				g_forge.grabbed_orig_x,
				g_forge.grabbed_orig_y,
				g_forge.grabbed_orig_z,
				g_forge.grabbed_orig_yaw,
				g_forge.grabbed_orig_pitch,
				g_forge.grabbed_orig_roll,
				0,
				0);
			forge_network_send_transform_ext(
				restore_live,
				restore_obj,
				g_forge.grabbed_orig_x,
				g_forge.grabbed_orig_y,
				g_forge.grabbed_orig_z,
				g_forge.grabbed_orig_yaw,
				g_forge.grabbed_orig_pitch,
				g_forge.grabbed_orig_roll,
				0,
				1);
			if (s_weld_follower_count > 0)
				forge_weld_restore_followers_orig();
			forge_set_status("Restored Item Position");
		}
	}
	forge_weld_clear_followers();
	g_forge.grabbed_live_index = -1;
	g_forge.grabbed_object_index = NONE;
	g_forge.grabbed_is_new_spawn = 0;
	g_forge.koth_group_placing = 0;
	g_forge.nudge_mode_active = 0;
}

static void forge_drop_or_place_held_item(void)
{
	int32_t released_live_idx = g_forge.grabbed_live_index;
	int was_new_spawn = g_forge.grabbed_is_new_spawn;
	struct forge_live_instance *released;
	uint32_t tx_id;

	if (released_live_idx < 0 || released_live_idx >= g_forge.live_instance_count)
		return;
	released = &g_forge.live_instances[released_live_idx];
	g_forge.grabbed_live_index = -1;
	g_forge.grabbed_object_index = NONE;
	g_forge.grabbed_is_new_spawn = 0;
	g_forge.nudge_mode_active = 0;

	forge_3d_move_instance_ext(
		released_live_idx,
		released->x,
		released->y,
		released->z,
		released->yaw,
		released->pitch,
		released->roll,
		0,
		0);
	if (!g_forge.koth_group_placing && released->group_tag == 'vehi')
	{
		float radius = 1.8f;
		struct object_datum const *robj = (released->object_index != NONE) ? forge_valid_object_get(released->object_index) : NULL;
		if (robj && robj->object.bounding_sphere_radius > 0.1f)
			radius = robj->object.bounding_sphere_radius;
		forge_damp_nearby_vehicle_impulses(released->x, released->y, released->z, radius, released->object_index);
	}
	if (!g_forge.koth_group_placing &&
		released->physics_mode == _forge_physics_normal &&
		released->object_index != NONE)
	{
		struct object_datum *uobj;
		forge_item_unbury(released->object_index);
		uobj = forge_valid_object_get(released->object_index);
		if (uobj)
			released->z = uobj->object.position.z;
		forge_sync_instance_extended_props_to_edit_state(released_live_idx);
	}

	tx_id = forge_undo_begin_tx();

	if (g_forge.koth_group_placing)
	{
		int k;
		for (k = 0; k < 10; k++)
		{
			int32_t nidx = g_forge.koth_group_live_indices[k];
			if (nidx >= 0 && nidx < g_forge.live_instance_count && g_forge.live_instances[nidx].active)
			{
				struct forge_live_instance const *ni = &g_forge.live_instances[nidx];
				forge_3d_move_instance_ext(nidx, ni->x, ni->y, ni->z, ni->yaw, ni->pitch, ni->roll, 0, 0);
				forge_network_send_transform_ext(nidx, ni->object_index, ni->x, ni->y, ni->z, ni->yaw, ni->pitch, ni->roll, 0, 1);
				if (was_new_spawn)
					forge_undo_push_record(tx_id, _undo_op_spawn, nidx, NULL, ni);
			}
		}
		forge_set_status("Placed KOTH Hill #%d", g_forge.koth_group_hill_id);
		g_forge.koth_group_placing = 0;
		forge_weld_clear_followers();
	}
	else
	{
		forge_network_send_transform_ext(
			released_live_idx,
			released->object_index,
			released->x,
			released->y,
			released->z,
			released->yaw,
			released->pitch,
			released->roll,
			0,
			1);

		if (was_new_spawn)
		{
			forge_undo_push_record(tx_id, _undo_op_spawn, released_live_idx, NULL, released);
		}
		else
		{
			struct forge_live_instance before_piv = *released;
			before_piv.x = g_forge.grabbed_orig_x;
			before_piv.y = g_forge.grabbed_orig_y;
			before_piv.z = g_forge.grabbed_orig_z;
			before_piv.yaw = g_forge.grabbed_orig_yaw;
			before_piv.pitch = g_forge.grabbed_orig_pitch;
			before_piv.roll = g_forge.grabbed_orig_roll;
			forge_undo_push_record(tx_id, _undo_op_transform, released_live_idx, &before_piv, released);
		}

		if (s_weld_follower_count > 0)
		{
			int w;
			forge_weld_update_followers(released_live_idx, 0, 1, 1);
			for (w = 0; w < s_weld_follower_count; w++)
			{
				int32_t fli = s_weld_followers[w].live_idx;
				if (fli >= 0 && fli < g_forge.live_instance_count && g_forge.live_instances[fli].active)
				{
					struct forge_live_instance const *fi = &g_forge.live_instances[fli];
					if (was_new_spawn)
					{
						forge_undo_push_record(tx_id, _undo_op_spawn, fli, NULL, fi);
					}
					else
					{
						struct forge_live_instance before_f = *fi;
						before_f.x = s_weld_followers[w].orig_x;
						before_f.y = s_weld_followers[w].orig_y;
						before_f.z = s_weld_followers[w].orig_z;
						before_f.yaw = s_weld_followers[w].orig_yaw;
						before_f.pitch = s_weld_followers[w].orig_pitch;
						before_f.roll = s_weld_followers[w].orig_roll;
						forge_undo_push_record(tx_id, _undo_op_transform, fli, &before_f, fi);
					}
				}
			}
			forge_set_status("Placed Group %d (%d items)", (int)released->group_id, s_weld_follower_count + 1);
			forge_weld_clear_followers();
		}
		else
		{
			forge_set_status("Placed '%s'", released->tag_path);
		}
	}
	forge_server_mark_dirty();
	recast_halo_notify_forge_dirty();
}

void forge_clear_all_stock_objects(void)
{
	long to_delete[1024];
	int to_delete_count = 0;
	int removed = 0;
	int i;
	struct object_iterator iter;
	struct object_datum *dobj;

	if (g_forge.grabbed_live_index >= 0)
		forge_drop_or_place_held_item();
	forge_weld_clear_followers();
	forge_undo_clear();

	for (i = 0; i < g_forge.live_instance_count; i++)
	{
		struct forge_live_instance const *inst = &g_forge.live_instances[i];
		if (!inst->active || !inst->is_default_scenario_object)
			continue;
		if (inst->group_tag == 'spwn' || inst->group_tag == 'tele' || inst->group_tag == 'flag' || inst->group_tag == 'ffsp')
			continue;
		forge_3d_delete_instance(i, 1);
		removed++;
	}

	object_iterator_new(&iter,
		_object_mask_scenery | _object_mask_vehicle | _object_mask_item | _object_mask_device,
		0);
	while ((dobj = object_iterator_next(&iter)) != NULL)
	{
		int is_user_forge = 0;
		if (dobj->object.parent_object_index != NONE)
			continue;
		for (i = 0; i < g_forge.live_instance_count; i++)
		{
			if (g_forge.live_instances[i].active &&
				g_forge.live_instances[i].object_index == iter.index &&
				!g_forge.live_instances[i].is_default_scenario_object)
			{
				is_user_forge = 1;
				break;
			}
		}
		if (!is_user_forge && to_delete_count < 1024)
			to_delete[to_delete_count++] = iter.index;
	}

	for (i = 0; i < to_delete_count; i++)
	{
		if (forge_valid_object_get(to_delete[i]))
		{
			object_delete(to_delete[i]);
			removed++;
		}
	}

	g_forge.edit_state.clear_stock_objects = 1;
	g_forge.clear_stock_confirm_pending = 0;
	forge_server_mark_dirty();
	forge_set_status("Canvas Mode: %d stock objects cleared", removed);
}

static real_point3d s_last_valid_spartan_pos = { 0.0f, 0.0f, 0.0f };
static int s_has_valid_spartan_pos = 0;

/* Computes a guaranteed-safe Spartan feet position from the Monitor camera position:
 * 1. Pushes horizontally clear of any walls within Spartan cylinder radius (0.38u).
 * 2. Pushes below any low ceiling within 0.25u above eye level.
 * 3. Raycasts down 0.75u: if a floor is closer than 0.75u, places Spartan feet 0.06u ABOVE the floor
 *    (never cam_z - 0.65f underneath the floor!).
 * 4. Verifies BSP leaf validity and falls back to the last known valid Spartan position if needed. */
static void forge_compute_safe_spartan_stand_pos(float cam_x, float cam_y, float cam_z, real_point3d *out_pos)
{
	unsigned long both_flags = FLAG(_collision_test_structure_bit) |
							   FLAG(_collision_test_front_facing_surfaces_bit) |
							   FLAG(_collision_test_back_facing_surfaces_bit);
	real_point3d eye_pt, stand_pt;
	struct collision_result coll, vcoll;
	real_vector3d ray_vec, step_vec;
	int k;

	eye_pt.x = cam_x;
	eye_pt.y = cam_y;
	eye_pt.z = cam_z;

	/* Ensure eye_pt starts inside a valid BSP leaf */
	if (scenario_leaf_index_from_point(&eye_pt) == NONE)
	{
		static float const s_SavedOffsets[18][3] = {
			{ 0.0f, 0.0f, 0.30f }, { 0.0f, 0.0f, -0.30f },
			{ 0.30f, 0.0f, 0.0f }, { -0.30f, 0.0f, 0.0f },
			{ 0.0f, 0.30f, 0.0f }, { 0.0f, -0.30f, 0.0f },
			{ 0.0f, 0.0f, 0.65f }, { 0.0f, 0.0f, -0.65f },
			{ 0.60f, 0.0f, 0.20f }, { -0.60f, 0.0f, 0.20f },
			{ 0.0f, 0.60f, 0.20f }, { 0.0f, -0.60f, 0.20f },
			{ 1.00f, 0.0f, 0.35f }, { -1.00f, 0.0f, 0.35f },
			{ 0.0f, 1.00f, 0.35f }, { 0.0f, -1.00f, 0.35f },
			{ 0.0f, 0.0f, 1.20f }, { 0.0f, 0.0f, -1.20f }
		};
		for (k = 0; k < 18; k++)
		{
			real_point3d probe;
			probe.x = cam_x + s_SavedOffsets[k][0];
			probe.y = cam_y + s_SavedOffsets[k][1];
			probe.z = cam_z + s_SavedOffsets[k][2];
			if (scenario_leaf_index_from_point(&probe) != NONE)
			{
				eye_pt = probe;
				break;
			}
		}
		if (scenario_leaf_index_from_point(&eye_pt) == NONE && s_has_valid_spartan_pos)
		{
			*out_pos = s_last_valid_spartan_pos;
			return;
		}
	}

	/* Push horizontally clear of nearby walls within Spartan cylinder radius (0.38u) */
	for (k = 0; k < 8; k++)
	{
		float ang = (float)k * 0.785398163f;
		float wall_pad = 0.38f;
		ray_vec.i = (float)cos((double)ang) * wall_pad;
		ray_vec.j = (float)sin((double)ang) * wall_pad;
		ray_vec.k = 0.0f;
		memset(&coll, 0, sizeof(coll));
		if (collision_test_vector(both_flags, &eye_pt, &ray_vec, NONE, &coll))
		{
			float d = coll.t * wall_pad;
			if (d < wall_pad)
			{
				float push = (wall_pad - d) + 0.02f;
				real_point3d cand = eye_pt;
				cand.x += coll.plane.n.i * push;
				cand.y += coll.plane.n.j * push;
				step_vec.i = cand.x - eye_pt.x;
				step_vec.j = cand.y - eye_pt.y;
				step_vec.k = 0.0f;
				memset(&vcoll, 0, sizeof(vcoll));
				if (!collision_test_vector(both_flags, &eye_pt, &step_vec, NONE, &vcoll) &&
					scenario_leaf_index_from_point(&cand) != NONE)
				{
					eye_pt = cand;
				}
			}
		}
	}

	/* Push below low ceiling directly above eye_pt */
	ray_vec.i = 0.0f;
	ray_vec.j = 0.0f;
	ray_vec.k = 0.28f;
	memset(&coll, 0, sizeof(coll));
	if (collision_test_vector(both_flags, &eye_pt, &ray_vec, NONE, &coll))
	{
		float d = coll.t * 0.28f;
		if (d < 0.25f)
		{
			real_point3d cand = eye_pt;
			cand.z -= (0.25f - d);
			step_vec.i = 0.0f;
			step_vec.j = 0.0f;
			step_vec.k = cand.z - eye_pt.z;
			memset(&vcoll, 0, sizeof(vcoll));
			if (!collision_test_vector(both_flags, &eye_pt, &step_vec, NONE, &vcoll) &&
				scenario_leaf_index_from_point(&cand) != NONE)
			{
				eye_pt = cand;
			}
		}
	}

	/* Raycast down to find the floor so Spartan feet stay above floor geometry */
	ray_vec.i = 0.0f;
	ray_vec.j = 0.0f;
	ray_vec.k = -0.75f;
	memset(&coll, 0, sizeof(coll));
	if (collision_test_vector(both_flags, &eye_pt, &ray_vec, NONE, &coll))
	{
		stand_pt.x = eye_pt.x;
		stand_pt.y = eye_pt.y;
		stand_pt.z = coll.point.z + 0.06f;
	}
	else
	{
		stand_pt.x = eye_pt.x;
		stand_pt.y = eye_pt.y;
		stand_pt.z = eye_pt.z - 0.65f;
	}

	/* Verify eye_pt -> stand_pt stays inside a valid BSP leaf */
	step_vec.i = stand_pt.x - eye_pt.x;
	step_vec.j = stand_pt.y - eye_pt.y;
	step_vec.k = stand_pt.z - eye_pt.z;
	memset(&vcoll, 0, sizeof(vcoll));
	if (collision_test_vector(both_flags, &eye_pt, &step_vec, NONE, &vcoll) ||
		scenario_leaf_index_from_point(&stand_pt) == NONE)
	{
		stand_pt = eye_pt;
	}

	if (scenario_leaf_index_from_point(&stand_pt) != NONE)
	{
		s_last_valid_spartan_pos = stand_pt;
		s_has_valid_spartan_pos = 1;
		*out_pos = stand_pt;
	}
	else if (s_has_valid_spartan_pos)
	{
		*out_pos = s_last_valid_spartan_pos;
	}
	else
	{
		*out_pos = stand_pt;
	}
}

void forge_apply_host_player_monitor_state(
	int player_abs_idx,
	int is_monitor,
	float x, float y, float z,
	float yaw, float pitch)
{
	long p_idx;
	int was_monitor;

	if (player_abs_idx < 0 || player_abs_idx >= 128)
		return;

	was_monitor = g_forge.player_is_monitor[player_abs_idx];
	g_forge.player_is_monitor[player_abs_idx] = (uint8_t)(is_monitor ? 1 : 0);
	g_forge.player_has_monitor_pos[player_abs_idx] = (uint8_t)(is_monitor ? 1 : 0);
	g_forge.player_monitor_pos[player_abs_idx][0] = x;
	g_forge.player_monitor_pos[player_abs_idx][1] = y;
	g_forge.player_monitor_pos[player_abs_idx][2] = z;
	g_forge.player_monitor_yaw[player_abs_idx] = yaw;
	g_forge.player_monitor_pitch[player_abs_idx] = pitch;

	if (!is_monitor)
	{
		g_forge.player_has_render_pos[player_abs_idx] = 0;
	}
	else if (!g_forge.player_has_render_pos[player_abs_idx] || !was_monitor)
	{
		g_forge.player_has_render_pos[player_abs_idx] = 1;
		g_forge.player_monitor_render_pos[player_abs_idx][0] = x;
		g_forge.player_monitor_render_pos[player_abs_idx][1] = y;
		g_forge.player_monitor_render_pos[player_abs_idx][2] = z;
		g_forge.player_monitor_render_yaw[player_abs_idx] = yaw;
		g_forge.player_monitor_render_pitch[player_abs_idx] = pitch;
	}
	else
	{
		float dx = x - g_forge.player_monitor_render_pos[player_abs_idx][0];
		float dy = y - g_forge.player_monitor_render_pos[player_abs_idx][1];
		float dz = z - g_forge.player_monitor_render_pos[player_abs_idx][2];
		if (dx * dx + dy * dy + dz * dz > 36.0f)
		{
			g_forge.player_monitor_render_pos[player_abs_idx][0] = x;
			g_forge.player_monitor_render_pos[player_abs_idx][1] = y;
			g_forge.player_monitor_render_pos[player_abs_idx][2] = z;
			g_forge.player_monitor_render_yaw[player_abs_idx] = yaw;
			g_forge.player_monitor_render_pitch[player_abs_idx] = pitch;
		}
	}

	if (!player_data)
		return;

	for (p_idx = data_next_index(player_data, NONE); p_idx != NONE; p_idx = data_next_index(player_data, p_idx))
	{
		if ((int)DATUM_INDEX_TO_ABSOLUTE_INDEX(p_idx) == player_abs_idx)
		{
			struct player_datum *pl = player_get(p_idx);
			if (pl && pl->unit_index != NONE)
			{
				struct unit_datum *u_chk = (struct unit_datum *)object_try_and_get_and_verify_type(pl->unit_index, _object_mask_unit);
				if (is_monitor && u_chk && (u_chk->object.parent_object_index != NONE || u_chk->unit.parent_seat_index != NONE))
				{
					/* A player seated inside a vehicle cannot switch into Monitor Mode */
					g_forge.player_is_monitor[player_abs_idx] = 0;
					g_forge.player_has_monitor_pos[player_abs_idx] = 0;
					g_forge.player_has_render_pos[player_abs_idx] = 0;
					forge_hide_spartan_linked_attachments_and_children(pl->unit_index, 0);
					return;
				}
				forge_hide_spartan_linked_attachments_and_children(pl->unit_index, is_monitor ? 1 : 0);
				if (player_abs_idx != forge_get_local_player_abs_index())
				{
					struct unit_datum *u = (struct unit_datum *)object_try_and_get_and_verify_type(pl->unit_index, _object_mask_unit);
					if (u)
					{
						real_point3d u_pos;
						real_vector3d m_fwd, m_up, h_fwd, h_up;
						euler_to_forward_up(yaw, pitch, 0.0f, &m_fwd, &m_up);
						euler_to_forward_up(yaw, 0.0f, 0.0f, &h_fwd, &h_up);
						if (is_monitor)
						{
							u_pos.x = x;
							u_pos.y = y;
							u_pos.z = z - 0.65f;
							if (scenario_leaf_index_from_point(&u_pos) == NONE)
								forge_compute_safe_spartan_stand_pos(x, y, z, &u_pos);
							SET_FLAG(u->object.flags, _object_no_collisions_bit, TRUE);
							SET_FLAG(u->object.flags, _object_at_rest_bit, TRUE);
							SET_FLAG(u->object.damage_flags, _object_cannot_take_damage_bit, TRUE);
							SET_FLAG(u->object.damage_flags, _object_shield_depleted_bit, FALSE);
							u->object.body_vitality = 1.0f;
							u->object.shield_vitality = 1.0f;
							object_set_automatic_deactivation(pl->unit_index, FALSE);
							if (scenario_leaf_index_from_point(&u_pos) != NONE)
								object_set_position(pl->unit_index, &u_pos, &h_fwd, &h_up);
							else
							{
								u->object.position = u_pos;
								u->object.forward = h_fwd;
								u->object.up = h_up;
							}
						}
						else
						{
							forge_compute_safe_spartan_stand_pos(x, y, z, &u_pos);
							SET_FLAG(u->object.flags, _object_no_collisions_bit, FALSE);
							SET_FLAG(u->object.flags, _object_at_rest_bit, FALSE);
							SET_FLAG(u->object.damage_flags, _object_cannot_take_damage_bit, FALSE);
							if (scenario_leaf_index_from_point(&u_pos) != NONE)
								object_set_position(pl->unit_index, &u_pos, &h_fwd, &h_up);
							else
							{
								u->object.position = u_pos;
								u->object.forward = h_fwd;
								u->object.up = h_up;
							}
							object_activate(pl->unit_index);
						}
						u->unit.desired_facing_vector = is_monitor ? m_fwd : h_fwd;
						u->unit.desired_aiming_vector = is_monitor ? m_fwd : h_fwd;
						u->unit.aiming_vector = is_monitor ? m_fwd : h_fwd;
						u->unit.desired_looking_vector = is_monitor ? m_fwd : h_fwd;
						u->unit.looking_vector = is_monitor ? m_fwd : h_fwd;
						u->object.translational_velocity.i = 0.0f;
						u->object.translational_velocity.j = 0.0f;
						u->object.translational_velocity.k = 0.0f;
						u->object.angular_velocity.i = 0.0f;
						u->object.angular_velocity.j = 0.0f;
						u->object.angular_velocity.k = 0.0f;
					}
				}
			}
			break;
		}
	}
}

static void forge_monitor_enforce_wall_clearance(real_point3d *pt, float keep_dist)
{
	static float const s_ProbeDirs[6][3] = {
		{  1.0f,  0.0f,  0.0f },
		{ -1.0f,  0.0f,  0.0f },
		{  0.0f,  1.0f,  0.0f },
		{  0.0f, -1.0f,  0.0f },
		{  0.0f,  0.0f,  1.0f },
		{  0.0f,  0.0f, -1.0f }
	};
	unsigned long both_flags = FLAG(_collision_test_structure_bit) |
							   FLAG(_collision_test_front_facing_surfaces_bit) |
							   FLAG(_collision_test_back_facing_surfaces_bit);
	int d;

	for (d = 0; d < 6; d++)
	{
		real_vector3d pvec, svec;
		struct collision_result pcoll, vcoll;
		pvec.i = s_ProbeDirs[d][0] * keep_dist;
		pvec.j = s_ProbeDirs[d][1] * keep_dist;
		pvec.k = s_ProbeDirs[d][2] * keep_dist;
		memset(&pcoll, 0, sizeof(pcoll));
		if (collision_test_vector(both_flags, pt, &pvec, NONE, &pcoll))
		{
			float dist = pcoll.t * keep_dist;
			if (dist < keep_dist)
			{
				float push = (keep_dist - dist);
				float dot = s_ProbeDirs[d][0] * pcoll.plane.n.i +
							s_ProbeDirs[d][1] * pcoll.plane.n.j +
							s_ProbeDirs[d][2] * pcoll.plane.n.k;
				real_point3d cand = *pt;
				if (dot < 0.0f)
				{
					cand.x += pcoll.plane.n.i * push;
					cand.y += pcoll.plane.n.j * push;
					cand.z += pcoll.plane.n.k * push;
				}
				else
				{
					cand.x -= s_ProbeDirs[d][0] * push;
					cand.y -= s_ProbeDirs[d][1] * push;
					cand.z -= s_ProbeDirs[d][2] * push;
				}
				svec.i = cand.x - pt->x;
				svec.j = cand.y - pt->y;
				svec.k = cand.z - pt->z;
				memset(&vcoll, 0, sizeof(vcoll));
				if (!collision_test_vector(both_flags, pt, &svec, NONE, &vcoll) &&
					scenario_leaf_index_from_point(&cand) != NONE)
				{
					*pt = cand;
				}
			}
		}
	}
}

static int forge_monitor_try_step(
	real_point3d const *from_pt,
	float dx, float dy, float dz,
	float pad,
	real_point3d *out_pt,
	real_plane3d *out_hit_plane)
{
	unsigned long both_flags = FLAG(_collision_test_structure_bit) |
							   FLAG(_collision_test_front_facing_surfaces_bit) |
							   FLAG(_collision_test_back_facing_surfaces_bit);
	float len = (float)sqrt((double)(dx * dx + dy * dy + dz * dz));
	real_vector3d dir, ray_vec, step_vec, perp1, perp2;
	struct collision_result best_coll, fcoll, vcoll;
	int hit = 0;
	int f;

	*out_pt = *from_pt;
	if (len <= 0.0001f)
		return 0;

	dir.i = dx / len;
	dir.j = dy / len;
	dir.k = dz / len;

	/* Build two perpendicular axes for 4 radial feeler rays around the camera cylinder */
	if ((float)fabs((double)dir.k) < 0.85f)
	{
		float plen = (float)sqrt((double)(dir.i * dir.i + dir.j * dir.j));
		perp1.i = -dir.j / plen;
		perp1.j =  dir.i / plen;
		perp1.k =  0.0f;
	}
	else
	{
		float plen = (float)sqrt((double)(dir.i * dir.i + dir.k * dir.k));
		perp1.i = -dir.k / plen;
		perp1.j =  0.0f;
		perp1.k =  dir.i / plen;
	}
	perp2.i = dir.j * perp1.k - dir.k * perp1.j;
	perp2.j = dir.k * perp1.i - dir.i * perp1.k;
	perp2.k = dir.i * perp1.j - dir.j * perp1.i;

	ray_vec.i = dir.i * (len + pad);
	ray_vec.j = dir.j * (len + pad);
	ray_vec.k = dir.k * (len + pad);

	memset(&best_coll, 0, sizeof(best_coll));
	if (collision_test_vector(both_flags, from_pt, &ray_vec, NONE, &best_coll))
		hit = 1;

	/* Cast 4 feeler rays around the Monitor's 0.16u radius so grazing walls/corners never clip */
	for (f = 0; f < 4; f++)
	{
		float s1 = (f == 0) ? 0.16f : ((f == 1) ? -0.16f : 0.0f);
		float s2 = (f == 2) ? 0.16f : ((f == 3) ? -0.16f : 0.0f);
		real_point3d f_orig;
		real_vector3d f_ofs;
		f_ofs.i = perp1.i * s1 + perp2.i * s2;
		f_ofs.j = perp1.j * s1 + perp2.j * s2;
		f_ofs.k = perp1.k * s1 + perp2.k * s2;
		f_orig.x = from_pt->x + f_ofs.i;
		f_orig.y = from_pt->y + f_ofs.j;
		f_orig.z = from_pt->z + f_ofs.k;
		memset(&vcoll, 0, sizeof(vcoll));
		if (scenario_leaf_index_from_point(&f_orig) != NONE &&
			!collision_test_vector(both_flags, from_pt, &f_ofs, NONE, &vcoll))
		{
			memset(&fcoll, 0, sizeof(fcoll));
			if (collision_test_vector(both_flags, &f_orig, &ray_vec, NONE, &fcoll))
			{
				if (!hit || fcoll.t < best_coll.t)
				{
					best_coll = fcoll;
					hit = 1;
				}
			}
		}
	}

	if (hit)
	{
		float hit_dist = best_coll.t * (len + pad);
		float allow = hit_dist - pad;
		if (out_hit_plane)
			*out_hit_plane = best_coll.plane;
		if (allow > 0.0005f)
		{
			real_point3d cand;
			cand.x = from_pt->x + dir.i * allow;
			cand.y = from_pt->y + dir.j * allow;
			cand.z = from_pt->z + dir.k * allow;
			step_vec.i = cand.x - from_pt->x;
			step_vec.j = cand.y - from_pt->y;
			step_vec.k = cand.z - from_pt->z;
			memset(&vcoll, 0, sizeof(vcoll));
			if (!collision_test_vector(both_flags, from_pt, &step_vec, NONE, &vcoll) &&
				scenario_leaf_index_from_point(&cand) != NONE)
			{
				*out_pt = cand;
			}
		}
		return 1;
	}
	else
	{
		real_point3d cand;
		cand.x = from_pt->x + dx;
		cand.y = from_pt->y + dy;
		cand.z = from_pt->z + dz;
		step_vec.i = dx;
		step_vec.j = dy;
		step_vec.k = dz;
		memset(&vcoll, 0, sizeof(vcoll));
		if (!collision_test_vector(both_flags, from_pt, &step_vec, NONE, &vcoll) &&
			scenario_leaf_index_from_point(&cand) != NONE)
		{
			*out_pt = cand;
			return 0;
		}
		return 1;
	}
}

static boolean forge_collision_test_vector(
	unsigned long flags,
	real_point3d const *point,
	real_vector3d const *vector,
	long ignore_object_index,
	struct collision_result *collision)
{
	struct
	{
		long obj_idx;
		unsigned long saved_flags;
	} hidden[192];
	int hidden_count = 0;
	int i;
	long local_unit = player_control_get_unit_index(0);
	boolean hit;

	if (local_unit != NONE && hidden_count < 192)
	{
		struct object_datum *o = forge_valid_object_get(local_unit);
		if (o)
		{
			hidden[hidden_count].obj_idx = local_unit;
			hidden[hidden_count].saved_flags = o->object.flags;
			hidden_count++;
			o->object.flags |= FLAG(_object_invisible_bit);
		}
	}
	if (ignore_object_index != NONE && ignore_object_index != local_unit && hidden_count < 192)
	{
		struct object_datum *o = forge_valid_object_get(ignore_object_index);
		if (o)
		{
			hidden[hidden_count].obj_idx = ignore_object_index;
			hidden[hidden_count].saved_flags = o->object.flags;
			hidden_count++;
			o->object.flags |= FLAG(_object_invisible_bit);
		}
	}
	if (g_forge.grabbed_live_index >= 0 &&
		ignore_object_index == g_forge.grabbed_object_index &&
		s_weld_follower_count > 0)
	{
		int w;
		for (w = 0; w < s_weld_follower_count && hidden_count < 192; w++)
		{
			int32_t fli = s_weld_followers[w].live_idx;
			if (fli >= 0 && fli < g_forge.live_instance_count &&
				g_forge.live_instances[fli].active &&
				g_forge.live_instances[fli].object_index != NONE)
			{
				long fobj = g_forge.live_instances[fli].object_index;
				if (fobj != local_unit && fobj != ignore_object_index)
				{
					struct object_datum *o = forge_valid_object_get(fobj);
					if (o)
					{
						hidden[hidden_count].obj_idx = fobj;
						hidden[hidden_count].saved_flags = o->object.flags;
						hidden_count++;
						o->object.flags |= FLAG(_object_invisible_bit);
					}
				}
			}
		}
	}
	if (player_data)
	{
		long p_idx;
		for (p_idx = data_next_index(player_data, NONE);
			 p_idx != NONE && hidden_count < 192;
			 p_idx = data_next_index(player_data, p_idx))
		{
			struct player_datum *pl = player_get(p_idx);
			if (pl && pl->unit_index != NONE &&
				pl->unit_index != local_unit &&
				pl->unit_index != ignore_object_index &&
				forge_is_unit_in_monitor_mode(pl->unit_index))
			{
				struct object_datum *o = forge_valid_object_get(pl->unit_index);
				if (o)
				{
					hidden[hidden_count].obj_idx = pl->unit_index;
					hidden[hidden_count].saved_flags = o->object.flags;
					hidden_count++;
					o->object.flags |= FLAG(_object_invisible_bit);
				}
			}
		}
	}

	hit = collision_test_vector(flags, point, vector, ignore_object_index, collision);

	for (i = 0; i < hidden_count; i++)
	{
		struct object_datum *o = forge_valid_object_get(hidden[i].obj_idx);
		if (o)
			o->object.flags = hidden[i].saved_flags;
	}
	return hit;
}

static void update_dev_commands_modal(
	int allow_mouse,
	float gp_lx,
	float gp_ly,
	int cur_esc, int prev_esc,
	int cur_bk, int prev_bk)
{
	static int s_prev_up = 0, s_prev_down = 0, s_prev_left = 0, s_prev_right = 0;
	static int s_prev_enter = 0, s_prev_lb = 0, s_prev_rb = 0, s_prev_lmb = 0, s_prev_rmb = 0;
	static int s_prev_tab = 0;
	static uint32_t s_last_stick_ms = 0;
	int cur_up, cur_down, cur_left, cur_right, cur_enter, cur_lb, cur_rb, cur_lmb, cur_rmb, cur_tab_k;
	int row_count, visible_rows = DEV_VISIBLE_ROWS;
	int wheel_notches = 0;
	float mdx = 0.0f, mdy = 0.0f;
	uint32_t now_ms = (uint32_t)system_milliseconds();

	if (g_forge.dev_menu_tab < 0 || g_forge.dev_menu_tab >= 5)
		g_forge.dev_menu_tab = 0;

	cur_up = ((GetAsyncKeyState(VK_UP) & 0x8000) != 0) || forge_gp_button_down(FORGE_GP_DPAD_UP);
	cur_down = ((GetAsyncKeyState(VK_DOWN) & 0x8000) != 0) || forge_gp_button_down(FORGE_GP_DPAD_DOWN);
	cur_left = ((GetAsyncKeyState(VK_LEFT) & 0x8000) != 0) || forge_gp_button_down(FORGE_GP_DPAD_LEFT);
	cur_right = ((GetAsyncKeyState(VK_RIGHT) & 0x8000) != 0) || forge_gp_button_down(FORGE_GP_DPAD_RIGHT);
	if (now_ms - s_last_stick_ms >= 150u)
	{
		if (gp_ly > 0.55f)       { cur_up = 1; s_prev_up = 0; s_last_stick_ms = now_ms; }
		else if (gp_ly < -0.55f) { cur_down = 1; s_prev_down = 0; s_last_stick_ms = now_ms; }
		else if (gp_lx < -0.55f) { cur_left = 1; s_prev_left = 0; s_last_stick_ms = now_ms; }
		else if (gp_lx > 0.55f)  { cur_right = 1; s_prev_right = 0; s_last_stick_ms = now_ms; }
	}
	cur_enter = ((GetAsyncKeyState(VK_RETURN) & 0x8000) != 0) || forge_gp_button_down(FORGE_GP_A);
	cur_lb = forge_gp_button_down(FORGE_GP_WHITE);
	cur_rb = forge_gp_button_down(FORGE_GP_BLACK);
	cur_tab_k = ((GetAsyncKeyState(VK_TAB) & 0x8000) != 0);
	cur_lmb = ((GetAsyncKeyState(VK_LBUTTON) & 0x8000) != 0);
	cur_rmb = ((GetAsyncKeyState(VK_RBUTTON) & 0x8000) != 0);

	if (s_dev_modal_just_opened)
	{
		s_dev_modal_just_opened = 0;
		goto dev_done;
	}

	if ((cur_esc && !prev_esc) || (cur_bk && !prev_bk) || (cur_rmb && !s_prev_rmb))
	{
		g_forge.active_modal = _forge_modal_none;
		goto dev_done;
	}

	if (cur_lb && !s_prev_lb)
	{
		g_forge.dev_menu_tab = (g_forge.dev_menu_tab + 4) % 5;
		g_forge.dev_menu_cursor = 0;
		g_forge.dev_menu_scroll = 0;
	}
	if ((cur_rb && !s_prev_rb) || (cur_tab_k && !s_prev_tab))
	{
		int step = ((GetAsyncKeyState(VK_SHIFT) & 0x8000) != 0 && cur_tab_k) ? 4 : 1;
		g_forge.dev_menu_tab = (g_forge.dev_menu_tab + step) % 5;
		g_forge.dev_menu_cursor = 0;
		g_forge.dev_menu_scroll = 0;
	}

	row_count = dev_tab_row_count(g_forge.dev_menu_tab);
	if (g_forge.dev_menu_cursor >= row_count)
		g_forge.dev_menu_cursor = (row_count > 0) ? (row_count - 1) : 0;
	if (g_forge.dev_menu_scroll > g_forge.dev_menu_cursor)
		g_forge.dev_menu_scroll = g_forge.dev_menu_cursor;

	if (cur_up && !s_prev_up && g_forge.dev_menu_cursor > 0)
	{
		g_forge.dev_menu_cursor--;
		if (g_forge.dev_menu_cursor < g_forge.dev_menu_scroll)
			g_forge.dev_menu_scroll = g_forge.dev_menu_cursor;
	}
	if (cur_down && !s_prev_down && g_forge.dev_menu_cursor + 1 < row_count)
	{
		g_forge.dev_menu_cursor++;
		if (g_forge.dev_menu_cursor >= g_forge.dev_menu_scroll + visible_rows)
			g_forge.dev_menu_scroll = g_forge.dev_menu_cursor - (visible_rows - 1);
	}

	/* Left / Right either adjusts value-type rows on Tab 0 or switches tabs on other tabs */
	if (cur_left && !s_prev_left)
	{
		if (g_forge.dev_menu_tab == 0 &&
			(g_forge.dev_menu_cursor == 2 || g_forge.dev_menu_cursor == 6 || g_forge.dev_menu_cursor == 7))
		{
			dev_execute_row(0, g_forge.dev_menu_cursor, -1);
		}
		else
		{
			g_forge.dev_menu_tab = (g_forge.dev_menu_tab + 4) % 5;
			g_forge.dev_menu_cursor = 0;
			g_forge.dev_menu_scroll = 0;
			row_count = dev_tab_row_count(g_forge.dev_menu_tab);
		}
	}
	if (cur_right && !s_prev_right)
	{
		if (g_forge.dev_menu_tab == 0 &&
			(g_forge.dev_menu_cursor == 2 || g_forge.dev_menu_cursor == 6 || g_forge.dev_menu_cursor == 7))
		{
			dev_execute_row(0, g_forge.dev_menu_cursor, 1);
		}
		else
		{
			g_forge.dev_menu_tab = (g_forge.dev_menu_tab + 1) % 5;
			g_forge.dev_menu_cursor = 0;
			g_forge.dev_menu_scroll = 0;
			row_count = dev_tab_row_count(g_forge.dev_menu_tab);
		}
	}

	if (allow_mouse)
	{
		halo_linux_mouse_look(0, &mdx, &mdy);
		if (fabs((double)mdx) > 0.0005 || fabs((double)mdy) > 0.0005)
		{
			s_dev_cursor_moved = 1;
			s_dev_cursor_lx -= mdx * 420.0f;
			s_dev_cursor_ly -= mdy * 420.0f;
			if (s_dev_cursor_lx < 2.0f) s_dev_cursor_lx = 2.0f;
			if (s_dev_cursor_lx > (float)(DEV_BOX_W - 2)) s_dev_cursor_lx = (float)(DEV_BOX_W - 2);
			if (s_dev_cursor_ly < 2.0f) s_dev_cursor_ly = 2.0f;
			if (s_dev_cursor_ly > (float)(DEV_BOX_H - 2)) s_dev_cursor_ly = (float)(DEV_BOX_H - 2);
		}
		platform_scoreboard_scroll(1, &wheel_notches, NULL);
		if (wheel_notches > 0 && g_forge.dev_menu_cursor > 0)
		{
			g_forge.dev_menu_cursor--;
			if (g_forge.dev_menu_cursor < g_forge.dev_menu_scroll)
				g_forge.dev_menu_scroll = g_forge.dev_menu_cursor;
		}
		else if (wheel_notches < 0 && g_forge.dev_menu_cursor + 1 < row_count)
		{
			g_forge.dev_menu_cursor++;
			if (g_forge.dev_menu_cursor >= g_forge.dev_menu_scroll + visible_rows)
				g_forge.dev_menu_scroll = g_forge.dev_menu_cursor - (visible_rows - 1);
		}

		if (s_dev_cursor_moved)
		{
			/* Row hover highlight */
			if (s_dev_cursor_lx >= 14.0f && s_dev_cursor_lx <= (float)(DEV_BOX_W - 14) &&
				s_dev_cursor_ly >= 62.0f && s_dev_cursor_ly < (float)(62 + visible_rows * 23))
			{
				int hr = ((int)(s_dev_cursor_ly - 62.0f)) / 23;
				int target_idx = g_forge.dev_menu_scroll + hr;
				if (target_idx >= 0 && target_idx < row_count)
					g_forge.dev_menu_cursor = target_idx;
			}
			if (cur_lmb && !s_prev_lmb)
			{
				/* Tab click */
				if (s_dev_cursor_ly >= 32.0f && s_dev_cursor_ly <= 54.0f &&
					s_dev_cursor_lx >= 12.0f && s_dev_cursor_lx <= (float)(DEV_BOX_W - 12))
				{
					int ht = (int)((s_dev_cursor_lx - 12.0f) / 74.0f);
					if (ht >= 0 && ht < 5)
					{
						g_forge.dev_menu_tab = ht;
						g_forge.dev_menu_cursor = 0;
						g_forge.dev_menu_scroll = 0;
						goto dev_done;
					}
				}
				/* Row click */
				if (s_dev_cursor_lx >= 14.0f && s_dev_cursor_lx <= (float)(DEV_BOX_W - 14) &&
					s_dev_cursor_ly >= 62.0f && s_dev_cursor_ly < (float)(62 + visible_rows * 23))
				{
					int hr = ((int)(s_dev_cursor_ly - 62.0f)) / 23;
					int target_idx = g_forge.dev_menu_scroll + hr;
					if (target_idx >= 0 && target_idx < row_count)
					{
						g_forge.dev_menu_cursor = target_idx;
						dev_execute_row(g_forge.dev_menu_tab, target_idx, 1);
						goto dev_done;
					}
				}
				/* Footer RUN / DONE clicks */
				if (s_dev_cursor_ly >= (float)(DEV_BOX_H - 34) && s_dev_cursor_ly <= (float)(DEV_BOX_H - 6))
				{
					if (s_dev_cursor_lx >= 14.0f && s_dev_cursor_lx <= 186.0f && row_count > 0)
					{
						dev_execute_row(g_forge.dev_menu_tab, g_forge.dev_menu_cursor, 1);
						goto dev_done;
					}
					if (s_dev_cursor_lx >= (float)(DEV_BOX_W - 150) && s_dev_cursor_lx <= (float)(DEV_BOX_W - 14))
					{
						g_forge.active_modal = _forge_modal_none;
						goto dev_done;
					}
				}
			}
		}
	}

	if (cur_enter && !s_prev_enter && row_count > 0)
	{
		dev_execute_row(g_forge.dev_menu_tab, g_forge.dev_menu_cursor, 0);
	}

dev_done:
	s_prev_up = cur_up;
	s_prev_down = cur_down;
	s_prev_left = cur_left;
	s_prev_right = cur_right;
	s_prev_enter = cur_enter;
	s_prev_lb = cur_lb;
	s_prev_rb = cur_rb;
	s_prev_tab = cur_tab_k;
	s_prev_lmb = cur_lmb;
	s_prev_rmb = cur_rmb;
}

static void draw_dev_commands_modal(
	short window_x0,
	short window_y0,
	short window_x1,
	short window_y1,
	long font_index)
{
	static char const *const s_tab_names[5] = {
		"CAMERA", "PLAYER", "WORLD/AI", "DEBUG", "CUSTOM"
	};
	short cx = (short)((window_x0 + window_x1) / 2);
	short cy = (short)((window_y0 + window_y1) / 2);
	short px0 = (short)(cx - DEV_BOX_W / 2);
	short py0 = (short)(cy - DEV_BOX_H / 2 - 4);
	short px1 = (short)(px0 + DEV_BOX_W);
	short py1 = (short)(py0 + DEV_BOX_H);
	int row_count, r, t;
	char label[96], val[48];

	if (g_forge.dev_menu_tab < 0 || g_forge.dev_menu_tab >= 5)
		g_forge.dev_menu_tab = 0;
	row_count = dev_tab_row_count(g_forge.dev_menu_tab);

	set_forge_hud_ui_scale(FORGE_IN_MATCH_HUD_SCALE, (float)cx, (float)cy);

	draw_ce_pause_box(px0, py0, DEV_BOX_W, DEV_BOX_H, 1);

	draw_ce_menu_str(1, font_index, (short)(px0 + 14), (short)(py0 + 4),
		"DEV COMMANDS", 0xFFFFFFFFu);
	draw_ce_menu_str_box(0, font_index, (short)(px1 - 120), (short)(py0 + 6), (short)(px1 - 14), (short)(py0 + 28), 1,
		g_forge.using_controller ? "{LB}/{RB} TAB" : "[HOME] CLOSE", ui_theme_accent_color());

	/* 5 Category Tabs */
	for (t = 0; t < 5; t++)
	{
		short tx0 = (short)(px0 + 12 + t * 74);
		short ty0 = (short)(py0 + 32);
		short tx1 = (short)(tx0 + 70);
		short ty1 = (short)(ty0 + 21);
		int is_tab_sel = (g_forge.dev_menu_tab == t);
		draw_ce_rounded_row_bar((short)(is_tab_sel ? 1 : 0), tx0, ty0, tx1, ty1);
		draw_ce_menu_str_box(0, font_index, (short)(tx0 + 2), (short)(ty0 + 1), (short)(tx1 - 2), ty1, 2,
			s_tab_names[t], is_tab_sel ? 0xFFFFFFFFu : 0xFF88BCEEu);
	}

	draw_ce_blue_line((short)(px0 + 14), (short)(py0 + 56), (short)(px1 - 14), 2);

	/* Rows */
	for (r = 0; r < DEV_VISIBLE_ROWS && (g_forge.dev_menu_scroll + r) < row_count; r++)
	{
		int idx = g_forge.dev_menu_scroll + r;
		int sel = (idx == g_forge.dev_menu_cursor);
		int is_on = -1;
		short rx0 = (short)(px0 + 14);
		short ry0 = (short)(py0 + 62 + r * 23);
		short rx1 = (short)(px1 - 14);
		short ry1 = (short)(ry0 + 21);
		uint32_t lbl_col = sel ? 0xFFFFFFFFu : ui_theme_accent_color();
		uint32_t val_col;

		if (sel)
			draw_ce_rounded_row_bar(1, rx0, ry0, rx1, ry1);

		dev_row_label_and_value(g_forge.dev_menu_tab, idx, label, sizeof(label), val, sizeof(val), &is_on);
		val_col = (is_on == 1) ? 0xFF55F088u : (is_on == 0 ? 0xFF7FA6CCu : (sel ? 0xFFFFFFFFu : 0xFFFFD866u));

		draw_ce_menu_str_box(0, font_index, (short)(rx0 + 10), (short)(ry0 + 1), (short)(rx1 - 98), ry1, 0,
			label, lbl_col);
		if (val[0])
		{
			char badge[56];
			snprintf(badge, sizeof(badge), "[%s]", val);
			draw_ce_menu_str_box(0, font_index, (short)(rx1 - 102), (short)(ry0 + 1), (short)(rx1 - 8), ry1, 1,
				badge, val_col);
		}
	}

	if (g_forge.dev_menu_scroll > 0)
	{
		draw_ce_menu_bitmap_cropped("pc\\bitmaps\\arrow_sm_up", 1,
			(short)(px1 - 24), (short)(py0 + 62), (short)(px1 - 12), (short)(py0 + 74), 16, 16, 0xFFFFFFFFu);
	}
	if (g_forge.dev_menu_scroll + DEV_VISIBLE_ROWS < row_count)
	{
		draw_ce_menu_bitmap_cropped("pc\\bitmaps\\arrow_sm_down", 1,
			(short)(px1 - 24), (short)(py1 - 52), (short)(px1 - 12), (short)(py1 - 40), 16, 16, 0xFFFFFFFFu);
	}

	draw_ce_text_button(font_index, (short)(px0 + 14), (short)(py1 - 32), 172, 24, 1,
		g_forge.using_controller ? "{A} RUN/TOGGLE" : "[ENTER] RUN/TOGGLE");
	draw_ce_text_button(font_index, (short)(px1 - 142), (short)(py1 - 32), 128, 24, 0,
		g_forge.using_controller ? "{B} DONE" : "[ESC] DONE");

	if (s_dev_cursor_moved)
	{
		short mx = (short)(px0 + (short)s_dev_cursor_lx);
		short my = (short)(py0 + (short)s_dev_cursor_ly);
		rectangle2d cr;
		cr.x0 = (short)(mx - 4); cr.y0 = (short)(my - 1); cr.x1 = (short)(mx + 5); cr.y1 = (short)(my + 2);
		draw_quad(&cr, 0xFF2896FFu);
		cr.x0 = (short)(mx - 1); cr.y0 = (short)(my - 4); cr.x1 = (short)(mx + 2); cr.y1 = (short)(my + 5);
		draw_quad(&cr, 0xFF2896FFu);
		cr.x0 = (short)(mx - 1); cr.y0 = (short)(my - 1); cr.x1 = (short)(mx + 2); cr.y1 = (short)(my + 2);
		draw_quad(&cr, 0xFFFFFFFFu);
	}
	set_forge_hud_ui_scale(1.0f, 0.0f, 0.0f);
}

static int ff_count_markers_of_type(int ff_type)
{
	int i, c = 0;
	for (i = 0; i < g_forge.live_instance_count; i++)
	{
		struct forge_live_instance const *inst = &g_forge.live_instances[i];
		if (inst->active && inst->group_tag == 'ffsp' && FORGE_FF_UNPACK_TYPE(inst->team_designator) == ff_type)
			c++;
	}
	return c;
}

static void ff_teleport_monitor_to_marker_type(int ff_type)
{
	int i;
	for (i = 0; i < g_forge.live_instance_count; i++)
	{
		struct forge_live_instance const *inst = &g_forge.live_instances[i];
		if (inst->active && inst->group_tag == 'ffsp' && FORGE_FF_UNPACK_TYPE(inst->team_designator) == ff_type)
		{
			g_forge.cam_x = inst->x;
			g_forge.cam_y = inst->y;
			g_forge.cam_z = inst->z + 1.5f;
			g_forge.active_modal = _forge_modal_none;
			forge_set_status("Teleported to FF: %s", forge_ff_spawn_type_label(ff_type));
			return;
		}
	}
	forge_set_status("No placed %s markers on this map", forge_ff_spawn_type_label(ff_type));
}

static int ff_config_tab_row_count(int tab)
{
	if (tab == 0) return 10; /* Map Rules */
	if (tab == 1) return NUMBER_OF_FORGE_FF_SPAWN_TYPES; /* 16 spawn types audit */
	return g_forge.edit_state.ff_trigger_count + 1; /* Existing triggers + [ADD NEW TRIGGER] */
}

static void update_ff_config_modal(
	float gp_lx,
	float gp_ly,
	int cur_esc, int prev_esc,
	int cur_bk, int prev_bk)
{
	static int s_prev_up = 0, s_prev_down = 0, s_prev_left = 0, s_prev_right = 0;
	static int s_prev_enter = 0, s_prev_lb = 0, s_prev_rb = 0, s_prev_tab = 0, s_prev_del = 0;
	static int s_prev_c = 0, s_prev_p = 0;
	static uint32_t s_last_stick_ms = 0;
	int cur_up, cur_down, cur_left, cur_right, cur_enter, cur_lb, cur_rb, cur_tab, cur_del, cur_c, cur_p;
	int row_count, visible_rows = 8;
	uint32_t now_ms = (uint32_t)system_milliseconds();
	struct forge_ff_map_config *cfg = &g_forge.edit_state.ff_config;

	if (g_forge.ff_config_tab < 0 || g_forge.ff_config_tab >= 3)
		g_forge.ff_config_tab = 0;

	cur_up = ((GetAsyncKeyState(VK_UP) & 0x8000) != 0) || forge_gp_button_down(FORGE_GP_DPAD_UP);
	cur_down = ((GetAsyncKeyState(VK_DOWN) & 0x8000) != 0) || forge_gp_button_down(FORGE_GP_DPAD_DOWN);
	cur_left = ((GetAsyncKeyState(VK_LEFT) & 0x8000) != 0) || forge_gp_button_down(FORGE_GP_DPAD_LEFT);
	cur_right = ((GetAsyncKeyState(VK_RIGHT) & 0x8000) != 0) || forge_gp_button_down(FORGE_GP_DPAD_RIGHT);
	if (now_ms - s_last_stick_ms >= 150u)
	{
		if (gp_ly > 0.55f)       { cur_up = 1; s_prev_up = 0; s_last_stick_ms = now_ms; }
		else if (gp_ly < -0.55f) { cur_down = 1; s_prev_down = 0; s_last_stick_ms = now_ms; }
		else if (gp_lx < -0.55f) { cur_left = 1; s_prev_left = 0; s_last_stick_ms = now_ms; }
		else if (gp_lx > 0.55f)  { cur_right = 1; s_prev_right = 0; s_last_stick_ms = now_ms; }
	}
	cur_enter = ((GetAsyncKeyState(VK_RETURN) & 0x8000) != 0) || forge_gp_button_down(FORGE_GP_A);
	cur_lb = forge_gp_button_down(FORGE_GP_WHITE);
	cur_rb = forge_gp_button_down(FORGE_GP_BLACK);
	cur_tab = ((GetAsyncKeyState(VK_TAB) & 0x8000) != 0);
	cur_del = ((GetAsyncKeyState(VK_DELETE) & 0x8000) != 0) || ((GetAsyncKeyState(VK_BACK) & 0x8000) != 0);
	cur_c = ((GetAsyncKeyState(0x43) & 0x8000) != 0);
	cur_p = ((GetAsyncKeyState(0x50) & 0x8000) != 0);

	if ((cur_esc && !prev_esc) || (cur_bk && !prev_bk))
	{
		g_forge.active_modal = _forge_modal_none;
		goto ff_cfg_done;
	}

	if (cur_lb && !s_prev_lb)
	{
		g_forge.ff_config_tab = (g_forge.ff_config_tab + 2) % 3;
		g_forge.ff_config_cursor = 0;
		g_forge.ff_config_scroll = 0;
	}
	if ((cur_rb && !s_prev_rb) || (cur_tab && !s_prev_tab))
	{
		g_forge.ff_config_tab = (g_forge.ff_config_tab + 1) % 3;
		g_forge.ff_config_cursor = 0;
		g_forge.ff_config_scroll = 0;
	}

	row_count = ff_config_tab_row_count(g_forge.ff_config_tab);
	if (g_forge.ff_config_cursor >= row_count)
		g_forge.ff_config_cursor = (row_count > 0) ? (row_count - 1) : 0;
	if (g_forge.ff_config_scroll > g_forge.ff_config_cursor)
		g_forge.ff_config_scroll = g_forge.ff_config_cursor;

	if (cur_up && !s_prev_up && g_forge.ff_config_cursor > 0)
	{
		g_forge.ff_config_cursor--;
		if (g_forge.ff_config_cursor < g_forge.ff_config_scroll)
			g_forge.ff_config_scroll = g_forge.ff_config_cursor;
	}
	if (cur_down && !s_prev_down && g_forge.ff_config_cursor + 1 < row_count)
	{
		g_forge.ff_config_cursor++;
		if (g_forge.ff_config_cursor >= g_forge.ff_config_scroll + visible_rows)
			g_forge.ff_config_scroll = g_forge.ff_config_cursor - visible_rows + 1;
	}

	{
		int dir = (cur_left && !s_prev_left) ? -1 : ((cur_right && !s_prev_right) || (cur_enter && !s_prev_enter) ? 1 : 0);
		if (g_forge.ff_config_tab == 0 && dir != 0)
		{
			switch (g_forge.ff_config_cursor)
			{
			case 0: cfg->enabled = cfg->enabled ? 0 : 1; break;
			case 1: cfg->default_submode = (uint8_t)((cfg->default_submode + 6 + dir) % 6); break;
			case 2: cfg->faction = (uint8_t)((cfg->faction + 10 + dir) % 10); break;
			case 3: cfg->difficulty = (uint8_t)((cfg->difficulty + 4 + dir) % 4); break;
			case 4: cfg->set_limit = (uint8_t)((cfg->set_limit + 11 + dir) % 11); break;
			case 5:
			{
				static int8_t const s_lives[7] = { -1, 3, 5, 7, 10, 15, 20 };
				int k, idx = 3;
				for (k = 0; k < 7; k++) if (s_lives[k] == cfg->starting_lives) { idx = k; break; }
				cfg->starting_lives = s_lives[(idx + 7 + dir) % 7];
				break;
			}
			case 6: cfg->wave_twists = (uint8_t)((cfg->wave_twists + 4 + dir) % 4); break;
			case 7: cfg->hvt_bosses = (uint8_t)((cfg->hvt_bosses + 3 + dir) % 3); break;
			case 8: cfg->bonus_style = (uint8_t)((cfg->bonus_style + 7 + dir) % 7); break;
			case 9: cfg->map_overrides_mode = cfg->map_overrides_mode ? 0 : 1; break;
			}
		}
		else if (g_forge.ff_config_tab == 1)
		{
			if (cur_enter && !s_prev_enter)
				ff_teleport_monitor_to_marker_type(g_forge.ff_config_cursor);
		}
		else if (g_forge.ff_config_tab == 2)
		{
			int c = g_forge.ff_config_cursor;
			if (c == g_forge.edit_state.ff_trigger_count)
			{
				if (cur_enter && !s_prev_enter && g_forge.edit_state.ff_trigger_count < FORGE_MAX_FF_TRIGGERS)
				{
					struct forge_ff_trigger *tr = &g_forge.edit_state.ff_triggers[g_forge.edit_state.ff_trigger_count++];
					memset(tr, 0, sizeof(*tr));
					tr->active = 1;
					tr->condition = 1;
					tr->action = 1;
					tr->channel = 0;
					tr->param = 1;
				}
			}
			else if (c >= 0 && c < g_forge.edit_state.ff_trigger_count)
			{
				struct forge_ff_trigger *tr = &g_forge.edit_state.ff_triggers[c];
				if (cur_del && !s_prev_del)
				{
					int k;
					for (k = c; k + 1 < g_forge.edit_state.ff_trigger_count; k++)
						g_forge.edit_state.ff_triggers[k] = g_forge.edit_state.ff_triggers[k + 1];
					g_forge.edit_state.ff_trigger_count--;
				}
				else if (cur_c && !s_prev_c)
				{
					int d = ((GetAsyncKeyState(VK_SHIFT) & 0x8000) != 0) ? -1 : 1;
					tr->channel = (uint8_t)((tr->channel + 16 + d) % 16);
				}
				else if (cur_p && !s_prev_p)
				{
					int d = ((GetAsyncKeyState(VK_SHIFT) & 0x8000) != 0) ? -1 : 1;
					tr->param = (int16_t)((tr->param + 11 + d) % 11);
				}
				else if (dir != 0)
				{
					if (cur_enter && !s_prev_enter)
						tr->active = tr->active ? 0 : 1;
					else if ((GetAsyncKeyState(VK_SHIFT) & 0x8000) != 0)
						tr->action = (uint8_t)((tr->action + 8 + dir) % 8);
					else
						tr->condition = (uint8_t)((tr->condition + 8 + dir) % 8);
				}
			}
		}
	}

ff_cfg_done:
	s_prev_up = cur_up;
	s_prev_down = cur_down;
	s_prev_left = cur_left;
	s_prev_right = cur_right;
	s_prev_enter = cur_enter;
	s_prev_lb = cur_lb;
	s_prev_rb = cur_rb;
	s_prev_tab = cur_tab;
	s_prev_del = cur_del;
	s_prev_c = cur_c;
	s_prev_p = cur_p;
}

static void draw_ff_config_modal(
	short window_x0,
	short window_y0,
	short window_x1,
	short window_y1,
	long font_index)
{
	static char const *const s_tabs[3] = { "MAP RULES", "SPAWN AUDIT", "TRIGGERS" };
	static char const *const s_submodes[6] = { "CLASSIC", "KOTH", "REQUISITION", "ESCALATION", "VERSUS", "AI DIRECTOR" };
	static char const *const s_factions[10] = { "COVENANT", "MIXED", "FLOOD", "GRUNTS", "ELITES", "SENTINELS", "COV+FLOOD", "COV+SENT", "FLD+SENT", "UNSC" };
	static char const *const s_diffs[4] = { "EASY", "NORMAL", "HEROIC", "LEGENDARY" };
	static char const *const s_twists[4] = { "OFF", "STANDARD", "FREQUENT", "EVERY WAVE" };
	static char const *const s_hvts[3] = { "OFF", "BOSS WAVES", "EVERY WAVE" };
	static char const *const s_bonus[7] = { "ROTATING", "GRUNTPOC.", "SNIPER PIN.", "FLOOD FRZ.", "BANSHEE SW.", "ZEALOT DUEL", "VEH STAMP." };
	short cx = (short)((window_x0 + window_x1) / 2);
	short cy = (short)((window_y0 + window_y1) / 2);
	short box_w = 408, box_h = 310;
	short px0 = (short)(cx - box_w / 2), py0 = (short)(cy - box_h / 2 - 4);
	short px1 = (short)(px0 + box_w), py1 = (short)(py0 + box_h);
	int t, r, visible_rows = 8;
	int row_count = ff_config_tab_row_count(g_forge.ff_config_tab);
	struct forge_ff_map_config const *cfg = &g_forge.edit_state.ff_config;

	set_forge_hud_ui_scale(FORGE_IN_MATCH_HUD_SCALE, (float)cx, (float)cy);
	draw_ce_pause_box(px0, py0, box_w, box_h, 1);

	draw_ce_menu_str(1, font_index, (short)(px0 + 14), (short)(py0 + 4),
		"FIREFIGHT BUILDER", 0xFFFFFFFFu);
	draw_ce_menu_str_box(0, font_index, (short)(px1 - 126), (short)(py0 + 6), (short)(px1 - 14), (short)(py0 + 28), 1,
		"[TAB] TAB  [F8] CLOSE", ui_theme_accent_color());

	for (t = 0; t < 3; t++)
	{
		short tx0 = (short)(px0 + 14 + t * 128);
		short ty0 = (short)(py0 + 32);
		short tx1 = (short)(tx0 + 122);
		short ty1 = (short)(ty0 + 21);
		int is_sel = (g_forge.ff_config_tab == t);
		draw_ce_rounded_row_bar((short)(is_sel ? 1 : 0), tx0, ty0, tx1, ty1);
		draw_ce_menu_str_box(0, font_index, (short)(tx0 + 2), (short)(ty0 + 1), (short)(tx1 - 2), ty1, 2,
			s_tabs[t], is_sel ? 0xFFFFFFFFu : ui_theme_accent_color());
	}

	draw_ce_blue_line((short)(px0 + 14), (short)(py0 + 56), (short)(px1 - 14), 2);

	for (r = 0; r < visible_rows && (g_forge.ff_config_scroll + r) < row_count; r++)
	{
		int idx = g_forge.ff_config_scroll + r;
		int sel = (idx == g_forge.ff_config_cursor);
		short rx0 = (short)(px0 + 14), ry0 = (short)(py0 + 62 + r * 24);
		short rx1 = (short)(px1 - 14), ry1 = (short)(ry0 + 22);
		uint32_t col = sel ? 0xFFFFFFFFu : ui_theme_accent_color();
		char lbl[72], val[48];

		lbl[0] = 0;
		val[0] = 0;
		if (sel)
			draw_ce_rounded_row_bar(1, rx0, ry0, rx1, ry1);

		if (g_forge.ff_config_tab == 0)
		{
			switch (idx)
			{
			case 0: snprintf(lbl, sizeof(lbl), "MAP CONFIG ENABLED:"); snprintf(val, sizeof(val), "%s", cfg->enabled ? "ON" : "OFF"); break;
			case 1: snprintf(lbl, sizeof(lbl), "DEFAULT SUB-MODE:"); snprintf(val, sizeof(val), "%s", s_submodes[cfg->default_submode % 6]); break;
			case 2: snprintf(lbl, sizeof(lbl), "DEFAULT FACTION:"); snprintf(val, sizeof(val), "%s", s_factions[cfg->faction % 10]); break;
			case 3: snprintf(lbl, sizeof(lbl), "DIFFICULTY:"); snprintf(val, sizeof(val), "%s", s_diffs[cfg->difficulty % 4]); break;
			case 4: snprintf(lbl, sizeof(lbl), "SET LIMIT:"); snprintf(val, sizeof(val), cfg->set_limit == 0 ? "UNLIMITED" : "%d SETS", (int)cfg->set_limit); break;
			case 5: snprintf(lbl, sizeof(lbl), "STARTING LIVES:"); snprintf(val, sizeof(val), cfg->starting_lives < 0 ? "UNLIMITED" : "%d", (int)cfg->starting_lives); break;
			case 6: snprintf(lbl, sizeof(lbl), "WAVE TWISTS:"); snprintf(val, sizeof(val), "%s", s_twists[cfg->wave_twists % 4]); break;
			case 7: snprintf(lbl, sizeof(lbl), "HVT BOSSES:"); snprintf(val, sizeof(val), "%s", s_hvts[cfg->hvt_bosses % 3]); break;
			case 8: snprintf(lbl, sizeof(lbl), "BONUS STYLE:"); snprintf(val, sizeof(val), "%s", s_bonus[cfg->bonus_style % 7]); break;
			case 9: snprintf(lbl, sizeof(lbl), "PRIORITY OVER MODE:"); snprintf(val, sizeof(val), "%s", cfg->map_overrides_mode ? "FORCE MAP" : "USE MODE IF SET"); break;
			}
		}
		else if (g_forge.ff_config_tab == 1)
		{
			int cnt = ff_count_markers_of_type(idx);
			snprintf(lbl, sizeof(lbl), "%s", forge_ff_spawn_type_label(idx));
			snprintf(val, sizeof(val), "%d PLACED", cnt);
		}
		else
		{
			if (idx == g_forge.edit_state.ff_trigger_count)
			{
				snprintf(lbl, sizeof(lbl), "+ ADD NEW TRIGGER (%d/%d)", g_forge.edit_state.ff_trigger_count, FORGE_MAX_FF_TRIGGERS);
			}
			else
			{
				struct forge_ff_trigger const *tr = &g_forge.edit_state.ff_triggers[idx];
				snprintf(lbl, sizeof(lbl), "#%d [%s] %s (CH%d)", idx + 1, tr->active ? "ON" : "OFF", forge_ff_trig_cond_label(tr->condition), (int)tr->channel);
				snprintf(val, sizeof(val), "%s (%d)", forge_ff_trig_act_label(tr->action), (int)tr->param);
			}
		}

		draw_ce_menu_str_box(0, font_index, (short)(rx0 + 10), (short)(ry0 + 2), (short)(rx1 - 120), ry1, 0, lbl, col);
		if (val[0])
			draw_ce_menu_str_box(0, font_index, (short)(rx1 - 122), (short)(ry0 + 2), (short)(rx1 - 10), ry1, 1, val, sel ? 0xFFFFFFFFu : 0xFFFFD866u);
	}

	draw_ce_text_button(font_index, (short)(px0 + 14), (short)(py1 - 32), 258, 24, 1,
		g_forge.ff_config_tab == 1 ? "[ENTER] TELEPORT TO MARKER" : (g_forge.ff_config_tab == 2 ? "[<-/->] COND [SHF] ACT [C] CH [P] VAL" : "[<-/->] CHANGE  [TAB] SWITCH"));
	draw_ce_text_button(font_index, (short)(px1 - 120), (short)(py1 - 32), 106, 24, 0, "[ESC] DONE");
}

void forge_3d_toggle_mode(void)
{
	int local_p_abs = forge_get_local_player_abs_index();
	long unit_idx = player_control_get_unit_index(0);

	if (g_forge.grabbed_live_index >= 0)
		forge_cancel_or_release_held_item();
	g_forge.active_modal = _forge_modal_none;
	if (g_forge.mode == _forge_mode_3d_monitor)
	{
		real_point3d sp_pos;
		sp_pos.x = g_forge.cam_x;
		sp_pos.y = g_forge.cam_y;
		sp_pos.z = g_forge.cam_z - 0.65f;
		g_forge.mode = _forge_mode_play;
		if (local_p_abs >= 0 && local_p_abs < 128)
		{
			g_forge.player_is_monitor[local_p_abs] = 0;
			g_forge.player_has_monitor_pos[local_p_abs] = 0;
		}
		if (unit_idx != NONE)
		{
			struct unit_datum *u = (struct unit_datum *)object_try_and_get_and_verify_type(unit_idx, _object_mask_unit);
			if (u)
			{
				real_vector3d fwd, up;
				forge_compute_safe_spartan_stand_pos(g_forge.cam_x, g_forge.cam_y, g_forge.cam_z, &sp_pos);
				euler_to_forward_up(g_forge.cam_yaw, 0.0f, 0.0f, &fwd, &up);
				SET_FLAG(u->object.flags, _object_no_collisions_bit, FALSE);
				SET_FLAG(u->object.flags, _object_at_rest_bit, FALSE);
				SET_FLAG(u->object.damage_flags, _object_cannot_take_damage_bit, FALSE);
				forge_hide_spartan_linked_attachments_and_children(unit_idx, 0);
				object_set_position(unit_idx, &sp_pos, &fwd, &up);
				u->unit.desired_facing_vector = fwd;
				u->unit.desired_aiming_vector = fwd;
				u->unit.aiming_vector = fwd;
				u->unit.desired_looking_vector = fwd;
				u->unit.looking_vector = fwd;
				u->object.translational_velocity.i = 0.0f;
				u->object.translational_velocity.j = 0.0f;
				u->object.translational_velocity.k = 0.0f;
				u->object.angular_velocity.i = 0.0f;
				u->object.angular_velocity.j = 0.0f;
				u->object.angular_velocity.k = 0.0f;
				object_activate(unit_idx);
			}
		}
		forge_network_send_monitor_mode(0, g_forge.cam_x, g_forge.cam_y, g_forge.cam_z, g_forge.cam_yaw, g_forge.cam_pitch);
		recast_halo_notify_forge_dirty();
		forge_set_status("Spartan Mode   %s Forge", forge_action_prompt(FORGE_BIND_TOGGLE_MODE));
	}
	else
	{
		struct unit_datum *u = (unit_idx != NONE)
			? (struct unit_datum *)object_try_and_get_and_verify_type(unit_idx, _object_mask_unit)
			: NULL;
		if (u && (u->object.parent_object_index != NONE || u->unit.parent_seat_index != NONE))
		{
			forge_set_status("Exit vehicle before entering Monitor Mode");
		}
		else
		{
			if (u)
			{
				if (scenario_leaf_index_from_point(&u->object.position) != NONE)
				{
					s_last_valid_spartan_pos = u->object.position;
					s_has_valid_spartan_pos = 1;
				}
				g_forge.cam_x = u->object.position.x;
				g_forge.cam_y = u->object.position.y;
				g_forge.cam_z = u->object.position.z + 0.65f;
				g_forge.cam_yaw = (float)atan2((double)u->unit.aiming_vector.j, (double)u->unit.aiming_vector.i);
				g_forge.cam_pitch = (float)asin((double)u->unit.aiming_vector.k);
				g_forge.monitor_cam_initialized = 1;
				forge_hide_spartan_linked_attachments_and_children(unit_idx, 1);
			}
			g_forge.mode = _forge_mode_3d_monitor;
			if (local_p_abs >= 0 && local_p_abs < 128)
			{
				g_forge.player_is_monitor[local_p_abs] = 1;
				g_forge.player_has_monitor_pos[local_p_abs] = 1;
				g_forge.player_monitor_pos[local_p_abs][0] = g_forge.cam_x;
				g_forge.player_monitor_pos[local_p_abs][1] = g_forge.cam_y;
				g_forge.player_monitor_pos[local_p_abs][2] = g_forge.cam_z;
				g_forge.player_monitor_yaw[local_p_abs] = g_forge.cam_yaw;
				g_forge.player_monitor_pitch[local_p_abs] = g_forge.cam_pitch;
			}
			forge_network_send_monitor_mode(1, g_forge.cam_x, g_forge.cam_y, g_forge.cam_z, g_forge.cam_yaw, g_forge.cam_pitch);
			forge_set_status("Forge Mode   %s Objects   %s View   %s Save",
				forge_action_prompt(FORGE_BIND_PALETTE),
				forge_action_prompt(FORGE_BIND_THIRD_PERSON),
				forge_action_prompt(FORGE_BIND_QUICK_SAVE));
		}
	}
}

static int forge_build_object_prop_rows(
	int32_t live_idx,
	uint8_t *out_ids,
	char labels[][40],
	char values[][48])
{
	static char const *const s_phys_names[3] = { "NORMAL", "FIXED", "PHASED" };
	static char const *const s_snap_names[4] = { "OFF", "15 DEG", "45 DEG", "90 DEG" };
	struct forge_live_instance const *inst;
	int is_ff_spawn;
	int can_cache_tag;
	int n = 0;

	if (live_idx < 0 || live_idx >= g_forge.live_instance_count)
		return 0;
	inst = &g_forge.live_instances[live_idx];
	if (!inst->active)
		return 0;

	is_ff_spawn = (inst->group_tag == 'ffsp');
	if (is_ff_spawn)
	{
		out_ids[n] = FORGE_PROP_FF_TYPE;
		snprintf(labels[n], 40, "SPAWN TYPE:");
		snprintf(values[n], 48, "%s", forge_ff_spawn_type_label(FORGE_FF_UNPACK_TYPE(inst->team_designator)));
		n++;

		out_ids[n] = FORGE_PROP_FF_ROUNDS;
		snprintf(labels[n], 40, "ROUNDS:");
		snprintf(values[n], 48, "%s", forge_ff_round_filter_label(FORGE_FF_UNPACK_ROUND(inst->team_designator)));
		n++;

		out_ids[n] = FORGE_PROP_FF_WAVES;
		snprintf(labels[n], 40, "WAVES:");
		snprintf(values[n], 48, "%s", forge_ff_wave_filter_label(FORGE_FF_UNPACK_WAVE(inst->team_designator)));
		n++;

		out_ids[n] = FORGE_PROP_FF_RADIUS;
		snprintf(labels[n], 40, "ZONE RADIUS:");
		snprintf(values[n], 48, "%.0f WU", inst->ff_radius >= 2.0f ? inst->ff_radius : 6.0f);
		n++;

		out_ids[n] = FORGE_PROP_FF_TRIG_CHAN;
		snprintf(labels[n], 40, "CHANNEL:");
		snprintf(values[n], 48, "#%d", (int)inst->ff_trigger_channel);
		n++;

		out_ids[n] = FORGE_PROP_FF_TRIG_COND;
		snprintf(labels[n], 40, "TRIG COND:");
		snprintf(values[n], 48, "%s", forge_ff_trig_cond_label(inst->ff_trigger_cond));
		n++;

		out_ids[n] = FORGE_PROP_FF_TRIG_ACT;
		snprintf(labels[n], 40, "TRIG ACTION:");
		snprintf(values[n], 48, "%s", forge_ff_trig_act_label(inst->ff_trigger_action));
		n++;

		if (g_forge.grabbed_live_index == live_idx)
		{
			out_ids[n] = FORGE_PROP_PRECISION_NUDGE;
			snprintf(labels[n], 40, "PRECISION NUDGE:");
			snprintf(values[n], 48, "%s", g_forge.nudge_mode_active ? "ON" : "OFF");
			n++;
		}

		out_ids[n] = FORGE_PROP_DROP_TO_FLOOR;
		snprintf(labels[n], 40, "%s DROP TO FLOOR", forge_action_prompt(FORGE_BIND_SNAP_FLOOR));
		values[n][0] = 0;
		n++;

		out_ids[n] = FORGE_PROP_DELETE_OBJECT;
		snprintf(labels[n], 40, "%s DELETE OBJECT", forge_action_prompt(FORGE_BIND_DELETE_OBJECT));
		values[n][0] = 0;
		n++;
		return n;
	}

	/* Team / Order / Channel */
	out_ids[n] = FORGE_PROP_TEAM_OR_CHANNEL;
	if (inst->group_tag == 'spwn')
	{
		snprintf(labels[n], 40, "TEAM:");
		snprintf(values[n], 48, "%s",
			(inst->team_designator == 1) ? "BLUE TEAM" : (inst->team_designator == 2 ? "FFA" : "RED TEAM"));
	}
	else if (inst->group_tag == 'flag' &&
		(inst->netgame_flag_type == _netgame_flag_ctf_flag || inst->netgame_flag_type == _netgame_flag_ctf_vehicle))
	{
		snprintf(labels[n], 40, "TEAM:");
		snprintf(values[n], 48, "%s", inst->team_designator == 1 ? "BLUE TEAM" : "RED TEAM");
	}
	else if (inst->group_tag == 'flag' &&
		(inst->netgame_flag_type == _netgame_flag_race_track || inst->netgame_flag_type == _netgame_flag_race_vehicle))
	{
		snprintf(labels[n], 40, "ORDER:");
		snprintf(values[n], 48, "#%d", (int)inst->team_designator);
	}
	else
	{
		snprintf(labels[n], 40, "CHANNEL:");
		snprintf(values[n], 48, "#%d", (int)inst->team_designator);
	}
	n++;

	/* Physics mode (Normal / Fixed / Phased) */
	if (inst->group_tag != 'spwn' &&
		inst->group_tag != 'tele' &&
		inst->group_tag != 'flag')
	{
		int pm = (inst->physics_mode < NUMBER_OF_FORGE_PHYSICS_MODES) ? (int)inst->physics_mode : 0;
		out_ids[n] = FORGE_PROP_PHYSICS_MODE;
		snprintf(labels[n], 40, "PHYSICS:");
		snprintf(values[n], 48, "%s", s_phys_names[pm]);
		n++;
	}

	/* Respawn timer (weapons, equipment, vehicles) */
	if (inst->group_tag == 'weap' ||
		inst->group_tag == 'eqip' ||
		inst->group_tag == 'vehi')
	{
		out_ids[n] = FORGE_PROP_RESPAWN_TIMER;
		snprintf(labels[n], 40, "RESPAWN:");
		if (inst->respawn_timer_sec <= 0)
		{
			snprintf(values[n], 48, "%s",
				(inst->group_tag == 'weap' || inst->group_tag == 'eqip') ? "DEFAULT (30S)" : "NEVER");
		}
		else
		{
			snprintf(values[n], 48, "%d SEC", (int)inst->respawn_timer_sec);
		}
		n++;
	}

	/* Weld group (1..16) */
	if (!g_forge.koth_group_placing)
	{
		out_ids[n] = FORGE_PROP_WELD_GROUP;
		snprintf(labels[n], 40, "WELD GROUP:");
		if (inst->group_id >= 1 && inst->group_id <= FORGE_MAX_WELD_GROUPS)
			snprintf(values[n], 48, "GROUP %d", (int)inst->group_id);
		else
			snprintf(values[n], 48, "NONE");
		n++;
	}

	/* Gametype spawn mode */
	out_ids[n] = FORGE_PROP_GAMETYPE_MODE;
	snprintf(labels[n], 40, "GAME MODE:");
	snprintf(values[n], 48, "%s", gametype_flags_label(inst->gametype_flags));
	n++;

	/* Precision nudge mode (when holding this object) */
	if (g_forge.grabbed_live_index == live_idx)
	{
		out_ids[n] = FORGE_PROP_PRECISION_NUDGE;
		snprintf(labels[n], 40, "PRECISION NUDGE:");
		snprintf(values[n], 48, "%s", g_forge.nudge_mode_active ? "ON" : "OFF");
		n++;
	}

	/* Rotation snap */
	out_ids[n] = FORGE_PROP_ROT_SNAP;
	snprintf(labels[n], 40, "ROT SNAP:");
	snprintf(values[n], 48, "%s", s_snap_names[g_forge.snap_mode]);
	n++;

	/* Drop to floor */
	out_ids[n] = FORGE_PROP_DROP_TO_FLOOR;
	snprintf(labels[n], 40, "%s DROP TO FLOOR", forge_action_prompt(FORGE_BIND_SNAP_FLOOR));
	values[n][0] = 0;
	n++;

	/* Delete object */
	out_ids[n] = FORGE_PROP_DELETE_OBJECT;
	snprintf(labels[n], 40, "%s DELETE OBJECT", forge_action_prompt(FORGE_BIND_DELETE_OBJECT));
	values[n][0] = 0;
	n++;

	/* Save active map tag to Forge cache */
	can_cache_tag = (inst->source_cache_id == 0 &&
					 inst->group_tag != 'spwn' &&
					 inst->group_tag != 'tele' &&
					 inst->group_tag != 'flag');
	if (can_cache_tag)
	{
		out_ids[n] = FORGE_PROP_CACHE_TAG;
		snprintf(labels[n], 40, "SAVE TO FORGE CACHE");
		values[n][0] = 0;
		n++;
	}

	return n;
}

static int32_t s_hover_rot_live_idx = -1;
static int32_t s_props_orig_live_idx = -1;
static struct scenario *s_last_scen = NULL;
static struct scenario *s_non_forge_state_scen = NULL;

void forge_3d_reset_map_statics(void)
{
	forge_set_no_hud_mode(0, 0);
	forge_undo_clear();
	s_last_scen = NULL;
	s_non_forge_state_scen = NULL;
	s_orig_sp_scen = NULL;
	s_orig_sp_addr = NULL;
	s_orig_sp_count = 0;
	s_orig_nf_scen = NULL;
	s_orig_nf_addr = NULL;
	s_orig_nf_count = 0;
	s_props_orig_live_idx = -1;
	s_props_target_live_idx = -1;
	s_hover_rot_live_idx = -1;
}

void forge_3d_update(float dt)
{
	static int prev_f1, prev_f2, prev_f3, prev_f4, prev_f5, prev_f6, prev_home, prev_f8, prev_esc, prev_x, prev_bk, prev_lmb;
	static int prev_up, prev_down, prev_left, prev_right, prev_enter, prev_g, prev_z, prev_f, prev_del, prev_rot;
	static int prev_copy, prev_tab_cache;
	static int prev_undo, prev_redo, prev_weld;
	static int prev_n, prev_h, prev_v, prev_b, prev_e, prev_q, prev_rb, prev_lb, s_del_fired;
	static uint32_t s_last_vehicle_copy_ms = 0;
	static int s_has_last_vehicle_copy_ms = 0;
	static uint32_t s_gp_b_hold_start_ms = 0;
	static int s_gp_b_hold_consumed = 0;
	static struct forge_live_instance s_hover_rot_orig_piv;
	static struct forge_live_instance s_props_orig_snap;
	static uint32_t s_last_stick_nav_ms = 0;
	static int s_init_wait_ticks = 0;
	static int s_non_forge_defaults_set = 0;
	static int s_prev_modal = 0;
	static long s_player_last_unit_index[128];
	struct scenario *scen;
	int cur_f1, cur_f2, cur_f3, cur_f4, cur_f5, cur_f6, cur_home, cur_f8, cur_esc, cur_x, cur_bk, cur_lmb, cur_rot;
	int cur_up, cur_down, cur_left, cur_right, cur_enter, cur_g, cur_z, cur_f, cur_del, cur_copy, cur_tab_cache;
	int ctrl_down, cur_undo, cur_redo, cur_weld;
	int cur_n, cur_h, cur_v, cur_b, cur_e, cur_q, cur_rb, cur_lb;
	float gp_lx = 0.0f, gp_ly = 0.0f, gp_rx = 0.0f, gp_ry = 0.0f, gp_lt = 0.0f, gp_rt = 0.0f;

	if (g_forge_session_enabled)
	{
		forge_runtime_init();
	}
	else if (!s_non_forge_defaults_set)
	{
		s_non_forge_defaults_set = 1;
		g_forge.hide_avatar_in_no_hud = 1;
	}
	if (g_forge_session_enabled || forge_dev_commands_allowed())
		forge_poll_controller_state(&gp_lx, &gp_ly, &gp_rx, &gp_ry, &gp_lt, &gp_rt);

	if (g_forge.active_modal == _forge_modal_save_copy_as && s_prev_modal != _forge_modal_save_copy_as)
		s_save_modal_just_opened = 1;
	if (g_forge.active_modal == _forge_modal_dev_commands && s_prev_modal != _forge_modal_dev_commands)
	{
		s_dev_cursor_lx = DEV_BOX_W * 0.5f;
		s_dev_cursor_ly = DEV_BOX_H * 0.5f;
		s_dev_cursor_moved = 0;
		s_dev_modal_just_opened = 1;
	}
	/* Record Undo transaction if closing Object Properties after modifying properties */
	if (s_prev_modal == _forge_modal_object_properties &&
		g_forge.active_modal != _forge_modal_object_properties &&
		s_props_orig_live_idx >= 0 &&
		s_props_orig_live_idx < g_forge.live_instance_count &&
		g_forge.live_instances[s_props_orig_live_idx].active)
	{
		struct forge_live_instance const *cur_p = &g_forge.live_instances[s_props_orig_live_idx];
		if (cur_p->team_designator != s_props_orig_snap.team_designator ||
			cur_p->gametype_flags != s_props_orig_snap.gametype_flags ||
			cur_p->physics_mode != s_props_orig_snap.physics_mode ||
			cur_p->respawn_timer_sec != s_props_orig_snap.respawn_timer_sec ||
			cur_p->group_id != s_props_orig_snap.group_id ||
			cur_p->ff_radius != s_props_orig_snap.ff_radius ||
			cur_p->ff_trigger_cond != s_props_orig_snap.ff_trigger_cond ||
			cur_p->ff_trigger_action != s_props_orig_snap.ff_trigger_action ||
			cur_p->ff_trigger_channel != s_props_orig_snap.ff_trigger_channel)
		{
			uint32_t tx_id = forge_undo_begin_tx();
			forge_undo_push_record(tx_id, _undo_op_props, s_props_orig_live_idx, &s_props_orig_snap, cur_p);
		}
		s_props_orig_live_idx = -1;
		s_props_target_live_idx = -1;
	}
	else if (g_forge.active_modal == _forge_modal_object_properties &&
		s_prev_modal != _forge_modal_object_properties)
	{
		int32_t p_idx = forge_get_active_props_live_index();
		if (p_idx >= 0 && p_idx < g_forge.live_instance_count)
		{
			s_props_orig_live_idx = p_idx;
			s_props_orig_snap = g_forge.live_instances[p_idx];
		}
	}
	s_prev_modal = g_forge.active_modal;

	if (forge_is_main_menu_active())
	{
		if (g_forge.no_hud_mode)
			forge_set_no_hud_mode(0, 0);
		g_forge.active_modal = _forge_modal_none;
		g_forge.photo_fov_deg = 0.0f;
		hud_unit_set_hide_vitals(FALSE);
		s_last_scen = NULL;
		s_props_orig_live_idx = -1;
		s_props_target_live_idx = -1;
		s_hover_rot_live_idx = -1;
		forge_undo_clear();
		return;
	}
	scen = global_scenario_try_and_get();
	if (!scen || scen->type == 2 /* _scenario_type_main_menu */)
	{
		s_last_scen = NULL;
		return;
	}
	if (scen != s_last_scen)
	{
		int k;
		s_last_scen = scen;
		s_non_forge_state_scen = NULL;
		s_init_wait_ticks = 0;
		s_has_valid_spartan_pos = 0;
		for (k = 0; k < 128; k++)
			s_player_last_unit_index[k] = NONE;
		g_forge.monitor_cam_initialized = 0;
		g_forge.live_instance_count = 0;
		g_forge.photo_fov_deg = 0.0f;
		g_forge.active_modal = _forge_modal_none;
		g_forge.nudge_mode_active = 0;
		s_props_orig_live_idx = -1;
		s_props_target_live_idx = -1;
		s_hover_rot_live_idx = -1;
		forge_undo_clear();
	}

	/* Clean 2-frame map preview capture state machine (armed frame presents clean, next frame restores UI) */
	if (g_forge.preview_capture_stage == 2)
	{
		forge_set_no_hud_mode(g_forge.preview_capture_prev_no_hud, 0);
		g_forge.preview_capture_stage = 0;
		forge_set_status(g_forge.preview_capture_write_bmp ? "Saved Map Preview + Screenshot" : "Saved Clean Screenshot");
	}
	else if (g_forge.preview_capture_stage == 1)
	{
		forge_set_no_hud_mode(1, 0);
		g_forge.preview_capture_stage = 2;
		platform_screenshot_request_preview(g_forge.preview_capture_write_bmp ? g_forge.preview_capture_bmp_path : NULL);
	}

	/* Handle Dev Commands & F6/Home even in non-Forge local SP / local-host sessions */
	if (!g_forge_session_enabled)
	{
		if (s_non_forge_state_scen != scen)
		{
			/* When playing a saved Forge map in normal Multiplayer / Splitscreen / Firefight outside Forge mode,
			 * load any non-baked, AI, or FF_SPAWN objects from [ForgeState] once on map load without overwriting
			 * the scenario's player spawns or netgame flags! */
			s_non_forge_state_scen = scen;
			g_forge.live_instance_count = 0;
			forge_load_saved_map_state_if_present(forge_get_active_map_name());
		}
		hud_unit_set_hide_vitals(forge_dev_commands_allowed() && (g_forge.no_hud_mode || g_forge.preview_capture_stage != 0));
		if (forge_dev_commands_allowed() && !ui_widgets_active())
		{
			cur_f6 = forge_action_down(FORGE_BIND_NO_HUD);
			cur_home = (GetAsyncKeyState(VK_HOME) & 0x8000) != 0;
			cur_esc = (GetAsyncKeyState(VK_ESCAPE) & 0x8000) != 0;
			cur_bk = ((GetAsyncKeyState(VK_BACK) & 0x8000) != 0) || forge_gp_button_down(FORGE_GP_B);

			if (!console_is_active() && !orig_network_chat_typing() &&
				!faber_social_is_typing() && !faber_guide_is_open() &&
				!faber_credits_is_blocking_input() && !ui_live_editor_active())
			{
				if (cur_f6 && !prev_f6 && g_forge.active_modal == _forge_modal_none)
					forge_set_no_hud_mode(!g_forge.no_hud_mode, 1);
				if (cur_home && !prev_home)
				{
					if (g_forge.active_modal == _forge_modal_dev_commands)
					{
						g_forge.active_modal = _forge_modal_none;
					}
					else
					{
						forge_dev_commands_reload_ini();
						g_forge.dev_menu_cursor = 0;
						g_forge.dev_menu_scroll = 0;
						g_forge.active_modal = _forge_modal_dev_commands;
					}
				}
				else if (g_forge.active_modal == _forge_modal_dev_commands)
				{
					update_dev_commands_modal(1, gp_lx, gp_ly, cur_esc, prev_esc, cur_bk, prev_bk);
				}
				/* Smooth Photo FOV adjust with [ / ] while in Clean Screenshot / No-HUD mode */
				if (g_forge.no_hud_mode && g_forge.active_modal == _forge_modal_none)
				{
					int fov_dec = (GetAsyncKeyState(VK_OEM_4) & 0x8000) != 0;
					int fov_inc = (GetAsyncKeyState(VK_OEM_6) & 0x8000) != 0;
					if (fov_dec != fov_inc)
					{
						float fcur = (g_forge.photo_fov_deg >= 25.0f) ? g_forge.photo_fov_deg : 80.0f;
						fcur += (fov_inc ? 45.0f : -45.0f) * dt;
						if (fcur < 30.0f) fcur = 30.0f;
						if (fcur > 120.0f) fcur = 120.0f;
						g_forge.photo_fov_deg = fcur;
					}
				}
			}
			prev_f6 = cur_f6;
			prev_home = cur_home;
			prev_esc = cur_esc;
			prev_bk = cur_bk;
		}
		return;
	}

	/* Initialize Forge session and spawn as Spartan at default player spawn point */
	if (!g_forge.monitor_cam_initialized)
	{
		long unit_idx = player_control_get_unit_index(0);
		real_point3d spawn_pos;
		float spawn_yaw = 0.0f;
		int ready = 0;

		s_init_wait_ticks++;
		if (unit_idx != NONE)
		{
			struct unit_datum *u = (struct unit_datum *)object_try_and_get_and_verify_type(unit_idx, _object_mask_unit);
			if (u)
			{
				real_point3d test_pt = u->object.position;
				test_pt.z += 0.3f;
				if (scenario_leaf_index_from_point(&test_pt) != NONE)
				{
					spawn_pos = u->object.position;
					spawn_yaw = (float)atan2((double)u->object.forward.j, (double)u->object.forward.i);
					ready = 1;
				}
				else if (find_valid_bsp_spawn_point(&spawn_pos, &spawn_yaw))
				{
					real_vector3d fwd, up;
					euler_to_forward_up(spawn_yaw, 0.0f, 0.0f, &fwd, &up);
					SET_FLAG(u->object.flags, _object_no_collisions_bit, FALSE);
					object_set_position(unit_idx, &spawn_pos, &fwd, &up);
					ready = 1;
				}
			}
		}
		else if (s_init_wait_ticks >= 4 && find_valid_bsp_spawn_point(&spawn_pos, &spawn_yaw))
		{
			ready = 1;
		}

		if (ready)
		{
			int k;
			s_init_wait_ticks = 0;
			s_has_valid_spartan_pos = 0;
			for (k = 0; k < 128; k++)
				s_player_last_unit_index[k] = NONE;
			memset(g_forge.player_is_monitor, 0, sizeof(g_forge.player_is_monitor));
			memset(g_forge.player_has_monitor_pos, 0, sizeof(g_forge.player_has_monitor_pos));
			memset(g_forge.player_has_render_pos, 0, sizeof(g_forge.player_has_render_pos));
			g_forge.cam_x = spawn_pos.x;
			g_forge.cam_y = spawn_pos.y;
			g_forge.cam_z = spawn_pos.z + 0.65f;
			g_forge.cam_yaw = spawn_yaw;
			g_forge.cam_pitch = 0.0f;
			g_forge.monitor_cam_initialized = 1;
			g_forge.mode = _forge_mode_play; /* Spawn as Spartan at default player spawn */
			forge_network_reset_session();
			forge_init_map_scenario_entities();
			forge_load_saved_map_state_if_present(forge_get_active_map_name());
			forge_network_send_monitor_mode(0, g_forge.cam_x, g_forge.cam_y, g_forge.cam_z, g_forge.cam_yaw, g_forge.cam_pitch);
			recast_halo_notify_forge_dirty();
			forge_set_status("%s Forge/Spartan   %s Quick Save",
				forge_action_prompt(FORGE_BIND_TOGGLE_MODE),
				forge_action_prompt(FORGE_BIND_QUICK_SAVE));
		}
		else
		{
			return;
		}
	}
	else if (g_forge.live_instance_count == 0 && (scen->players.count > 0 || scen->netgame_flags.count > 0))
	{
		forge_init_map_scenario_entities();
		forge_load_saved_map_state_if_present(forge_get_active_map_name());
	}

	/* Run collaborative multiplayer sync (late-join state sync, client object adoption, Monitor state heartbeat) */
	forge_network_sync_tick();

	/* Ensure any vehicle driven by a player has powered seat_power[0] = 1.0f so flyers/hovercraft thrust works */
	{
		long unit_idx = player_control_get_unit_index(0);
		if (unit_idx != NONE)
		{
			struct unit_datum *u = (struct unit_datum *)object_try_and_get_and_verify_type(unit_idx, _object_mask_unit);
			if (u && u->object.parent_object_index != NONE)
			{
				struct unit_datum *veh = (struct unit_datum *)object_try_and_get_and_verify_type(
					u->object.parent_object_index, _object_mask_vehicle);
				if (veh)
				{
					veh->unit.seat_power[0] = 1.0f;
					veh->unit.seat_power[1] = 1.0f;
				}
			}
		}
	}

	/* Keep Monitor floating invulnerable at cam_x/y/z and hide Spartan attachments even under open menus */
	if (g_forge.mode == _forge_mode_3d_monitor)
	{
		int local_p_abs = forge_get_local_player_abs_index();
		long unit_idx = player_control_get_unit_index(0);
		if (local_p_abs >= 0 && local_p_abs < 128)
		{
			g_forge.player_is_monitor[local_p_abs] = 1;
			g_forge.player_has_monitor_pos[local_p_abs] = 1;
			g_forge.player_monitor_pos[local_p_abs][0] = g_forge.cam_x;
			g_forge.player_monitor_pos[local_p_abs][1] = g_forge.cam_y;
			g_forge.player_monitor_pos[local_p_abs][2] = g_forge.cam_z;
			g_forge.player_monitor_yaw[local_p_abs] = g_forge.cam_yaw;
			g_forge.player_monitor_pitch[local_p_abs] = g_forge.cam_pitch;
		}
		if (unit_idx != NONE)
		{
			struct unit_datum *u = (struct unit_datum *)object_try_and_get_and_verify_type(unit_idx, _object_mask_unit);
			if (u)
			{
				real_point3d u_pos;
				real_vector3d m_fwd, m_up, h_fwd, h_up;
				forge_compute_safe_spartan_stand_pos(g_forge.cam_x, g_forge.cam_y, g_forge.cam_z, &u_pos);
				euler_to_forward_up(g_forge.cam_yaw, g_forge.cam_pitch, g_forge.cam_roll, &m_fwd, &m_up);
				euler_to_forward_up(g_forge.cam_yaw, 0.0f, 0.0f, &h_fwd, &h_up);
				SET_FLAG(u->object.flags, _object_no_collisions_bit, TRUE);
				SET_FLAG(u->object.flags, _object_at_rest_bit, TRUE);
				SET_FLAG(u->object.damage_flags, _object_cannot_take_damage_bit, TRUE);
				SET_FLAG(u->object.damage_flags, _object_shield_depleted_bit, FALSE);
				u->object.body_vitality = 1.0f;
				u->object.shield_vitality = 1.0f;
				forge_hide_spartan_linked_attachments_and_children(unit_idx, 1);
				object_set_automatic_deactivation(unit_idx, FALSE);
				if (scenario_leaf_index_from_point(&u_pos) != NONE)
				{
					object_set_position(unit_idx, &u_pos, &h_fwd, &h_up);
				}
				else
				{
					u->object.position = u_pos;
					u->object.forward = h_fwd;
					u->object.up = h_up;
				}
				u->unit.desired_facing_vector = m_fwd;
				u->unit.desired_aiming_vector = m_fwd;
				u->unit.aiming_vector = m_fwd;
				u->unit.desired_looking_vector = m_fwd;
				u->unit.looking_vector = m_fwd;
				u->object.translational_velocity.i = 0.0f;
				u->object.translational_velocity.j = 0.0f;
				u->object.translational_velocity.k = 0.0f;
				u->object.angular_velocity.i = 0.0f;
				u->object.angular_velocity.j = 0.0f;
				u->object.angular_velocity.k = 0.0f;
			}
		}
	}
	else
	{
		int local_p_abs = forge_get_local_player_abs_index();
		if (local_p_abs >= 0 && local_p_abs < 128)
		{
			g_forge.player_is_monitor[local_p_abs] = 0;
			g_forge.player_has_monitor_pos[local_p_abs] = 0;
		}
	}

	/* Per-player Monitor vs Spartan visibility, smooth remote Monitor interpolation & Host/Client physics protection */
	if (player_data)
	{
		int local_p_abs = forge_get_local_player_abs_index();
		float lerp_t = (dt > 0.0f && dt < 0.25f) ? (1.0f - (float)exp((double)(-18.0f * dt))) : 0.35f;
		uint8_t slot_present[128];
		int s_i;
		long p_idx;

		memset(slot_present, 0, sizeof(slot_present));
		for (p_idx = data_next_index(player_data, NONE); p_idx != NONE; p_idx = data_next_index(player_data, p_idx))
		{
			struct player_datum *pl = player_get(p_idx);
			int p_abs = (int)DATUM_INDEX_TO_ABSOLUTE_INDEX(p_idx);
			if (!pl || p_abs < 0 || p_abs >= 128)
				continue;
			slot_present[p_abs] = 1;
			if (pl->unit_index == NONE)
			{
				if (p_abs != local_p_abs)
				{
					g_forge.player_is_monitor[p_abs] = 0;
					g_forge.player_has_monitor_pos[p_abs] = 0;
					g_forge.player_has_render_pos[p_abs] = 0;
				}
				s_player_last_unit_index[p_abs] = NONE;
				continue;
			}
			if (s_player_last_unit_index[p_abs] != pl->unit_index)
			{
				if (p_abs != local_p_abs && s_player_last_unit_index[p_abs] != NONE)
				{
					g_forge.player_is_monitor[p_abs] = 0;
					g_forge.player_has_monitor_pos[p_abs] = 0;
					g_forge.player_has_render_pos[p_abs] = 0;
				}
				s_player_last_unit_index[p_abs] = pl->unit_index;
			}

			{
				int is_mon = forge_is_unit_in_monitor_mode(pl->unit_index);
				forge_hide_spartan_linked_attachments_and_children(pl->unit_index, is_mon ? 1 : 0);
				if (is_mon && p_abs != local_p_abs &&
					g_forge.player_has_monitor_pos[p_abs])
				{
					struct unit_datum *u;
					if (!g_forge.player_has_render_pos[p_abs])
					{
						g_forge.player_has_render_pos[p_abs] = 1;
						g_forge.player_monitor_render_pos[p_abs][0] = g_forge.player_monitor_pos[p_abs][0];
						g_forge.player_monitor_render_pos[p_abs][1] = g_forge.player_monitor_pos[p_abs][1];
						g_forge.player_monitor_render_pos[p_abs][2] = g_forge.player_monitor_pos[p_abs][2];
						g_forge.player_monitor_render_yaw[p_abs] = g_forge.player_monitor_yaw[p_abs];
						g_forge.player_monitor_render_pitch[p_abs] = g_forge.player_monitor_pitch[p_abs];
					}
					else
					{
						float dyaw = g_forge.player_monitor_yaw[p_abs] - g_forge.player_monitor_render_yaw[p_abs];
						float dpitch = g_forge.player_monitor_pitch[p_abs] - g_forge.player_monitor_render_pitch[p_abs];
						while (dyaw > 3.14159265f) dyaw -= 6.2831853f;
						while (dyaw < -3.14159265f) dyaw += 6.2831853f;
						g_forge.player_monitor_render_pos[p_abs][0] += (g_forge.player_monitor_pos[p_abs][0] - g_forge.player_monitor_render_pos[p_abs][0]) * lerp_t;
						g_forge.player_monitor_render_pos[p_abs][1] += (g_forge.player_monitor_pos[p_abs][1] - g_forge.player_monitor_render_pos[p_abs][1]) * lerp_t;
						g_forge.player_monitor_render_pos[p_abs][2] += (g_forge.player_monitor_pos[p_abs][2] - g_forge.player_monitor_render_pos[p_abs][2]) * lerp_t;
						g_forge.player_monitor_render_yaw[p_abs] += dyaw * lerp_t;
						g_forge.player_monitor_render_pitch[p_abs] += dpitch * lerp_t;
					}

					/* Lock remote Monitor player's hidden biped directly to (rx, ry, rz - 0.65f) every frame
					 * on BOTH Server and Client with zero velocity so overhead player name tags never fall or snap! */
					u = (struct unit_datum *)object_try_and_get_and_verify_type(pl->unit_index, _object_mask_unit);
					if (u)
					{
						real_point3d u_pos;
						real_vector3d m_fwd, m_up, h_fwd, h_up;
						float rx = g_forge.player_monitor_render_pos[p_abs][0];
						float ry = g_forge.player_monitor_render_pos[p_abs][1];
						float rz = g_forge.player_monitor_render_pos[p_abs][2];
						u_pos.x = rx;
						u_pos.y = ry;
						u_pos.z = rz - 0.65f;
						if (scenario_leaf_index_from_point(&u_pos) == NONE)
							forge_compute_safe_spartan_stand_pos(rx, ry, rz, &u_pos);
						euler_to_forward_up(g_forge.player_monitor_render_yaw[p_abs], g_forge.player_monitor_render_pitch[p_abs], 0.0f, &m_fwd, &m_up);
						euler_to_forward_up(g_forge.player_monitor_render_yaw[p_abs], 0.0f, 0.0f, &h_fwd, &h_up);
						SET_FLAG(u->object.flags, _object_no_collisions_bit, TRUE);
						SET_FLAG(u->object.flags, _object_at_rest_bit, TRUE);
						SET_FLAG(u->object.damage_flags, _object_cannot_take_damage_bit, TRUE);
						SET_FLAG(u->object.damage_flags, _object_shield_depleted_bit, FALSE);
						u->object.body_vitality = 1.0f;
						u->object.shield_vitality = 1.0f;
						object_set_automatic_deactivation(pl->unit_index, FALSE);
						if (scenario_leaf_index_from_point(&u_pos) != NONE)
							object_set_position(pl->unit_index, &u_pos, &h_fwd, &h_up);
						else
						{
							u->object.position = u_pos;
							u->object.forward = h_fwd;
							u->object.up = h_up;
						}
						u->unit.desired_facing_vector = m_fwd;
						u->unit.desired_aiming_vector = m_fwd;
						u->unit.aiming_vector = m_fwd;
						u->unit.desired_looking_vector = m_fwd;
						u->unit.looking_vector = m_fwd;
						u->object.translational_velocity.i = 0.0f;
						u->object.translational_velocity.j = 0.0f;
						u->object.translational_velocity.k = 0.0f;
						u->object.angular_velocity.i = 0.0f;
						u->object.angular_velocity.j = 0.0f;
						u->object.angular_velocity.k = 0.0f;
					}
				}
			}
		}
		for (s_i = 0; s_i < 128; s_i++)
		{
			if (!slot_present[s_i])
			{
				g_forge.player_is_monitor[s_i] = 0;
				g_forge.player_has_monitor_pos[s_i] = 0;
				g_forge.player_has_render_pos[s_i] = 0;
				s_player_last_unit_index[s_i] = NONE;
			}
		}
	}

	/* Validate grabbed_object_index each tick so a despawned/recreated object never leaves a stale handle */
	if (g_forge.grabbed_object_index != NONE && !forge_valid_object_get(g_forge.grabbed_object_index))
	{
		if (g_forge.grabbed_live_index >= 0 && g_forge.grabbed_live_index < g_forge.live_instance_count)
			g_forge.live_instances[g_forge.grabbed_live_index].object_index = NONE;
		g_forge.grabbed_object_index = NONE;
	}

	cur_f1 = forge_action_down(FORGE_BIND_TOGGLE_MODE);
	cur_f2 = forge_action_down(FORGE_BIND_PALETTE);
	cur_f3 = (GetAsyncKeyState(0x72) & 0x8000) != 0; /* VK_F3: Forge Map Options / Canvas Mode */
	cur_f4 = forge_action_down(FORGE_BIND_THIRD_PERSON);
	cur_f5 = forge_action_down(FORGE_BIND_QUICK_SAVE);
	cur_f6 = forge_action_down(FORGE_BIND_NO_HUD);
	cur_home = (GetAsyncKeyState(VK_HOME) & 0x8000) != 0;
	cur_f8 = (GetAsyncKeyState(0x77) & 0x8000) != 0; /* VK_F8 */
	cur_esc = (GetAsyncKeyState(VK_ESCAPE) & 0x8000) != 0;
	cur_x = forge_action_down(FORGE_BIND_OBJECT_OPTIONS);
	cur_bk = ((GetAsyncKeyState(VK_BACK) & 0x8000) != 0) || forge_gp_button_down(FORGE_GP_B);
	cur_lmb = ((GetAsyncKeyState(VK_LBUTTON) & 0x8000) != 0) ||
			  (g_forge.active_modal == _forge_modal_none && forge_gp_button_down(FORGE_GP_A));
	cur_tab_cache = ((GetAsyncKeyState(VK_TAB) & 0x8000) != 0) || forge_gp_button_down(FORGE_GP_BACK);
	ctrl_down = (GetAsyncKeyState(VK_CONTROL) & 0x8000) != 0;
	cur_undo = (ctrl_down && (GetAsyncKeyState('Z') & 0x8000) != 0) ? 1 : 0;
	cur_redo = (ctrl_down && (GetAsyncKeyState('Y') & 0x8000) != 0) ? 1 : 0;
	cur_weld = (ctrl_down && (GetAsyncKeyState('G') & 0x8000) != 0) ? 1 : 0;
	cur_n = (GetAsyncKeyState('N') & 0x8000) != 0;
	cur_h = (GetAsyncKeyState('H') & 0x8000) != 0;
	cur_v = (GetAsyncKeyState('V') & 0x8000) != 0;
	cur_b = (GetAsyncKeyState('B') & 0x8000) != 0;
	cur_e = (GetAsyncKeyState('E') & 0x8000) != 0;
	cur_q = (GetAsyncKeyState('Q') & 0x8000) != 0;
	cur_rb = forge_gp_button_down(FORGE_GP_RB) ? 1 : 0;
	cur_lb = forge_gp_button_down(FORGE_GP_LB) ? 1 : 0;

	/* Contextual Nudge: when Nudge is active while holding an object, V & B drive Nudge Axes & Rot Step */
	if (g_forge.mode == _forge_mode_3d_monitor &&
		g_forge.active_modal == _forge_modal_none &&
		g_forge.grabbed_live_index >= 0 &&
		g_forge.nudge_mode_active &&
		!g_forge.koth_group_placing)
	{
		cur_x = 0;
	}

	if (forge_should_suppress_editor_input(
			ui_widgets_active() ? 1 : 0,
			(orig_network_chat_typing() || faber_social_is_typing() || faber_guide_is_open() || faber_credits_is_blocking_input() || ui_live_editor_active()) ? 1 : 0,
			console_is_active() ? 1 : 0))
	{
		float sup_dyaw = 0.0f, sup_dpitch = 0.0f;
		halo_linux_mouse_look(0, &sup_dyaw, &sup_dpitch);
		prev_f1 = cur_f1;
		prev_f2 = cur_f2;
		prev_f3 = cur_f3;
		prev_f4 = cur_f4;
		prev_f5 = cur_f5;
		prev_f6 = cur_f6;
		prev_home = cur_home;
		prev_f8 = cur_f8;
		prev_esc = cur_esc;
		prev_x = cur_x;
		prev_bk = cur_bk;
		prev_lmb = cur_lmb;
		prev_tab_cache = cur_tab_cache;
		prev_undo = cur_undo;
		prev_redo = cur_redo;
		prev_weld = cur_weld;
		prev_n = cur_n;
		prev_h = cur_h;
		prev_v = cur_v;
		prev_b = cur_b;
		prev_e = cur_e;
		prev_q = cur_q;
		prev_rb = cur_rb;
		prev_lb = cur_lb;
		g_forge.hold_to_delete_timer = 0.0f;
		s_del_fired = 0;
		return;
	}

	/* When holding an item on controller and both Palette & Object Options share FORGE_GP_X,
	 * route FORGE_GP_X to Object Properties instead of opening the Spawn Palette (unless keyboard F2 is pressed). */
	if (g_forge.grabbed_live_index >= 0 &&
		g_forge.active_modal != _forge_modal_spawn_palette &&
		g_forge.bind_gp[FORGE_BIND_PALETTE] == g_forge.bind_gp[FORGE_BIND_OBJECT_OPTIONS] &&
		!(g_forge.bind_vk[FORGE_BIND_PALETTE] > 0 && (GetAsyncKeyState(g_forge.bind_vk[FORGE_BIND_PALETTE]) & 0x8000)))
	{
		cur_f2 = 0;
	}

	/* F8 toggles Firefight Map Config & Trigger Modal in Forge 3D Mode; Shift+F8 hot-reloads UI Theme */
	if (cur_f8 && !prev_f8)
	{
		if ((GetAsyncKeyState(VK_SHIFT) & 0x8000) != 0)
		{
			forge_ui_theme_load(1);
			forge_set_status("Reloaded Forge UI Theme");
		}
		else if (g_forge_session_enabled && g_forge.mode == _forge_mode_3d_monitor && g_forge.active_modal != _forge_modal_save_copy_as)
		{
			if (g_forge.active_modal == _forge_modal_firefight_config)
			{
				g_forge.active_modal = _forge_modal_none;
			}
			else
			{
				if (g_forge.grabbed_live_index >= 0)
					forge_cancel_or_release_held_item();
				if (g_forge.edit_state.ff_config.starting_lives == 0)
					g_forge.edit_state.ff_config.starting_lives = 7;
				g_forge.active_modal = _forge_modal_firefight_config;
			}
		}
	}

	{
		int modal_before_hotkeys = g_forge.active_modal;
		int radial_uses_f2 = (forge_radial_selection_enabled() &&
							  config_string("forge.radial_bind") &&
							  strcmp(config_string("forge.radial_bind"), "f2_x") == 0);
		int allow_f1 = !(modal_before_hotkeys != _forge_modal_none && g_forge.using_controller &&
						 !(g_forge.bind_vk[FORGE_BIND_TOGGLE_MODE] > 0 &&
						   (GetAsyncKeyState(g_forge.bind_vk[FORGE_BIND_TOGGLE_MODE]) & 0x8000)));
		int allow_f4 = !(modal_before_hotkeys != _forge_modal_none &&
						 !(g_forge.bind_vk[FORGE_BIND_THIRD_PERSON] > 0 &&
						   (GetAsyncKeyState(g_forge.bind_vk[FORGE_BIND_THIRD_PERSON]) & 0x8000)));
		int allow_f5 = !(modal_before_hotkeys != _forge_modal_none && g_forge.using_controller &&
						 !(g_forge.bind_vk[FORGE_BIND_QUICK_SAVE] > 0 &&
						   (GetAsyncKeyState(g_forge.bind_vk[FORGE_BIND_QUICK_SAVE]) & 0x8000)));

		/* Suppress top-right health & shield bars while in Monitor mode or Clean Screenshot mode (preserve bottom-left radar otherwise) */
		hud_unit_set_hide_vitals(
			g_forge_session_enabled &&
			g_forge.initialized &&
			!forge_is_main_menu_active() &&
			(g_forge.mode == _forge_mode_3d_monitor ||
			 g_forge.no_hud_mode ||
			 g_forge.preview_capture_stage != 0));

		/* Radial Wheel hold-to-open and exclusive look-lock selection */
		if (forge_radial_selection_enabled() &&
			g_forge.mode == _forge_mode_3d_monitor &&
			modal_before_hotkeys == _forge_modal_none &&
			g_forge.grabbed_live_index < 0 &&
			!forge_action_down(FORGE_BIND_ROTATE_HOLD))
		{
			int cats[11];
			int nsectors = forge_radial_sector_list(cats);
			int hold_down = forge_radial_hold_is_down();

			g_forge.radial_sector_count = nsectors;
			if (hold_down && !g_forge.radial_prev_hold)
			{
				int k, found = 0;
				g_forge.radial_active = 1;
				g_forge.radial_cursor_x = 0.0f;
				g_forge.radial_cursor_y = 0.0f;
				for (k = 0; k < nsectors; k++)
				{
					if (cats[k] == (int)g_forge.current_category)
					{
						g_forge.radial_hovered_sector = k;
						found = 1;
						break;
					}
				}
				if (!found)
					g_forge.radial_hovered_sector = 0;
			}
			else if (g_forge.radial_active)
			{
				if (cur_esc && !prev_esc)
				{
					g_forge.radial_active = 0;
					prev_esc = 1;
				}
				else if (!hold_down || (cur_lmb && !prev_lmb))
				{
					int sec = g_forge.radial_hovered_sector;
					if (sec < 0 || sec >= nsectors)
						sec = 0;
					g_forge.current_category = (enum forge_palette_category)cats[sec];
					g_forge.palette_cursor = 0;
					g_forge.palette_scroll = 0;
					g_forge.radial_locked_category_mode = 1;
					g_forge.radial_locked_category = (int)g_forge.current_category;
					g_forge.active_modal = _forge_modal_spawn_palette;
					g_forge.h3_menu_stage = 1;
					g_forge.radial_active = 0;
					prev_lmb = 1;
				}
			}
			g_forge.radial_prev_hold = hold_down;
		}
		else
		{
			g_forge.radial_active = 0;
			g_forge.radial_prev_hold = 0;
		}

		/* Mode & modal hotkeys */
		if (cur_f1 && !prev_f1 && allow_f1)
		{
			forge_3d_toggle_mode();
		}
		/* Only allow F2 / Controller B to toggle Forge Palette while in Monitor mode */
		if (cur_f2 && !prev_f2 &&
			!(radial_uses_f2 && modal_before_hotkeys == _forge_modal_none))
		{
			if (g_forge.mode == _forge_mode_3d_monitor)
			{
				if (modal_before_hotkeys == _forge_modal_spawn_palette)
				{
					g_forge.active_modal = _forge_modal_none;
					g_forge.radial_locked_category_mode = 0;
				}
				else
				{
					if (g_forge.grabbed_live_index >= 0)
						forge_cancel_or_release_held_item();
					g_forge.radial_locked_category_mode = 0;
					g_forge.active_modal = _forge_modal_spawn_palette;
					g_forge.h3_menu_stage = 1; /* Unified single-stage tabbed menu: cycle categories with [<-] / [->] */
					if (g_forge.current_category == _forge_cat_bipeds ||
						g_forge.current_category == _forge_cat_ai_squads)
					{
						g_forge.current_category = _forge_cat_weapons;
					}
				}
			}
		}
		if (cur_f4 && !prev_f4 && allow_f4)
		{
			g_forge.third_person_view = !g_forge.third_person_view;
			forge_set_status("3rd-Person View: %s", g_forge.third_person_view ? "ON" : "OFF");
		}
		/* F6 toggles Clean Screenshot / No-HUD Mode in both Monitor & Spartan modes */
		if (cur_f6 && !prev_f6 && modal_before_hotkeys != _forge_modal_save_copy_as)
		{
			forge_set_no_hud_mode(!g_forge.no_hud_mode, 1);
		}
		/* Home toggles Dev Commands menu (gated to Forge / local-host sessions) */
		if (cur_home && !prev_home && forge_dev_commands_allowed() && modal_before_hotkeys != _forge_modal_save_copy_as)
		{
			if (modal_before_hotkeys == _forge_modal_dev_commands)
			{
				g_forge.active_modal = _forge_modal_none;
			}
			else
			{
				if (g_forge.grabbed_live_index >= 0)
					forge_cancel_or_release_held_item();
				forge_dev_commands_reload_ini();
				g_forge.dev_menu_cursor = 0;
				g_forge.dev_menu_scroll = 0;
				g_forge.active_modal = _forge_modal_dev_commands;
				s_dev_modal_just_opened = 1;
				s_prev_modal = _forge_modal_dev_commands;
			}
		}
		/* Smooth Photo FOV adjust with [ / ] while in Clean Screenshot / No-HUD mode */
		if (g_forge.no_hud_mode && g_forge.active_modal == _forge_modal_none)
		{
			int fov_dec = (GetAsyncKeyState(VK_OEM_4) & 0x8000) != 0;
			int fov_inc = (GetAsyncKeyState(VK_OEM_6) & 0x8000) != 0;
			if (fov_dec != fov_inc)
			{
				float fcur = (g_forge.photo_fov_deg >= 25.0f) ? g_forge.photo_fov_deg : 80.0f;
				fcur += (fov_inc ? 45.0f : -45.0f) * dt;
				if (fcur < 30.0f) fcur = 30.0f;
				if (fcur > 120.0f) fcur = 120.0f;
				g_forge.photo_fov_deg = fcur;
			}
		}
		/* F5 in-game is strictly for Quick Save only (available after initial save via Esc -> SAVE MAP..) */
		if (cur_f5 && !prev_f5 && allow_f5)
		{
			if (g_forge.has_saved_map_once && g_forge.save_map_name[0])
			{
				forge_ui_save_copy_as(g_forge.save_map_name);
			}
			else
			{
				forge_set_status("Use [Esc] -> SAVE MAP.. for initial save first");
			}
		}
		/* F3 toggles Forge Map Options / Canvas Mode modal */
		if (cur_f3 && !prev_f3 && g_forge.mode == _forge_mode_3d_monitor && modal_before_hotkeys != _forge_modal_save_copy_as)
		{
			if (modal_before_hotkeys == _forge_modal_map_options || modal_before_hotkeys == _forge_modal_monitor_avatar)
			{
				g_forge.active_modal = _forge_modal_none;
				g_forge.clear_stock_confirm_pending = 0;
			}
			else
			{
				if (g_forge.grabbed_live_index >= 0)
					forge_cancel_or_release_held_item();
				g_forge.map_options_cursor = 0;
				g_forge.clear_stock_confirm_pending = 0;
				g_forge.active_modal = _forge_modal_map_options;
			}
		}
		if (cur_x && !prev_x && g_forge.mode == _forge_mode_3d_monitor)
		{
			if (modal_before_hotkeys == _forge_modal_object_properties || modal_before_hotkeys == _forge_modal_map_options)
			{
				g_forge.active_modal = _forge_modal_none;
				g_forge.clear_stock_confirm_pending = 0;
			}
			else if (g_forge.grabbed_live_index >= 0)
			{
				s_props_target_live_idx = g_forge.grabbed_live_index;
				g_forge.active_modal = _forge_modal_object_properties;
				g_forge.props_cursor = 0;
				g_forge.props_scroll = 0;
			}
			else
			{
				int32_t aimed = forge_pick_aimed_live_instance(NULL);
				if (aimed >= 0)
				{
					s_props_target_live_idx = aimed;
					g_forge.active_modal = _forge_modal_object_properties;
					g_forge.props_cursor = 0;
					g_forge.props_scroll = 0;
				}
				else
				{
					g_forge.map_options_cursor = 0;
					g_forge.clear_stock_confirm_pending = 0;
					g_forge.active_modal = _forge_modal_map_options;
				}
			}
		}
		if (((cur_esc && !prev_esc) || (cur_bk && !prev_bk)) &&
			modal_before_hotkeys != _forge_modal_none &&
			modal_before_hotkeys != _forge_modal_save_copy_as &&
			modal_before_hotkeys != _forge_modal_monitor_avatar)
		{
			g_forge.active_modal = _forge_modal_none;
			g_forge.radial_locked_category_mode = 0;
			g_forge.clear_stock_confirm_pending = 0;
		}
		else if (cur_esc && !prev_esc &&
				 modal_before_hotkeys == _forge_modal_none &&
				 g_forge.mode == _forge_mode_3d_monitor &&
				 g_forge.grabbed_live_index >= 0)
		{
			forge_cancel_or_release_held_item();
		}

		/* Controller Hold {B} (~350ms) to cancel / drop held item back to original transform */
		if (g_forge.mode == _forge_mode_3d_monitor &&
			modal_before_hotkeys == _forge_modal_none &&
			g_forge.grabbed_live_index >= 0 &&
			forge_gp_button_down(FORGE_GP_B))
		{
			uint32_t now_ms = (uint32_t)system_milliseconds();
			if (s_gp_b_hold_start_ms == 0)
				s_gp_b_hold_start_ms = now_ms ? now_ms : 1;
			else if (!s_gp_b_hold_consumed && (now_ms - s_gp_b_hold_start_ms) >= 350)
			{
				s_gp_b_hold_consumed = 1;
				forge_cancel_or_release_held_item();
			}
		}
		else
		{
			s_gp_b_hold_start_ms = 0;
			s_gp_b_hold_consumed = 0;
		}
	}

	prev_f1 = cur_f1;
	prev_f2 = cur_f2;
	prev_f3 = cur_f3;
	prev_f4 = cur_f4;
	prev_f5 = cur_f5;
	prev_f6 = cur_f6;
	prev_home = cur_home;
	prev_f8 = cur_f8;
	prev_esc = cur_esc;
	prev_x = cur_x;

	if (g_forge.active_modal == _forge_modal_save_copy_as)
	{
		update_save_modal_input();
		prev_bk = cur_bk;
		prev_lmb = cur_lmb;
		return;
	}
	if (g_forge.active_modal == _forge_modal_dev_commands)
	{
		update_dev_commands_modal(1, gp_lx, gp_ly, 0, 1, 0, 1);
		prev_bk = cur_bk;
		prev_lmb = cur_lmb;
		return;
	}
	if (g_forge.active_modal == _forge_modal_firefight_config)
	{
		update_ff_config_modal(gp_lx, gp_ly, 0, 1, 0, 1);
		prev_bk = cur_bk;
		prev_lmb = cur_lmb;
		return;
	}

	cur_up = ((GetAsyncKeyState(VK_UP) & 0x8000) != 0) || forge_gp_button_down(FORGE_GP_DPAD_UP);
	cur_down = ((GetAsyncKeyState(VK_DOWN) & 0x8000) != 0) || forge_gp_button_down(FORGE_GP_DPAD_DOWN);
	cur_left = ((GetAsyncKeyState(VK_LEFT) & 0x8000) != 0) || forge_gp_button_down(FORGE_GP_DPAD_LEFT);
	cur_right = ((GetAsyncKeyState(VK_RIGHT) & 0x8000) != 0) || forge_gp_button_down(FORGE_GP_DPAD_RIGHT);
	if (g_forge.active_modal != _forge_modal_none)
	{
		uint32_t now_ms = (uint32_t)system_milliseconds();
		if (now_ms - s_last_stick_nav_ms >= 150)
		{
			if (gp_ly > 0.55f)       { cur_up = 1; prev_up = 0; s_last_stick_nav_ms = now_ms; }
			else if (gp_ly < -0.55f) { cur_down = 1; prev_down = 0; s_last_stick_nav_ms = now_ms; }
			else if (gp_lx < -0.55f) { cur_left = 1; prev_left = 0; s_last_stick_nav_ms = now_ms; }
			else if (gp_lx > 0.55f)  { cur_right = 1; prev_right = 0; s_last_stick_nav_ms = now_ms; }
		}
	}
	cur_enter = ((GetAsyncKeyState(VK_RETURN) & 0x8000) != 0) || forge_gp_button_down(FORGE_GP_A);
	cur_rot = (g_forge.active_modal == _forge_modal_none) ? forge_action_down(FORGE_BIND_ROTATE_HOLD) : 0;
	cur_g = (g_forge.active_modal == _forge_modal_none && !cur_rot && !ctrl_down) ? forge_action_down(FORGE_BIND_ROT_SNAP) : 0;
	cur_z = (g_forge.active_modal == _forge_modal_none && !ctrl_down) ? forge_action_down(FORGE_BIND_SNAP_FLOOR) : 0;
	cur_f = (g_forge.active_modal == _forge_modal_none) ? forge_action_down(FORGE_BIND_SNAP_SURFACE) : 0;
	cur_del = (g_forge.active_modal == _forge_modal_none &&
			   ((!cur_rot && forge_action_down(FORGE_BIND_DELETE_OBJECT)) ||
				(GetAsyncKeyState(VK_BACK) & 0x8000))) != 0;
	cur_copy = (g_forge.active_modal == _forge_modal_none && !cur_rot) ? forge_action_down(FORGE_BIND_COPY_OBJECT) : 0;

	/* Unified Tabbed Spawn Palette Menu: [<-] / [->] switches category, [Up] / [Down] / Scroll selects item */
	if (g_forge.active_modal == _forge_modal_spawn_palette)
	{
		int filtered[512];
		int fcount;
		int const visible_rows = 10;

		g_forge.h3_menu_stage = 1;
		if (g_forge.radial_locked_category_mode)
		{
			g_forge.current_category = (enum forge_palette_category)g_forge.radial_locked_category;
		}
		else
		{
			if ((g_forge.current_category == _forge_cat_bipeds ||
				 g_forge.current_category == _forge_cat_ai_squads) &&
				get_filtered_catalog_indices_for_cat(g_forge.current_category, NULL, 1) <= 0)
			{
				g_forge.current_category = _forge_cat_weapons;
			}

			if (cur_left && !prev_left)
			{
				do {
					g_forge.current_category = (enum forge_palette_category)(
						(g_forge.current_category + NUMBER_OF_FORGE_PALETTE_CATEGORIES - 1) % NUMBER_OF_FORGE_PALETTE_CATEGORIES);
				} while ((g_forge.current_category == _forge_cat_bipeds ||
						  g_forge.current_category == _forge_cat_ai_squads) &&
						 get_filtered_catalog_indices_for_cat(g_forge.current_category, NULL, 1) <= 0);
				g_forge.palette_cursor = 0;
				g_forge.palette_scroll = 0;
			}
			if (cur_right && !prev_right)
			{
				do {
					g_forge.current_category = (enum forge_palette_category)(
						(g_forge.current_category + 1) % NUMBER_OF_FORGE_PALETTE_CATEGORIES);
				} while ((g_forge.current_category == _forge_cat_bipeds ||
						  g_forge.current_category == _forge_cat_ai_squads) &&
						 get_filtered_catalog_indices_for_cat(g_forge.current_category, NULL, 1) <= 0);
				g_forge.palette_cursor = 0;
				g_forge.palette_scroll = 0;
			}
		}

		fcount = get_filtered_catalog_indices(filtered, 512);
		if (g_forge.palette_cursor >= fcount)
			g_forge.palette_cursor = (fcount > 0) ? (fcount - 1) : 0;
		if (g_forge.palette_scroll > g_forge.palette_cursor)
			g_forge.palette_scroll = g_forge.palette_cursor;

		if (cur_up && !prev_up && g_forge.palette_cursor > 0)
		{
			g_forge.palette_cursor--;
			if (g_forge.palette_cursor < g_forge.palette_scroll)
				g_forge.palette_scroll = g_forge.palette_cursor;
		}
		if (cur_down && !prev_down && g_forge.palette_cursor + 1 < fcount)
		{
			g_forge.palette_cursor++;
			if (g_forge.palette_cursor >= g_forge.palette_scroll + visible_rows)
				g_forge.palette_scroll = g_forge.palette_cursor - (visible_rows - 1);
		}
		if (cur_tab_cache && !prev_tab_cache && fcount > 0 && g_forge.palette_cursor < fcount)
		{
			struct forge_catalog_entry const *ce = &g_forge.catalog[filtered[g_forge.palette_cursor]];
			if (ce->source_cache_id == 0)
			{
				forge_cache_active_map_tag(ce->group_tag, ce->tag_path);
				prev_tab_cache = 1;
				goto update_prev_keys;
			}
		}
		if (cur_enter && !prev_enter && fcount > 0 && g_forge.palette_cursor < fcount)
		{
			struct forge_catalog_entry const *ce = &g_forge.catalog[filtered[g_forge.palette_cursor]];
			real_vector3d cam_fwd, cam_up;
			real_point3d ray_orig;
			real_vector3d ray_vec;
			struct collision_result coll;
			unsigned long cflags = FLAG(_collision_test_structure_bit) |
								   FLAG(_collision_test_objects_bit) |
								   FLAG(_collision_test_front_facing_surfaces_bit);
			long p_idx = local_player_get_player_index(0);
			struct player_datum *pl = (p_idx != NONE) ? player_try_and_get(p_idx) : NULL;
			long local_unit = pl ? pl->unit_index : NONE;
			float spawn_dist = 4.5f;
			float sx, sy, sz;
			int32_t spawned_idx = -1;

			if (g_forge.grabbed_live_index >= 0)
				forge_cancel_or_release_held_item();

			/* Perform a fresh raycast along the current camera view ray so newly spawned items
			 * stick directly to the placement cursor and camera angle! */
			euler_to_forward_up(g_forge.cam_yaw, g_forge.cam_pitch, g_forge.cam_roll, &cam_fwd, &cam_up);
			ray_orig.x = g_forge.cam_x;
			ray_orig.y = g_forge.cam_y;
			ray_orig.z = g_forge.cam_z;
			ray_vec.i = cam_fwd.i * 20.0f;
			ray_vec.j = cam_fwd.j * 20.0f;
			ray_vec.k = cam_fwd.k * 20.0f;
			memset(&coll, 0, sizeof(coll));
			if (collision_test_vector(cflags, &ray_orig, &ray_vec, local_unit, &coll))
			{
				float dx = coll.point.x - g_forge.cam_x;
				float dy = coll.point.y - g_forge.cam_y;
				float dz = coll.point.z - g_forge.cam_z;
				spawn_dist = (float)sqrt((double)(dx * dx + dy * dy + dz * dz));
				if (spawn_dist < 1.5f) spawn_dist = 1.5f;
				if (spawn_dist > 20.0f) spawn_dist = 20.0f;
				g_forge.ray_hit_valid = 1;
				g_forge.ray_hit_x = coll.point.x;
				g_forge.ray_hit_y = coll.point.y;
				g_forge.ray_hit_z = coll.point.z;
				sx = coll.point.x;
				sy = coll.point.y;
				sz = coll.point.z + 0.08f;
			}
			else
			{
				spawn_dist = 4.5f;
				sx = g_forge.cam_x + cam_fwd.i * spawn_dist;
				sy = g_forge.cam_y + cam_fwd.j * spawn_dist;
				sz = g_forge.cam_z + cam_fwd.k * spawn_dist;
			}

			g_forge.koth_group_placing = 0;

			/* Item 4: Spawning [KOTH] Hill Marker drops a 4m diameter circle made of 10 linked points! */
			if (ce->group_tag == 'flag' && strstr(ce->tag_path, "koth") != NULL)
			{
				int cand_id, j, k, used;
				int16_t hill_id = 0;
				float r_init = 2.0f * (1.0f / 3.048f); /* 2.0m radius = 4.0m diameter in Halo world units */

				for (cand_id = 0; cand_id < 16; cand_id++)
				{
					used = 0;
					for (j = 0; j < g_forge.live_instance_count; j++)
					{
						if (g_forge.live_instances[j].active &&
							g_forge.live_instances[j].group_tag == 'flag' &&
							g_forge.live_instances[j].netgame_flag_type == 8 &&
							g_forge.live_instances[j].team_designator == cand_id)
						{
							used = 1;
							break;
						}
					}
					if (!used)
					{
						hill_id = (int16_t)cand_id;
						break;
					}
				}

				g_forge.koth_group_hill_id = hill_id;
				g_forge.koth_group_radius = r_init;
				for (k = 0; k < 10; k++)
				{
					float ang = (float)k * (6.283185307f / 10.0f);
					float nx = sx + r_init * (float)cos((double)ang);
					float ny = sy + r_init * (float)sin((double)ang);
					int32_t nidx = forge_3d_spawn_object_at(
						ce->group_tag,
						ce->tag_path,
						ce->source_cache_id,
						nx, ny, sz,
						ang, 0.0f, 0.0f,
						hill_id,
						1);
					g_forge.koth_group_live_indices[k] = nidx;
					if (k == 0)
						spawned_idx = nidx;
				}
				if (spawned_idx >= 0)
					g_forge.koth_group_placing = 1;
			}
			else
			{
				spawned_idx = forge_3d_spawn_object_at(
					ce->group_tag,
					ce->tag_path,
					ce->source_cache_id,
					sx, sy, sz,
					g_forge.cam_yaw, 0.0f, 0.0f,
					0,
					1);
			}

			/* Hitting Enter confirms the previewed item and attaches it to the placement beam */
			if (!(GetAsyncKeyState(VK_SHIFT) & 0x8000))
			{
				g_forge.active_modal = _forge_modal_none;
				g_forge.radial_locked_category_mode = 0;
				if (spawned_idx >= 0 && g_forge.mode == _forge_mode_3d_monitor)
				{
					g_forge.grabbed_live_index = spawned_idx;
					g_forge.grabbed_object_index = g_forge.live_instances[spawned_idx].object_index;
					g_forge.grabbed_is_new_spawn = 1;
					g_forge.grab_distance = spawn_dist;
					g_forge.grab_yaw = g_forge.cam_yaw;
					g_forge.grab_pitch = 0.0f;
					g_forge.grab_roll = 0.0f;
					if (g_forge.koth_group_placing)
					{
						forge_set_status("KOTH Hill #%d   [C+Scroll] Radius",
							g_forge.koth_group_hill_id);
					}
					else
					{
						forge_set_status("Holding %s", ce->display_name);
					}
				}
			}
			/* Prevent this same Enter/A press from immediately dropping the newly spawned item */
			prev_enter = 1;
			prev_lmb = 1;
			goto update_prev_keys;
		}
		goto update_prev_keys;
	}

	/* Forge Map Options / Canvas Mode Modal ([F3], or [V] when not holding/aiming at an object) */
	if (g_forge.active_modal == _forge_modal_map_options)
	{
		int is_host_or_local = (game_connection() != _game_connection_network_client) ? 1 : 0;
		int const num_rows = is_host_or_local ? 8 : 6;
		int const perm_row = is_host_or_local ? 6 : -1;
		int const clear_row = is_host_or_local ? 7 : -1;
		int step_up = (cur_up && !prev_up) ? 1 : 0;
		int step_down = (cur_down && !prev_down) ? 1 : 0;
		int dir = (cur_left && !prev_left) ? -1 : ((cur_right && !prev_right) ? 1 : 0);
		int enter_pressed = (cur_enter && !prev_enter) ? 1 : 0;
		int wheel_notches = 0;

		platform_scoreboard_scroll(1, &wheel_notches, NULL);
		if (wheel_notches < 0)
			step_up = 1;
		else if (wheel_notches > 0)
			step_down = 1;

		if (g_forge.map_options_cursor < 0 || g_forge.map_options_cursor >= num_rows)
			g_forge.map_options_cursor = 0;

		if (step_up && g_forge.map_options_cursor > 0)
		{
			g_forge.map_options_cursor--;
			g_forge.clear_stock_confirm_pending = 0;
		}
		if (step_down && g_forge.map_options_cursor < num_rows - 1)
		{
			g_forge.map_options_cursor++;
			g_forge.clear_stock_confirm_pending = 0;
		}

		if (g_forge.map_options_cursor == 4)
		{
			if (dir != 0)
			{
				g_forge.clear_stock_confirm_pending = 0;
				g_forge.monitor_avatar = (g_forge.monitor_avatar + dir + NUMBER_OF_FORGE_MONITOR_AVATARS) % NUMBER_OF_FORGE_MONITOR_AVATARS;
				forge_monitor_avatar_invalidate_cache();
				forge_controls_save();
				forge_broadcast_local_monitor_avatar();
				if (g_forge.monitor_avatar != _forge_avatar_guilty_spark &&
					!forge_monitor_avatar_is_available(g_forge.monitor_avatar))
				{
					forge_set_status("Sentinel needs campaign maps - using 343 Guilty Spark fallback");
				}
				else
				{
					forge_set_status("Monitor Avatar: %s", forge_monitor_avatar_name(g_forge.monitor_avatar));
				}
			}
			else if (enter_pressed)
			{
				g_forge.clear_stock_confirm_pending = 0;
				g_forge.avatar_modal_return_modal = _forge_modal_map_options;
				g_forge.avatar_modal_cursor = g_forge.monitor_avatar;
				g_forge.active_modal = _forge_modal_monitor_avatar;
				prev_enter = 1;
				prev_lmb = 1;
			}
		}
		else if (g_forge.map_options_cursor == 5 && (dir != 0 || enter_pressed))
		{
			int delta = (dir != 0) ? dir : 1;
			g_forge.clear_stock_confirm_pending = 0;
			g_forge.monitor_hud_mode = (g_forge.monitor_hud_mode + delta + NUMBER_OF_FORGE_MONITOR_HUD_MODES) % NUMBER_OF_FORGE_MONITOR_HUD_MODES;
			forge_controls_save();
			forge_set_status("Monitor Visor HUD: %s", forge_monitor_hud_mode_name(g_forge.monitor_hud_mode));
		}
		else if ((g_forge.map_options_cursor < 4 || g_forge.map_options_cursor == perm_row) && (dir != 0 || enter_pressed))
		{
			int delta = (dir != 0) ? dir : 1;
			g_forge.clear_stock_confirm_pending = 0;
			switch (g_forge.map_options_cursor)
			{
				case 0:
					g_forge.hold_to_delete_enabled = !g_forge.hold_to_delete_enabled;
					break;
				case 1:
					g_forge.held_facing_mode = !g_forge.held_facing_mode;
					break;
				case 2:
					g_forge.grab_min_distance += (float)delta * 0.5f;
					if (g_forge.grab_min_distance < 0.5f) g_forge.grab_min_distance = 0.5f;
					if (g_forge.grab_min_distance > 8.0f) g_forge.grab_min_distance = 8.0f;
					if (g_forge.grab_min_distance > g_forge.grab_max_distance - 1.0f)
						g_forge.grab_min_distance = g_forge.grab_max_distance - 1.0f;
					break;
				case 3:
					g_forge.grab_max_distance += (float)delta * 2.5f;
					if (g_forge.grab_max_distance < 6.0f) g_forge.grab_max_distance = 6.0f;
					if (g_forge.grab_max_distance > 60.0f) g_forge.grab_max_distance = 60.0f;
					if (g_forge.grab_max_distance < g_forge.grab_min_distance + 1.0f)
						g_forge.grab_max_distance = g_forge.grab_min_distance + 1.0f;
					break;
				case 6:
					if (is_host_or_local)
					{
						int next_perm = forge_server_get_edit_permission() ? FORGE_PERM_ALL_PLAYERS : FORGE_PERM_HOST_ONLY;
						forge_server_set_edit_permission(next_perm);
					}
					break;
				default:
					break;
			}
			forge_controls_save();
		}
		else if (clear_row >= 0 && g_forge.map_options_cursor == clear_row && enter_pressed)
		{
			if (!g_forge.clear_stock_confirm_pending)
			{
				g_forge.clear_stock_confirm_pending = 1;
				forge_set_status("Press [ENTER] / {A} again to clear all stock objects");
			}
			else
			{
				forge_clear_all_stock_objects();
				g_forge.active_modal = _forge_modal_none;
				prev_enter = 1;
			}
		}
		goto update_prev_keys;
	}

	/* FORGE MONITOR AVATAR SELECTOR MODAL (Dedicated Gallery + 3D Turntable) */
	if (g_forge.active_modal == _forge_modal_monitor_avatar)
	{
		int step_up = (cur_up && !prev_up) ? 1 : 0;
		int step_down = (cur_down && !prev_down) ? 1 : 0;
		int dir = (cur_left && !prev_left) ? -1 : ((cur_right && !prev_right) ? 1 : 0);
		int enter_pressed = (cur_enter && !prev_enter) ? 1 : 0;
		int back_pressed = (cur_bk && !prev_bk) || (cur_esc && !prev_esc);
		int wheel_notches = 0;

		platform_scoreboard_scroll(1, &wheel_notches, NULL);
		if (wheel_notches < 0)
			step_up = 1;
		else if (wheel_notches > 0)
			step_down = 1;

		if (back_pressed)
		{
			int ret = g_forge.avatar_modal_return_modal;
			g_forge.active_modal = (ret == _forge_modal_map_options) ? _forge_modal_map_options : _forge_modal_none;
			prev_enter = 1;
			prev_lmb = 1;
			goto update_prev_keys;
		}
		if (g_forge.avatar_modal_cursor < 0 || g_forge.avatar_modal_cursor > 3)
			g_forge.avatar_modal_cursor = 0;

		if (step_up)
			g_forge.avatar_modal_cursor = (g_forge.avatar_modal_cursor + 3) % 4;
		if (step_down)
			g_forge.avatar_modal_cursor = (g_forge.avatar_modal_cursor + 1) % 4;

		if (g_forge.avatar_modal_cursor < NUMBER_OF_FORGE_MONITOR_AVATARS)
		{
			if (enter_pressed)
			{
				g_forge.monitor_avatar = g_forge.avatar_modal_cursor;
				forge_monitor_avatar_invalidate_cache();
				forge_controls_save();
				forge_broadcast_local_monitor_avatar();
				if (g_forge.monitor_avatar != _forge_avatar_guilty_spark &&
					!forge_monitor_avatar_is_available(g_forge.monitor_avatar))
				{
					forge_set_status("Sentinel needs campaign maps - using 343 Guilty Spark fallback");
				}
				else
				{
					forge_set_status("Monitor Avatar equipped: %s", forge_monitor_avatar_name(g_forge.monitor_avatar));
				}
			}
		}
		else if (g_forge.avatar_modal_cursor == NUMBER_OF_FORGE_MONITOR_AVATARS && (dir != 0 || enter_pressed))
		{
			int delta = (dir != 0) ? dir : 1;
			g_forge.monitor_hud_mode = (g_forge.monitor_hud_mode + delta + NUMBER_OF_FORGE_MONITOR_HUD_MODES) % NUMBER_OF_FORGE_MONITOR_HUD_MODES;
			forge_controls_save();
			forge_set_status("Monitor Visor HUD: %s", forge_monitor_hud_mode_name(g_forge.monitor_hud_mode));
		}
		else if (g_forge.avatar_modal_cursor == NUMBER_OF_FORGE_MONITOR_AVATARS + 1 && (dir != 0 || enter_pressed))
		{
			g_forge.third_person_view = !g_forge.third_person_view;
			forge_set_status("3rd-Person View: %s", g_forge.third_person_view ? "ON" : "OFF");
		}
		goto update_prev_keys;
	}

	/* Scrollable Object Properties Modal (Physics, Respawn, Weld Group, Precision Nudge, Firefight Spawn, Cache Tag) */
	if (g_forge.active_modal == _forge_modal_object_properties && forge_get_active_props_live_index() >= 0)
	{
		int32_t live_idx = forge_get_active_props_live_index();
		struct forge_live_instance *inst = &g_forge.live_instances[live_idx];
		uint8_t row_ids[FORGE_MAX_PROP_ROWS];
		char dummy_labels[FORGE_MAX_PROP_ROWS][40];
		char dummy_values[FORGE_MAX_PROP_ROWS][48];
		int row_cnt = forge_build_object_prop_rows(live_idx, row_ids, dummy_labels, dummy_values);
		int const visible_rows = 8;
		int max_props_row = (row_cnt > 0) ? (row_cnt - 1) : 0;
		int dir = (cur_left && !prev_left) ? -1 : ((cur_right && !prev_right) || (cur_enter && !prev_enter) ? 1 : 0);
		int step_up = (cur_up && !prev_up) ? 1 : 0;
		int step_down = (cur_down && !prev_down) ? 1 : 0;
		int wheel_notches = 0;
		int prop_changed = 0;

		platform_scoreboard_scroll(1, &wheel_notches, NULL);
		if (wheel_notches < 0)
			step_up = 1;
		else if (wheel_notches > 0)
			step_down = 1;

		if (g_forge.props_cursor > max_props_row)
			g_forge.props_cursor = max_props_row;
		if (g_forge.props_cursor < 0)
			g_forge.props_cursor = 0;

		if (step_up && g_forge.props_cursor > 0)
			g_forge.props_cursor--;
		if (step_down && g_forge.props_cursor < max_props_row)
			g_forge.props_cursor++;

		if (g_forge.props_scroll > g_forge.props_cursor)
			g_forge.props_scroll = g_forge.props_cursor;
		if (g_forge.props_cursor >= g_forge.props_scroll + visible_rows)
			g_forge.props_scroll = g_forge.props_cursor - (visible_rows - 1);
		if (g_forge.props_scroll < 0)
			g_forge.props_scroll = 0;

		if (dir != 0 && row_cnt > 0)
		{
			uint8_t sel_id = row_ids[g_forge.props_cursor];
			int cur_type = FORGE_FF_UNPACK_TYPE(inst->team_designator);
			int cur_rnd  = FORGE_FF_UNPACK_ROUND(inst->team_designator);
			int cur_wav  = FORGE_FF_UNPACK_WAVE(inst->team_designator);
			switch (sel_id)
			{
				case FORGE_PROP_FF_TYPE:
					cur_type = (cur_type + NUMBER_OF_FORGE_FF_SPAWN_TYPES + dir) % NUMBER_OF_FORGE_FF_SPAWN_TYPES;
					inst->team_designator = FORGE_FF_PACK_USAGE(cur_type, cur_rnd, cur_wav);
					prop_changed = 1;
					break;
				case FORGE_PROP_FF_ROUNDS:
					cur_rnd = (cur_rnd + NUMBER_OF_FORGE_FF_ROUND_FILTERS + dir) % NUMBER_OF_FORGE_FF_ROUND_FILTERS;
					inst->team_designator = FORGE_FF_PACK_USAGE(cur_type, cur_rnd, cur_wav);
					prop_changed = 1;
					break;
				case FORGE_PROP_FF_WAVES:
					cur_wav = (cur_wav + NUMBER_OF_FORGE_FF_WAVE_FILTERS + dir) % NUMBER_OF_FORGE_FF_WAVE_FILTERS;
					inst->team_designator = FORGE_FF_PACK_USAGE(cur_type, cur_rnd, cur_wav);
					prop_changed = 1;
					break;
				case FORGE_PROP_FF_RADIUS:
					{
						float r = (inst->ff_radius >= 2.0f) ? inst->ff_radius : 6.0f;
						r += (float)dir * 1.0f;
						if (r < 2.0f) r = 30.0f;
						else if (r > 30.0f) r = 2.0f;
						inst->ff_radius = r;
					}
					prop_changed = 1;
					break;
				case FORGE_PROP_FF_TRIG_CHAN:
					inst->ff_trigger_channel = (uint8_t)((inst->ff_trigger_channel + 8 + dir) % 8);
					prop_changed = 1;
					break;
				case FORGE_PROP_FF_TRIG_COND:
					inst->ff_trigger_cond = (uint8_t)((inst->ff_trigger_cond + 8 + dir) % 8);
					prop_changed = 1;
					break;
				case FORGE_PROP_FF_TRIG_ACT:
					inst->ff_trigger_action = (uint8_t)((inst->ff_trigger_action + 8 + dir) % 8);
					prop_changed = 1;
					break;
				case FORGE_PROP_TEAM_OR_CHANNEL:
					if (inst->group_tag == 'spwn')
					{
						int cur_t = (inst->team_designator >= 0 && inst->team_designator <= 2) ? (int)inst->team_designator : 2;
						inst->team_designator = (int16_t)((cur_t + 3 + dir) % 3);
					}
					else if (inst->group_tag == 'flag' &&
						(inst->netgame_flag_type == _netgame_flag_ctf_flag || inst->netgame_flag_type == _netgame_flag_ctf_vehicle))
					{
						int cur_t = (inst->team_designator == 1) ? 1 : 0;
						inst->team_designator = (int16_t)((cur_t + 2 + dir) % 2);
					}
					else if (inst->group_tag == 'flag' &&
						(inst->netgame_flag_type == _netgame_flag_race_track || inst->netgame_flag_type == _netgame_flag_race_vehicle))
					{
						inst->team_designator = (int16_t)((inst->team_designator + 32 + dir) % 32);
					}
					else
					{
						inst->team_designator = (int16_t)((inst->team_designator + 16 + dir) % 16);
					}
					prop_changed = 1;
					break;
				case FORGE_PROP_PHYSICS_MODE:
					inst->physics_mode = (uint8_t)(((int)inst->physics_mode + NUMBER_OF_FORGE_PHYSICS_MODES + dir) % NUMBER_OF_FORGE_PHYSICS_MODES);
					if (inst->object_index != NONE)
					{
						forge_3d_move_instance_ext(
							live_idx,
							inst->x, inst->y, inst->z,
							inst->yaw, inst->pitch, inst->roll,
							(g_forge.grabbed_live_index == live_idx) ? 1 : 0, 0);
					}
					prop_changed = 1;
					break;
				case FORGE_PROP_RESPAWN_TIMER:
					{
						static int16_t const s_obj_respawn_opts[7] = { 0, 15, 30, 60, 90, 120, 180 };
						int cur_idx = 0, k;
						for (k = 0; k < 7; k++)
						{
							if (s_obj_respawn_opts[k] == inst->respawn_timer_sec)
							{
								cur_idx = k;
								break;
							}
						}
						cur_idx = (cur_idx + 7 + dir) % 7;
						inst->respawn_timer_sec = s_obj_respawn_opts[cur_idx];
					}
					inst->death_tick = -1;
					prop_changed = 1;
					break;
				case FORGE_PROP_WELD_GROUP:
					inst->group_id = (uint8_t)(((int)inst->group_id + (FORGE_MAX_WELD_GROUPS + 1) + dir) % (FORGE_MAX_WELD_GROUPS + 1));
					if (inst->group_id >= 1 && inst->group_id <= FORGE_MAX_WELD_GROUPS)
						g_forge.active_weld_group = inst->group_id;
					if (g_forge.grabbed_live_index == live_idx)
						forge_weld_capture_followers(live_idx);
					prop_changed = 1;
					break;
				case FORGE_PROP_GAMETYPE_MODE:
					inst->gametype_flags = cycle_gametype_flags(inst->gametype_flags, dir);
					prop_changed = 1;
					break;
				case FORGE_PROP_PRECISION_NUDGE:
					g_forge.nudge_mode_active = !g_forge.nudge_mode_active;
					if (g_forge.nudge_mode_active)
					{
						static float const s_nudge_steps[4] = { 0.01f, 0.05f, 0.10f, 0.25f };
						int sidx = g_forge.nudge_step_index & 3;
						int rdeg = (g_forge.nudge_rot_step_index == 1) ? 5 : 1;
						forge_set_status("Precision Nudge ON (Step %.2fu | %s | %d deg)",
							s_nudge_steps[sidx],
							g_forge.nudge_use_camera_axes ? "CAMERA" : "WORLD",
							rdeg);
					}
					else
					{
						forge_set_status("Precision Nudge OFF");
					}
					break;
				case FORGE_PROP_ROT_SNAP:
					g_forge.snap_mode = (enum forge_snap_angle_mode)((g_forge.snap_mode + NUMBER_OF_FORGE_SNAP_MODES + dir) % NUMBER_OF_FORGE_SNAP_MODES);
					break;
				case FORGE_PROP_DROP_TO_FLOOR:
					if (g_forge.grabbed_live_index >= 0)
					{
						cur_z = 1;
					}
					else
					{
						real_point3d down_orig;
						real_vector3d down_vec;
						struct collision_result gcoll;
						long ignore_obj = forge_valid_object_get(inst->object_index) ? inst->object_index : NONE;
						down_orig.x = inst->x;
						down_orig.y = inst->y;
						down_orig.z = inst->z + 2.0f;
						down_vec.i = 0.0f;
						down_vec.j = 0.0f;
						down_vec.k = -200.0f;
						memset(&gcoll, 0, sizeof(gcoll));
						if (forge_collision_test_vector(
							FLAG(_collision_test_structure_bit) | FLAG(_collision_test_objects_bit) | FLAG(_collision_test_front_facing_surfaces_bit),
							&down_orig, &down_vec, ignore_obj, &gcoll))
						{
							struct forge_live_instance before_snap = *inst;
							uint32_t tx_id = forge_undo_begin_tx();
							float new_z = gcoll.point.z + 0.08f;
							forge_3d_move_instance(live_idx, inst->x, inst->y, new_z, inst->yaw, inst->pitch, inst->roll, 1);
							forge_undo_push_record(tx_id, _undo_op_transform, live_idx, &before_snap, inst);
							forge_server_mark_dirty();
							forge_set_status("Snapped to Floor (Z=%.2f)", new_z);
						}
					}
					break;
				case FORGE_PROP_DELETE_OBJECT:
					if (cur_enter && !prev_enter)
					{
						s_props_orig_live_idx = -1;
						s_props_target_live_idx = -1;
						if (g_forge.grabbed_live_index >= 0)
							forge_delete_held_item_or_group();
						else
							forge_delete_instance_or_weld_group_with_undo(live_idx, 1);
						g_forge.active_modal = _forge_modal_none;
						goto update_prev_keys;
					}
					break;
				case FORGE_PROP_CACHE_TAG:
					if (cur_enter && !prev_enter)
					{
						if (forge_cache_active_map_tag(inst->group_tag, inst->tag_path) == 0)
						{
							inst->source_cache_id = 2;
							if (g_forge.props_cursor > 0)
								g_forge.props_cursor--;
						}
						goto update_prev_keys;
					}
					break;
				default:
					break;
			}

			if (prop_changed)
			{
				forge_sync_instance_extended_props_to_edit_state(live_idx);
				forge_server_mark_dirty();
				if (forge_is_multiplayer_session())
					forge_network_send_object_props(live_idx);
			}
		}
	}

	if (g_forge.mode == _forge_mode_3d_monitor)
	{
		float boost = ((GetAsyncKeyState(VK_SHIFT) & 0x8000) != 0) ? 2.5f : 1.0f;
		float spd = g_forge.cam_speed * g_forge.controller_fly_speed * boost * dt;
		float dyaw = 0.0f, dpitch = 0.0f;
		int rot_holding = 0;
		real_vector3d fwd, up, right_vec;

		/* Undo / Redo & Weld Group Keyboard Shortcuts in Monitor Mode */
		if (g_forge.active_modal == _forge_modal_none)
		{
			if (cur_undo && !prev_undo)
			{
				if (g_forge.grabbed_live_index >= 0)
				{
					forge_cancel_or_release_held_item();
				}
				else
				{
					forge_undo_step();
					forge_server_mark_dirty();
				}
			}
			else if (cur_redo && !prev_redo && g_forge.grabbed_live_index < 0)
			{
				forge_redo_step();
				forge_server_mark_dirty();
			}
			else if (cur_weld && !prev_weld)
			{
				if (GetAsyncKeyState(VK_SHIFT) & 0x8000)
				{
					g_forge.active_weld_group = (uint8_t)((g_forge.active_weld_group % FORGE_MAX_WELD_GROUPS) + 1);
					forge_set_status("Active Weld Group: #%d (%d member%s)",
						(int)g_forge.active_weld_group,
						forge_weld_count_group_members(g_forge.active_weld_group),
						forge_weld_count_group_members(g_forge.active_weld_group) == 1 ? "" : "s");
				}
				else
				{
					int32_t w_idx = (g_forge.grabbed_live_index >= 0)
						? g_forge.grabbed_live_index
						: forge_pick_aimed_live_instance(NULL);
					if (w_idx >= 0 && w_idx < g_forge.live_instance_count &&
						g_forge.live_instances[w_idx].active && !g_forge.koth_group_placing)
					{
						struct forge_live_instance *w_inst = &g_forge.live_instances[w_idx];
						struct forge_live_instance before_w = *w_inst;
						uint32_t tx_id = forge_undo_begin_tx();
						if (w_inst->group_id == g_forge.active_weld_group)
						{
							w_inst->group_id = 0;
							forge_set_status("Unwelded '%s' from Group %d",
								w_inst->tag_path, (int)g_forge.active_weld_group);
						}
						else
						{
							w_inst->group_id = (uint8_t)g_forge.active_weld_group;
							forge_set_status("Welded '%s' to Group %d (%d items)",
								w_inst->tag_path,
								(int)g_forge.active_weld_group,
								forge_weld_count_group_members((uint8_t)g_forge.active_weld_group));
						}
						forge_sync_instance_extended_props_to_edit_state(w_idx);
						forge_server_mark_dirty();
						if (forge_is_multiplayer_session())
							forge_network_send_object_props(w_idx);
						if (g_forge.grabbed_live_index == w_idx)
							forge_weld_capture_followers(w_idx);
						forge_undo_push_record(tx_id, _undo_op_props, w_idx, &before_w, w_inst);
					}
				}
			}
		}

		if (g_forge.active_modal == _forge_modal_none && cur_rot)
		{
			if (g_forge.grabbed_live_index >= 0)
			{
				s_hover_rot_live_idx = -1;
				rot_holding = 1;
			}
			else
			{
				if (!prev_rot || s_hover_rot_live_idx < 0 ||
					s_hover_rot_live_idx >= g_forge.live_instance_count ||
					!g_forge.live_instances[s_hover_rot_live_idx].active)
				{
					int32_t cand = forge_pick_aimed_live_instance(NULL);
					s_hover_rot_live_idx = cand;
					if (cand >= 0)
					{
						struct forge_live_instance *inst = &g_forge.live_instances[cand];
						forge_sync_live_instance_from_engine_object(inst);
						s_hover_rot_orig_piv = *inst;
						g_forge.grab_yaw = inst->yaw;
						g_forge.grab_pitch = inst->pitch;
						g_forge.grab_roll = inst->roll;
						forge_weld_capture_followers(cand);
					}
				}
				if (s_hover_rot_live_idx >= 0)
					rot_holding = 1;
			}
		}
		else
		{
			if (s_hover_rot_live_idx >= 0 &&
				s_hover_rot_live_idx < g_forge.live_instance_count &&
				g_forge.live_instances[s_hover_rot_live_idx].active)
			{
				struct forge_live_instance *inst = &g_forge.live_instances[s_hover_rot_live_idx];
				uint32_t tx_id = forge_undo_begin_tx();
				forge_3d_move_instance_ext(
					s_hover_rot_live_idx,
					inst->x, inst->y, inst->z,
					inst->yaw, inst->pitch, inst->roll,
					0, 1);
				forge_undo_push_record(tx_id, _undo_op_transform, s_hover_rot_live_idx, &s_hover_rot_orig_piv, inst);
				if (s_weld_follower_count > 0)
				{
					int w;
					forge_weld_update_followers(s_hover_rot_live_idx, 0, 1, 1);
					for (w = 0; w < s_weld_follower_count; w++)
					{
						int32_t fli = s_weld_followers[w].live_idx;
						if (fli >= 0 && fli < g_forge.live_instance_count && g_forge.live_instances[fli].active)
						{
							struct forge_live_instance const *fi = &g_forge.live_instances[fli];
							struct forge_live_instance before_f = *fi;
							before_f.x = s_weld_followers[w].orig_x;
							before_f.y = s_weld_followers[w].orig_y;
							before_f.z = s_weld_followers[w].orig_z;
							before_f.yaw = s_weld_followers[w].orig_yaw;
							before_f.pitch = s_weld_followers[w].orig_pitch;
							before_f.roll = s_weld_followers[w].orig_roll;
							forge_undo_push_record(tx_id, _undo_op_transform, fli, &before_f, fi);
						}
					}
					forge_weld_clear_followers();
				}
				forge_server_mark_dirty();
			}
			s_hover_rot_live_idx = -1;
		}

		/* Native Mouse Look + Controller Right Stick Look (when not holding rotate modifier) */
		halo_linux_mouse_look(0, &dyaw, &dpitch);
		if (!rot_holding && ((float)fabs((double)gp_rx) > 0.001f || (float)fabs((double)gp_ry) > 0.001f))
		{
			float pad_sens = 2.6f * g_forge.controller_look_sens;
			dyaw -= gp_rx * pad_sens * dt;
			dpitch += gp_ry * pad_sens * dt;
		}

		if (forge_should_mouse_rotate_held(rot_holding, g_forge.grabbed_live_index, g_forge.nudge_mode_active))
		{
			float pad_rot_sens = 2.6f * g_forge.controller_look_sens;
			if (cur_rot && !prev_rot)
			{
				forge_set_status(g_forge.using_controller
					? "Rotating Item: Left Stick = Pitch/Yaw  |  Right Stick = Roll"
					: "Rotating Item: Mouse Up/Down = Pitch, Left/Right = Yaw  |  [Q/E] Roll  |  [C] Reset");
			}
			g_forge.grab_yaw += dyaw * 1.4f;
			g_forge.grab_pitch += dpitch * 1.4f;
			if ((float)fabs((double)gp_lx) > 0.001f || (float)fabs((double)gp_ly) > 0.001f)
			{
				g_forge.grab_yaw -= gp_lx * pad_rot_sens * dt * 1.4f;
				g_forge.grab_pitch += gp_ly * pad_rot_sens * dt * 1.4f;
			}
			if ((float)fabs((double)gp_rx) > 0.001f)
			{
				g_forge.grab_roll += gp_rx * pad_rot_sens * dt * 1.4f;
			}
			if (!(g_forge.grabbed_live_index >= 0 && g_forge.nudge_mode_active))
			{
				if (GetAsyncKeyState(VK_LEFT) & 0x8000)  g_forge.grab_yaw += 2.0f * dt;
				if (GetAsyncKeyState(VK_RIGHT) & 0x8000) g_forge.grab_yaw -= 2.0f * dt;
				if (GetAsyncKeyState(VK_UP) & 0x8000)    g_forge.grab_pitch += 2.0f * dt;
				if (GetAsyncKeyState(VK_DOWN) & 0x8000)  g_forge.grab_pitch -= 2.0f * dt;
				if (GetAsyncKeyState('Q') & 0x8000)
					g_forge.grab_roll -= 2.0f * dt;
				if (GetAsyncKeyState('E') & 0x8000)
					g_forge.grab_roll += 2.0f * dt;
			}
			if (GetAsyncKeyState('C') & 0x8000)
			{
				g_forge.grab_pitch = 0.0f;
				g_forge.grab_roll = 0.0f;
			}
			while (g_forge.grab_yaw > 3.14159265f)   g_forge.grab_yaw -= 6.283185307f;
			while (g_forge.grab_yaw < -3.14159265f)  g_forge.grab_yaw += 6.283185307f;
			while (g_forge.grab_pitch > 3.14159265f) g_forge.grab_pitch -= 6.283185307f;
			while (g_forge.grab_pitch < -3.14159265f) g_forge.grab_pitch += 6.283185307f;
			while (g_forge.grab_roll > 3.14159265f)  g_forge.grab_roll -= 6.283185307f;
			while (g_forge.grab_roll < -3.14159265f) g_forge.grab_roll += 6.283185307f;

			if (g_forge.grabbed_live_index < 0 && s_hover_rot_live_idx >= 0 &&
				s_hover_rot_live_idx < g_forge.live_instance_count &&
				g_forge.live_instances[s_hover_rot_live_idx].active)
			{
				struct forge_live_instance *inst = &g_forge.live_instances[s_hover_rot_live_idx];
				float syaw = snap_angle_rad(g_forge.grab_yaw, g_forge.snap_mode);
				float spitch = snap_angle_rad(g_forge.grab_pitch, g_forge.snap_mode);
				float sroll = snap_angle_rad(g_forge.grab_roll, g_forge.snap_mode);
				forge_3d_move_instance_ext(
					s_hover_rot_live_idx,
					inst->x, inst->y, inst->z,
					syaw, spitch, sroll,
					1, 1);
				if (s_weld_follower_count > 0)
					forge_weld_update_followers(s_hover_rot_live_idx, 1, 1, 0);
			}
		}
		else if (g_forge.radial_active)
		{
			int nsectors = (g_forge.radial_sector_count > 0) ? g_forge.radial_sector_count : 8;
			float rlen;

			/* Consume look deltas exclusively for radial wheel cursor selection without turning camera */
			g_forge.radial_cursor_x -= dyaw * 2.2f;
			g_forge.radial_cursor_y -= dpitch * 2.2f;
			if ((float)fabs((double)gp_rx) > 0.22f || (float)fabs((double)gp_ry) > 0.22f)
			{
				g_forge.radial_cursor_x = gp_rx;
				g_forge.radial_cursor_y = -gp_ry;
			}
			if (GetAsyncKeyState(VK_LEFT) & 0x8000)  g_forge.radial_cursor_x -= 2.4f * dt;
			if (GetAsyncKeyState(VK_RIGHT) & 0x8000) g_forge.radial_cursor_x += 2.4f * dt;
			if (GetAsyncKeyState(VK_UP) & 0x8000)    g_forge.radial_cursor_y -= 2.4f * dt;
			if (GetAsyncKeyState(VK_DOWN) & 0x8000)  g_forge.radial_cursor_y += 2.4f * dt;

			rlen = (float)sqrt((double)(g_forge.radial_cursor_x * g_forge.radial_cursor_x +
										g_forge.radial_cursor_y * g_forge.radial_cursor_y));
			if (rlen > 1.0f)
			{
				g_forge.radial_cursor_x /= rlen;
				g_forge.radial_cursor_y /= rlen;
				rlen = 1.0f;
			}
			if (rlen > 0.16f)
			{
				float span = 6.283185307f / (float)nsectors;
				float ang = (float)atan2((double)g_forge.radial_cursor_y, (double)g_forge.radial_cursor_x);
				float shifted = ang + 1.570796327f + span * 0.5f;
				int sec;
				while (shifted < 0.0f)
					shifted += 6.283185307f;
				while (shifted >= 6.283185307f)
					shifted -= 6.283185307f;
				sec = (int)(shifted / span);
				if (sec < 0) sec = 0;
				if (sec >= nsectors) sec = nsectors - 1;
				g_forge.radial_hovered_sector = sec;
			}
		}
		else
		{
			g_forge.cam_yaw += dyaw;
			g_forge.cam_pitch += dpitch;
			if (forge_should_follow_camera_yaw(g_forge.grabbed_live_index, g_forge.held_facing_mode, g_forge.nudge_mode_active))
				g_forge.grab_yaw += dyaw;

			/* Optional keyboard fine rotation when modal is closed (disabled during Precision Nudge so Arrows drive nudge axes) */
			if (g_forge.active_modal == _forge_modal_none &&
				!(g_forge.grabbed_live_index >= 0 && g_forge.nudge_mode_active))
			{
				if (GetAsyncKeyState(VK_LEFT) & 0x8000)
				{
					g_forge.cam_yaw += 1.6f * dt;
					if (forge_should_follow_camera_yaw(g_forge.grabbed_live_index, g_forge.held_facing_mode, g_forge.nudge_mode_active))
						g_forge.grab_yaw += 1.6f * dt;
				}
				if (GetAsyncKeyState(VK_RIGHT) & 0x8000)
				{
					g_forge.cam_yaw -= 1.6f * dt;
					if (forge_should_follow_camera_yaw(g_forge.grabbed_live_index, g_forge.held_facing_mode, g_forge.nudge_mode_active))
						g_forge.grab_yaw -= 1.6f * dt;
				}
				if (GetAsyncKeyState(VK_UP) & 0x8000) g_forge.cam_pitch += 1.2f * dt;
				if (GetAsyncKeyState(VK_DOWN) & 0x8000) g_forge.cam_pitch -= 1.2f * dt;
			}
		}
		if (g_forge.cam_pitch > 1.48f) g_forge.cam_pitch = 1.48f;
		if (g_forge.cam_pitch < -1.48f) g_forge.cam_pitch = -1.48f;

		euler_to_forward_up(g_forge.cam_yaw, g_forge.cam_pitch, g_forge.cam_roll, &fwd, &up);
		right_vec.i = (float)sin((double)g_forge.cam_yaw);
		right_vec.j = -(float)cos((double)g_forge.cam_yaw);
		right_vec.k = 0.0f;

		/* 6DOF Monitor Flight (WASD / Left Stick + Space/E/RB up + Ctrl/Q/LB down) with non-sticking BSP collision & wall sliding */
		{
			float move_dx = 0.0f, move_dy = 0.0f, move_dz = 0.0f;
			int nudge_lock = (g_forge.grabbed_live_index >= 0 && g_forge.nudge_mode_active &&
				g_forge.active_modal == _forge_modal_none && !g_forge.koth_group_placing) ? 1 : 0;
			if (GetAsyncKeyState('W') & 0x8000)
			{
				move_dx += fwd.i * spd;
				move_dy += fwd.j * spd;
				move_dz += fwd.k * spd;
			}
			if (GetAsyncKeyState('S') & 0x8000)
			{
				move_dx -= fwd.i * spd;
				move_dy -= fwd.j * spd;
				move_dz -= fwd.k * spd;
			}
			if (GetAsyncKeyState('D') & 0x8000)
			{
				move_dx += right_vec.i * spd;
				move_dy += right_vec.j * spd;
			}
			if (GetAsyncKeyState('A') & 0x8000)
			{
				move_dx -= right_vec.i * spd;
				move_dy -= right_vec.j * spd;
			}
			if (g_forge.active_modal == _forge_modal_none && !rot_holding)
			{
				if ((float)fabs((double)gp_ly) > 0.001f)
				{
					move_dx += fwd.i * (gp_ly * spd);
					move_dy += fwd.j * (gp_ly * spd);
					move_dz += fwd.k * (gp_ly * spd);
				}
				if ((float)fabs((double)gp_lx) > 0.001f)
				{
					move_dx += right_vec.i * (gp_lx * spd);
					move_dy += right_vec.j * (gp_lx * spd);
				}
			}
			if ((GetAsyncKeyState(VK_SPACE) & 0x8000) || (!rot_holding && !nudge_lock && (GetAsyncKeyState('E') & 0x8000)) ||
				(g_forge.active_modal == _forge_modal_none && !nudge_lock && forge_gp_button_down(FORGE_GP_RB)))
			{
				move_dz += spd;
			}
			if (((GetAsyncKeyState(VK_CONTROL) & 0x8000) && !cur_undo && !cur_redo && !cur_weld) || (!rot_holding && !nudge_lock && (GetAsyncKeyState('Q') & 0x8000)) ||
				(g_forge.active_modal == _forge_modal_none && !nudge_lock && forge_gp_button_down(FORGE_GP_LB)))
			{
				move_dz -= spd;
			}

			if (move_dx != 0.0f || move_dy != 0.0f || move_dz != 0.0f)
			{
				float move_len = (float)sqrt((double)(move_dx * move_dx + move_dy * move_dy + move_dz * move_dz));
				if (move_len > 0.0001f)
				{
					real_point3d cur_pt, pt1, pt2, pt3;
					real_plane3d plane1, plane2;
					float pad = 0.28f;
					struct structure_bsp const *bsp = global_structure_bsp_get();
					int hit1;

					cur_pt.x = g_forge.cam_x;
					cur_pt.y = g_forge.cam_y;
					cur_pt.z = g_forge.cam_z;

					/* Keep camera at least 0.24u clear of any surrounding walls/floors/ceilings before moving */
					forge_monitor_enforce_wall_clearance(&cur_pt, 0.24f);

					memset(&plane1, 0, sizeof(plane1));
					hit1 = forge_monitor_try_step(&cur_pt, move_dx, move_dy, move_dz, pad, &pt1, &plane1);
					if (hit1)
					{
						float step1_dx = pt1.x - cur_pt.x;
						float step1_dy = pt1.y - cur_pt.y;
						float step1_dz = pt1.z - cur_pt.z;
						float moved1 = (float)sqrt((double)(step1_dx * step1_dx + step1_dy * step1_dy + step1_dz * step1_dz));
						float rem_frac = (move_len > moved1) ? ((move_len - moved1) / move_len) : 0.0f;
						float vn1 = move_dx * plane1.n.i + move_dy * plane1.n.j + move_dz * plane1.n.k;

						cur_pt = pt1;
						if (vn1 < 0.0f && rem_frac > 0.01f)
						{
							float slide_dx = (move_dx - vn1 * plane1.n.i) * rem_frac;
							float slide_dy = (move_dy - vn1 * plane1.n.j) * rem_frac;
							float slide_dz = (move_dz - vn1 * plane1.n.k) * rem_frac;
							int hit2;

							memset(&plane2, 0, sizeof(plane2));
							hit2 = forge_monitor_try_step(&cur_pt, slide_dx, slide_dy, slide_dz, pad, &pt2, &plane2);
							cur_pt = pt2;
							if (hit2)
							{
								float vn2 = slide_dx * plane2.n.i + slide_dy * plane2.n.j + slide_dz * plane2.n.k;
								if (vn2 < 0.0f)
								{
									/* Crease slide along intersection of plane1 and plane2 (verified with full collision_test_vector!) */
									float c_dx = slide_dx - vn2 * plane2.n.i;
									float c_dy = slide_dy - vn2 * plane2.n.j;
									float c_dz = slide_dz - vn2 * plane2.n.k;
									float c_dot1 = c_dx * plane1.n.i + c_dy * plane1.n.j + c_dz * plane1.n.k;
									c_dx -= c_dot1 * plane1.n.i;
									c_dy -= c_dot1 * plane1.n.j;
									c_dz -= c_dot1 * plane1.n.k;
									if (c_dx * c_dx + c_dy * c_dy + c_dz * c_dz > 0.00001f)
									{
										forge_monitor_try_step(&cur_pt, c_dx, c_dy, c_dz, pad, &pt3, NULL);
										cur_pt = pt3;
									}
								}
							}
						}

						/* If primary + slide made zero progress in a tight corner, try verified axis-separated steps */
						if ((cur_pt.x - g_forge.cam_x) * (cur_pt.x - g_forge.cam_x) +
							(cur_pt.y - g_forge.cam_y) * (cur_pt.y - g_forge.cam_y) +
							(cur_pt.z - g_forge.cam_z) * (cur_pt.z - g_forge.cam_z) < 0.000004f)
						{
							forge_monitor_try_step(&cur_pt, move_dx, move_dy, 0.0f, pad, &pt2, NULL);
							cur_pt = pt2;
							forge_monitor_try_step(&cur_pt, 0.0f, 0.0f, move_dz, pad, &pt3, NULL);
							cur_pt = pt3;
						}
					}
					else
					{
						cur_pt = pt1;
					}

					/* Post-step 6-axis wall clearance so the camera never ends a frame closer than 0.24u to any wall */
					forge_monitor_enforce_wall_clearance(&cur_pt, 0.24f);

					/* Clamp inside structure BSP world_bounds */
					if (bsp)
					{
						float margin_xy = 0.28f;
						float margin_z_low = 0.28f;
						float margin_z_high = 0.50f;
						if (bsp->world_bounds.x1 - bsp->world_bounds.x0 > 2.0f)
						{
							if (cur_pt.x < bsp->world_bounds.x0 + margin_xy)
								cur_pt.x = bsp->world_bounds.x0 + margin_xy;
							if (cur_pt.x > bsp->world_bounds.x1 - margin_xy)
								cur_pt.x = bsp->world_bounds.x1 - margin_xy;
						}
						if (bsp->world_bounds.y1 - bsp->world_bounds.y0 > 2.0f)
						{
							if (cur_pt.y < bsp->world_bounds.y0 + margin_xy)
								cur_pt.y = bsp->world_bounds.y0 + margin_xy;
							if (cur_pt.y > bsp->world_bounds.y1 - margin_xy)
								cur_pt.y = bsp->world_bounds.y1 - margin_xy;
						}
						if (bsp->world_bounds.z1 - bsp->world_bounds.z0 > 2.0f)
						{
							if (cur_pt.z < bsp->world_bounds.z0 + margin_z_low)
								cur_pt.z = bsp->world_bounds.z0 + margin_z_low;
							if (cur_pt.z > bsp->world_bounds.z1 - margin_z_high)
								cur_pt.z = bsp->world_bounds.z1 - margin_z_high;
						}
					}

					if (scenario_leaf_index_from_point(&cur_pt) != NONE)
					{
						g_forge.cam_x = cur_pt.x;
						g_forge.cam_y = cur_pt.y;
						g_forge.cam_z = cur_pt.z;
					}
				}
			}
		}

		/* Points 1, 2 & 8: Sync local player's unit position & facing to Monitor position AND keep Invulnerable! */
		{
			long unit_idx = player_control_get_unit_index(0);
			if (unit_idx != NONE)
			{
				struct unit_datum *u = (struct unit_datum *)object_try_and_get_and_verify_type(unit_idx, _object_mask_unit);
				if (u)
				{
					real_point3d u_pos;
					real_vector3d h_fwd, h_up;
					forge_compute_safe_spartan_stand_pos(g_forge.cam_x, g_forge.cam_y, g_forge.cam_z, &u_pos);
					euler_to_forward_up(g_forge.cam_yaw, 0.0f, 0.0f, &h_fwd, &h_up);
					SET_FLAG(u->object.flags, _object_no_collisions_bit, TRUE);
					SET_FLAG(u->object.flags, _object_at_rest_bit, TRUE);
					SET_FLAG(u->object.damage_flags, _object_cannot_take_damage_bit, TRUE);
					SET_FLAG(u->object.damage_flags, _object_shield_depleted_bit, FALSE);
					u->object.body_vitality = 1.0f;
					u->object.shield_vitality = 1.0f;
					forge_hide_spartan_linked_attachments_and_children(unit_idx, 1);
					object_set_automatic_deactivation(unit_idx, FALSE);
					if (scenario_leaf_index_from_point(&u_pos) != NONE)
					{
						object_set_position(unit_idx, &u_pos, &h_fwd, &h_up);
					}
					else
					{
						u->object.position = u_pos;
						u->object.forward = h_fwd;
						u->object.up = h_up;
					}
					u->unit.desired_facing_vector = fwd;
					u->unit.desired_aiming_vector = fwd;
					u->unit.aiming_vector = fwd;
					u->unit.desired_looking_vector = fwd;
					u->unit.looking_vector = fwd;
					u->object.translational_velocity.i = 0.0f;
					u->object.translational_velocity.j = 0.0f;
					u->object.translational_velocity.k = 0.0f;
					u->object.angular_velocity.i = 0.0f;
					u->object.angular_velocity.j = 0.0f;
					u->object.angular_velocity.k = 0.0f;
				}
			}
		}

		/* Physics beam raycast and ray-cone object/marker scanner (20m interaction range) */
		{
			real_point3d ray_origin;
			real_vector3d ray_vec;
			struct collision_result coll;
			unsigned long cflags = FLAG(_collision_test_structure_bit) |
				FLAG(_collision_test_objects_bit) |
				_collision_test_objects_all_types_flags |
				FLAG(_collision_test_forge_phased_objects_bit) |
				FLAG(_collision_test_front_facing_surfaces_bit);
			long local_unit = player_control_get_unit_index(0);
			long ignore_obj = g_forge.grabbed_object_index;
			float best_obj_score = 4.5f;
			float best_marker_score = 1.6f;
			int best_marker_idx = -1;
			int direct_obj_hit = 0;

			if (!forge_valid_object_get(ignore_obj))
				ignore_obj = local_unit;
			if (!forge_valid_object_get(ignore_obj))
				ignore_obj = NONE;

			ray_origin.x = g_forge.cam_x;
			ray_origin.y = g_forge.cam_y;
			ray_origin.z = g_forge.cam_z;
			ray_vec.i = fwd.i * 20.0f;
			ray_vec.j = fwd.j * 20.0f;
			ray_vec.k = fwd.k * 20.0f;

			g_forge.hovered_live_index = -1;
			memset(&coll, 0, sizeof(coll));
			if (forge_collision_test_vector(cflags, &ray_origin, &ray_vec, ignore_obj, &coll))
			{
				g_forge.ray_hit_valid = 1;
				g_forge.ray_hit_x = coll.point.x;
				g_forge.ray_hit_y = coll.point.y;
				g_forge.ray_hit_z = coll.point.z;
				g_forge.hovered_object_index = (coll.type == _collision_result_object) ? coll.object_index : NONE;
				if (g_forge.hovered_object_index == local_unit ||
					(g_forge.hovered_object_index != NONE &&
					 forge_is_non_editable_player_or_dropped_object(g_forge.hovered_object_index)))
				{
					g_forge.hovered_object_index = NONE;
				}
				if (g_forge.hovered_object_index != NONE)
				{
					direct_obj_hit = 1;
					best_obj_score = 0.0f;
				}
			}
			else
			{
				g_forge.ray_hit_valid = 1;
				g_forge.ray_hit_x = g_forge.cam_x + fwd.i * 8.0f;
				g_forge.ray_hit_y = g_forge.cam_y + fwd.j * 8.0f;
				g_forge.ray_hit_z = g_forge.cam_z + fwd.k * 8.0f;
				g_forge.hovered_object_index = NONE;
			}

			/* Secondary ray-cone & ray-endpoint scan over all map objects within 20m so weapons, equipment & scenery are selectable! */
			if (g_forge.hovered_object_index == NONE)
			{
				struct object_iterator iter;
				struct object_datum *obj;
				unsigned long edit_mask = _object_mask_scenery | _object_mask_vehicle |
					_object_mask_weapon | _object_mask_equipment | _object_mask_biped | _object_mask_device;
				long best_obj = NONE;

				object_iterator_new(&iter, edit_mask, 0);
				while ((obj = object_iterator_next(&iter)) != NULL)
				{
					long oidx = iter.index;
					float vx, vy, vz, cam_d2, dist_along, px, py, pz, perp_d2, hit_dx, hit_dy, hit_dz, hit_d2;

					if (oidx == local_unit || oidx == g_forge.grabbed_object_index)
						continue;
					if (obj->object.parent_object_index != NONE)
						continue;
					if (forge_is_non_editable_player_or_dropped_object(oidx))
						continue;

					vx = obj->object.position.x - g_forge.cam_x;
					vy = obj->object.position.y - g_forge.cam_y;
					vz = obj->object.position.z - g_forge.cam_z;
					cam_d2 = vx * vx + vy * vy + vz * vz;
					if (cam_d2 > 400.0f)
						continue;

					dist_along = vx * fwd.i + vy * fwd.j + vz * fwd.k;
					if (dist_along > 0.6f && dist_along <= 20.0f)
					{
						px = vx - fwd.i * dist_along;
						py = vy - fwd.j * dist_along;
						pz = vz - fwd.k * dist_along;
						perp_d2 = px * px + py * py + pz * pz;
						if (perp_d2 < 1.8f && perp_d2 < best_obj_score)
						{
							best_obj_score = perp_d2;
							best_obj = oidx;
						}
					}

					hit_dx = obj->object.position.x - g_forge.ray_hit_x;
					hit_dy = obj->object.position.y - g_forge.ray_hit_y;
					hit_dz = obj->object.position.z - g_forge.ray_hit_z;
					hit_d2 = hit_dx * hit_dx + hit_dy * hit_dy + hit_dz * hit_dz;
					if (hit_d2 < 3.2f && hit_d2 < best_obj_score)
					{
						best_obj_score = hit_d2;
						best_obj = oidx;
					}
				}
				g_forge.hovered_object_index = best_obj;
			}

			/* Scan virtual markers (Player Spawns, CTF Flags, Oddballs, KOTH Hills, Race Nodes, Teleporters) within 20m!
			 * Compare marker distance against indirect object scan so nearby rocks/weapons never block selecting spawns/flags! */
			{
				int i;
				for (i = 0; i < g_forge.live_instance_count; i++)
				{
					struct forge_live_instance const *inst = &g_forge.live_instances[i];
					float vx, vy, vz, cam_d2, dist_along, px, py, pz, perp_d2, hit_dx, hit_dy, hit_dz, hit_d2;
					if (!inst->active || inst->object_index != NONE || i == g_forge.grabbed_live_index)
						continue;
					vx = inst->x - g_forge.cam_x;
					vy = inst->y - g_forge.cam_y;
					vz = (inst->z + 0.15f) - g_forge.cam_z;
					cam_d2 = vx * vx + vy * vy + vz * vz;
					if (cam_d2 > 400.0f)
						continue;

					dist_along = vx * fwd.i + vy * fwd.j + vz * fwd.k;
					if (dist_along > 0.5f && dist_along <= 20.0f)
					{
						px = vx - fwd.i * dist_along;
						py = vy - fwd.j * dist_along;
						pz = vz - fwd.k * dist_along;
						perp_d2 = px * px + py * py + pz * pz;
						if (perp_d2 < 1.2f && perp_d2 < best_marker_score)
						{
							best_marker_score = perp_d2;
							best_marker_idx = i;
						}
					}

					hit_dx = inst->x - g_forge.ray_hit_x;
					hit_dy = inst->y - g_forge.ray_hit_y;
					hit_dz = inst->z - g_forge.ray_hit_z;
					hit_d2 = hit_dx * hit_dx + hit_dy * hit_dy + hit_dz * hit_dz;
					if (hit_d2 < 1.2f && hit_d2 < best_marker_score)
					{
						best_marker_score = hit_d2;
						best_marker_idx = i;
					}
				}

				if (best_marker_idx >= 0 && (!direct_obj_hit || best_marker_score < 0.35f) &&
					best_marker_score <= best_obj_score + 0.25f)
				{
					g_forge.hovered_live_index = best_marker_idx;
					g_forge.hovered_object_index = NONE;
				}
			}

			/* Update hovered_object_label for HUD display (including Player Spawns, Teleporters & KOTH/Oddball/CTF/Race markers) */
			g_forge.hovered_object_label[0] = 0;
			if (g_forge.hovered_live_index >= 0 && g_forge.hovered_live_index < g_forge.live_instance_count)
			{
				struct forge_live_instance const *inst = &g_forge.live_instances[g_forge.hovered_live_index];
				if (inst->group_tag == 'spwn')
				{
					char const *tname = (inst->team_designator == 1) ? "Blue Team Spawn" :
						(inst->team_designator == 2 ? "FFA Spawn (Yellow)" : "Red Team Spawn");
					snprintf(g_forge.hovered_object_label, sizeof(g_forge.hovered_object_label), "%s", tname);
				}
				else if (inst->group_tag == 'ffsp')
				{
					snprintf(g_forge.hovered_object_label, sizeof(g_forge.hovered_object_label),
						"FF Spawn: %s (%s / %s)",
						forge_ff_spawn_type_label(FORGE_FF_UNPACK_TYPE(inst->team_designator)),
						forge_ff_round_filter_label(FORGE_FF_UNPACK_ROUND(inst->team_designator)),
						forge_ff_wave_filter_label(FORGE_FF_UNPACK_WAVE(inst->team_designator)));
				}
				else if (inst->group_tag == 'tele')
				{
					int is_sender = (inst->netgame_flag_type == _netgame_flag_teleporter_source ||
						strstr(inst->tag_path, "sender") != NULL ||
						strstr(inst->tag_path, "origin") != NULL);
					snprintf(g_forge.hovered_object_label, sizeof(g_forge.hovered_object_label),
						"Teleporter %s (Ref #%d)", is_sender ? "In [^]" : "Out [v]", (int)inst->team_designator);
				}
				else if (inst->group_tag == 'flag')
				{
					if (inst->netgame_flag_type == _netgame_flag_ctf_flag)
						snprintf(g_forge.hovered_object_label, sizeof(g_forge.hovered_object_label),
							"%s CTF Flag Point", inst->team_designator == 1 ? "Blue" : "Red");
					else if (inst->netgame_flag_type == _netgame_flag_oddball_ball_spawn)
						snprintf(g_forge.hovered_object_label, sizeof(g_forge.hovered_object_label),
							"Oddball Spawn #%d", (int)inst->team_designator);
					else if (inst->netgame_flag_type == _netgame_flag_hill)
						snprintf(g_forge.hovered_object_label, sizeof(g_forge.hovered_object_label),
							"KOTH Hill Marker #%d", (int)inst->team_designator);
					else if (inst->netgame_flag_type == _netgame_flag_race_track)
						snprintf(g_forge.hovered_object_label, sizeof(g_forge.hovered_object_label),
							"Race Node #%d", (int)inst->team_designator);
					else
					{
						char const *slash = strrchr(inst->tag_path, '\\');
						snprintf(g_forge.hovered_object_label, sizeof(g_forge.hovered_object_label),
							"%s (#%d)", slash ? (slash + 1) : inst->tag_path, (int)inst->team_designator);
					}
				}
			}
			else if (g_forge.hovered_object_index != NONE)
			{
				struct object_datum *hobj = forge_valid_object_get(g_forge.hovered_object_index);
				if (hobj && hobj->definition_index != NONE)
				{
					float vx = hobj->object.position.x - g_forge.cam_x;
					float vy = hobj->object.position.y - g_forge.cam_y;
					float vz = hobj->object.position.z - g_forge.cam_z;
					if (vx * vx + vy * vy + vz * vz > 400.0f)
					{
						g_forge.hovered_object_index = NONE;
					}
					else
					{
						char const *tname = tag_get_name(hobj->definition_index);
						char const *slash = tname ? strrchr(tname, '\\') : NULL;
						snprintf(g_forge.hovered_object_label, sizeof(g_forge.hovered_object_label),
							"%s", slash ? (slash + 1) : (tname ? tname : "map_object"));
					}
				}
				else
				{
					g_forge.hovered_object_index = NONE;
				}
			}
		}

		/* Cycle Rotation Snap Mode (G: Off / 15 deg / 45 deg / 90 deg) */
		if (cur_g && !prev_g)
		{
			static char const *const snap_names[4] = { "Off (Free)", "15 Degrees", "45 Degrees", "90 Degrees" };
			g_forge.snap_mode = (enum forge_snap_angle_mode)((g_forge.snap_mode + 1) % NUMBER_OF_FORGE_SNAP_MODES);
			forge_set_status("Rotation Snapping: %s", snap_names[g_forge.snap_mode]);
		}

		/* Copy Hovered Object OR Stamp-Place Copy while Holding ([C] / Controller D-Pad Right) */
		if (cur_copy && !prev_copy)
		{
			int copy_mode = forge_copy_action_mode(g_forge.grabbed_live_index, g_forge.active_modal, rot_holding, g_forge.koth_group_placing);
			if (copy_mode == 2)
			{
				struct forge_live_instance src_inst = g_forge.live_instances[g_forge.grabbed_live_index];
				int32_t held_followers[FORGE_MAX_WELD_FOLLOWERS];
				int held_fcount = 0;
				uint8_t new_gid = 0;
				int copy_has_vehicle = (src_inst.group_tag == 'vehi') ? 1 : 0;
				uint32_t copy_now_ms = 0;
				int copy_blocked = 0;
				int32_t spawned_idx;
				int w;

				if (s_weld_follower_count > 0)
				{
					uint8_t cand_gid = forge_weld_find_unused_group_id(src_inst.group_id);
					if (cand_gid >= 1 && cand_gid <= FORGE_MAX_WELD_GROUPS &&
						forge_weld_count_group_members(cand_gid) == 0)
					{
						new_gid = cand_gid;
					}
					for (w = 0; w < s_weld_follower_count && held_fcount < FORGE_MAX_WELD_FOLLOWERS; w++)
					{
						int32_t fli = s_weld_followers[w].live_idx;
						if (fli >= 0 && fli < g_forge.live_instance_count && g_forge.live_instances[fli].active)
						{
							held_followers[held_fcount++] = fli;
							if (g_forge.live_instances[fli].group_tag == 'vehi')
								copy_has_vehicle = 1;
						}
					}
				}

				if (copy_has_vehicle)
				{
					copy_now_ms = (uint32_t)system_milliseconds();
					if (!forge_vehicle_copy_cooldown_ready(
							s_has_last_vehicle_copy_ms,
							copy_now_ms,
							s_last_vehicle_copy_ms,
							FORGE_VEHICLE_COPY_COOLDOWN_MS))
					{
						forge_set_status("Vehicle copy cooldown (1.0s)");
						copy_blocked = 1;
					}
				}

				if (!copy_blocked)
				{
					spawned_idx = forge_3d_spawn_object_at(
						src_inst.group_tag,
						src_inst.tag_path,
						src_inst.source_cache_id,
						src_inst.x,
						src_inst.y,
						src_inst.z,
						src_inst.yaw,
						src_inst.pitch,
						src_inst.roll,
						src_inst.team_designator,
						1);
					if (spawned_idx >= 0 && spawned_idx < g_forge.live_instance_count)
					{
						struct forge_live_instance *new_inst = &g_forge.live_instances[spawned_idx];
						uint32_t tx_id = forge_undo_begin_tx();
						if (copy_has_vehicle)
						{
							s_has_last_vehicle_copy_ms = 1;
							s_last_vehicle_copy_ms = copy_now_ms;
						}
						forge_copy_extended_props_between_instances(new_inst, &src_inst);
						new_inst->group_id = (held_fcount > 0 && new_gid >= 1) ? new_gid : 0;
						forge_3d_move_instance_ext(
							spawned_idx,
							new_inst->x, new_inst->y, new_inst->z,
							new_inst->yaw, new_inst->pitch, new_inst->roll,
							0, 0);
						if (new_inst->physics_mode == _forge_physics_normal && new_inst->object_index != NONE)
						{
							if (new_inst->group_tag == 'weap' || new_inst->group_tag == 'eqip')
							{
								struct object_datum *uobj;
								forge_item_unbury(new_inst->object_index);
								uobj = forge_valid_object_get(new_inst->object_index);
								if (uobj)
									new_inst->z = uobj->object.position.z;
							}
							else if (new_inst->group_tag == 'vehi')
							{
								float radius = 1.8f;
								struct object_datum const *nobj = forge_valid_object_get(new_inst->object_index);
								if (nobj && nobj->object.bounding_sphere_radius > 0.1f)
									radius = nobj->object.bounding_sphere_radius;
								forge_damp_nearby_vehicle_impulses(new_inst->x, new_inst->y, new_inst->z, radius, new_inst->object_index);
							}
						}
						forge_sync_instance_extended_props_to_edit_state(spawned_idx);
						forge_network_send_transform_ext(
							spawned_idx, new_inst->object_index,
							new_inst->x, new_inst->y, new_inst->z,
							new_inst->yaw, new_inst->pitch, new_inst->roll,
							0, 1);
						if (forge_is_multiplayer_session())
							forge_network_send_object_props(spawned_idx);
						forge_undo_push_record(tx_id, _undo_op_spawn, spawned_idx, NULL, new_inst);

						if (held_fcount > 0 && new_gid >= 1)
						{
							int fi;
							for (fi = 0; fi < held_fcount; fi++)
							{
								struct forge_live_instance fsrc = g_forge.live_instances[held_followers[fi]];
								int32_t fspawn = forge_3d_spawn_object_at(
									fsrc.group_tag,
									fsrc.tag_path,
									fsrc.source_cache_id,
									fsrc.x, fsrc.y, fsrc.z,
									fsrc.yaw, fsrc.pitch, fsrc.roll,
									fsrc.team_designator,
									1);
								if (fspawn >= 0 && fspawn < g_forge.live_instance_count)
								{
									struct forge_live_instance *fn = &g_forge.live_instances[fspawn];
									forge_copy_extended_props_between_instances(fn, &fsrc);
									fn->group_id = new_gid;
									forge_3d_move_instance_ext(
										fspawn, fn->x, fn->y, fn->z, fn->yaw, fn->pitch, fn->roll, 0, 0);
									forge_sync_instance_extended_props_to_edit_state(fspawn);
									forge_network_send_transform_ext(
										fspawn, fn->object_index,
										fn->x, fn->y, fn->z,
										fn->yaw, fn->pitch, fn->roll,
										0, 1);
									if (forge_is_multiplayer_session())
										forge_network_send_object_props(fspawn);
									forge_undo_push_record(tx_id, _undo_op_spawn, fspawn, NULL, fn);
								}
							}
						}
						forge_server_mark_dirty();
						forge_set_status("Stamped copy of '%s'", src_inst.tag_path);
					}
				}
			}
			else if (copy_mode == 1)
			{
				int32_t src_idx = forge_pick_aimed_live_instance(&fwd);
				if (src_idx >= 0)
				{
					struct forge_live_instance src_copy;
					int32_t src_followers[FORGE_MAX_WELD_FOLLOWERS];
					int src_fcount = 0;
					uint8_t new_gid = 0;
					int copy_has_vehicle = 0;
					uint32_t copy_now_ms = 0;
					int copy_blocked = 0;
					int32_t dup_idx;

					forge_sync_live_instance_from_engine_object(&g_forge.live_instances[src_idx]);
					src_copy = g_forge.live_instances[src_idx];
					copy_has_vehicle = (src_copy.group_tag == 'vehi') ? 1 : 0;

					if (src_copy.group_id >= 1 && src_copy.group_id <= FORGE_MAX_WELD_GROUPS)
					{
						int j;
						uint8_t cand_gid = forge_weld_find_unused_group_id(src_copy.group_id);
						if (cand_gid >= 1 && cand_gid <= FORGE_MAX_WELD_GROUPS &&
							forge_weld_count_group_members(cand_gid) == 0)
						{
							new_gid = cand_gid;
						}
						for (j = 0; j < g_forge.live_instance_count && src_fcount < FORGE_MAX_WELD_FOLLOWERS; j++)
						{
							if (j != src_idx && g_forge.live_instances[j].active &&
								g_forge.live_instances[j].group_id == src_copy.group_id)
							{
								forge_sync_live_instance_from_engine_object(&g_forge.live_instances[j]);
								src_followers[src_fcount++] = j;
								if (g_forge.live_instances[j].group_tag == 'vehi')
									copy_has_vehicle = 1;
							}
						}
					}

					if (copy_has_vehicle)
					{
						copy_now_ms = (uint32_t)system_milliseconds();
						if (!forge_vehicle_copy_cooldown_ready(
								s_has_last_vehicle_copy_ms,
								copy_now_ms,
								s_last_vehicle_copy_ms,
								FORGE_VEHICLE_COPY_COOLDOWN_MS))
						{
							forge_set_status("Vehicle copy cooldown (1.0s)");
							copy_blocked = 1;
						}
					}

					if (!copy_blocked)
					{
						dup_idx = forge_3d_spawn_object_at(
							src_copy.group_tag,
							src_copy.tag_path,
							src_copy.source_cache_id,
							src_copy.x, src_copy.y, src_copy.z,
							src_copy.yaw, src_copy.pitch, src_copy.roll,
							src_copy.team_designator,
							1);
						if (dup_idx >= 0)
						{
							struct forge_live_instance *dup = &g_forge.live_instances[dup_idx];
							float dx = dup->x - g_forge.cam_x;
							float dy = dup->y - g_forge.cam_y;
							float dz = dup->z - g_forge.cam_z;
							if (copy_has_vehicle)
							{
								s_has_last_vehicle_copy_ms = 1;
								s_last_vehicle_copy_ms = copy_now_ms;
							}
							forge_copy_extended_props_between_instances(dup, &src_copy);
							dup->group_id = (src_fcount > 0 && new_gid >= 1) ? new_gid : 0;
							if (dup->group_tag == 'vehi' && dup->object_index != NONE)
							{
								float radius = 1.8f;
								struct object_datum const *nobj = forge_valid_object_get(dup->object_index);
								if (nobj && nobj->object.bounding_sphere_radius > 0.1f)
									radius = nobj->object.bounding_sphere_radius;
								forge_damp_nearby_vehicle_impulses(dup->x, dup->y, dup->z, radius, dup->object_index);
							}
							forge_sync_instance_extended_props_to_edit_state(dup_idx);
							if (forge_is_multiplayer_session())
								forge_network_send_object_props(dup_idx);

							if (src_fcount > 0 && new_gid >= 1)
							{
								int fi;
								for (fi = 0; fi < src_fcount; fi++)
								{
									struct forge_live_instance fsrc = g_forge.live_instances[src_followers[fi]];
									int32_t fspawn = forge_3d_spawn_object_at(
										fsrc.group_tag,
										fsrc.tag_path,
										fsrc.source_cache_id,
										fsrc.x, fsrc.y, fsrc.z,
										fsrc.yaw, fsrc.pitch, fsrc.roll,
										fsrc.team_designator,
										1);
									if (fspawn >= 0 && fspawn < g_forge.live_instance_count)
									{
										struct forge_live_instance *fn = &g_forge.live_instances[fspawn];
										forge_copy_extended_props_between_instances(fn, &fsrc);
										fn->group_id = new_gid;
										forge_3d_move_instance_ext(
											fspawn, fn->x, fn->y, fn->z, fn->yaw, fn->pitch, fn->roll, 1, 0);
										forge_sync_instance_extended_props_to_edit_state(fspawn);
										forge_network_send_transform_ext(
											fspawn, fn->object_index,
											fn->x, fn->y, fn->z,
											fn->yaw, fn->pitch, fn->roll,
											1, 1);
										if (forge_is_multiplayer_session())
											forge_network_send_object_props(fspawn);
									}
								}
							}

							g_forge.koth_group_placing = 0;
							g_forge.nudge_mode_active = 0;
							g_forge.grabbed_live_index = dup_idx;
							g_forge.grabbed_object_index = dup->object_index;
							g_forge.grabbed_is_new_spawn = 1;
							g_forge.grab_distance = forge_clamp_grab_distance(
								(float)sqrt((double)(dx * dx + dy * dy + dz * dz)),
								g_forge.grab_min_distance,
								g_forge.grab_max_distance);
							g_forge.grab_yaw = dup->yaw;
							g_forge.grab_pitch = dup->pitch;
							g_forge.grab_roll = dup->roll;
							forge_weld_capture_followers(dup_idx);
							forge_set_status("Copied '%s'", dup->tag_path);
						}
					}
				}
			}
		}

		/* Grab / Release / Confirm Placement of Object on Physics Beam (Left Click or Enter when holding) */
		if ((g_forge.active_modal == _forge_modal_none && cur_lmb && !prev_lmb) ||
			(g_forge.active_modal == _forge_modal_none && g_forge.grabbed_live_index >= 0 && cur_enter && !prev_enter))
		{
			if (g_forge.grabbed_live_index >= 0)
			{
				forge_drop_or_place_held_item();
			}
			else
			{
				int i, best = -1;
				float best_d2 = 25.0f;

				/* Prefer directly hovered virtual marker */
				if (g_forge.hovered_live_index >= 0 &&
					g_forge.hovered_live_index < g_forge.live_instance_count &&
					g_forge.live_instances[g_forge.hovered_live_index].active)
				{
					best = g_forge.hovered_live_index;
				}

				/* Next try aimed world object within 20m */
				if (best < 0 && g_forge.hovered_object_index != NONE)
				{
					best = adopt_default_scenario_object(g_forge.hovered_object_index);
				}

				/* Check virtual markers along view ray within 20m */
				if (best < 0)
				{
					float best_ray_perp = 1.6f;
					for (i = 0; i < g_forge.live_instance_count; i++)
					{
						struct forge_live_instance const *inst = &g_forge.live_instances[i];
						float vx, vy, vz, dist_along, px, py, pz, perp_d2;
						if (!inst->active)
							continue;
						vx = inst->x - g_forge.cam_x;
						vy = inst->y - g_forge.cam_y;
						vz = (inst->z + 0.15f) - g_forge.cam_z;
						if (vx * vx + vy * vy + vz * vz > 400.0f)
							continue;
						dist_along = vx * fwd.i + vy * fwd.j + vz * fwd.k;
						if (dist_along > 0.5f && dist_along <= 20.0f)
						{
							px = vx - fwd.i * dist_along;
							py = vy - fwd.j * dist_along;
							pz = vz - fwd.k * dist_along;
							perp_d2 = px * px + py * py + pz * pz;
							if (perp_d2 < best_ray_perp)
							{
								best_ray_perp = perp_d2;
								best = i;
							}
						}
					}
				}

				/* Fallback: live_instances near ray_hit within 20m */
				if (best < 0)
				{
					for (i = 0; i < g_forge.live_instance_count; i++)
					{
						float cx_d, cy_d, cz_d, dx, dy, dz, d2;
						if (!g_forge.live_instances[i].active)
							continue;
						cx_d = g_forge.live_instances[i].x - g_forge.cam_x;
						cy_d = g_forge.live_instances[i].y - g_forge.cam_y;
						cz_d = g_forge.live_instances[i].z - g_forge.cam_z;
						if (cx_d * cx_d + cy_d * cy_d + cz_d * cz_d > 400.0f)
							continue;
						dx = g_forge.live_instances[i].x - g_forge.ray_hit_x;
						dy = g_forge.live_instances[i].y - g_forge.ray_hit_y;
						dz = g_forge.live_instances[i].z - g_forge.ray_hit_z;
						d2 = dx * dx + dy * dy + dz * dz;
						if (d2 < best_d2)
						{
							best_d2 = d2;
							best = i;
						}
					}
				}

				if (best >= 0)
				{
					struct forge_live_instance *inst = &g_forge.live_instances[best];
					struct object_datum *obj = forge_valid_object_get(inst->object_index);
					float dx, dy, dz;
					if (obj)
					{
						real_vector3d efwd, eup;
						float df, du;
						inst->x = obj->object.position.x;
						inst->y = obj->object.position.y;
						inst->z = obj->object.position.z;
						euler_to_forward_up(inst->yaw, inst->pitch, inst->roll, &efwd, &eup);
						df = (efwd.i - obj->object.forward.i) * (efwd.i - obj->object.forward.i) +
							(efwd.j - obj->object.forward.j) * (efwd.j - obj->object.forward.j) +
							(efwd.k - obj->object.forward.k) * (efwd.k - obj->object.forward.k);
						du = (eup.i - obj->object.up.i) * (eup.i - obj->object.up.i) +
							(eup.j - obj->object.up.j) * (eup.j - obj->object.up.j) +
							(eup.k - obj->object.up.k) * (eup.k - obj->object.up.k);
						if (df > 0.0004f || du > 0.0004f)
							forward_up_to_euler(&obj->object.forward, &obj->object.up, &inst->yaw, &inst->pitch, &inst->roll);
					}
					dx = inst->x - g_forge.cam_x;
					dy = inst->y - g_forge.cam_y;
					dz = inst->z - g_forge.cam_z;
					g_forge.koth_group_placing = 0;
					g_forge.nudge_mode_active = 0;
					g_forge.grabbed_live_index = best;
					g_forge.grabbed_object_index = inst->object_index;
					g_forge.grabbed_is_new_spawn = 0;
					g_forge.grabbed_orig_x = inst->x;
					g_forge.grabbed_orig_y = inst->y;
					g_forge.grabbed_orig_z = inst->z;
					g_forge.grabbed_orig_yaw = inst->yaw;
					g_forge.grabbed_orig_pitch = inst->pitch;
					g_forge.grabbed_orig_roll = inst->roll;
					g_forge.grab_distance = forge_clamp_grab_distance(
						(float)sqrt((double)(dx * dx + dy * dy + dz * dz)),
						g_forge.grab_min_distance,
						g_forge.grab_max_distance);
					g_forge.grab_yaw = inst->yaw;
					g_forge.grab_pitch = inst->pitch;
					g_forge.grab_roll = inst->roll;
					forge_weld_capture_followers(best);
					if (obj && obj->object.type == _object_type_vehicle)
					{
						forge_eject_all_passengers_from_vehicle(inst->object_index);
						if (forge_is_multiplayer_session())
						{
							forge_network_send_transform_ext(
								best,
								inst->object_index,
								inst->x,
								inst->y,
								inst->z,
								inst->yaw,
								inst->pitch,
								inst->roll,
								1,
								1);
						}
					}
					forge_set_status("Holding '%s'", inst->tag_path);
				}
			}
		}

		/* Update Grabbed Object Transform */
		if (g_forge.grabbed_live_index >= 0 && g_forge.grabbed_live_index < g_forge.live_instance_count)
		{
			float tx, ty, tz, syaw, spitch, sroll;
			int wheel_notches = 0;
			int radius_mod_held = ((GetAsyncKeyState('C') & 0x8000) || (GetAsyncKeyState(VK_SHIFT) & 0x8000)) != 0;

			/* Scroll wheel moves held item away/towards camera, OR scales KOTH Hill radius */
			platform_scoreboard_scroll(1, &wheel_notches, NULL);
			if (g_forge.koth_group_placing && radius_mod_held && wheel_notches != 0)
			{
				g_forge.koth_group_radius += (float)wheel_notches * (0.25f / 3.048f);
				if (g_forge.koth_group_radius < (0.4f / 3.048f)) g_forge.koth_group_radius = (0.4f / 3.048f);
				if (g_forge.koth_group_radius > (15.0f / 3.048f)) g_forge.koth_group_radius = (15.0f / 3.048f);
				forge_set_status("KOTH Hill #%d Diameter: %.1fm (Radius: %.2fm)",
					g_forge.koth_group_hill_id,
					g_forge.koth_group_radius * 2.0f * 3.048f,
					g_forge.koth_group_radius * 3.048f);
			}
			else if (wheel_notches != 0)
			{
				g_forge.grab_distance += (float)wheel_notches * 1.0f;
			}

			if (g_forge.koth_group_placing)
			{
				if ((GetAsyncKeyState(VK_OEM_PLUS) & 0x8000) || (GetAsyncKeyState(VK_OEM_6) & 0x8000))
				{
					g_forge.koth_group_radius += (1.5f / 3.048f) * dt;
					if (g_forge.koth_group_radius > (15.0f / 3.048f)) g_forge.koth_group_radius = (15.0f / 3.048f);
				}
				if ((GetAsyncKeyState(VK_OEM_MINUS) & 0x8000) || (GetAsyncKeyState(VK_OEM_4) & 0x8000))
				{
					g_forge.koth_group_radius -= (1.5f / 3.048f) * dt;
					if (g_forge.koth_group_radius < (0.4f / 3.048f)) g_forge.koth_group_radius = (0.4f / 3.048f);
				}
			}

			if (GetAsyncKeyState(VK_PRIOR) & 0x8000) g_forge.grab_distance += 8.0f * dt;
			if (GetAsyncKeyState(VK_NEXT) & 0x8000)  g_forge.grab_distance -= 8.0f * dt;
			g_forge.grab_distance = forge_clamp_grab_distance(
				g_forge.grab_distance,
				g_forge.grab_min_distance,
				g_forge.grab_max_distance);

			if (cur_n && !prev_n && g_forge.active_modal == _forge_modal_none && !g_forge.koth_group_placing)
			{
				static float const s_nudge_steps[4] = { 0.01f, 0.05f, 0.10f, 0.25f };
				int sidx;
				int rdeg;
				g_forge.nudge_mode_active = !g_forge.nudge_mode_active;
				sidx = g_forge.nudge_step_index & 3;
				rdeg = (g_forge.nudge_rot_step_index == 1) ? 5 : 1;
				if (g_forge.nudge_mode_active)
				{
					g_forge.grab_yaw = snap_angle_rad(g_forge.grab_yaw, g_forge.snap_mode);
					g_forge.grab_pitch = snap_angle_rad(g_forge.grab_pitch, g_forge.snap_mode);
					g_forge.grab_roll = snap_angle_rad(g_forge.grab_roll, g_forge.snap_mode);
					forge_set_status("Precision Nudge ON (Step %.2fu | %s | %d deg)",
						s_nudge_steps[sidx],
						g_forge.nudge_use_camera_axes ? "CAMERA" : "WORLD",
						rdeg);
				}
				else
				{
					forge_set_status("Precision Nudge OFF");
				}
			}

			/* Precision Nudge Mode: hold position independent of crosshair beam and apply discrete step/angle nudges */
			if (g_forge.nudge_mode_active &&
				g_forge.active_modal == _forge_modal_none &&
				!g_forge.koth_group_placing)
			{
				static float const s_nudge_steps[4] = { 0.01f, 0.05f, 0.10f, 0.25f };
				struct forge_live_instance *held_inst = &g_forge.live_instances[g_forge.grabbed_live_index];
				int sidx = g_forge.nudge_step_index & 3;
				float step = s_nudge_steps[sidx];

				if ((cur_tab_cache && !prev_tab_cache) || (cur_h && !prev_h))
				{
					g_forge.nudge_step_index = (sidx + 1) & 3;
					forge_controls_save();
					forge_set_status("Nudge Step: %.2fu", s_nudge_steps[g_forge.nudge_step_index & 3]);
					step = s_nudge_steps[g_forge.nudge_step_index & 3];
				}
				if (cur_v && !prev_v)
				{
					g_forge.nudge_use_camera_axes = !g_forge.nudge_use_camera_axes;
					forge_controls_save();
					forge_set_status("Nudge Axes: %s", g_forge.nudge_use_camera_axes ? "CAMERA" : "WORLD");
				}
				if (cur_b && !prev_b)
				{
					g_forge.nudge_rot_step_index = (g_forge.nudge_rot_step_index == 0) ? 1 : 0;
					forge_set_status("Nudge Rot Step: %d deg", (g_forge.nudge_rot_step_index == 1) ? 5 : 1);
				}

				tx = held_inst->x;
				ty = held_inst->y;
				tz = held_inst->z;

				if (cur_rot)
				{
					int yaw_s = (cur_left && !prev_left) ? 1 : ((cur_right && !prev_right) ? -1 : 0);
					int pitch_s = (cur_up && !prev_up) ? 1 : ((cur_down && !prev_down) ? -1 : 0);
					int roll_s = ((cur_e && !prev_e) || (cur_rb && !prev_rb)) ? 1 :
						(((cur_q && !prev_q) || (cur_lb && !prev_lb)) ? -1 : 0);
					if (yaw_s != 0)
						g_forge.grab_yaw += forge_compute_nudge_angle_step(yaw_s, g_forge.nudge_rot_step_index);
					if (pitch_s != 0)
						g_forge.grab_pitch += forge_compute_nudge_angle_step(pitch_s, g_forge.nudge_rot_step_index);
					if (roll_s != 0)
						g_forge.grab_roll += forge_compute_nudge_angle_step(roll_s, g_forge.nudge_rot_step_index);
					while (g_forge.grab_yaw > 3.14159265f)   g_forge.grab_yaw -= 6.283185307f;
					while (g_forge.grab_yaw < -3.14159265f)  g_forge.grab_yaw += 6.283185307f;
					while (g_forge.grab_pitch > 3.14159265f) g_forge.grab_pitch -= 6.283185307f;
					while (g_forge.grab_pitch < -3.14159265f) g_forge.grab_pitch += 6.283185307f;
					while (g_forge.grab_roll > 3.14159265f)  g_forge.grab_roll -= 6.283185307f;
					while (g_forge.grab_roll < -3.14159265f) g_forge.grab_roll += 6.283185307f;
				}
				else
				{
					int axis_x = (cur_right && !prev_right) ? 1 : ((cur_left && !prev_left) ? -1 : 0);
					int axis_y = (cur_up && !prev_up) ? 1 : ((cur_down && !prev_down) ? -1 : 0);
					int axis_z = ((cur_e && !prev_e) || (cur_rb && !prev_rb)) ? 1 :
						(((cur_q && !prev_q) || (cur_lb && !prev_lb)) ? -1 : 0);
					if (axis_x != 0 || axis_y != 0 || axis_z != 0)
					{
						float ndx = 0.0f, ndy = 0.0f, ndz = 0.0f;
						forge_compute_nudge_delta(
							axis_x, axis_y, axis_z,
							step, g_forge.nudge_use_camera_axes, g_forge.cam_yaw,
							&ndx, &ndy, &ndz);
						tx += ndx;
						ty += ndy;
						tz += ndz;
					}
				}
				g_forge.ray_hit_valid = 1;
				g_forge.ray_hit_x = tx;
				g_forge.ray_hit_y = ty;
				g_forge.ray_hit_z = tz;
			}
			else
			{
				/* Keep the placement cursor and held object locked to the camera crosshair ray
				 * (and clamped against any closer BSP/surface hit along the beam unless Physics Mode is PHASED) */
				int is_phased = (g_forge.live_instances[g_forge.grabbed_live_index].physics_mode == _forge_physics_phased);
				real_point3d beam_orig;
				real_vector3d beam_vec;
				struct collision_result bcoll;
				long ignore_grab = forge_valid_object_get(g_forge.grabbed_object_index) ? g_forge.grabbed_object_index : NONE;
				beam_orig.x = g_forge.cam_x;
				beam_orig.y = g_forge.cam_y;
				beam_orig.z = g_forge.cam_z;
				beam_vec.i = fwd.i * g_forge.grab_distance;
				beam_vec.j = fwd.j * g_forge.grab_distance;
				beam_vec.k = fwd.k * g_forge.grab_distance;
				memset(&bcoll, 0, sizeof(bcoll));
				if (!is_phased && forge_collision_test_vector(
					FLAG(_collision_test_structure_bit) | FLAG(_collision_test_front_facing_surfaces_bit),
					&beam_orig, &beam_vec, ignore_grab, &bcoll))
				{
					tx = bcoll.point.x + bcoll.plane.n.i * 0.05f;
					ty = bcoll.point.y + bcoll.plane.n.j * 0.05f;
					tz = bcoll.point.z + bcoll.plane.n.k * 0.05f;
				}
				else
				{
					tx = g_forge.cam_x + fwd.i * g_forge.grab_distance;
					ty = g_forge.cam_y + fwd.j * g_forge.grab_distance;
					tz = g_forge.cam_z + fwd.k * g_forge.grab_distance;
				}
				g_forge.ray_hit_valid = 1;
				g_forge.ray_hit_x = tx;
				g_forge.ray_hit_y = ty;
				g_forge.ray_hit_z = tz;
			}

			/* Hold Z to continuously snap held object to floor, then Click (or Enter) to place on ground! */
			if (cur_z)
			{
				real_point3d down_orig;
				real_vector3d down_vec;
				struct collision_result gcoll;
				long ignore_grab = forge_valid_object_get(g_forge.grabbed_object_index) ? g_forge.grabbed_object_index : NONE;
				down_orig.x = tx;
				down_orig.y = ty;
				down_orig.z = tz + 2.0f;
				down_vec.i = 0.0f;
				down_vec.j = 0.0f;
				down_vec.k = -200.0f;
				memset(&gcoll, 0, sizeof(gcoll));
				if (forge_collision_test_vector(
					FLAG(_collision_test_structure_bit) | FLAG(_collision_test_objects_bit) | FLAG(_collision_test_front_facing_surfaces_bit),
					&down_orig, &down_vec, ignore_grab, &gcoll))
				{
					tz = gcoll.point.z + 0.08f;
					if (!prev_z)
						forge_set_status("Snapping to Floor (Z=%.2f)", tz);
				}
			}

			/* Hold/Press F to Snap to Surface WITHOUT forcing or flipping item orientation */
			if (cur_f)
			{
				real_point3d surf_orig;
				real_vector3d surf_vec;
				struct collision_result scoll;
				long ignore_grab = forge_valid_object_get(g_forge.grabbed_object_index) ? g_forge.grabbed_object_index : NONE;
				surf_orig.x = g_forge.cam_x;
				surf_orig.y = g_forge.cam_y;
				surf_orig.z = g_forge.cam_z;
				surf_vec.i = fwd.i * 30.0f;
				surf_vec.j = fwd.j * 30.0f;
				surf_vec.k = fwd.k * 30.0f;
				memset(&scoll, 0, sizeof(scoll));
				if (forge_collision_test_vector(
					FLAG(_collision_test_structure_bit) | FLAG(_collision_test_objects_bit) | FLAG(_collision_test_front_facing_surfaces_bit),
					&surf_orig, &surf_vec, ignore_grab, &scoll))
				{
					real_vector3d surf_up = scoll.plane.n;
					float sdx, sdy, sdz, sdist;
					tx = scoll.point.x + surf_up.i * 0.05f;
					ty = scoll.point.y + surf_up.j * 0.05f;
					tz = scoll.point.z + surf_up.k * 0.05f;
					g_forge.ray_hit_x = tx;
					g_forge.ray_hit_y = ty;
					g_forge.ray_hit_z = tz;
					sdx = tx - g_forge.cam_x;
					sdy = ty - g_forge.cam_y;
					sdz = tz - g_forge.cam_z;
					sdist = (float)sqrt((double)(sdx * sdx + sdy * sdy + sdz * sdz));
					if (sdist >= 1.0f && sdist <= 30.0f)
						g_forge.grab_distance = forge_clamp_grab_distance(sdist, g_forge.grab_min_distance, g_forge.grab_max_distance);
					if (!prev_f)
						forge_set_status("Snapped to Surface (%.1f, %.1f, %.1f)", tx, ty, tz);
				}
			}

			if (g_forge.nudge_mode_active)
			{
				syaw = g_forge.grab_yaw;
				spitch = g_forge.grab_pitch;
				sroll = g_forge.grab_roll;
				g_forge.snap_point_locked = 0;
			}
			else
			{
				syaw = snap_angle_rad(g_forge.grab_yaw, g_forge.snap_mode);
				spitch = snap_angle_rad(g_forge.grab_pitch, g_forge.snap_mode);
				sroll = snap_angle_rad(g_forge.grab_roll, g_forge.snap_mode);
			}

			if (g_forge.koth_group_placing)
			{
				int k;
				for (k = 0; k < 10; k++)
				{
					int32_t nidx = g_forge.koth_group_live_indices[k];
					float ang = syaw + (float)k * (6.283185307f / 10.0f);
					float nx = tx + g_forge.koth_group_radius * (float)cos((double)ang);
					float ny = ty + g_forge.koth_group_radius * (float)sin((double)ang);
					float nz = tz;
					if (cur_z)
					{
						real_point3d n_orig;
						real_vector3d n_vec;
						struct collision_result ncoll;
						n_orig.x = nx;
						n_orig.y = ny;
						n_orig.z = tz + 2.0f;
						n_vec.i = 0.0f;
						n_vec.j = 0.0f;
						n_vec.k = -200.0f;
						memset(&ncoll, 0, sizeof(ncoll));
						if (forge_collision_test_vector(
							FLAG(_collision_test_structure_bit) | FLAG(_collision_test_front_facing_surfaces_bit),
							&n_orig, &n_vec, NONE, &ncoll))
						{
							nz = ncoll.point.z + 0.04f;
						}
					}
					if (nidx >= 0 && nidx < g_forge.live_instance_count)
						forge_3d_move_instance_ext(nidx, nx, ny, nz, ang, 0.0f, 0.0f, 1, 1);
				}
			}
			else
			{
				/* Preserve 3D Magnetic Snap Points outside Precision Nudge mode; bypass ONLY while nudging */
				if (!g_forge.nudge_mode_active)
				{
					forge_eval_magnetic_snap_for_held_instance(
						g_forge.grabbed_live_index,
						&tx,
						&ty,
						&tz,
						&syaw,
						spitch,
						sroll);
				}
				forge_3d_move_instance_ext(g_forge.grabbed_live_index, tx, ty, tz, syaw, spitch, sroll, 1, 1);
				if (s_weld_follower_count > 0)
					forge_weld_update_followers(g_forge.grabbed_live_index, 1, 1, 0);
			}
		}
		else
		{
			g_forge.snap_point_locked = 0;
			platform_scoreboard_scroll(0, NULL, NULL);
		}

		/* Delete Item (Delete / Backspace on keyboard, or Y on controller): 0.5s Hold-to-Delete on held OR aimed item (or Weld Group) */
		if (g_forge.active_modal != _forge_modal_none)
		{
			g_forge.hold_to_delete_timer = 0.0f;
			s_del_fired = 0;
		}
		else
		{
			int32_t aimed_del = (cur_del && g_forge.grabbed_live_index < 0)
				? forge_pick_aimed_live_instance(&fwd) : -1;
			int del_target_ok = (g_forge.grabbed_live_index >= 0 || aimed_del >= 0) ? 1 : 0;
			if (forge_hold_to_delete_tick(
					g_forge.hold_to_delete_enabled,
					(cur_del && del_target_ok) ? 1 : 0,
					(cur_del && !prev_del && del_target_ok) ? 1 : 0,
					dt,
					&g_forge.hold_to_delete_timer,
					&s_del_fired))
			{
				if (g_forge.grabbed_live_index >= 0)
				{
					forge_delete_held_item_or_group();
				}
				else if (aimed_del >= 0 && aimed_del < g_forge.live_instance_count && g_forge.live_instances[aimed_del].active)
				{
					forge_delete_instance_or_weld_group_with_undo(aimed_del, 1);
				}
			}
		}
	}
	else
	{
		g_forge.hold_to_delete_timer = 0.0f;
		s_del_fired = 0;
		platform_scoreboard_scroll(0, NULL, NULL);
	}

update_prev_keys:
	prev_up = cur_up;
	prev_down = cur_down;
	prev_left = cur_left;
	prev_right = cur_right;
	prev_enter = cur_enter;
	prev_g = cur_g;
	prev_z = cur_z;
	prev_f = cur_f;
	prev_del = cur_del;
	prev_copy = cur_copy;
	prev_tab_cache = cur_tab_cache;
	prev_rot = cur_rot;
	prev_bk = cur_bk;
	prev_lmb = cur_lmb;
	prev_undo = cur_undo;
	prev_redo = cur_redo;
	prev_weld = cur_weld;
	prev_n = cur_n;
	prev_h = cur_h;
	prev_v = cur_v;
	prev_b = cur_b;
	prev_e = cur_e;
	prev_q = cur_q;
	prev_rb = cur_rb;
	prev_lb = cur_lb;
}

static void forge_compute_live_monitor_camera_pose(
	real_point3d *out_pos,
	real_vector3d *out_fwd,
	real_vector3d *out_up)
{
	euler_to_forward_up(g_forge.cam_yaw, g_forge.cam_pitch, g_forge.cam_roll, out_fwd, out_up);
	if (g_forge.third_person_view)
	{
		/* Pull camera back behind Monitor (slightly wider for Master Chief scale reference), clamped against BSP/skybox walls */
		float pullback_dist = (g_forge.monitor_avatar_mode == 1) ? 2.65f : 2.4f;
		float cam_lift = (g_forge.monitor_avatar_mode == 1) ? 0.08f : 0.25f;
		real_point3d mon_pt, cam_pt;
		real_vector3d pullback_vec;
		struct collision_result cam_coll;
		unsigned long cflags = FLAG(_collision_test_structure_bit) |
							   FLAG(_collision_test_front_facing_surfaces_bit) |
							   FLAG(_collision_test_back_facing_surfaces_bit);
		struct structure_bsp const *bsp = global_structure_bsp_get();

		mon_pt.x = g_forge.cam_x;
		mon_pt.y = g_forge.cam_y;
		mon_pt.z = g_forge.cam_z;

		pullback_vec.i = -out_fwd->i * pullback_dist;
		pullback_vec.j = -out_fwd->j * pullback_dist;
		pullback_vec.k = -out_fwd->k * pullback_dist + cam_lift;

		memset(&cam_coll, 0, sizeof(cam_coll));
		if (collision_test_pill(FLAG(_collision_test_structure_bit), &mon_pt, &pullback_vec, 0.22f, NONE, &cam_coll) ||
			collision_test_vector(cflags, &mon_pt, &pullback_vec, NONE, &cam_coll))
		{
			float frac = cam_coll.t - 0.12f;
			if (frac < 0.0f)
				frac = 0.0f;
			cam_pt.x = mon_pt.x + pullback_vec.i * frac;
			cam_pt.y = mon_pt.y + pullback_vec.j * frac;
			cam_pt.z = mon_pt.z + pullback_vec.k * frac;
		}
		else
		{
			cam_pt.x = mon_pt.x + pullback_vec.i;
			cam_pt.y = mon_pt.y + pullback_vec.j;
			cam_pt.z = mon_pt.z + pullback_vec.k;
		}

		if (bsp)
		{
			if (bsp->world_bounds.x1 - bsp->world_bounds.x0 > 2.0f)
			{
				if (cam_pt.x < bsp->world_bounds.x0 + 0.35f) cam_pt.x = bsp->world_bounds.x0 + 0.35f;
				if (cam_pt.x > bsp->world_bounds.x1 - 0.35f) cam_pt.x = bsp->world_bounds.x1 - 0.35f;
			}
			if (bsp->world_bounds.y1 - bsp->world_bounds.y0 > 2.0f)
			{
				if (cam_pt.y < bsp->world_bounds.y0 + 0.35f) cam_pt.y = bsp->world_bounds.y0 + 0.35f;
				if (cam_pt.y > bsp->world_bounds.y1 - 0.35f) cam_pt.y = bsp->world_bounds.y1 - 0.35f;
			}
			if (bsp->world_bounds.z1 - bsp->world_bounds.z0 > 2.0f)
			{
				if (cam_pt.z < bsp->world_bounds.z0 + 0.35f) cam_pt.z = bsp->world_bounds.z0 + 0.35f;
				if (cam_pt.z > bsp->world_bounds.z1 - 0.45f) cam_pt.z = bsp->world_bounds.z1 - 0.45f;
			}
		}

		if (scenario_leaf_index_from_point(&cam_pt) == NONE)
			cam_pt = mon_pt;

		*out_pos = cam_pt;
	}
	else
	{
		out_pos->x = g_forge.cam_x;
		out_pos->y = g_forge.cam_y;
		out_pos->z = g_forge.cam_z;
	}
}

void forge_3d_apply_monitor_camera(short local_player_index)
{
	/* IMPORTANT: observer_set_camera() stores the pointer in observer->pending_command
	 * and observer_update() reads/writes through that pointer AFTER director_update() returns!
	 * Therefore s_cmd MUST be static (never a stack local). */
	static struct observer_command s_cmd;

	if (local_player_index != 0 || forge_is_main_menu_active())
		return;
	if (!g_forge_session_enabled)
	{
		if (forge_dev_commands_allowed() && g_forge.active_modal == _forge_modal_dev_commands)
		{
			director_inhibit_input(0);
			director_inhibit_facing(0);
		}
		return;
	}
	if (g_forge.mode == _forge_mode_play && g_forge.active_modal == _forge_modal_none)
		return;

	director_inhibit_input(0);
	director_inhibit_facing(0);

	if (g_forge.mode == _forge_mode_3d_monitor)
	{
		float fov_rad = (g_forge.photo_fov_deg >= 25.0f && g_forge.photo_fov_deg <= 130.0f)
			? (g_forge.photo_fov_deg * 0.0174532925f)
			: 1.3962634f; /* 80 degrees */
		memset(&s_cmd, 0, sizeof(s_cmd));
		s_cmd.flags = FLAG(_observer_command_valid_bit) | FLAG(_observer_command_ignore_obstructions_bit);
		forge_compute_live_monitor_camera_pose(&s_cmd.focus_position, &s_cmd.forward, &s_cmd.up);
		s_cmd.focus_distance = 0.0f;
		s_cmd.field_of_view = fov_rad;
		observer_set_camera(0, &s_cmd);
	}
}

int forge_3d_fill_live_observer_result(void *out_observer_result)
{
	struct observer_result *obs = (struct observer_result *)out_observer_result;
	struct location loc;

	if (!obs || !g_forge_session_enabled || !g_forge.initialized || forge_is_main_menu_active())
		return 0;
	if (g_forge.mode != _forge_mode_3d_monitor)
		return 0;

	forge_compute_live_monitor_camera_pose(&obs->position, &obs->forward, &obs->up);
	if (g_forge.photo_fov_deg >= 25.0f && g_forge.photo_fov_deg <= 130.0f)
		obs->field_of_view = g_forge.photo_fov_deg * 0.0174532925f;
	obs->velocity.i = 0.0f;
	obs->velocity.j = 0.0f;
	obs->velocity.k = 0.0f;
	scenario_location_from_point(&loc, &obs->position);
	if (loc.leaf_index != NONE)
	{
		obs->location = loc;
	}
	else
	{
		real_point3d mon_pt = { g_forge.cam_x, g_forge.cam_y, g_forge.cam_z };
		scenario_location_from_point(&loc, &mon_pt);
		if (loc.leaf_index != NONE)
			obs->location = loc;
	}
	return 1;
}

int forge_3d_fill_spartan_third_person_observer(void *out_observer_result)
{
	struct observer_result *obs = (struct observer_result *)out_observer_result;
	long unit_idx;
	struct unit_datum *u;
	struct biped_datum *b;
	real_vector3d aim, world_up, right, cam_up, offset_vec, pullback_vec;
	real_point3d head_pt, anchor_pt, cam_pt;
	struct collision_result coll;
	struct structure_bsp const *bsp;
	struct location loc;
	unsigned long cflags = FLAG(_collision_test_structure_bit) |
						   FLAG(_collision_test_front_facing_surfaces_bit) |
						   FLAG(_collision_test_back_facing_surfaces_bit);
	float eye_z, aim_len, right_len, up_len;

	if (!obs || !forge_spartan_third_person_active())
		return 0;

	unit_idx = player_control_get_unit_index(0);
	u = (struct unit_datum *)object_try_and_get_and_verify_type(unit_idx, _object_mask_biped);
	if (!u)
		return 0;
	b = (struct biped_datum *)u;

	aim = u->unit.aiming_vector;
	aim_len = (float)sqrt((double)(aim.i * aim.i + aim.j * aim.j + aim.k * aim.k));
	if (aim_len > 0.001f)
	{
		aim.i /= aim_len;
		aim.j /= aim_len;
		aim.k /= aim_len;
	}
	else
	{
		aim.i = 1.0f; aim.j = 0.0f; aim.k = 0.0f;
	}

	world_up.i = 0.0f; world_up.j = 0.0f; world_up.k = 1.0f;
	cross_product3d(&aim, &world_up, &right);
	right_len = (float)sqrt((double)(right.i * right.i + right.j * right.j + right.k * right.k));
	if (right_len > 0.001f)
	{
		right.i /= right_len;
		right.j /= right_len;
		right.k /= right_len;
	}
	else
	{
		right.i = 0.0f; right.j = -1.0f; right.k = 0.0f;
	}
	cross_product3d(&right, &aim, &cam_up);
	up_len = (float)sqrt((double)(cam_up.i * cam_up.i + cam_up.j * cam_up.j + cam_up.k * cam_up.k));
	if (up_len > 0.001f)
	{
		cam_up.i /= up_len;
		cam_up.j /= up_len;
		cam_up.k /= up_len;
	}
	else
	{
		cam_up = world_up;
	}

	eye_z = 0.62f - b->biped.crouch * 0.20f;
	head_pt.x = u->object.position.x;
	head_pt.y = u->object.position.y;
	head_pt.z = u->object.position.z + eye_z;

	/* Slight over-the-shoulder right offset clamped against BSP walls */
	offset_vec.i = right.i * 0.22f;
	offset_vec.j = right.j * 0.22f;
	offset_vec.k = right.k * 0.22f;
	memset(&coll, 0, sizeof(coll));
	if (collision_test_vector(cflags, &head_pt, &offset_vec, unit_idx, &coll))
	{
		float frac = coll.t - 0.12f;
		if (frac < 0.0f) frac = 0.0f;
		anchor_pt.x = head_pt.x + offset_vec.i * frac;
		anchor_pt.y = head_pt.y + offset_vec.j * frac;
		anchor_pt.z = head_pt.z + offset_vec.k * frac;
	}
	else
	{
		anchor_pt.x = head_pt.x + offset_vec.i;
		anchor_pt.y = head_pt.y + offset_vec.j;
		anchor_pt.z = head_pt.z + offset_vec.k;
	}

	pullback_vec.i = -aim.i * 2.15f;
	pullback_vec.j = -aim.j * 2.15f;
	pullback_vec.k = -aim.k * 2.15f + 0.14f;

	memset(&coll, 0, sizeof(coll));
	if (collision_test_pill(FLAG(_collision_test_structure_bit), &anchor_pt, &pullback_vec, 0.20f, unit_idx, &coll) ||
		collision_test_vector(cflags, &anchor_pt, &pullback_vec, unit_idx, &coll))
	{
		float frac = coll.t - 0.12f;
		if (frac < 0.0f) frac = 0.0f;
		cam_pt.x = anchor_pt.x + pullback_vec.i * frac;
		cam_pt.y = anchor_pt.y + pullback_vec.j * frac;
		cam_pt.z = anchor_pt.z + pullback_vec.k * frac;
	}
	else
	{
		cam_pt.x = anchor_pt.x + pullback_vec.i;
		cam_pt.y = anchor_pt.y + pullback_vec.j;
		cam_pt.z = anchor_pt.z + pullback_vec.k;
	}

	bsp = global_structure_bsp_get();
	if (bsp)
	{
		if (bsp->world_bounds.x1 - bsp->world_bounds.x0 > 2.0f)
		{
			if (cam_pt.x < bsp->world_bounds.x0 + 0.35f) cam_pt.x = bsp->world_bounds.x0 + 0.35f;
			if (cam_pt.x > bsp->world_bounds.x1 - 0.35f) cam_pt.x = bsp->world_bounds.x1 - 0.35f;
		}
		if (bsp->world_bounds.y1 - bsp->world_bounds.y0 > 2.0f)
		{
			if (cam_pt.y < bsp->world_bounds.y0 + 0.35f) cam_pt.y = bsp->world_bounds.y0 + 0.35f;
			if (cam_pt.y > bsp->world_bounds.y1 - 0.35f) cam_pt.y = bsp->world_bounds.y1 - 0.35f;
		}
		if (bsp->world_bounds.z1 - bsp->world_bounds.z0 > 2.0f)
		{
			if (cam_pt.z < bsp->world_bounds.z0 + 0.35f) cam_pt.z = bsp->world_bounds.z0 + 0.35f;
			if (cam_pt.z > bsp->world_bounds.z1 - 0.45f) cam_pt.z = bsp->world_bounds.z1 - 0.45f;
		}
	}

	if (scenario_leaf_index_from_point(&cam_pt) == NONE)
		cam_pt = anchor_pt;

	obs->position = cam_pt;
	obs->forward = aim;
	obs->up = cam_up;
	obs->velocity.i = 0.0f;
	obs->velocity.j = 0.0f;
	obs->velocity.k = 0.0f;
	if (g_forge.photo_fov_deg >= 25.0f && g_forge.photo_fov_deg <= 130.0f)
		obs->field_of_view = g_forge.photo_fov_deg * 0.0174532925f;
	scenario_location_from_point(&loc, &obs->position);
	if (loc.leaf_index != NONE)
	{
		obs->location = loc;
	}
	else
	{
		scenario_location_from_point(&loc, &head_pt);
		if (loc.leaf_index != NONE)
			obs->location = loc;
	}
	return 1;
}

static void draw_teleporter_and_objective_markers(
	short window_x0,
	short window_y0,
	short window_x1,
	short window_y1,
	long font_index)
{
	int i;

	/* Player Spawns, Teleporter Origin/Destination, Race Markers, Oddball Markers,
	 * and CTF Flags now render as true 3D translucent world models in
	 * render_world_objective_and_spawn_markers() (forge_runtime_tags.c).
	 * In 2D HUD space we only draw floating text labels while in Forge Mode.
	 * In Spartan Play mode, hide Forge-only Spawn Point and Objective markers and labels completely! */
	if (g_forge.mode != _forge_mode_3d_monitor)
		return;

	/* Only show floating marker names when the pickup reticle is over the item (or holding it) */
	for (i = 0; i < g_forge.live_instance_count; i++)
	{
		struct forge_live_instance const *inst = &g_forge.live_instances[i];
		union real_point3d wpt;
		union real_point2d spt;
		int is_hi;
		short sx, sy;

		if (!inst->active)
			continue;
		if (inst->group_tag != 'spwn' && inst->group_tag != 'tele' && inst->group_tag != 'flag' && inst->group_tag != 'ffsp')
			continue;

		is_hi = (i == g_forge.grabbed_live_index || i == g_forge.hovered_live_index);
		if (!is_hi)
			continue;

		if (inst->group_tag == 'ffsp')
		{
			int ff_type = FORGE_FF_UNPACK_TYPE(inst->team_designator);
			uint32_t ring_col = (ff_type == _forge_ff_spawn_player_vehicle) ? 0xFF24FF54u :
				(ff_type == _forge_ff_spawn_dropship_zone ? 0xFFFFC824u :
				(ff_type >= _forge_ff_spawn_ai_and_vehicles ? 0xFFFF8C14u : 0xFFFF6868u));
			char ff_lbl[64];

			snprintf(ff_lbl, sizeof(ff_lbl), "FF: %s", forge_ff_spawn_type_label(ff_type));
			wpt.x = inst->x;
			wpt.y = inst->y;
			wpt.z = inst->z + 0.14f;
			if (render_camera_world_to_screen(&render.camera, &render.frustum, &wpt, &spt))
			{
				sx = (short)(window_x0 + (short)(spt.x + 0.5f));
				sy = (short)(window_y0 + (short)(spt.y + 0.5f));
				if (sx >= window_x0 + 20 && sx <= window_x1 - 20 && sy >= window_y0 + 10 && sy <= window_y1 - 10)
				{
					set_forge_hud_ui_scale(FORGE_IN_MATCH_HUD_SCALE, (float)sx, (float)sy);
					draw_ce_menu_str_box(0, font_index, (short)(sx - 100), (short)(sy + 6), (short)(sx + 100), (short)(sy + 32), 2, ff_lbl, ring_col);
				}
			}
			continue;
		}
		if (inst->group_tag == 'spwn')
		{
			uint32_t ring_col;
			char const *team_lbl;

			if (inst->team_designator == 1)
			{
				ring_col = 0xFF2896FFu;
				team_lbl = "BLUE SPAWN";
			}
			else if (inst->team_designator == 0)
			{
				ring_col = 0xFFFF6868u;
				team_lbl = "RED SPAWN";
			}
			else
			{
				ring_col = 0xFFFFFFFFu;
				team_lbl = "FFA SPAWN";
			}

			wpt.x = inst->x;
			wpt.y = inst->y;
			wpt.z = inst->z + 0.14f;
			if (render_camera_world_to_screen(&render.camera, &render.frustum, &wpt, &spt))
			{
				sx = (short)(window_x0 + (short)(spt.x + 0.5f));
				sy = (short)(window_y0 + (short)(spt.y + 0.5f));
				if (sx >= window_x0 + 20 && sx <= window_x1 - 20 && sy >= window_y0 + 10 && sy <= window_y1 - 10)
				{
					set_forge_hud_ui_scale(FORGE_IN_MATCH_HUD_SCALE, (float)sx, (float)sy);
					draw_ce_menu_str_box(0, font_index, (short)(sx - 80), (short)(sy + 6), (short)(sx + 80), (short)(sy + 32), 2, team_lbl, ring_col);
				}
			}
			continue;
		}

		wpt.x = inst->x;
		wpt.y = inst->y;
		wpt.z = inst->z + 0.28f;
		if (!render_camera_world_to_screen(&render.camera, &render.frustum, &wpt, &spt))
			continue;

		sx = (short)(window_x0 + (short)(spt.x + 0.5f));
		sy = (short)(window_y0 + (short)(spt.y + 0.5f));
		if (sx < window_x0 + 10 || sx > window_x1 - 10 || sy < window_y0 + 10 || sy > window_y1 - 10)
			continue;

		set_forge_hud_ui_scale(FORGE_IN_MATCH_HUD_SCALE, (float)sx, (float)sy);
		if (inst->group_tag == 'tele')
		{
			int is_sender = (inst->netgame_flag_type == _netgame_flag_teleporter_source ||
				strstr(inst->tag_path, "sender") != NULL ||
				strstr(inst->tag_path, "origin") != NULL);
			char lbl[64];

			snprintf(lbl, sizeof(lbl), "%s #%d", is_sender ? "TELE ORIGIN" : "TELE DEST", (int)inst->team_designator);
			draw_ce_menu_str_box(0, font_index, (short)(sx - 90), (short)(sy + 8), (short)(sx + 90), (short)(sy + 34), 2, lbl, 0xFFFFFFFFu);
		}
		else if (inst->group_tag == 'flag')
		{
			char lbl[64];
			char const *kind = "OBJECTIVE";
			uint32_t border_col = 0xFFFFFFFFu;

			if (inst->netgame_flag_type == _netgame_flag_hill || strstr(inst->tag_path, "koth"))
			{
				kind = "KOTH HILL";
				border_col = 0xFFFFFFFFu;
			}
			else if (inst->netgame_flag_type == _netgame_flag_oddball_ball_spawn || strstr(inst->tag_path, "oddball"))
			{
				kind = "ODDBALL";
				border_col = 0xFFFFFFFFu;
			}
			else if (inst->netgame_flag_type == _netgame_flag_ctf_flag ||
					 inst->netgame_flag_type == _netgame_flag_ctf_vehicle ||
					 strstr(inst->tag_path, "ctf"))
			{
				kind = (inst->team_designator == 1) ? "BLUE FLAG" : "RED FLAG";
				border_col = (inst->team_designator == 1) ? 0xFF2896FFu : 0xFFFF6868u;
			}
			else if (inst->netgame_flag_type == _netgame_flag_race_track ||
					 inst->netgame_flag_type == _netgame_flag_race_vehicle ||
					 strstr(inst->tag_path, "race"))
			{
				kind = (inst->netgame_flag_type == _netgame_flag_race_vehicle) ? "RACE VEH" : "RACE MARKER";
				border_col = 0xFFFFFFFFu;
			}

			snprintf(lbl, sizeof(lbl), "%s #%d", kind, (int)inst->team_designator);
			draw_ce_menu_str_box(0, font_index, (short)(sx - 90), (short)(sy + 8), (short)(sx + 90), (short)(sy + 34), 2, lbl, border_col);
		}
	}

	/* Draw 3D-projected Snap Point HUD indicators while holding an object with snap points */
	if (g_forge.grabbed_live_index >= 0 && g_forge.grabbed_live_index < g_forge.live_instance_count && !g_forge.koth_group_placing)
	{
		struct forge_live_instance const *held = &g_forge.live_instances[g_forge.grabbed_live_index];
		struct forge_tag_snap_config const *held_cfg =
			(held->active && held->tag_path[0]) ? forge_snap_points_get_for_tag(held->group_tag, held->tag_path, 0) : NULL;

		if (held_cfg && held_cfg->point_count > 0)
		{
			set_forge_hud_ui_scale(1.0f, 0.0f, 0.0f);
			for (i = 0; i < g_forge.live_instance_count; i++)
			{
				struct forge_live_instance const *inst = &g_forge.live_instances[i];
				struct forge_tag_snap_config const *cfg;
				real_vector3d fwd_v, left_v, up_v;
				float dx, dy, dz;
				int p;

				if (!inst->active || !inst->tag_path[0])
					continue;
				dx = inst->x - held->x;
				dy = inst->y - held->y;
				dz = inst->z - held->z;
				if (dx * dx + dy * dy + dz * dz > 28.0f * 28.0f)
					continue;

				cfg = forge_snap_points_get_for_tag(inst->group_tag, inst->tag_path, 0);
				if (!cfg || cfg->point_count <= 0)
					continue;

				euler_to_basis_vectors(inst->yaw, inst->pitch, inst->roll, &fwd_v, &left_v, &up_v);
				for (p = 0; p < cfg->point_count; p++)
				{
					struct forge_snap_point const *sp = &cfg->points[p];
					union real_point3d wpt;
					union real_point2d spt;
					short sx, sy;
					rectangle2d sq;
					uint32_t fill_col = (i == g_forge.grabbed_live_index) ? 0xD0FFD040u : 0xC828D8FFu;

					wpt.x = inst->x + sp->x * fwd_v.i + sp->y * left_v.i + sp->z * up_v.i;
					wpt.y = inst->y + sp->x * fwd_v.j + sp->y * left_v.j + sp->z * up_v.j;
					wpt.z = inst->z + sp->x * fwd_v.k + sp->y * left_v.k + sp->z * up_v.k;
					if (!render_camera_world_to_screen(&render.camera, &render.frustum, &wpt, &spt))
						continue;

					sx = (short)(window_x0 + (short)(spt.x + 0.5f));
					sy = (short)(window_y0 + (short)(spt.y + 0.5f));
					if (sx < window_x0 + 8 || sx > window_x1 - 8 || sy < window_y0 + 8 || sy > window_y1 - 8)
						continue;

					sq.x0 = (short)(sx - 3);
					sq.y0 = (short)(sy - 3);
					sq.x1 = (short)(sx + 3);
					sq.y1 = (short)(sy + 3);
					draw_quad(&sq, fill_col);
					draw_box_border(sq.x0, sq.y0, sq.x1, sq.y1, 1, 0xFFFFFFFFu);
				}
			}

			if (g_forge.snap_point_locked)
			{
				union real_point3d lpt;
				union real_point2d spt;
				lpt.x = g_forge.snap_lock_world_x;
				lpt.y = g_forge.snap_lock_world_y;
				lpt.z = g_forge.snap_lock_world_z;
				if (render_camera_world_to_screen(&render.camera, &render.frustum, &lpt, &spt))
				{
					short sx = (short)(window_x0 + (short)(spt.x + 0.5f));
					short sy = (short)(window_y0 + (short)(spt.y + 0.5f));
					if (sx >= window_x0 + 16 && sx <= window_x1 - 16 && sy >= window_y0 + 16 && sy <= window_y1 - 16)
					{
						rectangle2d lsq = { (short)(sy - 6), (short)(sx - 6), (short)(sy + 6), (short)(sx + 6) };
						draw_quad(&lsq, 0xE030FF60u);
						draw_box_border(lsq.x0, lsq.y0, lsq.x1, lsq.y1, 2, 0xFFFFFFFFu);
						set_forge_hud_ui_scale(FORGE_IN_MATCH_HUD_SCALE, (float)sx, (float)sy);
						draw_ce_menu_str_box(
							0,
							font_index,
							(short)(sx - 150),
							(short)(sy - 26),
							(short)(sx + 150),
							(short)(sy - 4),
							2,
							g_forge.snap_lock_label[0] ? g_forge.snap_lock_label : "SNAP LOCKED",
							0xFF40FF78u);
					}
				}
			}
		}
	}

	set_forge_hud_ui_scale(1.0f, 0.0f, 0.0f);
}

static void forge_f3_preview_layout(
	short win_x0, short win_y0, short win_x1, short win_y1,
	short *out_px0, short *out_py0,
	short *out_card_x0, short *out_card_y0, short *out_card_w, short *out_card_h,
	short *out_pv_x0, short *out_pv_y0, short *out_pv_x1, short *out_pv_y1)
{
	int is_host_or_local = (game_connection() != _game_connection_network_client) ? 1 : 0;
	short box_w = 420;
	short box_h = is_host_or_local ? 356 : 272;
	short bar_top_y = (short)(win_y1 - 26);
	short px0 = 0, py0 = 0;
	short card_w = 248, card_h = 264;
	short card_x0, card_y0;

	forge_compute_ui_anchor(box_w, box_h, win_x0, win_y0, win_x1, win_y1, bar_top_y, &px0, &py0);
	if ((short)((float)px0 + (float)(box_w + 12 + card_w) * FORGE_IN_MATCH_HUD_SCALE) <= (short)(win_x1 - 8))
		card_x0 = (short)(px0 + box_w + 12);
	else
		card_x0 = (short)(px0 - 12 - card_w);
	card_y0 = py0;

	if (out_px0) *out_px0 = px0;
	if (out_py0) *out_py0 = py0;
	if (out_card_x0) *out_card_x0 = card_x0;
	if (out_card_y0) *out_card_y0 = card_y0;
	if (out_card_w) *out_card_w = card_w;
	if (out_card_h) *out_card_h = card_h;
	if (out_pv_x0) *out_pv_x0 = (short)(card_x0 + 14);
	if (out_pv_y0) *out_pv_y0 = (short)(card_y0 + 36);
	if (out_pv_x1) *out_pv_x1 = (short)(card_x0 + card_w - 14);
	if (out_pv_y1) *out_pv_y1 = (short)(card_y0 + 178);
}

void forge_avatar_preview_get_screen_rect(
	short win_x0, short win_y0, short win_x1, short win_y1,
	int modal_mode,
	short *out_x0, short *out_y0, short *out_x1, short *out_y1)
{
	float scale = FORGE_IN_MATCH_HUD_SCALE;
	float orig_x, orig_y;
	short vx0, vy0, vx1, vy1;

	if (modal_mode == _forge_modal_monitor_avatar)
	{
		short cx = (short)((win_x0 + win_x1) / 2);
		short cy = (short)((win_y0 + win_y1) / 2);
		short total_w = 780;
		short left_w = 436;
		short right_w = 328;
		short box_h = 376;
		short px0 = (short)(cx - total_w / 2);
		short py0 = (short)(cy - box_h / 2);
		short card_x0 = (short)(px0 + left_w + 16);
		short card_x1 = (short)(card_x0 + right_w);
		orig_x = (float)cx;
		orig_y = (float)cy;
		vx0 = (short)(card_x0 + 14);
		vx1 = (short)(card_x1 - 14);
		vy0 = (short)(py0 + 36);
		vy1 = (short)(py0 + 242);
	}
	else
	{
		short px0 = 0, py0 = 0;
		forge_f3_preview_layout(
			win_x0, win_y0, win_x1, win_y1,
			&px0, &py0,
			NULL, NULL, NULL, NULL,
			&vx0, &vy0, &vx1, &vy1);
		orig_x = (float)px0;
		orig_y = (float)py0;
	}

	if (out_x0) *out_x0 = (short)(orig_x + ((float)vx0 - orig_x) * scale + 0.5f);
	if (out_y0) *out_y0 = (short)(orig_y + ((float)vy0 - orig_y) * scale + 0.5f);
	if (out_x1) *out_x1 = (short)(orig_x + ((float)vx1 - orig_x) * scale + 0.5f);
	if (out_y1) *out_y1 = (short)(orig_y + ((float)vy1 - orig_y) * scale + 0.5f);
}

void forge_3d_draw_hud(
	short local_player_index,
	short window_x0,
	short window_y0,
	short window_x1,
	short window_y1,
	long font_index,
	short line_height)
{
	static char const *const cat_names[NUMBER_OF_FORGE_PALETTE_CATEGORIES] = {
		"WEAPONS",
		"EQUIPMENT",
		"VEHICLES",
		"BIPEDS",
		"SCENERY",
		"DOORS",
		"LIGHTS",
		"SPAWNS",
		"OBJECTIVES",
		"AI SQUADS",
		"FIREFIGHT"
	};
	static char const *const snap_names[4] = { "OFF", "15 DEG", "45 DEG", "90 DEG" };
	char buf[256];
	short w = (short)(window_x1 - window_x0);
	short h = (short)(window_y1 - window_y0);

	(void)line_height;

	/* Never draw any Forge overlay on the main menu (levels\ui\ui) or when disallowed */
	if (local_player_index != 0 || w <= 0 || h <= 0)
		return;
	{
		int allow_dev_modal = (forge_dev_commands_allowed() && g_forge.active_modal == _forge_modal_dev_commands);
		int allow_dev_toast = (forge_dev_commands_allowed() &&
							   !g_forge.no_hud_mode &&
							   g_forge.preview_capture_stage == 0 &&
							   g_forge.status_message[0] &&
							   (uint32_t)system_milliseconds() < g_forge.status_message_until_ms);
		if (!g_forge_session_enabled && !allow_dev_modal && !allow_dev_toast)
			return;
	}
	if (forge_is_main_menu_active())
		return;
	if (ui_widgets_active())
		return;

	/* Ensure customizable UI theme & PNG backgrounds from Faber_data/ui/ are loaded */
	forge_ui_theme_ensure_loaded();

	/* Clean Screenshot / No-HUD Mode: suppress 100% of Forge 2D UI unless Dev Commands modal is open */
	if (g_forge.no_hud_mode || g_forge.preview_capture_stage != 0)
	{
		if (g_forge.active_modal == _forge_modal_dev_commands && forge_dev_commands_allowed())
			draw_dev_commands_modal(window_x0, window_y0, window_x1, window_y1, font_index);
		set_forge_hud_ui_scale(1.0f, 0.0f, 0.0f);
		return;
	}

	/* Non-Forge local SP / local host: only render Dev Commands modal when open */
	if (!g_forge_session_enabled)
	{
		if (g_forge.active_modal == _forge_modal_dev_commands && forge_dev_commands_allowed())
			draw_dev_commands_modal(window_x0, window_y0, window_x1, window_y1, font_index);
		if (g_forge.status_message[0] && (uint32_t)system_milliseconds() < g_forge.status_message_until_ms)
		{
			draw_sized_bottom_pill_bar(
				font_index, window_x0, window_x1, (short)(window_y1 - 26),
				g_forge.status_message, NULL, 1, _forge_ui_area_toast_bar, 0xFFFFFFFFu, NULL);
		}
		set_forge_hud_ui_scale(1.0f, 0.0f, 0.0f);
		return;
	}

	/* Draw 3D-projected Player Spawns & Teleporter / Objective floating labels */
	draw_teleporter_and_objective_markers(window_x0, window_y0, window_x1, window_y1, font_index);

	{
		short bar_top_y = (short)(window_y1 - 26);
		char const *p_toggle = forge_action_prompt(FORGE_BIND_TOGGLE_MODE);
		char const *p_pal = forge_action_prompt(FORGE_BIND_PALETTE);
		char const *p_view = forge_action_prompt(FORGE_BIND_THIRD_PERSON);
		char const *p_qsave = forge_action_prompt(FORGE_BIND_QUICK_SAVE);
		char const *p_rot = forge_action_prompt(FORGE_BIND_ROTATE_HOLD);
		char const *p_floor = forge_action_prompt(FORGE_BIND_SNAP_FLOOR);
		char const *p_surf = forge_action_prompt(FORGE_BIND_SNAP_SURFACE);
		char const *p_snap = forge_action_prompt(FORGE_BIND_ROT_SNAP);
		char const *p_opts = forge_action_prompt(FORGE_BIND_OBJECT_OPTIONS);
		char const *p_del = forge_action_prompt(FORGE_BIND_DELETE_OBJECT);
		char const *p_copy = forge_action_prompt(FORGE_BIND_COPY_OBJECT);
		char const *p_click = g_forge.using_controller ? "{A}" : "[CLICK]";
		char const *p_cancel = g_forge.using_controller ? "HOLD {B}" : "[ESC]";
		char const *p_dist = g_forge.using_controller ? "{LS}" : "[SCROLL]";
		char const *p_esc_save = g_forge.using_controller ? "{START}" : "[ESC]";

		/* Spartan Play Mode: Bottom bar dynamically sized to fit text pixel width */
		if (g_forge.mode == _forge_mode_play && g_forge.active_modal == _forge_modal_none)
		{
			if (g_forge.has_saved_map_once)
				snprintf(buf, sizeof(buf), "%s FORGE   %s QUICK SAVE", p_toggle, p_qsave);
			else
				snprintf(buf, sizeof(buf), "%s FORGE", p_toggle);
			draw_sized_bottom_pill_bar(
				font_index, window_x0, window_x1, (short)(window_y1 - 2),
				buf, NULL, 0, _forge_ui_area_bottom_bar, ui_theme_accent_color(), &bar_top_y);
		}
		else if (g_forge.mode == _forge_mode_3d_monitor)
		{
			/* Clean Unarmed Monitor Reticle at screen center */
			short cx = (short)((window_x0 + window_x1) / 2);
			short cy = (short)((window_y0 + window_y1) / 2);
			uint32_t ret_col = (g_forge.grabbed_live_index >= 0 || g_forge.hovered_live_index >= 0 || g_forge.hovered_object_index != NONE || g_forge.hovered_object_label[0])
				? 0xFFFFFFFFu : ui_theme_accent_color();
			rectangle2d rt;
			short px0, py0, px1, py1;

			set_forge_hud_ui_scale(FORGE_IN_MATCH_HUD_SCALE, (float)cx, (float)cy);

			/* Center dot */
			rt.x0 = (short)(cx - 1); rt.y0 = (short)(cy - 1); rt.x1 = (short)(cx + 2); rt.y1 = (short)(cy + 2);
			draw_quad(&rt, ret_col);
			/* Four unarmed bracket ticks around center */
			rt.x0 = (short)(cx - 11); rt.y0 = (short)(cy - 1); rt.x1 = (short)(cx - 5); rt.y1 = (short)(cy + 2);
			draw_quad(&rt, ret_col);
			rt.x0 = (short)(cx + 6); rt.y0 = (short)(cy - 1); rt.x1 = (short)(cx + 12); rt.y1 = (short)(cy + 2);
			draw_quad(&rt, ret_col);
			rt.x0 = (short)(cx - 1); rt.y0 = (short)(cy - 11); rt.x1 = (short)(cx + 2); rt.y1 = (short)(cy - 5);
			draw_quad(&rt, ret_col);
			rt.x0 = (short)(cx - 1); rt.y0 = (short)(cy + 6); rt.x1 = (short)(cx + 2); rt.y1 = (short)(cy + 12);
			draw_quad(&rt, ret_col);

			/* Show hovered object/marker label right below reticle in base-game UI font */
			if (g_forge.grabbed_live_index < 0 && g_forge.hovered_object_label[0])
			{
				char upper_lbl[96];
				format_clean_uppercase_item_name(g_forge.hovered_object_label, upper_lbl, sizeof(upper_lbl));
				snprintf(buf, sizeof(buf), "%s %s   %s OPTIONS   %s COPY", p_click, upper_lbl, p_opts, p_copy);
				draw_ce_menu_str_box(0, font_index, (short)(cx - 260), (short)(cy + 16), (short)(cx + 260), (short)(cy + 42), 2, buf, 0xFFFFFFFFu);
			}

			/* Hold-to-Delete progress bar centered below reticle when active */
			if (g_forge.hold_to_delete_enabled &&
				g_forge.hold_to_delete_timer > 0.0f &&
				g_forge.active_modal == _forge_modal_none)
			{
				float frac = g_forge.hold_to_delete_timer / 0.5f;
				short bw = 120;
				short bx0 = (short)(cx - bw / 2);
				short by0 = (short)(cy + 44);
				short fill_w;
				rectangle2d bg_r, fill_r;
				if (frac < 0.0f) frac = 0.0f;
				if (frac > 1.0f) frac = 1.0f;
				fill_w = (short)(frac * (float)(bw - 4) + 0.5f);
				bg_r.x0 = bx0; bg_r.y0 = by0; bg_r.x1 = (short)(bx0 + bw); bg_r.y1 = (short)(by0 + 10);
				draw_quad(&bg_r, 0xD0081020u);
				draw_box_border(bx0, by0, (short)(bx0 + bw), (short)(by0 + 10), 1, 0xFFFFB428u);
				if (fill_w > 0)
				{
					fill_r.x0 = (short)(bx0 + 2); fill_r.y0 = (short)(by0 + 2);
					fill_r.x1 = (short)(bx0 + 2 + fill_w); fill_r.y1 = (short)(by0 + 8);
					draw_quad(&fill_r, 0xFFFF4848u);
				}
				draw_ce_menu_str_box(0, font_index, (short)(cx - 100), (short)(by0 + 12), (short)(cx + 100), (short)(by0 + 32), 2,
					"HOLD TO DELETE...", 0xFFFFB428u);
			}

			/* Top-Right Forge Mode Status & Budget Box (positioned cleanly near top-right since Monitor hides vitals,
			 * scaled down an additional 50% and styled with 9-slice rounded Halo CE box & UI fonts) */
			px0 = (short)(window_x1 - 236);
			py0 = (short)(window_y0 + 10);
			px1 = (short)(window_x1 - 12);
			py1 = (short)(py0 + 54);
			set_forge_hud_ui_scale(FORGE_COUNTER_HUD_SCALE, (float)px1, (float)py0);
			draw_ce_pause_box(px0, py0, (short)(px1 - px0), (short)(py1 - py0), 0);

			draw_ce_menu_str(1, font_index, (short)(px0 + 14), (short)(py0 + 6), "FORGE", 0xFFFFFFFFu);
			snprintf(buf, sizeof(buf), "%d / %d",
				count_active_live_instances(), FORGE_MAX_LIVE_INSTANCES);
			draw_ce_menu_str_box(1, font_index, (short)(px0 + 84), (short)(py0 + 6), (short)(px1 - 14), (short)(py0 + 30), 1 /* right */,
				buf, 0xFFFFFFFFu);

			snprintf(buf, sizeof(buf), "%s SNAP: %s",
				p_snap, snap_names[g_forge.snap_mode]);
			draw_ce_menu_str_box(0, font_index, (short)(px0 + 14), (short)(py0 + 28), (short)(px1 - 14), (short)(py1 - 6), 0,
				buf, ui_theme_accent_color());

			/* Bottom Control Strip dynamically sized to fit exact pixel width (and 2 lines when holding an item) */
			if (g_forge.active_modal == _forge_modal_none)
			{
				if (g_forge.grabbed_live_index >= 0)
				{
					char line1[160];
					char line2[160];
					if (g_forge.nudge_mode_active)
					{
						static float const s_nudge_steps[4] = { 0.01f, 0.05f, 0.10f, 0.25f };
						int sidx = g_forge.nudge_step_index & 3;
						int rdeg = (g_forge.nudge_rot_step_index == 1) ? 5 : 1;
						snprintf(line1, sizeof(line1),
							"NUDGE: STEP %.2fU (%s) | ROT %d DEG (VIEW LOCKED) | [N] EXIT",
							s_nudge_steps[sidx],
							g_forge.nudge_use_camera_axes ? "CAM" : "WORLD",
							rdeg);
						snprintf(line2, sizeof(line2),
							"[TAB/H] STEP  [V] AXES  [B] ROT  [ARROWS/E/Q] NUDGE  %s STAMP  %s PLACE",
							p_copy, p_click);
					}
					else
					{
						snprintf(line1, sizeof(line1),
							"%s PLACE  %s STAMP  %s %.0fM  %s PITCH/YAW  %s SURFACE",
							p_click, p_copy, p_dist, g_forge.grab_distance, p_rot, p_surf);
						snprintf(line2, sizeof(line2),
							"%s FLOOR  %s OPTIONS  [N] NUDGE  %s DELETE  %s CANCEL",
							p_floor, p_opts, p_del, p_cancel);
					}
					draw_sized_bottom_pill_bar(
						font_index, window_x0, window_x1, (short)(window_y1 - 2),
						line1, line2, 0, _forge_ui_area_bottom_bar,
						g_forge.nudge_mode_active ? 0xFFFFB428u : ui_theme_accent_color(), &bar_top_y);
				}
				else
				{
					char const *pal_lbl = forge_radial_selection_enabled() ? forge_radial_prompt_str() : p_pal;
					if (g_forge.has_saved_map_once)
					{
						snprintf(buf, sizeof(buf),
							"%s OBJECTS  %s GRAB  %s COPY  [F3] MAP  %s VIEW  %s SAVE  %s PLAY",
							pal_lbl, p_click, p_copy, p_view, p_qsave, p_toggle);
					}
					else
					{
						snprintf(buf, sizeof(buf),
							"%s OBJECTS  %s GRAB  %s COPY  [F3] MAP  %s VIEW  %s SAVE  [F8] FF CFG  %s PLAY",
							pal_lbl, p_click, p_copy, p_view, p_esc_save, p_toggle);
					}
					draw_sized_bottom_pill_bar(
						font_index, window_x0, window_x1, (short)(window_y1 - 2),
						buf, NULL, 0, _forge_ui_area_bottom_bar, ui_theme_accent_color(), &bar_top_y);
				}
			}

			/* Halo CE Radial Category Selection Wheel (Corner or Hold-Only) */
			if (forge_radial_selection_enabled() && g_forge.active_modal == _forge_modal_none)
			{
				char const *vis = config_string("forge.radial_visibility");
				int hold_only = (vis && strcmp(vis, "hold_only") == 0);
				if (g_forge.radial_active || !hold_only)
				{
					int cats[11];
					int nsectors = forge_radial_sector_list(cats);
					short wheel_sz = g_forge.radial_active ? 228 : 148;
					short wx0, wy0, wx1, wy1, cx_w, cy_w;
					struct forge_radial_png_slot *ring_slot = &s_radial_ring_slots[nsectors == 11 ? 1 : 0];
					struct forge_radial_png_slot *wedge_arr = (nsectors == 11) ? s_radial_wedge11_slots : s_radial_wedge9_slots;
					int active_sec = g_forge.radial_hovered_sector;
					int si;

					if (active_sec < 0 || active_sec >= nsectors)
						active_sec = 0;

					forge_compute_ui_anchor(wheel_sz, wheel_sz, window_x0, window_y0, window_x1, window_y1, bar_top_y, &wx0, &wy0);
					wx1 = (short)(wx0 + wheel_sz);
					wy1 = (short)(wy0 + wheel_sz);
					cx_w = (short)((wx0 + wx1) / 2);
					cy_w = (short)((wy0 + wy1) / 2);

					set_forge_hud_ui_scale(FORGE_IN_MATCH_HUD_SCALE, (float)cx_w, (float)cy_w);
					if (ring_slot->valid)
					{
						uint32_t ring_tint = g_forge.radial_active ? 0xFFFFFFFFu : 0xD8E8F8FFu;
						draw_ui_png_quad(&ring_slot->bitmap, wx0, wy0, wx1, wy1, ring_tint);
					}
					if (g_forge.radial_active && wedge_arr[active_sec].valid)
					{
						draw_ui_png_quad(&wedge_arr[active_sec].bitmap, wx0, wy0, wx1, wy1, 0xFFFFFFFFu);
					}

					/* Crisp 128x128 category icons centered inside each wedge */
					for (si = 0; si < nsectors; si++)
					{
						int cat_idx = cats[si];
						float theta = -1.570796327f + (float)si * (6.283185307f / (float)nsectors);
						float r_icon = (float)wheel_sz * 0.275f;
						short icx = (short)(cx_w + (short)(r_icon * (float)cos((double)theta)));
						short icy = (short)(cy_w + (short)(r_icon * (float)sin((double)theta)));
						int is_sel = (g_forge.radial_active && si == active_sec) || (!g_forge.radial_active && cat_idx == (int)g_forge.current_category);
						short icon_half = g_forge.radial_active ? (is_sel ? 14 : 11) : (is_sel ? 9 : 8);
						if (cat_idx >= 0 && cat_idx < NUMBER_OF_FORGE_PALETTE_CATEGORIES && s_radial_icon_slots[cat_idx].valid)
						{
							draw_ui_png_quad(
								&s_radial_icon_slots[cat_idx].bitmap,
								(short)(icx - icon_half), (short)(icy - icon_half),
								(short)(icx + icon_half), (short)(icy + icon_half),
								is_sel ? 0xFFFFFFFFu : 0xD8BEE8FFu);
						}
					}

					/* Center hub status label + directional cursor dot when active */
					{
						int hub_cat = g_forge.radial_active ? cats[active_sec] : (int)g_forge.current_category;
						char const *hub_name = (hub_cat >= 0 && hub_cat < NUMBER_OF_FORGE_PALETTE_CATEGORIES) ? cat_names[hub_cat] : "FORGE";
						if (g_forge.radial_active)
						{
							short dx = (short)(cx_w + (short)(g_forge.radial_cursor_x * 16.0f));
							short dy = (short)(cy_w + (short)(g_forge.radial_cursor_y * 16.0f));
							rectangle2d cdot = { (short)(dy - 2), (short)(dx - 2), (short)(dy + 3), (short)(dx + 3) };
							draw_quad(&cdot, 0xFF8CE2FFu);
							draw_ce_menu_str_box(0, font_index, (short)(cx_w - 36), (short)(cy_w - 14), (short)(cx_w + 36), (short)(cy_w + 2), 2, hub_name, 0xFFFFFFFFu);
							draw_ce_menu_str_box(0, font_index, (short)(cx_w - 36), (short)(cy_w + 2), (short)(cx_w + 36), (short)(cy_w + 18), 2, "RELEASE", 0xFF8CE2FFu);
						}
						else
						{
							char prompt_buf[32];
							snprintf(prompt_buf, sizeof(prompt_buf), "HOLD %s", forge_radial_prompt_str());
							draw_ce_menu_str_box(0, font_index, (short)(cx_w - 30), (short)(cy_w - 8), (short)(cx_w + 30), (short)(cy_w + 10), 2, prompt_buf, 0xFF8CE2FFu);
						}
					}
					set_forge_hud_ui_scale(1.0f, 0.0f, 0.0f);
				}
			}
		}

		/* ---------- Unified tabbed Forge object palette (F2) */
		if (g_forge.active_modal == _forge_modal_spawn_palette)
		{
			int filtered[512];
			int fcount = get_filtered_catalog_indices(filtered, 512);
			int r, max_rows = 10;
			short box_w = 296;
			short box_h = 336;
			short px0, py0, px1, py1;
			short spin_x0, spin_y0, spin_x1, spin_y1;
			short y_cur;
			char clean_name[64];

			forge_compute_ui_anchor(box_w, box_h, window_x0, window_y0, window_x1, window_y1, bar_top_y, &px0, &py0);
			px1 = (short)(px0 + box_w);
			py1 = (short)(py0 + box_h);
			spin_x0 = (short)(px0 + 14);
			spin_y0 = (short)(py0 + 32);
			spin_x1 = (short)(px1 - 14);
			spin_y1 = (short)(spin_y0 + 26);

			set_forge_hud_ui_scale(FORGE_IN_MATCH_HUD_SCALE, (float)px0, (float)py0);

			/* Authentic Halo CE 9-slice Objectives/Pause Box container */
			draw_ce_pause_box(px0, py0, box_w, box_h, 1);

			/* Top Header Bar Text in ui\large_ui */
			draw_ce_menu_str(1, font_index, (short)(px0 + 14), (short)(py0 + 4),
				g_forge.radial_locked_category_mode ? "FORGE RADIAL" : "FORGE PALETTE", 0xFFFFFFFFu);
			snprintf(buf, sizeof(buf), "%d / %d", count_active_live_instances(), FORGE_MAX_LIVE_INSTANCES);
			draw_ce_menu_str_box(0, font_index, (short)(px1 - 110), (short)(py0 + 6), (short)(px1 - 14), (short)(py0 + 28), 1 /* right */,
				buf, ui_theme_accent_color());

			/* Category Spinner Row (3-slice rounded option_bkds_sm + arrow_sm_left + arrow_sm_right + ui\large_ui) */
			draw_ce_rounded_row_bar(1, spin_x0, spin_y0, spin_x1, spin_y1);
			if (!g_forge.radial_locked_category_mode)
			{
				draw_ce_menu_bitmap_cropped("pc\\bitmaps\\arrow_sm_left", 0, (short)(spin_x0 + 6), (short)(spin_y0 + 7), (short)(spin_x0 + 12), (short)(spin_y0 + 19), 6, 12, 0xFFFFFFFFu);
				draw_ce_menu_bitmap_cropped("pc\\bitmaps\\arrow_sm_right", 0, (short)(spin_x1 - 12), (short)(spin_y0 + 7), (short)(spin_x1 - 6), (short)(spin_y0 + 19), 6, 12, 0xFFFFFFFFu);
			}

			snprintf(buf, sizeof(buf), "%s (%d/%d)",
				cat_names[g_forge.current_category],
				fcount > 0 ? (g_forge.palette_cursor + 1) : 0,
				fcount);
			draw_ce_menu_str_box(1, font_index, (short)(spin_x0 + 16), (short)(spin_y0 + 2), (short)(spin_x1 - 16), spin_y1, 2 /* center */,
				buf, 0xFFFFFFFFu);

			/* Horizontal Blue Divider Line (bitmaps/blue) */
			draw_ce_blue_line((short)(px0 + 14), (short)(spin_y1 + 3), (short)(px1 - 14), 2);

			/* 10 Item Rows with rounded highlight on BOTH left and right ends when selected */
			y_cur = (short)(spin_y1 + 8);
			for (r = 0; r < max_rows && (g_forge.palette_scroll + r) < fcount; r++)
			{
				int idx = g_forge.palette_scroll + r;
				struct forge_catalog_entry const *ce = &g_forge.catalog[filtered[idx]];
				int sel = (idx == g_forge.palette_cursor);
				int placed_cnt = count_active_instances_for_catalog_entry(ce);
				uint32_t row_col = sel ? 0xFFFFFFFFu : ui_theme_accent_color();
				short rx0 = (short)(px0 + 14);
				short ry0 = y_cur;
				short rx1 = (short)(px1 - 14);
				short ry1 = (short)(ry0 + 22);

				if (sel)
					draw_ce_rounded_row_bar(1, rx0, ry0, rx1, ry1);

				format_clean_uppercase_item_name(ce->display_name, clean_name, sizeof(clean_name));
				draw_ce_menu_str_box(0, font_index, (short)(rx0 + 10), (short)(ry0 + 1), (short)(rx1 - 38), ry1, 0,
					clean_name, row_col);

				snprintf(buf, sizeof(buf), "%d", placed_cnt);
				draw_ce_menu_str_box(0, font_index, (short)(rx1 - 40), (short)(ry0 + 1), (short)(rx1 - 10), ry1, 1 /* right */,
					buf, row_col);

				y_cur = (short)(y_cur + 23);
			}

			/* Scroll indicator arrows using authentic arrow_sm_up / arrow_sm_down bitmaps */
			if (g_forge.palette_scroll > 0)
			{
				draw_ce_menu_bitmap_cropped("pc\\bitmaps\\arrow_sm_up", 1,
					(short)(px1 - 24), (short)(spin_y1 + 9), (short)(px1 - 12), (short)(spin_y1 + 21), 16, 16, 0xFFFFFFFFu);
			}
			if (g_forge.palette_scroll + max_rows < fcount)
			{
				draw_ce_menu_bitmap_cropped("pc\\bitmaps\\arrow_sm_down", 1,
					(short)(px1 - 24), (short)(py1 - 50), (short)(px1 - 12), (short)(py1 - 38), 16, 16, 0xFFFFFFFFu);
			}

			/* Footer Action Buttons using authentic bitmaps/text_button_background */
			{
				int sel_is_local_map_tag = (fcount > 0 && g_forge.palette_cursor >= 0 && g_forge.palette_cursor < fcount &&
											g_forge.catalog[filtered[g_forge.palette_cursor]].source_cache_id == 0);
				if (sel_is_local_map_tag)
				{
					draw_ce_text_button(font_index, (short)(px0 + 10), (short)(py1 - 32), 86, 24, 1,
						g_forge.using_controller ? "{A} PLACE" : "[ENT] PLACE");
					draw_ce_text_button(font_index, (short)(px0 + 100), (short)(py1 - 32), 104, 24, 1,
						g_forge.using_controller ? "{BK} CACHE TAG" : "[TAB] CACHE TAG");
					draw_ce_text_button(font_index, (short)(px1 - 88), (short)(py1 - 32), 78, 24, 0,
						g_forge.using_controller ? "{B} DONE" : "[ESC] DONE");
				}
				else
				{
					draw_ce_text_button(font_index, (short)(px0 + 14), (short)(py1 - 32), 128, 24, 1,
						g_forge.using_controller ? "{A} PLACE" : "[ENTER] PLACE");
					draw_ce_text_button(font_index, (short)(px1 - 142), (short)(py1 - 32), 128, 24, 0,
						g_forge.using_controller ? "{B} DONE" : "[ESC] DONE");
				}
			}
		}

		/* ---------- Forge Map Options / Canvas Mode (F3) */
		if (g_forge.active_modal == _forge_modal_map_options)
		{
			int is_host_or_local = (game_connection() != _game_connection_network_client) ? 1 : 0;
			int const num_rows = is_host_or_local ? 8 : 6;
			int const clear_row = is_host_or_local ? 7 : -1;
			char const *opt_labels[8];
			char opt_vals[8][48];
			short box_w = 420;
			short box_h = is_host_or_local ? 356 : 272;
			short px0 = 0, py0 = 0, px1, py1;
			short card_x0 = 0, card_y0 = 0, card_w = 0, card_h = 0;
			short pv_x0 = 0, pv_y0 = 0, pv_x1 = 0, pv_y1 = 0;
			int r;

			opt_labels[0] = "HOLD TO DELETE:";
			opt_labels[1] = "HELD FACING:";
			opt_labels[2] = "GRAB MIN RANGE:";
			opt_labels[3] = "GRAB MAX RANGE:";
			opt_labels[4] = "MONITOR AVATAR:";
			opt_labels[5] = "MONITOR VISOR HUD:";
			if (is_host_or_local)
			{
				opt_labels[6] = "EDIT PERMISSION:";
				opt_labels[7] = "CLEAR ALL STOCK OBJECTS";
			}

			snprintf(opt_vals[0], sizeof(opt_vals[0]), "%s", g_forge.hold_to_delete_enabled ? "ON (0.5S)" : "OFF (INSTANT)");
			snprintf(opt_vals[1], sizeof(opt_vals[1]), "%s", g_forge.held_facing_mode ? "FOLLOW CAM" : "WORLD LOCKED");
			snprintf(opt_vals[2], sizeof(opt_vals[2]), "%.1fM", g_forge.grab_min_distance);
			snprintf(opt_vals[3], sizeof(opt_vals[3]), "%.1fM", g_forge.grab_max_distance);
			snprintf(opt_vals[4], sizeof(opt_vals[4]), "%s", forge_monitor_avatar_name(g_forge.monitor_avatar));
			snprintf(opt_vals[5], sizeof(opt_vals[5]), "%s", forge_monitor_hud_mode_name(g_forge.monitor_hud_mode));
			if (is_host_or_local)
			{
				snprintf(opt_vals[6], sizeof(opt_vals[6]), "%s", forge_server_get_edit_permission() ? "HOST ONLY" : "ALL PLAYERS");
			}
			if (clear_row >= 0)
			{
				if (g_forge.clear_stock_confirm_pending)
					snprintf(opt_vals[clear_row], sizeof(opt_vals[clear_row]), "CONFIRM? [ENTER]");
				else if (g_forge.edit_state.clear_stock_objects)
					snprintf(opt_vals[clear_row], sizeof(opt_vals[clear_row]), "DONE (CANVAS)");
				else
					opt_vals[clear_row][0] = '\0';
			}

			forge_f3_preview_layout(
				window_x0, window_y0, window_x1, window_y1,
				&px0, &py0,
				&card_x0, &card_y0, &card_w, &card_h,
				&pv_x0, &pv_y0, &pv_x1, &pv_y1);
			px1 = (short)(px0 + box_w);
			py1 = (short)(py0 + box_h);

			set_forge_hud_ui_scale(FORGE_IN_MATCH_HUD_SCALE, (float)px0, (float)py0);
			draw_ce_pause_box(px0, py0, box_w, box_h, 1);
			draw_ce_menu_str(1, font_index, (short)(px0 + 14), (short)(py0 + 4),
				"FORGE MAP OPTIONS", 0xFFFFFFFFu);

			for (r = 0; r < num_rows; r++)
			{
				short rx0 = (short)(px0 + 14);
				short ry0 = (r < 4) ? (short)(py0 + 34 + r * 28)
					: (r < 6) ? (short)(py0 + 174 + (r - 4) * 28)
					: (short)(py0 + 258 + (r - 6) * 28);
				short rx1 = (short)(px1 - 14);
				short ry1 = (short)(ry0 + 25);
				int sel = (g_forge.map_options_cursor == r);
				uint32_t col = sel ? 0xFFFFFFFFu : ui_theme_accent_color();
				if (clear_row >= 0 && r == clear_row && g_forge.clear_stock_confirm_pending)
					col = 0xFFFFB428u;

				if (r == 4)
				{
					draw_ce_blue_line((short)(px0 + 14), (short)(py0 + 148), (short)(px1 - 14), 2);
					draw_ce_menu_str_box(0, font_index, (short)(px0 + 16), (short)(py0 + 152), (short)(px1 - 16), (short)(py0 + 172),
						0, "MONITOR APPEARANCE", 0xFF7FD4FFu);
				}
				if (r == 6)
				{
					draw_ce_blue_line((short)(px0 + 14), (short)(py0 + 232), (short)(px1 - 14), 2);
					draw_ce_menu_str_box(0, font_index, (short)(px0 + 16), (short)(py0 + 236), (short)(px1 - 16), (short)(py0 + 256),
						0, "MAP ACTIONS", 0xFF7FD4FFu);
				}

				draw_ce_rounded_row_bar((short)(sel ? 1 : 0), rx0, ry0, rx1, ry1);
				draw_ce_menu_str_box(1, font_index, (short)(rx0 + 10), (short)(ry0 + 2), (short)(rx1 - 10), ry1, 0, opt_labels[r], col);
				if (opt_vals[r][0])
				{
					short vx0 = (short)(rx0 + 186);
					short vx1 = (short)(rx1 - 8);
					if (clear_row < 0 || r < clear_row)
					{
						draw_ce_menu_bitmap_cropped("pc\\bitmaps\\arrow_sm_left", 0, vx0, (short)(ry0 + 6), (short)(vx0 + 6), (short)(ry0 + 18), 6, 12, 0xFFFFFFFFu);
						draw_ce_menu_bitmap_cropped("pc\\bitmaps\\arrow_sm_right", 0, (short)(vx1 - 6), (short)(ry0 + 6), vx1, (short)(ry0 + 18), 6, 12, 0xFFFFFFFFu);
					}
					draw_ce_menu_str_box(0, font_index, (short)(vx0 + 8), (short)(ry0 + 3), (short)(vx1 - 8), ry1, 2 /* center */, opt_vals[r], col);
				}
			}

			if (g_forge.map_options_cursor == 4 || g_forge.map_options_cursor == 5)
			{
				short card_x1 = (short)(card_x0 + card_w);
				short card_y1 = (short)(card_y0 + card_h);
				int is_sent = (g_forge.monitor_avatar != _forge_avatar_guilty_spark);
				int avail = forge_monitor_avatar_is_available(g_forge.monitor_avatar);
				uint32_t accent = (is_sent && avail) ? 0xFFFACC15u : 0xFF38BDF8u;

				draw_ce_pause_box_with_viewport(card_x0, card_y0, card_w, card_h, pv_x0, pv_y0, pv_x1, pv_y1);
				draw_box_border(pv_x0, pv_y0, pv_x1, pv_y1, 1, accent);

				draw_ce_menu_str_box(1, font_index, (short)(card_x0 + 12), (short)(card_y0 + 4), (short)(card_x1 - 74), (short)(card_y0 + 28),
					0, "LIVE 3D PREVIEW", 0xFFFFFFFFu);
				draw_ce_menu_str_box(0, font_index, (short)(card_x1 - 74), (short)(card_y0 + 5), (short)(card_x1 - 12), (short)(card_y0 + 28),
					1, (is_sent && avail) ? "YELLOW" : "BLUE", accent);

				draw_ce_menu_str_box(0, font_index, (short)(card_x0 + 12), (short)(pv_y1 + 6), (short)(card_x1 - 12), (short)(pv_y1 + 26),
					2, forge_monitor_avatar_name(g_forge.monitor_avatar), 0xFFFFFFFFu);
				draw_ce_menu_str_box(0, font_index, (short)(card_x0 + 12), (short)(pv_y1 + 26), (short)(card_x1 - 12), (short)(pv_y1 + 46),
					2, avail ? (is_sent ? "DONOR: CAMPAIGN CACHE" : "STOCK MONITOR") : "FALLBACK: 343 SPARK",
					avail ? 0xFF9CD4FFu : 0xFFFFB428u);

				draw_ce_text_button(font_index, (short)(card_x0 + 14), (short)(card_y1 - 34), (short)(card_w - 28), 24,
					g_forge.map_options_cursor == 4,
					g_forge.using_controller ? "{A} FULL GALLERY" : "[ENTER] FULL GALLERY");
			}

			draw_ce_text_button(font_index, (short)(px0 + 14), (short)(py1 - 32), 148, 24, 1,
				g_forge.using_controller ? "{A} SELECT" : "[ENTER] SELECT");
			draw_ce_text_button(font_index, (short)(px1 - 162), (short)(py1 - 32), 148, 24, 0,
				g_forge.using_controller ? "{B} DONE" : "[ESC] DONE");
		}

		/* ---------- Forge Monitor Avatar selector modal */
		if (g_forge.active_modal == _forge_modal_monitor_avatar)
		{
			static char const *const s_subtitles[NUMBER_OF_FORGE_MONITOR_AVATARS] = {
				"Classic Forerunner Monitor",
				"Aggressor Construct (Campaign Cache)"
			};
			static char const *const s_model_tags[NUMBER_OF_FORGE_MONITOR_AVATARS] = {
				"characters\\monitor\\monitor",
				"characters\\sentinel\\sentinel"
			};
			short cx = (short)((window_x0 + window_x1) / 2);
			short cy = (short)((window_y0 + window_y1) / 2);
			short total_w = 780;
			short left_w = 436;
			short right_w = 328;
			short box_h = 376;
			short px0 = (short)(cx - total_w / 2);
			short py0 = (short)(cy - box_h / 2);
			short px1 = (short)(px0 + left_w);
			short py1 = (short)(py0 + box_h);
			short card_x0 = (short)(px0 + left_w + 16);
			short card_x1 = (short)(card_x0 + right_w);
			short pv_x0 = (short)(card_x0 + 14);
			short pv_x1 = (short)(card_x1 - 14);
			short pv_y0 = (short)(py0 + 36);
			short pv_y1 = (short)(py0 + 242);
			int focus_av = (g_forge.avatar_modal_cursor >= 0 && g_forge.avatar_modal_cursor < NUMBER_OF_FORGE_MONITOR_AVATARS)
				? g_forge.avatar_modal_cursor
				: g_forge.monitor_avatar;
			int focus_avail = forge_monitor_avatar_is_available(focus_av);
			int use_yellow = (g_forge.monitor_hud_mode == _forge_monitor_hud_yellow) ||
				(g_forge.monitor_hud_mode == _forge_monitor_hud_auto && focus_av != _forge_avatar_guilty_spark && focus_avail);
			uint32_t visor_accent = (g_forge.monitor_hud_mode == _forge_monitor_hud_off)
				? 0xFF8AA2B8u : (use_yellow ? 0xFFFACC15u : 0xFF38BDF8u);
			int i;

			set_forge_hud_ui_scale(FORGE_IN_MATCH_HUD_SCALE, (float)cx, (float)cy);

			draw_ce_pause_box(px0, py0, left_w, box_h, 1);
			draw_ce_menu_str_box(1, font_index, (short)(px0 + 14), (short)(py0 + 4), (short)(px1 - 126), (short)(py0 + 28),
				0, "FORGE MONITOR AVATAR", 0xFFFFFFFFu);
			draw_ce_menu_str_box(0, font_index, (short)(px1 - 126), (short)(py0 + 5), (short)(px1 - 14), (short)(py0 + 28),
				1, "MONITOR MODE", 0xFF7FD4FFu);

			draw_ce_menu_str_box(0, font_index, (short)(px0 + 16), (short)(py0 + 32), (short)(px1 - 16), (short)(py0 + 50),
				0, "SELECT MONITOR MODEL", 0xFF7FD4FFu);

			for (i = 0; i < NUMBER_OF_FORGE_MONITOR_AVATARS; i++)
			{
				short cx0 = (short)(px0 + 14);
				short cy0 = (short)(py0 + 54 + i * 58);
				short cx1 = (short)(px1 - 14);
				short cy1 = (short)(cy0 + 52);
				int focused = (g_forge.avatar_modal_cursor == i);
				int equipped = (g_forge.monitor_avatar == i);
				int avail = forge_monitor_avatar_is_available(i);
				uint32_t badge_col = (i == _forge_avatar_guilty_spark) ? 0xFF38BDF8u : 0xFFFACC15u;

				draw_ce_rounded_row_bar((short)((focused || equipped) ? 1 : 0), cx0, cy0, cx1, cy1);
				if (focused)
					draw_box_border(cx0, cy0, cx1, cy1, 1, 0xFF66D8FFu);

				draw_ce_menu_str_box(1, font_index, (short)(cx0 + 12), (short)(cy0 + 4), (short)(cx1 - 120), (short)(cy0 + 26),
					0, forge_monitor_avatar_name(i), focused ? 0xFFFFFFFFu : 0xFFD4ECFFu);
				draw_ce_menu_str_box(0, font_index, (short)(cx1 - 120), (short)(cy0 + 5), (short)(cx1 - 10), (short)(cy0 + 26),
					1, equipped ? "[ACTIVE]" : (avail ? (i == 0 ? "[BLUE VISOR]" : "[YELLOW VISOR]") : "[NO CAMPAIGN]"),
					equipped ? 0xFF54FF88u : (avail ? badge_col : 0xFFFF9040u));
				draw_ce_menu_str_box(0, font_index, (short)(cx0 + 12), (short)(cy0 + 27), (short)(cx1 - 12), (short)(cy1 - 4),
					0, s_subtitles[i], 0xFF9CC4E8u);
			}

			draw_ce_blue_line((short)(px0 + 14), (short)(py0 + 172), (short)(px1 - 14), 2);
			draw_ce_menu_str_box(0, font_index, (short)(px0 + 16), (short)(py0 + 178), (short)(px1 - 16), (short)(py0 + 198),
				0, "OPTICAL VISOR & CAMERA", 0xFF7FD4FFu);

			for (i = 0; i < 2; i++)
			{
				short rx0 = (short)(px0 + 14);
				short ry0 = (short)(py0 + 202 + i * 36);
				short rx1 = (short)(px1 - 14);
				short ry1 = (short)(ry0 + 28);
				short vx0 = (short)(rx0 + 192);
				short vx1 = (short)(rx1 - 8);
				int sel = (g_forge.avatar_modal_cursor == NUMBER_OF_FORGE_MONITOR_AVATARS + i);
				uint32_t col = sel ? 0xFFFFFFFFu : 0xFF9CD4FFu;
				char val_buf[40];

				draw_ce_rounded_row_bar((short)(sel ? 1 : 0), rx0, ry0, rx1, ry1);
				draw_ce_menu_str_box(1, font_index, (short)(rx0 + 10), (short)(ry0 + 3), (short)(vx0 - 6), ry1,
					0, (i == 0) ? "MONITOR VISOR HUD:" : "THIRD-PERSON [F4]:", col);
				if (i == 0)
					snprintf(val_buf, sizeof(val_buf), "%s", forge_monitor_hud_mode_name(g_forge.monitor_hud_mode));
				else
					snprintf(val_buf, sizeof(val_buf), "%s", g_forge.third_person_view ? "ON" : "OFF");
				draw_ce_menu_bitmap_cropped("pc\\bitmaps\\arrow_sm_left", 0, vx0, (short)(ry0 + 8), (short)(vx0 + 6), (short)(ry0 + 20), 6, 12, 0xFFFFFFFFu);
				draw_ce_menu_bitmap_cropped("pc\\bitmaps\\arrow_sm_right", 0, (short)(vx1 - 6), (short)(ry0 + 8), vx1, (short)(ry0 + 20), 6, 12, 0xFFFFFFFFu);
				draw_ce_menu_str_box(0, font_index, (short)(vx0 + 8), (short)(ry0 + 4), (short)(vx1 - 8), ry1, 2, val_buf, col);
			}

			draw_ce_menu_str_box(0, font_index, (short)(px0 + 14), (short)(py1 - 70), (short)(px1 - 14), (short)(py1 - 50),
				2, "[UP/DOWN] SELECT  [LEFT/RIGHT] ADJUST", 0xFF7FD4FFu);

			draw_ce_text_button(font_index, (short)(px0 + 14), (short)(py1 - 36), 192, 24, 1,
				g_forge.using_controller ? "{A} APPLY & EQUIP" : "[ENTER] APPLY & EQUIP");
			draw_ce_text_button(font_index, (short)(px1 - 154), (short)(py1 - 36), 140, 24, 0,
				g_forge.using_controller ? "{B} BACK" : "[ESC] BACK");

			/* Right Panel: Matched CE Pause Frame with Transparent 3D Viewport Cutout */
			draw_ce_pause_box_with_viewport(card_x0, py0, right_w, box_h, pv_x0, pv_y0, pv_x1, pv_y1);
			draw_box_border(pv_x0, pv_y0, pv_x1, pv_y1, 1, visor_accent);
			draw_ce_menu_str_box(1, font_index, (short)(card_x0 + 14), (short)(py0 + 4), (short)(card_x1 - 126), (short)(py0 + 28),
				0, "3D MODEL PREVIEW", 0xFFFFFFFFu);
			draw_ce_menu_str_box(0, font_index, (short)(card_x1 - 126), (short)(py0 + 5), (short)(card_x1 - 14), (short)(py0 + 28),
				1, "LIVE TURNTABLE", 0xFF9CD4FFu);

			{
				char meta_line1[80], meta_line2[80], meta_line3[80];
				snprintf(meta_line1, sizeof(meta_line1), "MODEL: %s",
					(focus_av != _forge_avatar_guilty_spark && !focus_avail) ? s_model_tags[0] : s_model_tags[focus_av]);
				snprintf(meta_line2, sizeof(meta_line2), "DONOR CACHE: %s", forge_monitor_avatar_donor_label(focus_av));
				snprintf(meta_line3, sizeof(meta_line3), "VISOR TINT: %s",
					(g_forge.monitor_hud_mode == _forge_monitor_hud_off) ? "DISABLED (OFF)" :
					(use_yellow ? "AMBER-YELLOW" : "CYAN-BLUE"));

				draw_ce_menu_str_box(0, font_index, (short)(card_x0 + 14), (short)(pv_y1 + 10), (short)(card_x1 - 14), (short)(pv_y1 + 30),
					0, meta_line1, 0xFFD4ECFFu);
				draw_ce_menu_str_box(0, font_index, (short)(card_x0 + 14), (short)(pv_y1 + 34), (short)(card_x1 - 14), (short)(pv_y1 + 54),
					0, meta_line2, focus_avail ? 0xFF9CD4FFu : 0xFFFFB428u);
				draw_ce_menu_str_box(0, font_index, (short)(card_x0 + 14), (short)(pv_y1 + 58), (short)(card_x1 - 14), (short)(pv_y1 + 78),
					0, meta_line3, visor_accent);
				draw_ce_menu_str_box(0, font_index, (short)(card_x0 + 14), (short)(py1 - 34), (short)(card_x1 - 14), (short)(py1 - 14),
					2, "NO EXTERNAL MOD ASSETS REQUIRED", 0xFF7FD4FFu);
			}
		}

		/* ---------- Scrollable object properties panel */
		if (g_forge.active_modal == _forge_modal_object_properties && forge_get_active_props_live_index() >= 0)
		{
			int32_t props_idx = forge_get_active_props_live_index();
			struct forge_live_instance const *inst = &g_forge.live_instances[props_idx];
			int is_ff_spawn = (inst->group_tag == 'ffsp');
			uint8_t row_ids[FORGE_MAX_PROP_ROWS];
			char labels[FORGE_MAX_PROP_ROWS][40];
			char values[FORGE_MAX_PROP_ROWS][48];
			int row_cnt = forge_build_object_prop_rows(props_idx, row_ids, labels, values);
			int vis_rows = (row_cnt > 8) ? 8 : (row_cnt > 0 ? row_cnt : 1);
			int scroll_off = g_forge.props_scroll;
			short box_w = 332;
			short box_h = (short)(84 + vis_rows * 28);
			short px0, py0, px1, py1;
			int r;

			if (scroll_off + vis_rows > row_cnt)
				scroll_off = row_cnt - vis_rows;
			if (scroll_off < 0)
				scroll_off = 0;

			forge_compute_ui_anchor(box_w, box_h, window_x0, window_y0, window_x1, window_y1, bar_top_y, &px0, &py0);
			px1 = (short)(px0 + box_w);
			py1 = (short)(py0 + box_h);

			set_forge_hud_ui_scale(FORGE_IN_MATCH_HUD_SCALE, (float)px0, (float)py0);

			draw_ce_pause_box(px0, py0, box_w, box_h, 1);

			draw_ce_menu_str(1, font_index, (short)(px0 + 14), (short)(py0 + 4),
				is_ff_spawn ? "FIREFIGHT SPAWN" : "OBJECT PROPERTIES", 0xFFFFFFFFu);
			if (row_cnt > vis_rows)
			{
				snprintf(buf, sizeof(buf), "%d/%d", g_forge.props_cursor + 1, row_cnt);
				draw_ce_menu_str_box(0, font_index, (short)(px1 - 76), (short)(py0 + 6), (short)(px1 - 14), (short)(py0 + 28), 1 /* right */,
					buf, ui_theme_accent_color());
			}

			for (r = 0; r < vis_rows && (scroll_off + r) < row_cnt; r++)
			{
				int idx = scroll_off + r;
				short rx0 = (short)(px0 + 14);
				short ry0 = (short)(py0 + 34 + r * 28);
				short rx1 = (short)(px1 - 14);
				short ry1 = (short)(ry0 + 25);
				int sel = (g_forge.props_cursor == idx);
				uint32_t col = sel ? 0xFFFFFFFFu : ui_theme_accent_color();

				draw_ce_rounded_row_bar((short)(sel ? 1 : 0), rx0, ry0, rx1, ry1);

				draw_ce_menu_str_box(1, font_index, (short)(rx0 + 10), (short)(ry0 + 2), (short)(rx1 - 10), ry1, 0, labels[idx], col);
				if (values[idx][0])
				{
					short vx0 = (short)(rx0 + 128);
					short vx1 = (short)(rx1 - 8);
					draw_ce_menu_bitmap_cropped("pc\\bitmaps\\arrow_sm_left", 0, vx0, (short)(ry0 + 6), (short)(vx0 + 6), (short)(ry0 + 18), 6, 12, 0xFFFFFFFFu);
					draw_ce_menu_bitmap_cropped("pc\\bitmaps\\arrow_sm_right", 0, (short)(vx1 - 6), (short)(ry0 + 6), vx1, (short)(ry0 + 18), 6, 12, 0xFFFFFFFFu);
					draw_ce_menu_str_box(0, font_index, (short)(vx0 + 10), (short)(ry0 + 3), (short)(vx1 - 10), ry1, 2 /* center */, values[idx], col);
				}
			}

			if (scroll_off > 0)
			{
				draw_ce_menu_bitmap_cropped("pc\\bitmaps\\arrow_sm_up", 1,
					(short)(px1 - 24), (short)(py0 + 22), (short)(px1 - 12), (short)(py0 + 34), 16, 16, 0xFFFFFFFFu);
			}
			if (scroll_off + vis_rows < row_cnt)
			{
				draw_ce_menu_bitmap_cropped("pc\\bitmaps\\arrow_sm_down", 1,
					(short)(px1 - 24), (short)(py1 - 46), (short)(px1 - 12), (short)(py1 - 34), 16, 16, 0xFFFFFFFFu);
			}

			draw_ce_text_button(font_index, (short)(px0 + 14), (short)(py1 - 32), 136, 24, 1,
				g_forge.using_controller ? "{A} SELECT" : "[ENTER] SELECT");
			draw_ce_text_button(font_index, (short)(px1 - 150), (short)(py1 - 32), 136, 24, 0,
				g_forge.using_controller ? "{B} DONE" : "[ESC] DONE");
		}

		/* ---------- Initial Save Map dialog */
		if (g_forge.active_modal == _forge_modal_save_copy_as)
		{
			short cx = (short)((window_x0 + window_x1) / 2);
			short cy = (short)((window_y0 + window_y1) / 2);
			short box_w = 416;
			short box_h = 225;
			short px0 = (short)(cx - box_w / 2);
			short py0 = (short)(cy - box_h / 2 - 8);
			short px1 = (short)(px0 + box_w);
			short py1 = (short)(py0 + box_h);
			short in_x0 = (short)(px0 + 28);
			short in_y0 = (short)(py0 + 74);
			short in_x1 = (short)(px1 - 28);
			short in_y1 = (short)(in_y0 + 28);
			size_t name_len = strlen(g_forge.save_map_name);
			char const *visible_input = g_forge.save_map_name;
			char short_name[32];

			set_forge_hud_ui_scale(FORGE_IN_MATCH_HUD_SCALE, (float)cx, (float)cy);

			if (name_len > 22)
				visible_input = g_forge.save_map_name + (name_len - 22);

			if (name_len > 18)
				snprintf(short_name, sizeof(short_name), "%.15s...", g_forge.save_map_name);
			else
				snprintf(short_name, sizeof(short_name), "%s", g_forge.save_map_name);

			draw_ce_pause_box(px0, py0, box_w, box_h, 1);

			draw_ce_menu_str(1, font_index, (short)(px0 + 18), (short)(py0 + 4),
				"SAVE MAP..", 0xFFFFFFFFu);

			draw_ce_menu_str(1, font_index, in_x0, (short)(py0 + 44),
				"ENTER FORGE MAP NAME:", ui_theme_accent_color());

			if (!draw_ce_rounded_row_bar(1, in_x0, in_y0, in_x1, in_y1))
			{
				rectangle2d ib = { in_y0, in_x0, in_y1, in_x1 };
				draw_quad(&ib, ui_theme_panel_bottom());
				draw_box_border(in_x0, in_y0, in_x1, in_y1, 1, ui_theme_accent_color());
			}

			snprintf(buf, sizeof(buf), "%s_", visible_input);
			draw_ce_menu_str_box(1, font_index, (short)(in_x0 + 14), (short)(in_y0 + 3), (short)(in_x1 - 14), in_y1, 0,
				buf, 0xFFFFFFFFu);

			draw_ce_blue_line(in_x0, (short)(py0 + 114), in_x1, 2);

			snprintf(buf, sizeof(buf), "Saves as: custom_maps\\%s.map", short_name);
			draw_ce_menu_str_box(0, font_index, in_x0, (short)(py0 + 124), in_x1, (short)(py0 + 144), 0,
				buf, ui_theme_accent_color());

			snprintf(buf, sizeof(buf), "After initial save, press %s in-game for Quick Save.", p_qsave);
			draw_ce_menu_str_box(0, font_index, in_x0, (short)(py0 + 146), in_x1, (short)(py0 + 168), 0,
				buf, ui_theme_accent_color());

			draw_ce_text_button(font_index, (short)(cx - 138), (short)(py1 - 34), 128, 24, 1,
				g_forge.using_controller ? "{A} SAVE" : "[ENTER] SAVE");
			draw_ce_text_button(font_index, (short)(cx + 10), (short)(py1 - 34), 128, 24, 0,
				g_forge.using_controller ? "{B} CANCEL" : "[ESC] CANCEL");
		}

		if (g_forge.active_modal == _forge_modal_dev_commands && forge_dev_commands_allowed())
		{
			draw_dev_commands_modal(window_x0, window_y0, window_x1, window_y1, font_index);
		}
		if (g_forge.active_modal == _forge_modal_firefight_config)
		{
			draw_ff_config_modal(window_x0, window_y0, window_x1, window_y1, font_index);
		}

		/* Status Toast Banner dynamically sized to fit text pixel width */
		if (g_forge.status_message[0] && (uint32_t)system_milliseconds() < g_forge.status_message_until_ms)
		{
			draw_sized_bottom_pill_bar(
				font_index, window_x0, window_x1, (short)(bar_top_y - 4),
				g_forge.status_message, NULL, 1, _forge_ui_area_toast_bar, 0xFFFFFFFFu, NULL);
		}
	}

	set_forge_hud_ui_scale(1.0f, 0.0f, 0.0f);
}



