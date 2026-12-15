/*
MANTLE_BRIDGE_GAME.C

Main-thread engine handlers for the Mantle Editor Bridge (Protocol v1):
- HALO_BOOT_MAP & HALO_BOOT_SPAWN clean startup overrides
- Capabilities handshake
- Unrestricted console exec + output capture
- Fast in-process ping-pong map hot-reload + player/flycam pose restore
- 2-way live camera & Player 0 teleport
- Live RGBA8888 GL bitmap hot-swap validation & clearing
- Bounds-checked tag memory read/write with expectedBase64 optimistic lock
- Live engine telemetry (pools, HS threads, triggered volumes, windowRect)
- SDL3 native window control
*/

#include "mantle_bridge_game.h"

#if !defined(HALO_ANDROID) && !defined(HALO_WEB) && !defined(HALO_SWITCH) && !defined(HALO_PS5)

#include <ctype.h>
#include <math.h>
#include <stdarg.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "cseries/cseries.h"
#include "ai/actors.h"
#include "bitmaps/bitmap_group.h"
#include "cache/cache_files.h"
#include "camera/director.h"
#include "camera/editor_flying_camera.h"
#include "camera/observer.h"
#include "effects/decals.h"
#include "effects/particles.h"
#include "game/game.h"
#include "game/players.h"
#include "hs/hs.h"
#include "main/console.h"
#include "main/main.h"
#include "networking/network_game_globals.h"
#include "objects/object_lights.h"
#include "objects/objects.h"
#include "scenario/scenario.h"
#include "scenario/scenario_definitions.h"
#include "structures/structures.h"
#include "tag_files/files.h"
#include "tag_files/tag_groups.h"
#include "units/units.h"
#include "custom_edition_cache.h"
#include "ocem_profile.h"

extern char const *config_string(char const *name);
extern char const *forge_version_string(void);
extern int platform_window_get_rect(int *left, int *top, int *width, int *height);
extern int platform_window_control(int always_on_top_mode, int focus);
extern void *mantle_bitmap_override_get(void const *bitmap_ptr);
extern int mantle_bitmap_override_set(
	void const *bitmap_ptr,
	long tag_index,
	short bitmap_index,
	int width,
	int height,
	unsigned char const *rgba,
	unsigned int byte_len);
extern void mantle_bitmap_override_clear_all(void);

struct mantle_pending_pose
{
	int active;
	int wait_unload;
	int has_spawn;
	float x, y, z, yaw_deg;
	int bsp_index;
	int restore_flycam;
	float cam_x, cam_y, cam_z;
	float cam_yaw, cam_pitch;
};

static struct mantle_pending_pose s_pending_pose;

/* ---------- minimal C89 query / JSON / base64 helpers */

static int mantle_query_param(char const *query, char const *key, char *out, unsigned int out_sz)
{
	size_t klen = strlen(key);
	char const *p = query;

	if (!query || !query[0] || !out || out_sz == 0)
		return 0;
	out[0] = '\0';
	while (*p)
	{
		char const *amp = strchr(p, '&');
		size_t plen = amp ? (size_t)(amp - p) : strlen(p);
		if (plen > klen && p[klen] == '=' && strncmp(p, key, klen) == 0)
		{
			size_t vlen = plen - klen - 1;
			if (vlen >= out_sz)
				vlen = out_sz - 1;
			memcpy(out, p + klen + 1, vlen);
			out[vlen] = '\0';
			return 1;
		}
		if (!amp)
			break;
		p = amp + 1;
	}
	return 0;
}

/* counts preceding backslashes so escaped quotes inside \\ paths work */
static int mantle_is_escaped_quote(char const *base, char const *p)
{
	int bs_count = 0;

	while (p > base && p[-1] == '\\')
	{
		bs_count++;
		p--;
	}
	return (bs_count & 1);
}

static void mantle_buf_appendf(char *dst, unsigned int cap, unsigned int *pos, char const *fmt, ...)
{
	va_list ap;
	int n;

	if (!dst || !pos || cap == 0 || *pos >= cap)
		return;
	va_start(ap, fmt);
	n = vsnprintf(dst + *pos, cap - *pos, fmt, ap);
	va_end(ap);
	if (n < 0 || (unsigned int)n >= cap - *pos)
		*pos = cap - 1U;
	else
		*pos += (unsigned int)n;
	dst[cap - 1U] = '\0';
}

static char const *mantle_json_find_key(char const *json, char const *key)
{
	size_t klen = strlen(key);
	char const *p = json;
	int depth = 0;
	int in_str = 0;

	while (*p)
	{
		if (*p == '"' && !mantle_is_escaped_quote(json, p))
		{
			if (!in_str)
			{
				char const *start = p + 1;
				char const *end = start;
				while (*end && !(*end == '"' && !mantle_is_escaped_quote(json, end)))
					end++;
				if (depth == 1 && (size_t)(end - start) == klen && strncmp(start, key, klen) == 0)
				{
					char const *after = end + 1;
					while (*after && isspace((unsigned char)*after))
						after++;
					if (*after == ':')
					{
						after++;
						while (*after && isspace((unsigned char)*after))
							after++;
						return after;
					}
				}
				p = (*end) ? end + 1 : end;
				continue;
			}
		}
		if (*p == '{')
			depth++;
		else if (*p == '}' && depth > 0)
			depth--;
		p++;
	}
	return NULL;
}

static int mantle_json_get_string(char const *json, char const *key, char *out, unsigned int out_sz)
{
	char const *v = mantle_json_find_key(json, key);
	unsigned int i = 0;

	if (!v || *v != '"' || !out || out_sz == 0)
		return 0;
	v++;
	while (*v && *v != '"' && i + 1 < out_sz)
	{
		if (*v == '\\' && v[1])
		{
			v++;
			switch (*v)
			{
			case 'n': out[i++] = '\n'; break;
			case 'r': out[i++] = '\r'; break;
			case 't': out[i++] = '\t'; break;
			default:  out[i++] = *v; break;
			}
			v++;
		}
		else
		{
			out[i++] = *v++;
		}
	}
	out[i] = '\0';
	return 1;
}

static int mantle_json_get_number(char const *json, char const *key, double *out)
{
	char const *v = mantle_json_find_key(json, key);
	char *endp = NULL;
	double d;

	if (!v)
		return 0;
	if (*v == '"')
	{
		char buf[64];
		if (!mantle_json_get_string(json, key, buf, sizeof(buf)))
			return 0;
		d = strtod(buf, &endp);
		if (endp == buf)
			return 0;
		*out = d;
		return 1;
	}
	if (!isdigit((unsigned char)*v) && *v != '-' && *v != '+')
		return 0;
	d = strtod(v, &endp);
	if (endp == v)
		return 0;
	*out = d;
	return 1;
}

static int mantle_json_get_bool(char const *json, char const *key, int *out)
{
	char const *v = mantle_json_find_key(json, key);
	if (!v)
		return 0;
	if (strncmp(v, "true", 4) == 0)
	{
		*out = 1;
		return 1;
	}
	if (strncmp(v, "false", 5) == 0)
	{
		*out = 0;
		return 1;
	}
	return 0;
}

static int mantle_json_get_object(char const *json, char const *key, char *out, unsigned int out_sz)
{
	char const *v = mantle_json_find_key(json, key);
	int depth = 0;
	int in_str = 0;
	unsigned int i = 0;

	if (!v || *v != '{' || !out || out_sz == 0)
		return 0;
	while (*v && i + 1 < out_sz)
	{
		char ch = *v;
		int esc = (ch == '"' && mantle_is_escaped_quote(out, out + i));
		v++;
		out[i++] = ch;
		if (ch == '"' && !esc)
			in_str = !in_str;
		else if (!in_str)
		{
			if (ch == '{') depth++;
			else if (ch == '}')
			{
				depth--;
				if (depth == 0)
					break;
			}
		}
	}
	out[i] = '\0';
	return depth == 0;
}

static void mantle_json_append_escaped(char *dst, unsigned int cap, unsigned int *pos, char const *s)
{
	unsigned int p = *pos;
	if (!s) s = "";
	if (p < cap) dst[p++] = '"';
	while (*s && p + 6 < cap)
	{
		unsigned char ch = (unsigned char)*s++;
		if (ch == '"' || ch == '\\')
		{
			dst[p++] = '\\';
			dst[p++] = (char)ch;
		}
		else if (ch == '\n')
		{
			dst[p++] = '\\'; dst[p++] = 'n';
		}
		else if (ch == '\r')
		{
			dst[p++] = '\\'; dst[p++] = 'r';
		}
		else if (ch == '\t')
		{
			dst[p++] = '\\'; dst[p++] = 't';
		}
		else if (ch < 0x20)
		{
			int w = snprintf(dst + p, cap - p, "\\u%04x", (unsigned int)ch);
			if (w > 0) p += (unsigned int)w;
		}
		else
		{
			dst[p++] = (char)ch;
		}
	}
	if (p < cap) dst[p++] = '"';
	if (p < cap) dst[p] = '\0';
	else if (cap > 0) dst[cap - 1] = '\0';
	*pos = p;
}

static int mantle_b64_val(unsigned char c)
{
	if (c >= 'A' && c <= 'Z') return (int)(c - 'A');
	if (c >= 'a' && c <= 'z') return (int)(c - 'a') + 26;
	if (c >= '0' && c <= '9') return (int)(c - '0') + 52;
	if (c == '+') return 62;
	if (c == '/') return 63;
	return -1;
}

static unsigned int mantle_b64_encode(unsigned char const *in, unsigned int in_len, char *out, unsigned int out_cap)
{
	static char const tbl[] = "ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789+/";
	unsigned int i = 0;
	unsigned int o = 0;

	while (i < in_len && o + 4 < out_cap)
	{
		unsigned int a = in[i++];
		unsigned int b = (i < in_len) ? in[i++] : 0;
		unsigned int c = (i < in_len) ? in[i++] : 0;
		unsigned int triple = (a << 16) | (b << 8) | c;
		out[o++] = tbl[(triple >> 18) & 63];
		out[o++] = tbl[(triple >> 12) & 63];
		out[o++] = tbl[(triple >> 6) & 63];
		out[o++] = tbl[triple & 63];
	}
	if (i == in_len)
	{
		if ((in_len % 3) == 1 && o >= 2)
		{
			out[o - 1] = '=';
			out[o - 2] = '=';
		}
		else if ((in_len % 3) == 2 && o >= 1)
		{
			out[o - 1] = '=';
		}
	}
	if (o < out_cap) out[o] = '\0';
	return o;
}

static int mantle_b64_decode(char const *in, unsigned char *out, unsigned int out_cap, unsigned int *out_len)
{
	unsigned int len = (unsigned int)strlen(in);
	unsigned int i = 0;
	unsigned int o = 0;

	if ((len % 4) != 0)
		return 0;
	while (i < len)
	{
		int a = mantle_b64_val((unsigned char)in[i++]);
		int b = mantle_b64_val((unsigned char)in[i++]);
		int pad3 = (in[i] == '=');
		int c = pad3 ? 0 : mantle_b64_val((unsigned char)in[i]);
		int pad4;
		int d;
		unsigned int triple;

		i++;
		pad4 = (in[i] == '=');
		d = pad4 ? 0 : mantle_b64_val((unsigned char)in[i]);
		i++;

		if (a < 0 || b < 0 || c < 0 || d < 0)
			return 0;
		triple = ((unsigned int)a << 18) | ((unsigned int)b << 12) | ((unsigned int)c << 6) | (unsigned int)d;
		if (o >= out_cap) return 0;
		out[o++] = (unsigned char)((triple >> 16) & 0xFF);
		if (!pad3)
		{
			if (o >= out_cap) return 0;
			out[o++] = (unsigned char)((triple >> 8) & 0xFF);
		}
		if (!pad4)
		{
			if (o >= out_cap) return 0;
			out[o++] = (unsigned char)(triple & 0xFF);
		}
	}
	*out_len = o;
	return 1;
}

/* ---------- engine helpers */

static int mantle_is_remote_mp_client(void)
{
	return network_game_distributed_client() ? 1 : 0;
}

static int mantle_teleport_player0(float x, float y, float z, float yaw_deg)
{
	long p_idx = local_player_get_player_index(0);
	struct player_datum *player;
	long unit_idx;
	struct unit_datum *u;
	long target_idx;
	struct object_datum *obj;
	float rad = yaw_deg * (3.14159265f / 180.0f);
	real_point3d pt;
	real_vector3d fwd, up;

	if (p_idx == NONE)
		return 0;
	player = player_get(p_idx);
	if (!player || player->unit_index == NONE)
		return 0;
	unit_idx = player->unit_index;
	u = (struct unit_datum *)object_try_and_get_and_verify_type(unit_idx, _object_mask_unit);
	if (!u)
		return 0;

	target_idx = (u->object.parent_object_index != NONE) ? u->object.parent_object_index : unit_idx;
	obj = object_try_and_get(target_idx);
	if (!obj)
		return 0;

	pt.x = x; pt.y = y; pt.z = z;
	fwd.i = (float)cos((double)rad);
	fwd.j = (float)sin((double)rad);
	fwd.k = 0.0f;
	up.i = 0.0f; up.j = 0.0f; up.k = 1.0f;

	obj->object.translational_velocity.i = 0.0f;
	obj->object.translational_velocity.j = 0.0f;
	obj->object.translational_velocity.k = 0.0f;
	obj->object.angular_velocity.i = 0.0f;
	obj->object.angular_velocity.j = 0.0f;
	obj->object.angular_velocity.k = 0.0f;

	object_set_position(target_idx, &pt, &fwd, &up);
	u->unit.desired_facing_vector = fwd;
	u->unit.desired_aiming_vector = fwd;
	u->unit.aiming_vector = fwd;
	u->unit.desired_looking_vector = fwd;
	u->unit.looking_vector = fwd;
	player_control_set_facing(0, &fwd);
	return 1;
}

static void mantle_enter_flycam(float x, float y, float z, float yaw, float pitch)
{
	real_point3d pt;
	real_euler_angles2d ang;

	pt.x = x; pt.y = y; pt.z = z;
	ang.yaw = yaw;
	ang.pitch = pitch;
	director_set_mode(_director_mode_editor);
	director_camera_switch_fast = TRUE;
	editor_camera_set_focus(&pt, &ang);
	editor_camera_set_position(&pt, &ang);
}

static int mantle_parse_hex_address(char const *json, char const *key, unsigned long *addr_out)
{
	char buf[64];
	double d;

	if (mantle_json_get_string(json, key, buf, sizeof(buf)))
	{
		char *endp = NULL;
		unsigned long v = strtoul(buf, &endp, 0);
		if (endp == buf || *endp != '\0')
			return 0;
		*addr_out = v;
		return 1;
	}
	if (mantle_json_get_number(json, key, &d) && d >= 0.0)
	{
		*addr_out = (unsigned long)d;
		return 1;
	}
	return 0;
}

static int mantle_resolve_tag_window(byte **base_out, unsigned long *base_addr_out, long *used_out, long *max_out)
{
	byte *base = NULL;
	long used = 0;
	long maxb = 0;

	if (!cache_file_tag_window(&base, &used, &maxb) || !base || used <= 0)
		return 0;
	*base_out = base;
	*base_addr_out = (unsigned long)0x40440000UL;
	if ((unsigned long)base != 0x40440000UL)
		*base_addr_out = (unsigned long)base;
	*used_out = used;
	*max_out = maxb;
	return 1;
}

static void mantle_normalize_map_name(
	char const *input,
	char *out,
	size_t cap)
{
	size_t i;

	if (!out || !cap)
		return;
	out[0] = 0;
	if (!input || !input[0])
		return;
	snprintf(out, cap, "%s", input);
	for (i = 0; out[i]; i++)
	{
		if (out[i] == '/')
			out[i] = '\\';
	}
	if (!strchr(out, '\\'))
	{
		char custom_cand[256];
		char resolved[256];

		snprintf(custom_cand, sizeof(custom_cand), "custom_maps\\%s", out);
		if (custom_edition_map_file_named(custom_cand, resolved))
		{
			size_t rlen = strlen(resolved);
			boolean is_ocem_file =
				(rlen > 6 && !_stricmp(resolved + rlen - 6, ".ocemu")) ||
				(rlen > 5 && !_stricmp(resolved + rlen - 5, ".ocem"));
			boolean stock_exists = FALSE;

			if (!is_ocem_file)
			{
				char stock_path[256];
				struct file_reference ref;

				snprintf(stock_path, sizeof(stock_path), "d:\\maps\\%s.map", out);
				stock_exists = file_exists(file_reference_create_from_path(&ref, stock_path, FALSE));
			}
			if (is_ocem_file || !stock_exists)
				snprintf(out, cap, "%s", custom_cand);
		}
	}
}

void mantle_bridge_game_on_startup(void)
{
	char const *boot_map = config_string("debug.boot_map");
	char const *boot_spawn = config_string("debug.boot_spawn");
	char normalized_map[256];

	memset(&s_pending_pose, 0, sizeof(s_pending_pose));
	s_pending_pose.bsp_index = -1;

	if (boot_map && boot_map[0])
	{
		mantle_normalize_map_name(boot_map, normalized_map, sizeof(normalized_map));
		main_set_map_name(normalized_map);
	}
	if (boot_spawn && boot_spawn[0])
	{
		float x = 0.0f, y = 0.0f, z = 0.0f, yaw = 0.0f;
		int bsp = -1;
		int n = sscanf(boot_spawn, "%f,%f,%f,%f,%d", &x, &y, &z, &yaw, &bsp);
		if (n >= 4)
		{
			s_pending_pose.active = 1;
			s_pending_pose.wait_unload = 0;
			s_pending_pose.has_spawn = 1;
			s_pending_pose.x = x;
			s_pending_pose.y = y;
			s_pending_pose.z = z;
			s_pending_pose.yaw_deg = yaw;
			s_pending_pose.bsp_index = (n >= 5) ? bsp : -1;
		}
	}
}

void mantle_bridge_game_on_map_unload(void)
{
	if (s_pending_pose.active)
		s_pending_pose.wait_unload = 0;
}

void mantle_bridge_game_tick(void)
{
	long p_idx;
	struct player_datum *player;

	if (!s_pending_pose.active || s_pending_pose.wait_unload)
		return;
	if (!game_in_progress() || cache_files_loaded_scenario_type() == _scenario_type_main_menu)
		return;

	p_idx = local_player_get_player_index(0);
	if (p_idx == NONE)
		return;
	player = player_get(p_idx);
	if (!player || player->unit_index == NONE)
		return;

	if (s_pending_pose.bsp_index >= 0 && s_pending_pose.bsp_index != global_structure_bsp_index_get())
		scenario_switch_structure_bsp((short)s_pending_pose.bsp_index);

	if (s_pending_pose.has_spawn)
		mantle_teleport_player0(s_pending_pose.x, s_pending_pose.y, s_pending_pose.z, s_pending_pose.yaw_deg);

	if (s_pending_pose.restore_flycam)
		mantle_enter_flycam(
			s_pending_pose.cam_x, s_pending_pose.cam_y, s_pending_pose.cam_z,
			s_pending_pose.cam_yaw, s_pending_pose.cam_pitch);

	memset(&s_pending_pose, 0, sizeof(s_pending_pose));
	s_pending_pose.bsp_index = -1;
}

int mantle_bridge_game_handle_request(
	char const *method,
	char const *path,
	char const *query,
	unsigned char const *body,
	unsigned int body_len,
	int *status_code_out,
	char *resp_buf,
	unsigned int resp_cap)
{
	char const *json_body = (body && body_len > 0) ? (char const *)body : "";

	if (strcmp(method, "GET") == 0 && strcmp(path, "/mantle/capabilities") == 0)
	{
		char const *ver = forge_version_string();
		*status_code_out = 200;
#if OCEM_BUILD_PROFILE >= OCEM_PROFILE_PC_UNLIMITED
		snprintf(
			resp_buf, resp_cap,
			"{\"ok\":true,\"runtime\":\"faber_ce\",\"version\":\"%s\",\"protocol\":1,"
			"\"capabilities\":{\"inProcessMapReload\":true,\"liveTagMemoryPatch\":true,"
			"\"liveTextureHotSwap\":true,\"liveCameraSync\":true,\"liveTelemetry\":true,"
			"\"sdlWindowControl\":true,\"consoleExec\":true,"
			"\"ocemSupport\":true,\"ocemMaxProfile\":1}}",
			(ver && ver[0]) ? ver : "0.0.0");
#else
		snprintf(
			resp_buf, resp_cap,
			"{\"ok\":true,\"runtime\":\"faber_ce\",\"version\":\"%s\",\"protocol\":1,"
			"\"capabilities\":{\"inProcessMapReload\":true,\"liveTagMemoryPatch\":true,"
			"\"liveTextureHotSwap\":true,\"liveCameraSync\":true,\"liveTelemetry\":true,"
			"\"sdlWindowControl\":true,\"consoleExec\":true,"
			"\"ocemSupport\":true,\"ocemMaxProfile\":0}}",
			(ver && ver[0]) ? ver : "0.0.0");
#endif
		return 1;
	}

	if (strcmp(method, "POST") == 0 && strcmp(path, "/mantle/console") == 0)
	{
		char cmd[4096];
		char out[32768];
		unsigned int pos = 0;

		if (mantle_is_remote_mp_client())
		{
			*status_code_out = 403;
			snprintf(resp_buf, resp_cap, "{\"ok\":false,\"error\":\"mp_remote_blocked\"}");
			return 1;
		}
		if (!mantle_json_get_string(json_body, "command", cmd, sizeof(cmd)) || !cmd[0])
		{
			*status_code_out = 400;
			snprintf(resp_buf, resp_cap, "{\"ok\":false,\"error\":\"missing_command\"}");
			return 1;
		}
		out[0] = '\0';
		console_process_command_bridge(cmd, out, sizeof(out));
		*status_code_out = 200;
		pos = 0;
		mantle_buf_appendf(resp_buf, resp_cap, &pos, "{\"ok\":true,\"output\":");
		mantle_json_append_escaped(resp_buf, resp_cap, &pos, out);
		mantle_buf_appendf(resp_buf, resp_cap, &pos, "}");
		return 1;
	}

	if (strcmp(method, "POST") == 0 &&
		(strcmp(path, "/mantle/map/reload") == 0 || strcmp(path, "/mantle/reload-map") == 0))
	{
		char map_name[256];
		char normalized_map[256];
		char spawn_obj[256];
		int restore_pose = 0;
		unsigned int pos = 0;

		if (mantle_is_remote_mp_client())
		{
			*status_code_out = 403;
			snprintf(resp_buf, resp_cap, "{\"ok\":false,\"error\":\"mp_remote_blocked\"}");
			return 1;
		}
		if ((!mantle_json_get_string(json_body, "mapName", map_name, sizeof(map_name)) || !map_name[0]) &&
			(!mantle_json_get_string(json_body, "map", map_name, sizeof(map_name)) || !map_name[0]))
		{
			*status_code_out = 400;
			snprintf(resp_buf, resp_cap, "{\"ok\":false,\"error\":\"missing_map_name\"}");
			return 1;
		}
		mantle_normalize_map_name(map_name, normalized_map, sizeof(normalized_map));

		memset(&s_pending_pose, 0, sizeof(s_pending_pose));
		s_pending_pose.bsp_index = -1;

		if (mantle_json_get_object(json_body, "spawnOverride", spawn_obj, sizeof(spawn_obj)))
		{
			double ox = 0, oy = 0, oz = 0, oyaw = 0;
			if (mantle_json_get_number(spawn_obj, "x", &ox) &&
				mantle_json_get_number(spawn_obj, "y", &oy) &&
				mantle_json_get_number(spawn_obj, "z", &oz))
			{
				mantle_json_get_number(spawn_obj, "yawDeg", &oyaw);
				s_pending_pose.active = 1;
				s_pending_pose.wait_unload = 1;
				s_pending_pose.has_spawn = 1;
				s_pending_pose.x = (float)ox;
				s_pending_pose.y = (float)oy;
				s_pending_pose.z = (float)oz;
				s_pending_pose.yaw_deg = (float)oyaw;
			}
		}
		else if (mantle_json_get_bool(json_body, "restorePose", &restore_pose) && restore_pose)
		{
			long p_idx = local_player_get_player_index(0);
			struct player_datum *player = (p_idx != NONE) ? player_get(p_idx) : NULL;
			if (player && player->unit_index != NONE)
			{
				struct unit_datum *u = (struct unit_datum *)object_try_and_get_and_verify_type(player->unit_index, _object_mask_unit);
				if (u)
				{
					s_pending_pose.active = 1;
					s_pending_pose.wait_unload = 1;
					s_pending_pose.has_spawn = 1;
					s_pending_pose.x = u->object.position.x;
					s_pending_pose.y = u->object.position.y;
					s_pending_pose.z = u->object.position.z;
					s_pending_pose.yaw_deg = (float)atan2((double)u->unit.aiming_vector.j, (double)u->unit.aiming_vector.i) * (180.0f / 3.14159265f);
				}
			}
			if (director_is_flying_camera(0))
			{
				real_point3d cpos;
				real_euler_angles2d cang;
				editor_camera_get_focus(&cpos, &cang);
				s_pending_pose.active = 1;
				s_pending_pose.wait_unload = 1;
				s_pending_pose.restore_flycam = 1;
				s_pending_pose.cam_x = cpos.x;
				s_pending_pose.cam_y = cpos.y;
				s_pending_pose.cam_z = cpos.z;
				s_pending_pose.cam_yaw = cang.yaw;
				s_pending_pose.cam_pitch = cang.pitch;
			}
		}

		mantle_bitmap_override_clear_all();
		main_set_map_name(normalized_map);

		*status_code_out = 200;
		pos = 0;
		mantle_buf_appendf(resp_buf, resp_cap, &pos, "{\"ok\":true,\"queued\":true,\"mapName\":");
		mantle_json_append_escaped(resp_buf, resp_cap, &pos, normalized_map);
		mantle_buf_appendf(resp_buf, resp_cap, &pos, "}");
		return 1;
	}

	if (strcmp(method, "GET") == 0 && strcmp(path, "/mantle/camera") == 0)
	{
		int in_game = game_in_progress() ? 1 : 0;
		int in_ui = (cache_files_loaded_scenario_type() == _scenario_type_main_menu) ? 1 : 0;
		int flycam = (in_game && !in_ui && director_is_flying_camera(0)) ? 1 : 0;
		short bsp_idx = in_game ? global_structure_bsp_index_get() : -1;
		struct observer_result const *obs = in_game ? observer_get_camera(0) : NULL;
		float cx = obs ? obs->position.x : 0.0f, cy = obs ? obs->position.y : 0.0f, cz = obs ? obs->position.z : 0.0f;
		float fx = obs ? obs->forward.i : 1.0f, fy = obs ? obs->forward.j : 0.0f, fz = obs ? obs->forward.k : 0.0f;
		float ux = obs ? obs->up.i : 0.0f, uy = obs ? obs->up.j : 0.0f, uz = obs ? obs->up.k : 1.0f;
		float fov_deg = obs ? (obs->field_of_view * (180.0f / 3.14159265f)) : 70.0f;
		int p_spawned = 0;
		float px = 0.0f, py = 0.0f, pz = 0.0f, pyaw = 0.0f;
		long weapon_id = -1;
		long vehicle_id = -1;

		if (in_game && !in_ui)
		{
			long p_idx = local_player_get_player_index(0);
			struct player_datum *player = (p_idx != NONE) ? player_get(p_idx) : NULL;
			if (player && player->unit_index != NONE)
			{
				struct unit_datum *u = (struct unit_datum *)object_try_and_get_and_verify_type(player->unit_index, _object_mask_unit);
				if (u)
				{
					p_spawned = 1;
					px = u->object.position.x;
					py = u->object.position.y;
					pz = u->object.position.z;
					pyaw = (float)atan2((double)u->unit.aiming_vector.j, (double)u->unit.aiming_vector.i) * (180.0f / 3.14159265f);
					if (u->unit.current_weapon_index >= 0 && u->unit.current_weapon_index < MAXIMUM_WEAPONS_PER_UNIT)
					{
						long wobj = u->unit.weapon_object_indices[u->unit.current_weapon_index];
						struct object_datum *wo = (wobj != NONE) ? object_try_and_get(wobj) : NULL;
						if (wo)
							weapon_id = wo->definition_index;
					}
					if (u->object.parent_object_index != NONE)
					{
						struct object_datum *vo = object_try_and_get(u->object.parent_object_index);
						if (vo)
							vehicle_id = vo->definition_index;
					}
				}
			}
		}

		*status_code_out = 200;
		snprintf(
			resp_buf, resp_cap,
			"{\"ok\":true,\"inGame\":%s,\"inUiMap\":%s,\"flycam\":%s,\"bspIndex\":%d,"
			"\"camera\":{\"x\":%.6f,\"y\":%.6f,\"z\":%.6f,\"fx\":%.6f,\"fy\":%.6f,\"fz\":%.6f,"
			"\"ux\":%.6f,\"uy\":%.6f,\"uz\":%.6f,\"fovDeg\":%.3f},"
			"\"player\":{\"spawned\":%s,\"x\":%.6f,\"y\":%.6f,\"z\":%.6f,\"yawDeg\":%.3f,"
			"\"heldWeaponTagId\":%ld,\"drivenVehicleTagId\":%ld}}",
			in_game ? "true" : "false",
			in_ui ? "true" : "false",
			flycam ? "true" : "false",
			(int)bsp_idx,
			cx, cy, cz, fx, fy, fz, ux, uy, uz, fov_deg,
			p_spawned ? "true" : "false",
			px, py, pz, pyaw,
			weapon_id, vehicle_id);
		return 1;
	}

	if (strcmp(method, "POST") == 0 && strcmp(path, "/mantle/camera") == 0)
	{
		char mode[32];
		double dx = 0, dy = 0, dz = 0, dfx = 1, dfy = 0, dfz = 0, dyaw = 0;

		if (mantle_is_remote_mp_client())
		{
			*status_code_out = 403;
			snprintf(resp_buf, resp_cap, "{\"ok\":false,\"error\":\"mp_remote_blocked\"}");
			return 1;
		}
		if (!game_in_progress() || cache_files_loaded_scenario_type() == _scenario_type_main_menu)
		{
			*status_code_out = 400;
			snprintf(resp_buf, resp_cap, "{\"ok\":false,\"error\":\"not_in_game\"}");
			return 1;
		}
		if (!mantle_json_get_string(json_body, "mode", mode, sizeof(mode)))
		{
			*status_code_out = 400;
			snprintf(resp_buf, resp_cap, "{\"ok\":false,\"error\":\"missing_mode\"}");
			return 1;
		}
		if (!mantle_json_get_number(json_body, "x", &dx) ||
			!mantle_json_get_number(json_body, "y", &dy) ||
			!mantle_json_get_number(json_body, "z", &dz))
		{
			*status_code_out = 400;
			snprintf(resp_buf, resp_cap, "{\"ok\":false,\"error\":\"missing_coordinates\"}");
			return 1;
		}

		if (strcmp(mode, "flycam") == 0)
		{
			int has_fwd = mantle_json_get_number(json_body, "fx", &dfx) &&
						  mantle_json_get_number(json_body, "fy", &dfy);
			float yaw, pitch;
			mantle_json_get_number(json_body, "fz", &dfz);
			mantle_json_get_number(json_body, "yawDeg", &dyaw);
			if (has_fwd && (dfx * dfx + dfy * dfy + dfz * dfz) > 1e-8)
			{
				double flen = sqrt(dfx * dfx + dfy * dfy + dfz * dfz);
				double horiz = sqrt(dfx * dfx + dfy * dfy);
				yaw = (float)atan2(dfy, dfx);
				pitch = (float)atan2(dfz / flen, horiz / flen);
			}
			else
			{
				yaw = (float)dyaw * (3.14159265f / 180.0f);
				pitch = 0.0f;
			}
			mantle_enter_flycam((float)dx, (float)dy, (float)dz, yaw, pitch);
			*status_code_out = 200;
			snprintf(resp_buf, resp_cap, "{\"ok\":true}");
			return 1;
		}
		else if (strcmp(mode, "teleport_player") == 0)
		{
			mantle_json_get_number(json_body, "yawDeg", &dyaw);
			if (!mantle_teleport_player0((float)dx, (float)dy, (float)dz, (float)dyaw))
			{
				*status_code_out = 400;
				snprintf(resp_buf, resp_cap, "{\"ok\":false,\"error\":\"no_player_unit\"}");
				return 1;
			}
			*status_code_out = 200;
			snprintf(resp_buf, resp_cap, "{\"ok\":true}");
			return 1;
		}
		else
		{
			*status_code_out = 400;
			snprintf(resp_buf, resp_cap, "{\"ok\":false,\"error\":\"invalid_mode\"}");
			return 1;
		}
	}

	if (strcmp(method, "POST") == 0 && strcmp(path, "/mantle/bitmap/update") == 0)
	{
		char s_ti[32], s_bi[32], s_w[32], s_h[32], s_fmt[32], s_tid[32];
		long tag_idx;
		unsigned long group_tag = 0;
		long datum_tag_index = NONE;
		int bmp_idx, w, h;
		struct bitmap_group *bg;
		struct bitmap_data *bdata;

		if (mantle_is_remote_mp_client())
		{
			*status_code_out = 403;
			snprintf(resp_buf, resp_cap, "{\"ok\":false,\"error\":\"mp_remote_blocked\"}");
			return 1;
		}
		if (!game_in_progress())
		{
			*status_code_out = 400;
			snprintf(resp_buf, resp_cap, "{\"ok\":false,\"error\":\"no_map_loaded\"}");
			return 1;
		}
		if (!mantle_query_param(query, "tagIndex", s_ti, sizeof(s_ti)) ||
			!mantle_query_param(query, "bitmapIndex", s_bi, sizeof(s_bi)) ||
			!mantle_query_param(query, "width", s_w, sizeof(s_w)) ||
			!mantle_query_param(query, "height", s_h, sizeof(s_h)) ||
			!mantle_query_param(query, "format", s_fmt, sizeof(s_fmt)))
		{
			*status_code_out = 400;
			snprintf(resp_buf, resp_cap, "{\"ok\":false,\"error\":\"missing_query_params\"}");
			return 1;
		}
		if (strcmp(s_fmt, "rgba8888") != 0)
		{
			*status_code_out = 400;
			snprintf(resp_buf, resp_cap, "{\"ok\":false,\"error\":\"unsupported_format\"}");
			return 1;
		}
		tag_idx = strtol(s_ti, NULL, 10);
		bmp_idx = (int)strtol(s_bi, NULL, 10);
		w = (int)strtol(s_w, NULL, 10);
		h = (int)strtol(s_h, NULL, 10);
		if (w <= 0 || h <= 0 || w > 4096 || h > 4096 ||
			!cache_file_resolve_absolute_tag(tag_idx, &group_tag, &datum_tag_index))
		{
			*status_code_out = 400;
			snprintf(resp_buf, resp_cap, "{\"ok\":false,\"error\":\"invalid_dimensions_or_tag\"}");
			return 1;
		}
		if ((unsigned long long)w * (unsigned long long)h * 4ULL != (unsigned long long)body_len)
		{
			*status_code_out = 400;
			snprintf(resp_buf, resp_cap, "{\"ok\":false,\"error\":\"body_size_mismatch\"}");
			return 1;
		}
		if (group_tag != 'bitm')
		{
			*status_code_out = 400;
			snprintf(resp_buf, resp_cap, "{\"ok\":false,\"error\":\"not_a_bitmap_tag\"}");
			return 1;
		}
		if (mantle_query_param(query, "tagId", s_tid, sizeof(s_tid)))
		{
			unsigned long expected_id = strtoul(s_tid, NULL, 0);
			if ((unsigned long)datum_tag_index != expected_id)
			{
				*status_code_out = 409;
				snprintf(resp_buf, resp_cap, "{\"ok\":false,\"error\":\"tag_id_mismatch\"}");
				return 1;
			}
		}
		bg = (struct bitmap_group *)tag_get('bitm', datum_tag_index);
		if (!bg || bmp_idx < 0 || bmp_idx >= bg->bitmaps.count)
		{
			*status_code_out = 400;
			snprintf(resp_buf, resp_cap, "{\"ok\":false,\"error\":\"invalid_bitmap_index\"}");
			return 1;
		}
		bdata = TAG_BLOCK_GET_ELEMENT(&bg->bitmaps, (short)bmp_idx, struct bitmap_data);
		if (!mantle_bitmap_override_set(bdata, datum_tag_index, (short)bmp_idx, w, h, body, body_len))
		{
			*status_code_out = 500;
			snprintf(resp_buf, resp_cap, "{\"ok\":false,\"error\":\"gl_override_failed\"}");
			return 1;
		}

		*status_code_out = 200;
		snprintf(
			resp_buf, resp_cap,
			"{\"ok\":true,\"tagIndex\":%ld,\"bitmapIndex\":%d,\"width\":%d,\"height\":%d}",
			tag_idx, bmp_idx, w, h);
		return 1;
	}

	if (strcmp(method, "DELETE") == 0 && strcmp(path, "/mantle/bitmap/overrides") == 0)
	{
		if (mantle_is_remote_mp_client())
		{
			*status_code_out = 403;
			snprintf(resp_buf, resp_cap, "{\"ok\":false,\"error\":\"mp_remote_blocked\"}");
			return 1;
		}
		mantle_bitmap_override_clear_all();
		*status_code_out = 200;
		snprintf(resp_buf, resp_cap, "{\"ok\":true}");
		return 1;
	}

	if (strcmp(method, "POST") == 0 && strcmp(path, "/mantle/tag/read") == 0)
	{
		unsigned long addr = 0;
		double dlen = 0;
		unsigned int length;
		byte *base = NULL;
		unsigned long base_addr = 0;
		long used = 0, maxb = 0;
		unsigned long offset;
		unsigned int pos;

		if (!mantle_parse_hex_address(json_body, "address", &addr) ||
			!mantle_json_get_number(json_body, "length", &dlen) ||
			dlen <= 0.0 || dlen > 65536.0)
		{
			*status_code_out = 400;
			snprintf(resp_buf, resp_cap, "{\"ok\":false,\"error\":\"invalid_address_or_length\"}");
			return 1;
		}
		length = (unsigned int)dlen;
		if (!mantle_resolve_tag_window(&base, &base_addr, &used, &maxb))
		{
			*status_code_out = 400;
			snprintf(resp_buf, resp_cap, "{\"ok\":false,\"error\":\"no_tag_window\"}");
			return 1;
		}
		if (addr < base_addr || length > (unsigned int)used || (addr - base_addr) > (unsigned long)used - (unsigned long)length)
		{
			*status_code_out = 400;
			snprintf(resp_buf, resp_cap, "{\"ok\":false,\"error\":\"address_out_of_bounds\"}");
			return 1;
		}
		offset = addr - base_addr;
		*status_code_out = 200;
		pos = 0;
		mantle_buf_appendf(resp_buf, resp_cap, &pos, "{\"ok\":true,\"dataBase64\":\"");
		if (resp_cap > pos + 4U)
			pos += mantle_b64_encode(base + offset, length, resp_buf + pos, resp_cap - pos - 4U);
		mantle_buf_appendf(resp_buf, resp_cap, &pos, "\"}");
		return 1;
	}

	if (strcmp(method, "POST") == 0 && strcmp(path, "/mantle/tag/write") == 0)
	{
		unsigned long addr = 0;
		static char b64_data[90000];
		static char b64_exp[90000];
		static unsigned char raw_data[65536];
		static unsigned char raw_exp[65536];
		unsigned int raw_len = 0;
		unsigned int exp_len = 0;
		byte *base = NULL;
		unsigned long base_addr = 0;
		long used = 0, maxb = 0;
		unsigned long offset;

		if (mantle_is_remote_mp_client())
		{
			*status_code_out = 403;
			snprintf(resp_buf, resp_cap, "{\"ok\":false,\"error\":\"mp_remote_blocked\"}");
			return 1;
		}
		if (!mantle_parse_hex_address(json_body, "address", &addr) ||
			!mantle_json_get_string(json_body, "dataBase64", b64_data, sizeof(b64_data)) ||
			!mantle_b64_decode(b64_data, raw_data, (unsigned int)sizeof(raw_data), &raw_len) ||
			raw_len == 0)
		{
			*status_code_out = 400;
			snprintf(resp_buf, resp_cap, "{\"ok\":false,\"error\":\"invalid_write_payload\"}");
			return 1;
		}
		if (!mantle_resolve_tag_window(&base, &base_addr, &used, &maxb))
		{
			*status_code_out = 400;
			snprintf(resp_buf, resp_cap, "{\"ok\":false,\"error\":\"no_tag_window\"}");
			return 1;
		}
		if (addr < base_addr || raw_len > (unsigned int)used || (addr - base_addr) > (unsigned long)used - (unsigned long)raw_len)
		{
			*status_code_out = 400;
			snprintf(resp_buf, resp_cap, "{\"ok\":false,\"error\":\"address_out_of_bounds\"}");
			return 1;
		}
		offset = addr - base_addr;
		if (mantle_json_get_string(json_body, "expectedBase64", b64_exp, sizeof(b64_exp)))
		{
			if (!mantle_b64_decode(b64_exp, raw_exp, (unsigned int)sizeof(raw_exp), &exp_len) ||
				exp_len != raw_len ||
				memcmp(base + offset, raw_exp, raw_len) != 0)
			{
				*status_code_out = 409;
				snprintf(resp_buf, resp_cap, "{\"ok\":false,\"error\":\"baseline_mismatch\"}");
				return 1;
			}
		}
		memcpy(base + offset, raw_data, raw_len);
		*status_code_out = 200;
		snprintf(resp_buf, resp_cap, "{\"ok\":true}");
		return 1;
	}

	if (strcmp(method, "GET") == 0 && strcmp(path, "/mantle/telemetry") == 0)
	{
		char const *map_name = cache_file_loaded_map_name();
		int in_game = game_in_progress() ? 1 : 0;
		short bsp_idx = in_game ? global_structure_bsp_index_get() : -1;
		struct observer_result const *obs = in_game ? observer_get_camera(0) : NULL;
		short cluster_idx = obs ? obs->location.cluster_index : -1;
		byte *tw_base = NULL;
		unsigned long tw_addr = 0;
		long tw_used = 0, tw_max = 24117248L;
		long obj_used = (object_header_data && object_header_data->valid) ? object_header_data->actual_count : 0;
		long obj_max = object_header_data ? object_header_data->maximum_count : 2048;
		long actor_used = (actor_data && actor_data->valid) ? actor_data->actual_count : 0;
		long part_used = (particle_data && particle_data->valid) ? particle_data->actual_count : 0;
		long decal_used = decals_active_count();
		long light_used = lights_active_count();
		long hs_used = 0, hs_max = 256, hs_count = 0;
		static char hs_names[64][32];
		static char hs_states[64][16];
		static long hs_sleep[64];
		int win_l = 0, win_t = 0, win_w = 0, win_h = 0;
		unsigned int pos = 0;
		long ti;

		mantle_resolve_tag_window(&tw_base, &tw_addr, &tw_used, &tw_max);
		hs_count = hs_runtime_inspect_threads(&hs_used, &hs_max, hs_names, hs_states, hs_sleep, 64);
		platform_window_get_rect(&win_l, &win_t, &win_w, &win_h);

		*status_code_out = 200;
		pos = 0;
		mantle_buf_appendf(resp_buf, resp_cap, &pos, "{\"ok\":true,\"mapName\":");
		mantle_json_append_escaped(resp_buf, resp_cap, &pos, map_name ? map_name : "");
		mantle_buf_appendf(
			resp_buf, resp_cap, &pos,
			",\"bspIndex\":%d,\"clusterIndex\":%d,"
			"\"pools\":{\"tagSpaceUsedBytes\":%ld,\"tagSpaceMaxBytes\":%ld,"
			"\"objectsUsed\":%ld,\"objectsMax\":%ld,"
			"\"actorsUsed\":%ld,\"particlesUsed\":%ld,\"decalsUsed\":%ld,\"lightsUsed\":%ld,"
			"\"hsThreadsUsed\":%ld,\"hsThreadsMax\":%ld},\"hsThreads\":[",
			(int)bsp_idx, (int)cluster_idx,
			tw_used, tw_max,
			obj_used, obj_max,
			actor_used, part_used, decal_used, light_used,
			hs_used, hs_max);

		for (ti = 0; ti < hs_count && pos + 128U < resp_cap; ti++)
		{
			if (ti > 0)
				mantle_buf_appendf(resp_buf, resp_cap, &pos, ",");
			mantle_buf_appendf(resp_buf, resp_cap, &pos, "{\"name\":");
			mantle_json_append_escaped(resp_buf, resp_cap, &pos, hs_names[ti]);
			mantle_buf_appendf(resp_buf, resp_cap, &pos, ",\"state\":");
			mantle_json_append_escaped(resp_buf, resp_cap, &pos, hs_states[ti]);
			mantle_buf_appendf(resp_buf, resp_cap, &pos, ",\"sleepTicks\":%ld}", hs_sleep[ti]);
		}

		mantle_buf_appendf(resp_buf, resp_cap, &pos, "],\"triggeredVolumes\":[");
		if (in_game && cache_files_loaded_scenario_type() != _scenario_type_main_menu)
		{
			long p_idx = local_player_get_player_index(0);
			struct player_datum *player = (p_idx != NONE) ? player_get(p_idx) : NULL;
			struct scenario *scen = global_scenario_try_and_get();
			if (player && player->unit_index != NONE && scen && scen->trigger_volumes.count > 0)
			{
				short vi;
				int first = 1;
				for (vi = 0; vi < scen->trigger_volumes.count && pos + 96U < resp_cap; vi++)
				{
					if (scenario_trigger_volume_test_object(vi, player->unit_index))
					{
						struct scenario_trigger_volume *tv = TAG_BLOCK_GET_ELEMENT(
							&scen->trigger_volumes, vi, struct scenario_trigger_volume);
						if (!first)
							mantle_buf_appendf(resp_buf, resp_cap, &pos, ",");
						first = 0;
						mantle_json_append_escaped(resp_buf, resp_cap, &pos, tv->name);
					}
				}
			}
		}
		mantle_buf_appendf(
			resp_buf, resp_cap, &pos,
			"],\"windowRect\":{\"left\":%d,\"top\":%d,\"width\":%d,\"height\":%d}}",
			win_l, win_t, win_w, win_h);
		return 1;
	}

	if (strcmp(method, "POST") == 0 && strcmp(path, "/mantle/window") == 0)
	{
		int aot = -1;
		int aot_val = 0;
		int focus = 0;
		int l = 0, t = 0, w = 0, h = 0;

		if (mantle_json_get_bool(json_body, "alwaysOnTop", &aot_val))
			aot = aot_val ? 1 : 0;
		mantle_json_get_bool(json_body, "focus", &focus);
		platform_window_control(aot, focus);
		platform_window_get_rect(&l, &t, &w, &h);
		*status_code_out = 200;
		snprintf(
			resp_buf, resp_cap,
			"{\"ok\":true,\"windowRect\":{\"left\":%d,\"top\":%d,\"width\":%d,\"height\":%d}}",
			l, t, w, h);
		return 1;
	}

	*status_code_out = 404;
	snprintf(resp_buf, resp_cap, "{\"ok\":false,\"error\":\"not_found\"}");
	return 1;
}

#else

void mantle_bridge_game_on_startup(void) {}
void mantle_bridge_game_tick(void) {}
void mantle_bridge_game_on_map_unload(void) {}
int mantle_bridge_game_handle_request(
	char const *method,
	char const *path,
	char const *query,
	unsigned char const *body,
	unsigned int body_len,
	int *status_code_out,
	char *resp_buf,
	unsigned int resp_cap)
{
	(void)method; (void)path; (void)query; (void)body; (void)body_len;
	if (status_code_out) *status_code_out = 503;
	if (resp_buf && resp_cap > 0) snprintf(resp_buf, resp_cap, "{\"ok\":false,\"error\":\"unsupported\"}");
	return 1;
}

#endif
