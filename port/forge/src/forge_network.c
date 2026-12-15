/*
 * OpenCE : Faber ("OpenCE - Faber.exe")
 * Collaborative P2P Forge Network Synchronization:
 * - Bidirectional Spawn (!FS: / !FH:), Transform (!FM:), and Delete (!FD:) replication
 * - Per-Player Monitor vs. Spartan mode & 3D Monitor flight state synchronization (!FT:)
 * - Late-join / full-session state synchronization (!FQ)
 * - Automatic client-side external tag & .ocetags faulting on object creation
 * Strictly modular inside FORGE CODE/ with zero modifications to source/ or port/.
 */

#include "cseries.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <ctype.h>
#include "game/game.h"
#include "game/players.h"
#include "objects/objects.h"
#include "units/units.h"
#include "units/unit_definitions.h"
#include "items/items.h"
#include "scenario/scenario_definitions.h"
#include "tag_files/tag_groups.h"
#include "network_distributed.h"
#include "network_chat.h"

#include "forge_engine.h"
#include "shared_forge_packs.h"

extern unsigned long system_milliseconds(void);
extern void orig_network_objects_handle_changes(void const *entries, short count);

struct forge_chat_line_payload
{
	uint8_t player_index;
	uint8_t flags;
	uint8_t pad[2];
	char text[64];
};

struct forge_chat_packet
{
	struct distributed_message_header header;
	struct forge_chat_line_payload line;
};

struct forge_distributed_object_change
{
	byte change;
	byte flags;
	byte owner_player_index;
	byte forced_shader_permutation_index;
	long object_index;
	long definition_index;
	short owner_team_index;
	short variant_number;
	real_point3d position;
	real_vector3d forward;
	real_vector3d up;
	real_vector3d translational_velocity;
	real_vector3d angular_velocity;
	real_rgb_color change_colors[4];
	byte region_permutations[8];
};

#define FORGE_MAX_TRACKED_NET_OBJECTS 2048
#define FORGE_MAX_CLIENT_MACHINES     32

static unsigned long g_last_transform_send_ms = 0;
static unsigned long g_last_monitor_send_ms = 0;
static float g_last_monitor_sent_x = 0.0f;
static float g_last_monitor_sent_y = 0.0f;
static float g_last_monitor_sent_z = 0.0f;
static float g_last_monitor_sent_yaw = 0.0f;
static float g_last_monitor_sent_pitch = 0.0f;
static int g_client_requested_full_sync = 0;
static unsigned long g_client_join_ms = 0;

/* Maps absolute object index -> resolved local tag definition_index & Forge live_idx */
static long g_net_obj_def_index[FORGE_MAX_TRACKED_NET_OBJECTS];
static int32_t g_net_obj_live_index[FORGE_MAX_TRACKED_NET_OBJECTS];
static uint8_t g_net_obj_is_held[FORGE_MAX_TRACKED_NET_OBJECTS];
static uint8_t g_net_obj_has_deferred_create[FORGE_MAX_TRACKED_NET_OBJECTS];
static struct forge_distributed_object_change g_net_obj_deferred_create[FORGE_MAX_TRACKED_NET_OBJECTS];
static uint8_t g_suppressed_change_slots[256];

/* Host per-machine incremental full-sync cursor (-1 = idle, >= 0 = next live_idx to send) */
static int g_host_machine_known[FORGE_MAX_CLIENT_MACHINES];
static int g_host_machine_sync_cursor[FORGE_MAX_CLIENT_MACHINES];
static int g_host_machine_mon_synced[FORGE_MAX_CLIENT_MACHINES];

enum forge_net_rate_kind
{
	FORGE_RATE_TRANSFORM = 0,
	FORGE_RATE_MUTATION  = 1,
	FORGE_RATE_SYNC_REQ  = 2,
	FORGE_RATE_SAVE_REQ  = 3
};

struct forge_machine_rate_bucket
{
	uint32_t transform_last_ms;
	float transform_tokens;
	uint32_t mutation_last_ms;
	float mutation_tokens;
	uint32_t last_sync_req_ms;
	uint32_t last_save_req_ms;
	uint8_t initialized;
	uint8_t has_sync_req;
	uint8_t has_save_req;
	uint8_t pad_rb;
};

struct forge_pending_slot_props
{
	uint8_t valid;
	uint8_t physics_mode;
	uint8_t group_id;
	uint8_t pad_pp;
	int16_t team_designator;
	uint16_t gametype_flags;
	int16_t respawn_timer_sec;
	int16_t pad_pp2;
};

static struct forge_machine_rate_bucket g_host_machine_rates[FORGE_MAX_CLIENT_MACHINES];
static struct forge_pending_slot_props g_pending_slot_props[FORGE_MAX_LIVE_INSTANCES];

static int forge_net_is_finite_float(float v)
{
	uint32_t bits = 0;
	memcpy(&bits, &v, sizeof(bits));
	return (bits & 0x7F800000u) != 0x7F800000u;
}

static int forge_net_coords_valid(float x, float y, float z, int yaw_cr, int pitch_cr, int roll_cr)
{
	if (!forge_net_is_finite_float(x) || !forge_net_is_finite_float(y) || !forge_net_is_finite_float(z))
		return 0;
	if (x < -50000.0f || x > 50000.0f || y < -50000.0f || y > 50000.0f || z < -50000.0f || z > 50000.0f)
		return 0;
	if (yaw_cr < -100000 || yaw_cr > 100000 || pitch_cr < -100000 || pitch_cr > 100000 || roll_cr < -100000 || roll_cr > 100000)
		return 0;
	return 1;
}

int forge_server_get_edit_permission(void)
{
	return g_forge.edit_permission ? FORGE_PERM_HOST_ONLY : FORGE_PERM_ALL_PLAYERS;
}

void forge_server_set_edit_permission(int perm)
{
	g_forge.edit_permission = perm ? FORGE_PERM_HOST_ONLY : FORGE_PERM_ALL_PLAYERS;
}

static int forge_net_client_edit_allowed(int edit_permission, char const *text)
{
	if (!text || text[0] != '!' || text[1] != 'F')
		return 0;
	if (edit_permission != FORGE_PERM_HOST_ONLY)
		return 1;
	if (strncmp(text, "!FT:", 4) == 0 || strcmp(text, "!FQ") == 0)
		return 1;
	return 0;
}

static int forge_net_packet_rate_kind(char const *text)
{
	if (!text || text[0] != '!' || text[1] != 'F')
		return -1;
	if (strncmp(text, "!FM:", 4) == 0)
		return FORGE_RATE_TRANSFORM;
	if (strncmp(text, "!FQ", 3) == 0)
		return FORGE_RATE_SYNC_REQ;
	if (strncmp(text, "!FW", 3) == 0)
		return FORGE_RATE_SAVE_REQ;
	if (strncmp(text, "!FS:", 4) == 0 ||
		strncmp(text, "!FD:", 4) == 0 ||
		strncmp(text, "!FOP:", 5) == 0 ||
		strncmp(text, "!FXA:", 5) == 0)
		return FORGE_RATE_MUTATION;
	return -1;
}

static int forge_net_rate_limit_allow(
	struct forge_machine_rate_bucket *b,
	uint32_t now_ms,
	int kind)
{
	float dt_ms;

	if (!b || kind < 0)
		return 1;

	if (!b->initialized)
	{
		b->initialized = 1;
		b->transform_last_ms = now_ms;
		b->transform_tokens = 45.0f;
		b->mutation_last_ms = now_ms;
		b->mutation_tokens = 20.0f;
		b->has_sync_req = 0;
		b->has_save_req = 0;
	}

	switch (kind)
	{
		case FORGE_RATE_TRANSFORM:
			dt_ms = (float)(uint32_t)(now_ms - b->transform_last_ms);
			b->transform_last_ms = now_ms;
			b->transform_tokens += dt_ms * 0.035f;
			if (b->transform_tokens > 45.0f)
				b->transform_tokens = 45.0f;
			if (b->transform_tokens < 1.0f)
				return 0;
			b->transform_tokens -= 1.0f;
			return 1;

		case FORGE_RATE_MUTATION:
			dt_ms = (float)(uint32_t)(now_ms - b->mutation_last_ms);
			b->mutation_last_ms = now_ms;
			b->mutation_tokens += dt_ms * 0.012f;
			if (b->mutation_tokens > 20.0f)
				b->mutation_tokens = 20.0f;
			if (b->mutation_tokens < 1.0f)
				return 0;
			b->mutation_tokens -= 1.0f;
			return 1;

		case FORGE_RATE_SYNC_REQ:
			if (b->has_sync_req && (uint32_t)(now_ms - b->last_sync_req_ms) < 2000u)
				return 0;
			b->has_sync_req = 1;
			b->last_sync_req_ms = now_ms;
			return 1;

		case FORGE_RATE_SAVE_REQ:
			if (b->has_save_req && (uint32_t)(now_ms - b->last_save_req_ms) < 30000u)
				return 0;
			b->has_save_req = 1;
			b->last_save_req_ms = now_ms;
			return 1;

		default:
			return 1;
	}
}

static int forge_instance_has_extended_props(struct forge_live_instance const *inst)
{
	if (!inst || !inst->active)
		return 0;
	if (inst->is_default_scenario_object && inst->edit_entry_index >= 0)
		return 1;
	if (inst->gametype_flags != 0 && inst->gametype_flags != 0x0FFFu)
		return 1;
	if (inst->physics_mode != 0 || inst->respawn_timer_sec > 0 || inst->group_id != 0)
		return 1;
	return 0;
}

static void forge_format_props_packet(char *out_buf, size_t out_sz, int32_t live_idx, struct forge_live_instance const *inst)
{
	snprintf(
		out_buf,
		out_sz,
		"!FOP:%X:%d:%X:%u:%d:%u",
		(unsigned int)live_idx,
		(int)inst->team_designator,
		(unsigned int)inst->gametype_flags,
		(unsigned int)inst->physics_mode,
		(int)inst->respawn_timer_sec,
		(unsigned int)inst->group_id);
}

static void forge_apply_props_to_live_slot(
	int32_t live_idx,
	int16_t team_designator,
	uint16_t gametype_flags,
	uint8_t physics_mode,
	int16_t respawn_timer_sec,
	uint8_t group_id)
{
	struct forge_live_instance *inst;

	if (live_idx < 0 || live_idx >= g_forge.live_instance_count)
		return;
	inst = &g_forge.live_instances[live_idx];
	if (!inst->active)
		return;

	inst->team_designator = team_designator;
	inst->gametype_flags = gametype_flags;
	inst->physics_mode = physics_mode;
	inst->respawn_timer_sec = respawn_timer_sec;
	inst->group_id = group_id;

	forge_sync_instance_extended_props_to_edit_state(live_idx);

	if (inst->object_index != NONE && live_idx != g_forge.grabbed_live_index)
	{
		forge_3d_move_instance_ext(live_idx, inst->x, inst->y, inst->z,
			inst->yaw, inst->pitch, inst->roll, 0, 0);
	}
}

uint32_t forge_catalog_entry_hash(uint32_t group_tag, char const *tag_path)
{
	uint32_t h = 2166136261u;
	char const *p;

	h = (h ^ ((group_tag >> 24) & 0xFF)) * 16777619u;
	h = (h ^ ((group_tag >> 16) & 0xFF)) * 16777619u;
	h = (h ^ ((group_tag >> 8) & 0xFF)) * 16777619u;
	h = (h ^ (group_tag & 0xFF)) * 16777619u;

	if (tag_path)
	{
		for (p = tag_path; *p; p++)
		{
			unsigned char c = (unsigned char)*p;
			if (c == '/')
				c = '\\';
			else if (c >= 'A' && c <= 'Z')
				c = (unsigned char)(c - 'A' + 'a');
			h = (h ^ c) * 16777619u;
		}
	}
	return h ? h : 1u;
}

struct forge_catalog_entry const *forge_find_catalog_entry_by_hash(uint32_t hash)
{
	int i;
	for (i = 0; i < g_forge.catalog_count; i++)
	{
		if (forge_catalog_entry_hash(g_forge.catalog[i].group_tag, g_forge.catalog[i].tag_path) == hash)
			return &g_forge.catalog[i];
	}
	return NULL;
}

static void forge_send_packet_to_host(char const *text)
{
	struct forge_chat_packet pkt;
	if (!text || !text[0])
		return;
	memset(&pkt, 0, sizeof(pkt));
	pkt.line.player_index = 0;
	pkt.line.flags = 0;
	snprintf(pkt.line.text, sizeof(pkt.line.text), "%s", text);
	distributed_send(&pkt, _distributed_message_chat_up, 1, sizeof(pkt), _distributed_to_host_reliably);
}

static void forge_send_packet_to_machine(long machine_index, char const *text)
{
	struct forge_chat_packet pkt;
	if (!text || !text[0] || machine_index < 0)
		return;
	memset(&pkt, 0, sizeof(pkt));
	pkt.line.player_index = 0;
	pkt.line.flags = 0;
	snprintf(pkt.line.text, sizeof(pkt.line.text), "%s", text);
	distributed_send_to_machine_reliably(machine_index, &pkt, _distributed_message_chat_down, 1, sizeof(pkt));
}

static void forge_broadcast_packet_to_clients(char const *text, long exclude_machine_index)
{
	long machines[FORGE_MAX_CLIENT_MACHINES];
	short count, i;

	if (!text || !text[0])
		return;
	count = distributed_client_machines(machines, FORGE_MAX_CLIENT_MACHINES);
	for (i = 0; i < count; i++)
	{
		if (machines[i] != exclude_machine_index)
			forge_send_packet_to_machine(machines[i], text);
	}
}

void forge_network_reset_session(void)
{
	int i;
	g_last_transform_send_ms = 0;
	g_last_monitor_send_ms = 0;
	g_last_monitor_sent_x = 0.0f;
	g_last_monitor_sent_y = 0.0f;
	g_last_monitor_sent_z = 0.0f;
	g_last_monitor_sent_yaw = 0.0f;
	g_last_monitor_sent_pitch = 0.0f;
	g_client_requested_full_sync = 0;
	g_client_join_ms = system_milliseconds();

	memset(g_forge.player_is_monitor, 0, sizeof(g_forge.player_is_monitor));
	memset(g_forge.player_has_monitor_pos, 0, sizeof(g_forge.player_has_monitor_pos));
	memset(g_forge.player_monitor_pos, 0, sizeof(g_forge.player_monitor_pos));
	memset(g_forge.player_monitor_yaw, 0, sizeof(g_forge.player_monitor_yaw));
	memset(g_forge.player_monitor_pitch, 0, sizeof(g_forge.player_monitor_pitch));
	memset(g_forge.player_has_render_pos, 0, sizeof(g_forge.player_has_render_pos));
	memset(g_forge.player_monitor_render_pos, 0, sizeof(g_forge.player_monitor_render_pos));
	memset(g_forge.player_monitor_render_yaw, 0, sizeof(g_forge.player_monitor_render_yaw));
	memset(g_forge.player_monitor_render_pitch, 0, sizeof(g_forge.player_monitor_render_pitch));
	memset(g_forge.player_monitor_avatar, 0, sizeof(g_forge.player_monitor_avatar));

	for (i = 0; i < FORGE_MAX_TRACKED_NET_OBJECTS; i++)
	{
		g_net_obj_def_index[i] = NONE;
		g_net_obj_live_index[i] = -1;
		g_net_obj_is_held[i] = 0;
		g_net_obj_has_deferred_create[i] = 0;
	}
	for (i = 0; i < FORGE_MAX_CLIENT_MACHINES; i++)
	{
		g_host_machine_known[i] = 0;
		g_host_machine_sync_cursor[i] = -1;
		g_host_machine_mon_synced[i] = 0;
	}
	memset(g_host_machine_rates, 0, sizeof(g_host_machine_rates));
	memset(g_pending_slot_props, 0, sizeof(g_pending_slot_props));
}

static void forge_format_host_spawn_packet(
	char *out_buf,
	size_t out_size,
	int32_t live_idx,
	uint32_t group_tag,
	char const *tag_path,
	long obj_idx,
	float x, float y, float z,
	float yaw, float pitch, float roll,
	int16_t team_designator)
{
	uint32_t hash = forge_catalog_entry_hash(group_tag, tag_path);
	unsigned int obj_enc = 0u;
	int yaw_cr = (int)(yaw * 100.0f);
	int pitch_cr = (int)(pitch * 100.0f);
	int roll_cr = (int)(roll * 100.0f);

	/* Only encode object_index for network-shared objects ('vehi', 'weap', 'eqip', 'bipd', 'garb', 'actv').
	 * Non-networked objects ('scen', 'mach', 'ctrl', 'lifi') have independent local object_index values on Host and Client! */
	if (obj_idx != NONE && forge_object_is_network_shared(group_tag))
	{
		unsigned int base_enc = (unsigned int)((DATUM_INDEX_TO_ABSOLUTE_INDEX(obj_idx) + 1) & 0xFFFu);
		unsigned int weap0_enc = 0u;
		struct object_datum *obj = object_try_and_get(obj_idx);
		if (obj && TEST_FLAG(_object_mask_unit, obj->object.type))
		{
			struct unit_datum *unit = (struct unit_datum *)obj;
			if (unit->unit.weapon_object_indices[0] != NONE)
			{
				weap0_enc = (unsigned int)((DATUM_INDEX_TO_ABSOLUTE_INDEX(unit->unit.weapon_object_indices[0]) + 1) & 0xFFFu);
			}
		}
		obj_enc = base_enc | (weap0_enc << 12);
	}
	if (live_idx >= 0 && g_forge.grabbed_live_index == live_idx)
	{
		obj_enc |= (1u << 24);
	}

	snprintf(
		out_buf,
		out_size,
		"!FH:%X:%08X:%X:%.2f:%.2f:%.2f:%d:%d:%d:%d",
		(unsigned int)live_idx,
		(unsigned int)hash,
		obj_enc,
		x, y, z,
		yaw_cr, pitch_cr, roll_cr,
		(int)team_designator);
}

void forge_set_player_monitor_avatar(int p_abs, int avatar_id)
{
	if (p_abs < 0 || p_abs >= 128)
		return;
	if (avatar_id < 0 || avatar_id >= NUMBER_OF_FORGE_MONITOR_AVATARS)
		avatar_id = _forge_avatar_guilty_spark;
	g_forge.player_monitor_avatar[p_abs] = (uint8_t)avatar_id;
}

void forge_network_send_monitor_mode(int is_monitor, float x, float y, float z, float yaw, float pitch)
{
	char msg[80];
	int local_p_abs;
	int yaw_cr = (int)(yaw * 100.0f);
	int pitch_cr = (int)(pitch * 100.0f);

	if (!forge_is_multiplayer_session())
		return;

	local_p_abs = forge_get_local_player_abs_index();
	if (local_p_abs < 0 || local_p_abs >= 128)
		local_p_abs = 0;

	g_last_monitor_send_ms = system_milliseconds();
	g_last_monitor_sent_x = x;
	g_last_monitor_sent_y = y;
	g_last_monitor_sent_z = z;
	g_last_monitor_sent_yaw = yaw;
	g_last_monitor_sent_pitch = pitch;
	forge_set_player_monitor_avatar(local_p_abs, g_forge.monitor_avatar);

	snprintf(
		msg,
		sizeof(msg),
		"!FT:%d:%d:%.2f:%.2f:%.2f:%d:%d:%d",
		local_p_abs,
		is_monitor ? 1 : 0,
		x, y, z,
		yaw_cr, pitch_cr,
		(int)g_forge.player_monitor_avatar[local_p_abs]);

	if (game_connection() == _game_connection_network_client)
	{
		forge_send_packet_to_host(msg);
	}
	else if (game_connection() == _game_connection_network_server)
	{
		forge_broadcast_packet_to_clients(msg, -1);
	}
}

void forge_network_sync_tick(void)
{
	unsigned long now;

	if (!forge_is_multiplayer_session())
		return;

	now = system_milliseconds();

	/* Broadcast local Monitor flight position/aiming at 20 Hz when moving/aiming, or 2.5 Hz when stationary */
	if (g_forge.mode == _forge_mode_3d_monitor)
	{
		float dx = g_forge.cam_x - g_last_monitor_sent_x;
		float dy = g_forge.cam_y - g_last_monitor_sent_y;
		float dz = g_forge.cam_z - g_last_monitor_sent_z;
		float dyaw = g_forge.cam_yaw - g_last_monitor_sent_yaw;
		float dpitch = g_forge.cam_pitch - g_last_monitor_sent_pitch;
		int moved = (dx * dx + dy * dy + dz * dz > 0.0004f) ||
					(dyaw * dyaw + dpitch * dpitch > 0.0001f);
		unsigned long min_interval = moved ? 50u : 400u;
		if (now - g_last_monitor_send_ms >= min_interval)
		{
			forge_network_send_monitor_mode(1, g_forge.cam_x, g_forge.cam_y, g_forge.cam_z, g_forge.cam_yaw, g_forge.cam_pitch);
		}
	}

	if (game_connection() == _game_connection_network_client)
	{
		if (!g_client_requested_full_sync && g_forge.monitor_cam_initialized && (now - g_client_join_ms >= 250))
		{
			g_client_requested_full_sync = 1;
			forge_send_packet_to_host("!FQ");
			if (g_forge.mode == _forge_mode_3d_monitor)
				forge_network_send_monitor_mode(1, g_forge.cam_x, g_forge.cam_y, g_forge.cam_z, g_forge.cam_yaw, g_forge.cam_pitch);
		}
	}
	else if (game_connection() == _game_connection_network_server)
	{
		long machines[FORGE_MAX_CLIENT_MACHINES];
		uint8_t active_mask[FORGE_MAX_CLIENT_MACHINES];
		short count, i;
		int m;

		memset(active_mask, 0, sizeof(active_mask));
		count = distributed_client_machines(machines, FORGE_MAX_CLIENT_MACHINES);
		for (i = 0; i < count; i++)
		{
			long midx = machines[i];
			if (midx >= 0 && midx < FORGE_MAX_CLIENT_MACHINES)
			{
				active_mask[midx] = 1;
				if (!g_host_machine_known[midx])
				{
					g_host_machine_known[midx] = 1;
					g_host_machine_sync_cursor[midx] = 0;
					g_host_machine_mon_synced[midx] = 0;
				}
			}
		}

		for (m = 0; m < FORGE_MAX_CLIENT_MACHINES; m++)
		{
			int packets_sent = 0;
			if (!active_mask[m])
			{
				g_host_machine_known[m] = 0;
				g_host_machine_sync_cursor[m] = -1;
				g_host_machine_mon_synced[m] = 0;
				continue;
			}

			/* Sync active Monitor players to newly joined client machine */
			if (!g_host_machine_mon_synced[m])
			{
				int p_abs;
				for (p_abs = 0; p_abs < 128; p_abs++)
				{
					if (g_forge.player_is_monitor[p_abs])
					{
						char msg[80];
						snprintf(
							msg,
							sizeof(msg),
							"!FT:%d:1:%.2f:%.2f:%.2f:%d:%d:%d",
							p_abs,
							g_forge.player_monitor_pos[p_abs][0],
							g_forge.player_monitor_pos[p_abs][1],
							g_forge.player_monitor_pos[p_abs][2],
							(int)(g_forge.player_monitor_yaw[p_abs] * 100.0f),
							(int)(g_forge.player_monitor_pitch[p_abs] * 100.0f),
							(int)g_forge.player_monitor_avatar[p_abs]);
						forge_send_packet_to_machine(m, msg);
						packets_sent++;
					}
				}
				g_host_machine_mon_synced[m] = 1;
			}

			/* Drip-feed up to 6 live_instances per tick to newly joined client machine */
			while (g_host_machine_sync_cursor[m] >= 0 &&
				   g_host_machine_sync_cursor[m] < g_forge.live_instance_count &&
				   packets_sent < 6)
			{
				int32_t idx = g_host_machine_sync_cursor[m]++;
				struct forge_live_instance const *inst = &g_forge.live_instances[idx];
				char msg[64];

				if (!inst->active)
				{
					if (inst->is_default_scenario_object)
					{
						snprintf(msg, sizeof(msg), "!FD:%d:-1", (int)idx);
						forge_send_packet_to_machine(m, msg);
						packets_sent++;
					}
				}
				else if (!inst->is_default_scenario_object)
				{
					forge_format_host_spawn_packet(
						msg,
						sizeof(msg),
						idx,
						inst->group_tag,
						inst->tag_path,
						inst->object_index,
						inst->x, inst->y, inst->z,
						inst->yaw, inst->pitch, inst->roll,
						inst->team_designator);
					forge_send_packet_to_machine(m, msg);
					packets_sent++;
					if (forge_instance_has_extended_props(inst))
					{
						char prop_msg[64];
						forge_format_props_packet(prop_msg, sizeof(prop_msg), idx, inst);
						forge_send_packet_to_machine(m, prop_msg);
						packets_sent++;
					}
				}
				else if (inst->edit_entry_index >= 0)
				{
					int obj_abs = (inst->object_index != NONE && forge_object_is_network_shared(inst->group_tag))
						? (int)DATUM_INDEX_TO_ABSOLUTE_INDEX(inst->object_index) : -1;
					int is_held = (g_forge.grabbed_live_index == idx) ? 1 : 0;
					snprintf(
						msg,
						sizeof(msg),
						"!FM:%d:%d:%.2f:%.2f:%.2f:%d:%d:%d:%d",
						(int)idx,
						obj_abs,
						inst->x, inst->y, inst->z,
						(int)(inst->yaw * 100.0f),
						(int)(inst->pitch * 100.0f),
						(int)(inst->roll * 100.0f),
						is_held);
					forge_send_packet_to_machine(m, msg);
					packets_sent++;
					if (forge_instance_has_extended_props(inst))
					{
						char prop_msg[64];
						forge_format_props_packet(prop_msg, sizeof(prop_msg), idx, inst);
						forge_send_packet_to_machine(m, prop_msg);
						packets_sent++;
					}
				}
			}

			if (g_host_machine_sync_cursor[m] >= g_forge.live_instance_count)
				g_host_machine_sync_cursor[m] = -1;
		}
	}
}

void forge_network_send_spawn_ext(
	int32_t live_idx,
	uint32_t group_tag,
	char const *tag_path,
	uint8_t source_cache_id,
	float x, float y, float z,
	float yaw, float pitch, float roll,
	int16_t team_designator,
	long host_obj_idx,
	long host_def_idx)
{
	char msg[64];
	uint32_t hash;

	(void)source_cache_id;
	if (!forge_is_multiplayer_session() || !tag_path || !tag_path[0])
		return;

	hash = forge_catalog_entry_hash(group_tag, tag_path);

	if (host_obj_idx != NONE && forge_object_is_network_shared(group_tag))
	{
		int obj_abs = (int)DATUM_INDEX_TO_ABSOLUTE_INDEX(host_obj_idx);
		if (obj_abs >= 0 && obj_abs < FORGE_MAX_TRACKED_NET_OBJECTS)
		{
			if (host_def_idx != NONE)
				g_net_obj_def_index[obj_abs] = host_def_idx;
			if (live_idx >= 0)
				g_net_obj_live_index[obj_abs] = live_idx;
		}
	}

	if (game_connection() == _game_connection_network_client)
	{
		if (live_idx >= 0 && live_idx < g_forge.live_instance_count)
			g_forge.live_instances[live_idx].pad_inst |= 0x80u;
		snprintf(
			msg,
			sizeof(msg),
			"!FS:%08X:%.2f:%.2f:%.2f:%d:%d:%d:%d",
			(unsigned int)hash,
			x, y, z,
			(int)(yaw * 100.0f),
			(int)(pitch * 100.0f),
			(int)(roll * 100.0f),
			(int)team_designator);
		forge_send_packet_to_host(msg);
	}
	else if (game_connection() == _game_connection_network_server)
	{
		forge_format_host_spawn_packet(
			msg,
			sizeof(msg),
			live_idx,
			group_tag,
			tag_path,
			host_obj_idx,
			x, y, z,
			yaw, pitch, roll,
			team_designator);
		forge_broadcast_packet_to_clients(msg, -1);
	}
}

void forge_network_send_object_props(int32_t live_idx)
{
	char msg[64];
	struct forge_live_instance const *inst;

	if (!forge_is_multiplayer_session())
		return;
	if (live_idx < 0 || live_idx >= g_forge.live_instance_count)
		return;
	inst = &g_forge.live_instances[live_idx];
	if (!inst->active)
		return;

	forge_format_props_packet(msg, sizeof(msg), live_idx, inst);
	if (game_connection() == _game_connection_network_client)
		forge_send_packet_to_host(msg);
	else if (game_connection() == _game_connection_network_server)
		forge_broadcast_packet_to_clients(msg, -1);
}

void forge_network_send_transform_ext(
	int32_t live_idx,
	long obj_idx,
	float x, float y, float z,
	float yaw, float pitch, float roll,
	int is_held,
	int immediate)
{
	unsigned long now;
	char msg[64];
	int obj_abs;

	if (!forge_is_multiplayer_session())
		return;

	now = system_milliseconds();
	if (!immediate && (now - g_last_transform_send_ms < 50))
		return;
	g_last_transform_send_ms = now;

	{
		int is_net_shared = (live_idx < 0 || live_idx >= g_forge.live_instance_count ||
			forge_object_is_network_shared(g_forge.live_instances[live_idx].group_tag));
		obj_abs = (is_net_shared && obj_idx != NONE) ? (int)DATUM_INDEX_TO_ABSOLUTE_INDEX(obj_idx) : -1;
		if (is_net_shared && obj_abs < 0 && live_idx >= 0)
		{
			int k;
			for (k = 0; k < FORGE_MAX_TRACKED_NET_OBJECTS; k++)
			{
				if (g_net_obj_live_index[k] == live_idx)
				{
					obj_abs = k;
					break;
				}
			}
		}
		if (is_net_shared && obj_abs >= 0 && obj_abs < FORGE_MAX_TRACKED_NET_OBJECTS)
		{
			g_net_obj_is_held[obj_abs] = is_held ? 1 : 0;
		}
	}

	snprintf(
		msg,
		sizeof(msg),
		"!FM:%d:%d:%.2f:%.2f:%.2f:%d:%d:%d:%d",
		(int)live_idx,
		obj_abs,
		x, y, z,
		(int)(yaw * 100.0f),
		(int)(pitch * 100.0f),
		(int)(roll * 100.0f),
		is_held ? 1 : 0);

	if (game_connection() == _game_connection_network_client)
	{
		forge_send_packet_to_host(msg);
	}
	else if (game_connection() == _game_connection_network_server)
	{
		forge_broadcast_packet_to_clients(msg, -1);
	}
}

void forge_network_send_delete_ext(int32_t live_idx, long obj_idx)
{
	char msg[64];
	int obj_abs;

	if (!forge_is_multiplayer_session())
		return;

	{
		int is_net_shared = (live_idx < 0 || live_idx >= g_forge.live_instance_count ||
			forge_object_is_network_shared(g_forge.live_instances[live_idx].group_tag));
		obj_abs = (is_net_shared && obj_idx != NONE) ? (int)DATUM_INDEX_TO_ABSOLUTE_INDEX(obj_idx) : -1;
	}
	snprintf(msg, sizeof(msg), "!FD:%d:%d", (int)live_idx, obj_abs);

	if (game_connection() == _game_connection_network_client)
	{
		forge_send_packet_to_host(msg);
	}
	else if (game_connection() == _game_connection_network_server)
	{
		forge_broadcast_packet_to_clients(msg, -1);
	}
}

static long forge_find_live_object_by_abs_index(int obj_abs)
{
	if (obj_abs < 0 || !object_header_data)
		return NONE;
	if (obj_abs < object_header_data->count)
	{
		long cand;
		for (cand = data_next_index(object_header_data, NONE);
			 cand != NONE;
			 cand = data_next_index(object_header_data, cand))
		{
			if ((int)DATUM_INDEX_TO_ABSOLUTE_INDEX(cand) == obj_abs)
				return cand;
		}
	}
	return NONE;
}

static int32_t forge_resolve_target_live_idx(int live_idx, int obj_abs)
{
	if (live_idx >= 0 && live_idx < g_forge.live_instance_count &&
		g_forge.live_instances[live_idx].active &&
		!forge_object_is_network_shared(g_forge.live_instances[live_idx].group_tag))
	{
		return live_idx;
	}
	if (obj_abs >= 0 && obj_abs < FORGE_MAX_TRACKED_NET_OBJECTS)
	{
		int32_t mapped_idx = g_net_obj_live_index[obj_abs];
		if (mapped_idx >= 0 && mapped_idx < g_forge.live_instance_count && g_forge.live_instances[mapped_idx].active)
			return mapped_idx;
	}
	if (obj_abs >= 0)
	{
		long obj_idx = forge_find_live_object_by_abs_index(obj_abs);
		if (obj_idx != NONE)
		{
			int32_t adopted_idx = forge_3d_adopt_or_find_object_instance(obj_idx);
			if (adopted_idx >= 0)
			{
				if (obj_abs < FORGE_MAX_TRACKED_NET_OBJECTS)
					g_net_obj_live_index[obj_abs] = adopted_idx;
				return adopted_idx;
			}
		}
	}
	if (live_idx >= 0 && live_idx < g_forge.live_instance_count && g_forge.live_instances[live_idx].active)
		return live_idx;
	if (live_idx >= 0 && live_idx < g_forge.live_instance_count)
		return live_idx;
	return -1;
}

static void forge_client_configure_linked_object(int32_t live_idx, long obj_idx, int is_held)
{
	struct object_datum *obj;
	uint8_t pmode = _forge_physics_normal;

	if (obj_idx == NONE)
		return;

	obj = object_try_and_get(obj_idx);
	if (!obj)
		return;

	object_set_automatic_deactivation(obj_idx, FALSE);
	object_activate(obj_idx);

	if (live_idx >= 0 && live_idx < g_forge.live_instance_count && g_forge.live_instances[live_idx].active)
		pmode = g_forge.live_instances[live_idx].physics_mode;

	forge_apply_physics_mode_flags(&obj->object.flags, pmode, is_held);
	if (TEST_FLAG(_object_mask_unit, obj->object.type))
	{
		if (is_held)
			SET_FLAG(obj->object.flags, _object_at_rest_bit, TRUE);
		else
			SET_FLAG(obj->object.flags, _object_at_rest_bit, FALSE);
		unit_set_enterable_by_player(obj_idx, TRUE);
		unit_set_controllable(obj_idx, TRUE);
	}
	else if (!is_held)
	{
		SET_FLAG(obj->object.flags, _object_at_rest_bit, FALSE);
	}

	if (live_idx >= 0 && live_idx < g_forge.live_instance_count && g_forge.live_instances[live_idx].active)
	{
		g_forge.live_instances[live_idx].object_index = obj_idx;
		if (g_forge.grabbed_live_index == live_idx)
			g_forge.grabbed_object_index = obj_idx;
	}
}

static void forge_client_handle_host_spawn(
	int host_live_idx,
	uint32_t hash,
	int obj_abs,
	int weap0_abs,
	int host_is_held,
	float x, float y, float z,
	float yaw, float pitch, float roll,
	int16_t team_designator)
{
	struct forge_catalog_entry const *ce = forge_find_catalog_entry_by_hash(hash);
	uint32_t actual_grp;
	long def_idx = NONE;
	long weap0_def_idx = NONE;
	int32_t match_idx = -1;
	int matched_client_unlinked = 0;
	int is_net_shared = 0;
	int i;

	if (!ce)
		return;

	actual_grp = ce->group_tag;
	is_net_shared = forge_object_is_network_shared(ce->group_tag);
	{
		if (!is_net_shared)
		{
			obj_abs = -1;
			weap0_abs = -1;
		}
		if (ce->group_tag != 'spwn' && ce->group_tag != 'tele' && ce->group_tag != 'flag' && ce->group_tag != 'ffsp')
		{
			/* Fault in external Xbox campaign tags or .ocetags packages on the client before object creation! */
			def_idx = forge_resolve_engine_tag(ce->group_tag, ce->tag_path, &actual_grp);
		}

		if (is_net_shared && obj_abs >= 0 && obj_abs < FORGE_MAX_TRACKED_NET_OBJECTS)
		{
			if (def_idx != NONE)
				g_net_obj_def_index[obj_abs] = def_idx;
			g_net_obj_is_held[obj_abs] = host_is_held ? 1 : 0;
		}

		if (is_net_shared && weap0_abs >= 0 && weap0_abs < FORGE_MAX_TRACKED_NET_OBJECTS && def_idx != NONE && actual_grp == 'vehi')
		{
			struct unit_definition const *udef = (struct unit_definition const *)tag_get('unit', def_idx);
			if (udef && udef->unit.initial_weapons.count > 0 && udef->unit.initial_weapons.address)
			{
				struct tag_reference const *iw_ref = (struct tag_reference const *)udef->unit.initial_weapons.address;
				if (iw_ref->index != NONE)
				{
					weap0_def_idx = iw_ref->index;
					g_net_obj_def_index[weap0_abs] = weap0_def_idx;
				}
			}
		}

		/* Match held pending/unlinked instance of this exact tag first */
		if (g_forge.grabbed_live_index >= 0 && g_forge.grabbed_live_index < g_forge.live_instance_count)
		{
			struct forge_live_instance const *cand = &g_forge.live_instances[g_forge.grabbed_live_index];
			if (cand->active && !cand->is_default_scenario_object &&
				((cand->pad_inst & 0x80u) != 0 || (is_net_shared && cand->object_index == NONE)) &&
				cand->group_tag == ce->group_tag && _stricmp(cand->tag_path, ce->tag_path) == 0)
			{
				match_idx = g_forge.grabbed_live_index;
				matched_client_unlinked = 1;
			}
		}

		/* Match host_live_idx if it points to a pending/unlinked instance of this tag */
		if (match_idx < 0 && host_live_idx >= 0 && host_live_idx < g_forge.live_instance_count)
		{
			struct forge_live_instance const *cand = &g_forge.live_instances[host_live_idx];
			if (cand->active && !cand->is_default_scenario_object &&
				((cand->pad_inst & 0x80u) != 0 || (is_net_shared && cand->object_index == NONE)) &&
				cand->group_tag == ce->group_tag && _stricmp(cand->tag_path, ce->tag_path) == 0)
			{
				match_idx = host_live_idx;
				matched_client_unlinked = 1;
			}
		}

		/* Scan for any pending/unlinked Client-created instance of this tag */
		if (match_idx < 0)
		{
			for (i = g_forge.live_instance_count - 1; i >= 0; i--)
			{
				struct forge_live_instance const *cand = &g_forge.live_instances[i];
				if (!cand->active || cand->is_default_scenario_object)
					continue;
				if ((cand->pad_inst & 0x80u) == 0 && (!is_net_shared || cand->object_index != NONE))
					continue;
				if (cand->group_tag == ce->group_tag && _stricmp(cand->tag_path, ce->tag_path) == 0)
				{
					match_idx = i;
					matched_client_unlinked = 1;
					break;
				}
			}
		}

		/* Fall back to existing live slot matched by host_live_idx, net_obj, or position */
		if (match_idx < 0)
		{
			long existing_obj = is_net_shared ? forge_find_live_object_by_abs_index(obj_abs) : NONE;
			if (host_live_idx >= 0 && host_live_idx < g_forge.live_instance_count)
			{
				struct forge_live_instance const *hcand = &g_forge.live_instances[host_live_idx];
				if (hcand->active && !hcand->is_default_scenario_object &&
					hcand->group_tag == ce->group_tag && _stricmp(hcand->tag_path, ce->tag_path) == 0)
				{
					match_idx = host_live_idx;
				}
			}
			for (i = g_forge.live_instance_count - 1; match_idx < 0 && i >= 0; i--)
			{
				struct forge_live_instance const *cand = &g_forge.live_instances[i];
				float dx, dy, dz;
				if (!cand->active || cand->is_default_scenario_object)
					continue;
				if (existing_obj != NONE && cand->object_index == existing_obj)
				{
					match_idx = i;
					break;
				}
				if (cand->group_tag != ce->group_tag || _stricmp(cand->tag_path, ce->tag_path) != 0)
					continue;
				dx = cand->x - x;
				dy = cand->y - y;
				dz = cand->z - z;
				if (dx * dx + dy * dy + dz * dz < 4.0f)
				{
					match_idx = i;
					break;
				}
			}
		}

		if (match_idx >= 0)
		{
			g_forge.live_instances[match_idx].pad_inst &= (uint8_t)~0x80u;
			if (host_live_idx >= 0 &&
				host_live_idx < FORGE_MAX_LIVE_INSTANCES &&
				match_idx != host_live_idx &&
				!g_forge.live_instances[host_live_idx].active)
			{
				g_forge.live_instances[host_live_idx] = g_forge.live_instances[match_idx];
				memset(&g_forge.live_instances[match_idx], 0, sizeof(g_forge.live_instances[match_idx]));
				if (host_live_idx >= g_forge.live_instance_count)
					g_forge.live_instance_count = host_live_idx + 1;
				if (g_forge.grabbed_live_index == match_idx)
					g_forge.grabbed_live_index = host_live_idx;
				if (g_forge.hovered_live_index == match_idx)
					g_forge.hovered_live_index = host_live_idx;
				match_idx = host_live_idx;
			}
			if (!is_net_shared && matched_client_unlinked && match_idx < g_forge.live_instance_count)
			{
				struct forge_live_instance const *inst = &g_forge.live_instances[match_idx];
				int effective_held = (g_forge.grabbed_live_index == match_idx) ? 1 : 0;
				forge_network_send_transform_ext(
					match_idx,
					NONE,
					inst->x, inst->y, inst->z,
					inst->yaw, inst->pitch, inst->roll,
					effective_held,
					1);
			}
		}
		else
		{
			match_idx = forge_3d_spawn_object_at_slot(
				host_live_idx,
				ce->group_tag,
				ce->tag_path,
				ce->source_cache_id,
				x, y, z,
				yaw, pitch, roll,
				team_designator,
				0);
		}
	}

	if (is_net_shared && obj_abs >= 0 && obj_abs < FORGE_MAX_TRACKED_NET_OBJECTS)
	{
		long existing_obj;
		int effective_held = host_is_held;

		if (match_idx >= 0)
		{
			g_net_obj_live_index[obj_abs] = match_idx;
			if (matched_client_unlinked)
			{
				effective_held = (g_forge.grabbed_live_index == match_idx) ? 1 : 0;
				g_net_obj_is_held[obj_abs] = (uint8_t)effective_held;
			}
		}

		/* If _distributed_message_object_changes arrived BEFORE !FH:, replay deferred creation now! */
		existing_obj = forge_find_live_object_by_abs_index(obj_abs);
		if (existing_obj == NONE && g_net_obj_has_deferred_create[obj_abs] && def_idx != NONE)
		{
			struct forge_distributed_object_change re_change = g_net_obj_deferred_create[obj_abs];
			g_net_obj_has_deferred_create[obj_abs] = 0;
			re_change.definition_index = def_idx;
			orig_network_objects_handle_changes(&re_change, 1);
			existing_obj = forge_find_live_object_by_abs_index(obj_abs);
		}

		if (weap0_abs >= 0 && weap0_abs < FORGE_MAX_TRACKED_NET_OBJECTS &&
			forge_find_live_object_by_abs_index(weap0_abs) == NONE &&
			g_net_obj_has_deferred_create[weap0_abs] && weap0_def_idx != NONE)
		{
			struct forge_distributed_object_change re_weap = g_net_obj_deferred_create[weap0_abs];
			g_net_obj_has_deferred_create[weap0_abs] = 0;
			re_weap.definition_index = weap0_def_idx;
			orig_network_objects_handle_changes(&re_weap, 1);
		}

		if (existing_obj != NONE && match_idx >= 0 && match_idx < g_forge.live_instance_count)
		{
			forge_client_configure_linked_object(match_idx, existing_obj, effective_held);
			if (matched_client_unlinked)
			{
				struct forge_live_instance const *inst = &g_forge.live_instances[match_idx];
				forge_3d_move_instance_ext(
					match_idx,
					inst->x, inst->y, inst->z,
					inst->yaw, inst->pitch, inst->roll,
					effective_held,
					0);
				forge_network_send_transform_ext(
					match_idx,
					existing_obj,
					inst->x, inst->y, inst->z,
					inst->yaw, inst->pitch, inst->roll,
					effective_held,
					1);
			}
		}
	}
	else if (!is_net_shared && !matched_client_unlinked && match_idx >= 0 && match_idx < g_forge.live_instance_count)
	{
		forge_3d_move_instance_ext(match_idx, x, y, z, yaw, pitch, roll, host_is_held, 0);
	}

	if (match_idx >= 0 && match_idx < FORGE_MAX_LIVE_INSTANCES && g_pending_slot_props[match_idx].valid)
	{
		struct forge_pending_slot_props const pp = g_pending_slot_props[match_idx];
		g_pending_slot_props[match_idx].valid = 0;
		forge_apply_props_to_live_slot(
			match_idx,
			pp.team_designator,
			pp.gametype_flags,
			pp.physics_mode,
			pp.respawn_timer_sec,
			pp.group_id);
	}
}

int forge_network_intercept_chat_packet(long machine_index, char const *text, int is_from_client_to_host)
{
	if (!text || text[0] != '!' || text[1] != 'F')
		return 0;
	if (text[2] == 'F')
		return 0; /* !FF* packets belong to Firefight (REQ / Director) */

	if (!g_forge_session_enabled && is_from_client_to_host && strcmp(text, "!FQ") != 0)
		return 1;

	if (is_from_client_to_host && game_connection() == _game_connection_network_server)
	{
		int rkind;
		if (machine_index < 0 || machine_index >= FORGE_MAX_CLIENT_MACHINES)
			return 1;
		if (!forge_net_client_edit_allowed(forge_server_get_edit_permission(), text))
			return 1;
		rkind = forge_net_packet_rate_kind(text);
		if (rkind >= 0)
		{
			uint32_t now_ms = (uint32_t)system_milliseconds();
			if (!forge_net_rate_limit_allow(&g_host_machine_rates[machine_index], now_ms, rkind))
				return 1;
		}
	}

	/* Monitor state & 3D flight sync (!FT:) */
	if (strncmp(text, "!FT:", 4) == 0)
	{
		int p_abs = -1, is_mon = 0, yaw_cr = 0, pitch_cr = 0, avatar_id = 0;
		float x = 0.0f, y = 0.0f, z = 0.0f;
		/* Optional 8th field :<avatar_id> is backwards-compatible (7-field senders -> 343 Guilty Spark) */
		if (sscanf(text + 4, "%d:%d:%f:%f:%f:%d:%d:%d", &p_abs, &is_mon, &x, &y, &z, &yaw_cr, &pitch_cr, &avatar_id) >= 7 &&
			forge_net_coords_valid(x, y, z, yaw_cr, pitch_cr, 0))
		{
			if (avatar_id < 0 || avatar_id >= NUMBER_OF_FORGE_MONITOR_AVATARS)
				avatar_id = _forge_avatar_guilty_spark;
			if (is_from_client_to_host && game_connection() == _game_connection_network_server)
			{
				/* Verify or resolve the player index belonging to this client machine */
				if (p_abs < 0 || p_abs >= 128 || !distributed_machine_has_player(machine_index, (short)p_abs))
				{
					short cand;
					p_abs = -1;
					for (cand = 0; cand < 128; cand++)
					{
						if (distributed_machine_has_player(machine_index, cand))
						{
							p_abs = cand;
							break;
						}
					}
				}
				if (p_abs >= 0 && p_abs < 128)
				{
					char relay[96];
					forge_set_player_monitor_avatar(p_abs, avatar_id);
					forge_apply_host_player_monitor_state(
						p_abs,
						is_mon,
						x, y, z,
						(float)yaw_cr / 100.0f,
						(float)pitch_cr / 100.0f);
					snprintf(
						relay,
						sizeof(relay),
						"!FT:%d:%d:%.2f:%.2f:%.2f:%d:%d:%d",
						p_abs,
						is_mon ? 1 : 0,
						x, y, z,
						yaw_cr,
						pitch_cr,
						avatar_id);
					forge_broadcast_packet_to_clients(relay, machine_index);
				}
			}
			else if (!is_from_client_to_host && game_connection() == _game_connection_network_client)
			{
				if (p_abs >= 0 && p_abs < 128 && p_abs != forge_get_local_player_abs_index())
				{
					forge_set_player_monitor_avatar(p_abs, avatar_id);
					forge_apply_host_player_monitor_state(
						p_abs,
						is_mon,
						x, y, z,
						(float)yaw_cr / 100.0f,
						(float)pitch_cr / 100.0f);
				}
			}
		}
		return 1;
	}

	/* Client full-state sync request (!FQ) */
	if (strncmp(text, "!FQ", 3) == 0)
	{
		if (is_from_client_to_host && game_connection() == _game_connection_network_server)
		{
			if (machine_index >= 0 && machine_index < FORGE_MAX_CLIENT_MACHINES)
			{
				char pack_csv[48];
				g_host_machine_known[machine_index] = 1;
				g_host_machine_sync_cursor[machine_index] = 0;
				g_host_machine_mon_synced[machine_index] = 0;
				if (shared_forge_packs_format_active_summary(pack_csv, sizeof(pack_csv)) > 0)
				{
					char pack_pkt[64];
					snprintf(pack_pkt, sizeof(pack_pkt), "!FP:%s", pack_csv);
					forge_broadcast_packet_to_clients(pack_pkt, NONE);
				}
			}
		}
		return 1;
	}

	/* Host -> Client active .ofpack manifest (!FP:<csv>) */
	if (strncmp(text, "!FP:", 4) == 0)
	{
		if (!is_from_client_to_host && game_connection() == _game_connection_network_client)
		{
			char copy[64];
			char *tok;
			snprintf(copy, sizeof(copy), "%s", text + 4);
			tok = copy;
			while (tok && *tok)
			{
				char *comma = strchr(tok, ',');
				if (comma)
					*comma = '\0';
				if (tok[0] && !shared_forge_packs_has_pack_id(tok))
				{
					forge_set_status("MP ASSET GUARD: Missing .ofpack '%s' (Faber_data/packs/ or SharedForge/packs/)", tok);
					break;
				}
				tok = comma ? (comma + 1) : NULL;
			}
		}
		return 1;
	}

	/* Extended object properties sync (!FOP:<slot>:<team>:<gflags>:<phys>:<respawn>:<group>) */
	if (strncmp(text, "!FOP:", 5) == 0)
	{
		unsigned int live_idx_u = 0, gflags = 0, pmode = 0, gid = 0;
		int team = 0, rsec = 0;
		if (sscanf(text + 5, "%X:%d:%X:%u:%d:%u",
				&live_idx_u, &team, &gflags, &pmode, &rsec, &gid) == 6 &&
			(int)live_idx_u >= 0 && (int)live_idx_u < FORGE_MAX_LIVE_INSTANCES)
		{
			if (team < -1) team = -1;
			if (team > 31) team = 31;
			if (pmode >= NUMBER_OF_FORGE_PHYSICS_MODES) pmode = 0;
			if (gid > FORGE_MAX_WELD_GROUPS) gid = 0;
			if (rsec < 0 || rsec > 3600) rsec = 0;

			if ((int)live_idx_u < g_forge.live_instance_count &&
				g_forge.live_instances[live_idx_u].active)
			{
				forge_apply_props_to_live_slot(
					(int32_t)live_idx_u,
					(int16_t)team,
					(uint16_t)gflags,
					(uint8_t)pmode,
					(int16_t)rsec,
					(uint8_t)gid);
				if (is_from_client_to_host && game_connection() == _game_connection_network_server)
				{
					char relay[64];
					forge_server_mark_dirty();
					forge_format_props_packet(relay, sizeof(relay), (int32_t)live_idx_u, &g_forge.live_instances[live_idx_u]);
					forge_broadcast_packet_to_clients(relay, machine_index);
				}
			}
			else
			{
				/* Buffer early !FOP: packet if it arrives before !FS: / !FH: creates the live slot */
				struct forge_pending_slot_props *pp = &g_pending_slot_props[live_idx_u];
				pp->valid = 1;
				pp->team_designator = (int16_t)team;
				pp->gametype_flags = (uint16_t)gflags;
				pp->physics_mode = (uint8_t)pmode;
				pp->respawn_timer_sec = (int16_t)rsec;
				pp->group_id = (uint8_t)gid;
			}
		}
		return 1;
	}

	/* Client -> Host packets (!FS:, !FM:, !FD:) */
	if (is_from_client_to_host && game_connection() == _game_connection_network_server)
	{
		if (strncmp(text, "!FS:", 4) == 0)
		{
			unsigned int hash = 0;
			float x = 0.0f, y = 0.0f, z = 0.0f;
			int yaw_cr = 0, pitch_cr = 0, roll_cr = 0, team = 0;
			if (sscanf(text + 4, "%X:%f:%f:%f:%d:%d:%d:%d", &hash, &x, &y, &z, &yaw_cr, &pitch_cr, &roll_cr, &team) == 8 &&
				forge_net_coords_valid(x, y, z, yaw_cr, pitch_cr, roll_cr))
			{
				struct forge_catalog_entry const *ce = forge_find_catalog_entry_by_hash(hash);
				if (ce)
				{
					/* Host spawns authoritatively and broadcasts !FH: to all Clients (broadcast_net = 1) */
					if (forge_3d_spawn_object_at(
							ce->group_tag,
							ce->tag_path,
							ce->source_cache_id,
							x, y, z,
							(float)yaw_cr / 100.0f,
							(float)pitch_cr / 100.0f,
							(float)roll_cr / 100.0f,
							(int16_t)team,
							1) >= 0)
					{
						forge_server_mark_dirty();
					}
				}
			}
			return 1;
		}
		else if (strncmp(text, "!FM:", 4) == 0)
		{
			int live_idx = -1, obj_abs = -1, yaw_cr = 0, pitch_cr = 0, roll_cr = 0, is_held = 0;
			float x = 0.0f, y = 0.0f, z = 0.0f;
			int n = sscanf(text + 4, "%d:%d:%f:%f:%f:%d:%d:%d:%d", &live_idx, &obj_abs, &x, &y, &z, &yaw_cr, &pitch_cr, &roll_cr, &is_held);
			if (n >= 8 && forge_net_coords_valid(x, y, z, yaw_cr, pitch_cr, roll_cr))
			{
				int32_t target_idx = forge_resolve_target_live_idx(live_idx, obj_abs);
				if (obj_abs >= 0 && obj_abs < FORGE_MAX_TRACKED_NET_OBJECTS)
					g_net_obj_is_held[obj_abs] = (n >= 9 && is_held) ? 1 : 0;
				if (target_idx >= 0)
				{
					char relay[96];
					int host_obj_abs = obj_abs;
					if (host_obj_abs < 0 &&
						g_forge.live_instances[target_idx].object_index != NONE &&
						forge_object_is_network_shared(g_forge.live_instances[target_idx].group_tag))
					{
						host_obj_abs = (int)DATUM_INDEX_TO_ABSOLUTE_INDEX(g_forge.live_instances[target_idx].object_index);
					}
					forge_3d_move_instance_ext(
						target_idx,
						x, y, z,
						(float)yaw_cr / 100.0f,
						(float)pitch_cr / 100.0f,
						(float)roll_cr / 100.0f,
						(n >= 9) ? is_held : 0,
						0);
					forge_server_mark_dirty();
					snprintf(
						relay,
						sizeof(relay),
						"!FM:%d:%d:%.2f:%.2f:%.2f:%d:%d:%d:%d",
						(int)target_idx,
						host_obj_abs,
						x, y, z,
						yaw_cr,
						pitch_cr,
						roll_cr,
						(n >= 9 && is_held) ? 1 : 0);
					forge_broadcast_packet_to_clients(relay, machine_index);
				}
			}
			return 1;
		}
		else if (strncmp(text, "!FD:", 4) == 0)
		{
			int live_idx = -1, obj_abs = -1;
			if (sscanf(text + 4, "%d:%d", &live_idx, &obj_abs) >= 1)
			{
				int32_t target_idx = forge_resolve_target_live_idx(live_idx, obj_abs);
				if (target_idx >= 0)
				{
					forge_3d_delete_instance(target_idx, 0);
					forge_server_mark_dirty();
					forge_broadcast_packet_to_clients(text, machine_index);
				}
			}
			return 1;
		}
	}
	/* Host -> Client packets (!FH:, !FM:, !FD:) */
	else if (!is_from_client_to_host && game_connection() == _game_connection_network_client)
	{
		if (strncmp(text, "!FH:", 4) == 0)
		{
			unsigned int live_idx_u = 0, hash = 0, obj_enc = 0;
			float x = 0.0f, y = 0.0f, z = 0.0f;
			int yaw_cr = 0, pitch_cr = 0, roll_cr = 0, team = 0;
			if (sscanf(
					text + 4,
					"%X:%X:%X:%f:%f:%f:%d:%d:%d:%d",
					&live_idx_u,
					&hash,
					&obj_enc,
					&x, &y, &z,
					&yaw_cr, &pitch_cr, &roll_cr,
					&team) == 10 &&
				forge_net_coords_valid(x, y, z, yaw_cr, pitch_cr, roll_cr))
			{
				unsigned int base_enc = obj_enc & 0xFFFu;
				unsigned int weap0_enc = (obj_enc >> 12) & 0xFFFu;
				int host_is_held = (obj_enc & (1u << 24)) ? 1 : 0;
				int obj_abs = (base_enc > 0) ? (int)(base_enc - 1) : -1;
				int weap0_abs = (weap0_enc > 0) ? (int)(weap0_enc - 1) : -1;
				forge_client_handle_host_spawn(
					(int)live_idx_u,
					(uint32_t)hash,
					obj_abs,
					weap0_abs,
					host_is_held,
					x, y, z,
					(float)yaw_cr / 100.0f,
					(float)pitch_cr / 100.0f,
					(float)roll_cr / 100.0f,
					(int16_t)team);
			}
			return 1;
		}
		else if (strncmp(text, "!FM:", 4) == 0)
		{
			int live_idx = -1, obj_abs = -1, yaw_cr = 0, pitch_cr = 0, roll_cr = 0, is_held = 0;
			float x = 0.0f, y = 0.0f, z = 0.0f;
			int n = sscanf(text + 4, "%d:%d:%f:%f:%f:%d:%d:%d:%d", &live_idx, &obj_abs, &x, &y, &z, &yaw_cr, &pitch_cr, &roll_cr, &is_held);
			if (n >= 8 && forge_net_coords_valid(x, y, z, yaw_cr, pitch_cr, roll_cr))
			{
				int32_t target_idx = forge_resolve_target_live_idx(live_idx, obj_abs);
				if (obj_abs >= 0 && obj_abs < FORGE_MAX_TRACKED_NET_OBJECTS)
					g_net_obj_is_held[obj_abs] = (n >= 9 && is_held) ? 1 : 0;
				if (target_idx >= 0 && target_idx != g_forge.grabbed_live_index)
				{
					forge_3d_move_instance_ext(
						target_idx,
						x, y, z,
						(float)yaw_cr / 100.0f,
						(float)pitch_cr / 100.0f,
						(float)roll_cr / 100.0f,
						(n >= 9) ? is_held : 0,
						0);
				}
			}
			return 1;
		}
		else if (strncmp(text, "!FD:", 4) == 0)
		{
			int live_idx = -1, obj_abs = -1;
			if (sscanf(text + 4, "%d:%d", &live_idx, &obj_abs) >= 1)
			{
				int32_t target_idx = forge_resolve_target_live_idx(live_idx, obj_abs);
				if (target_idx >= 0)
				{
					forge_3d_delete_instance(target_idx, 0);
				}
			}
			return 1;
		}
	}

	return 1;
}

void forge_network_pre_handle_object_changes(void const *entries, short count)
{
	struct forge_distributed_object_change *changes = (struct forge_distributed_object_change *)entries;
	uint32_t base_tag_count = forge_get_base_map_tag_count();
	short i;

	memset(g_suppressed_change_slots, 0, sizeof(g_suppressed_change_slots));
	if (!changes || count <= 0)
		return;

	for (i = 0; i < count; i++)
	{
		if (changes[i].change == 0 /* _object_change_create */ && changes[i].object_index != NONE)
		{
			int obj_abs = (int)DATUM_INDEX_TO_ABSOLUTE_INDEX(changes[i].object_index);
			if (obj_abs >= 0 && obj_abs < FORGE_MAX_TRACKED_NET_OBJECTS)
			{
				g_net_obj_deferred_create[obj_abs] = changes[i];
				g_net_obj_has_deferred_create[obj_abs] = 1;
				if (g_net_obj_def_index[obj_abs] != NONE)
				{
					changes[i].definition_index = g_net_obj_def_index[obj_abs];
				}
				else if (base_tag_count > 0 &&
						 changes[i].definition_index != NONE &&
						 (uint32_t)DATUM_INDEX_TO_ABSOLUTE_INDEX(changes[i].definition_index) >= base_tag_count)
				{
					/* Dynamic tag from Host not yet resolved on Client via !FH: — defer creation cleanly */
					if (i < (short)sizeof(g_suppressed_change_slots))
					{
						g_suppressed_change_slots[i] = 1;
						changes[i].change = 0xFF;
					}
				}
			}
		}
		else if (changes[i].change == 1 /* _object_change_delete */ && changes[i].object_index != NONE)
		{
			int obj_abs = (int)DATUM_INDEX_TO_ABSOLUTE_INDEX(changes[i].object_index);
			if (obj_abs >= 0 && obj_abs < FORGE_MAX_TRACKED_NET_OBJECTS)
			{
				g_net_obj_has_deferred_create[obj_abs] = 0;
			}
		}
	}
}

void forge_network_post_handle_object_changes(void const *entries, short count)
{
	struct forge_distributed_object_change *changes = (struct forge_distributed_object_change *)entries;
	short i;

	if (!changes || count <= 0)
		return;

	for (i = 0; i < count; i++)
	{
		if (i < (short)sizeof(g_suppressed_change_slots) && g_suppressed_change_slots[i])
		{
			changes[i].change = 0;
			continue;
		}
		if (changes[i].change == 0 /* _object_change_create */ && changes[i].object_index != NONE)
		{
			int obj_abs = (int)DATUM_INDEX_TO_ABSOLUTE_INDEX(changes[i].object_index);
			if (obj_abs >= 0 && obj_abs < FORGE_MAX_TRACKED_NET_OBJECTS)
			{
				long existing_obj = forge_find_live_object_by_abs_index(obj_abs);
				if (existing_obj != NONE)
				{
					int32_t live_idx = g_net_obj_live_index[obj_abs];
					int is_held = g_net_obj_is_held[obj_abs] ? 1 : 0;
					g_net_obj_has_deferred_create[obj_abs] = 0;
					if (live_idx >= 0 && g_forge.grabbed_live_index == live_idx)
						is_held = 1;
					forge_client_configure_linked_object(live_idx, existing_obj, is_held);
				}
			}
		}
	}
}
