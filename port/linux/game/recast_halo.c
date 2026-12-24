/*
RECAST_HALO.C

Halo: CE unified collision_bsp extractor + tiled Recast/Detour NavMesh builder
and debug overlay (port/linux/game). Strictly C89 (gnu89).
*/

#include "cseries/cseries.h"
#include "math/real_math.h"
#include "ai/actors.h"
#include "ai/ai.h"
#include "ai/path.h"
#include "devices/device_definitions.h"
#include "game/game.h"
#include "game/game_engine.h"
#include "main/main.h"
#include "memory/data.h"
#include "models/model_definitions.h"
#include "networking/network_game_globals.h"
#include "objects/object_definitions.h"
#include "objects/object_types.h"
#include "objects/objects.h"
#include "physics/breakable_surfaces.h"
#include "physics/collision_bsp.h"
#include "physics/collision_bsp_definitions.h"
#include "physics/collision_model_definitions.h"
#include "physics/collision_models.h"
#include "physics/collision_usage.h"
#include "physics/collisions.h"
#include "render/render.h"
#include "render/render_debug.h"
#include "scenario/scenario.h"
#include "scenario/scenario_definitions.h"
#include "structures/structure_bsp_definitions.h"
#include "structures/structures.h"
#include "tag_files/tag_groups.h"
#include "units/units.h"
#include "units/vehicle_datum.h"

#include "halo_port_capacity.h"
#include "../src/port_config.h"
#include "../src/posix.h"
#include "recast_nav.h"
#include "recast_halo.h"

#include <stdio.h>
#include <string.h>

enum
{
	RECAST_HALO_TILES_PER_TICK = 4,
	RECAST_HALO_DIRTY_TILES_PER_TICK = 2,
	RECAST_HALO_DEBUG_MAX_EDGES = 3072,
	RECAST_HALO_DEBUG_MAX_PATHS = 32,
	RECAST_HALO_DEBUG_MAX_PATH_PTS = 16,
	RECAST_HALO_DEBUG_MAX_COVER = 64,
	RECAST_HALO_MAX_TRACKED_OBJS = 1024,
	RECAST_HALO_MAX_DIRTY_BOXES = 64,
	RECAST_COLLISION_SURFACE_TWO_SIDED_BIT = 0,
	RECAST_COLLISION_SURFACE_BREAKABLE_BIT = 3
};

#define RECAST_COVER_COLLISION_FLAGS \
	(FLAG(_collision_test_front_facing_surfaces_bit) | \
	FLAG(_collision_test_back_facing_surfaces_bit) | \
	FLAG(_collision_test_ignore_invisible_surfaces_bit) | \
	FLAG(_collision_test_structure_bit) | \
	FLAG(_collision_test_objects_bit) | \
	FLAG(_collision_test_objects_scenery_bit) | \
	FLAG(_collision_test_objects_machines_bit))

#define RECAST_FLOOR_COLLISION_FLAGS \
	(FLAG(_collision_test_front_facing_surfaces_bit) | \
	FLAG(_collision_test_structure_bit) | \
	FLAG(_collision_test_objects_bit) | \
	FLAG(_collision_test_objects_scenery_bit) | \
	FLAG(_collision_test_objects_machines_bit))

#define RECAST_SOLID_WORLD_FLAGS \
	(FLAG(_collision_test_front_facing_surfaces_bit) | \
	FLAG(_collision_test_back_facing_surfaces_bit) | \
	FLAG(_collision_test_structure_bit) | \
	FLAG(_collision_test_objects_bit) | \
	FLAG(_collision_test_objects_scenery_bit) | \
	FLAG(_collision_test_objects_machines_bit))

struct recast_debug_path_entry
{
	long key;
	long expire_time;
	short point_count;
	real_point3d points[RECAST_HALO_DEBUG_MAX_PATH_PTS];
};

struct recast_debug_cover_entry
{
	real_point3d point;
	int score;
	long expire_time;
};

struct recast_tracked_obj_entry
{
	long object_index;
	long definition_index;
	real_point3d position;
	real_vector3d forward;
	real_vector3d up;
	real scale;
	real aabb_min[3];
	real aabb_max[3];
	byte seen;
};

struct recast_actor_stuck_state
{
	short identifier;
	short stuck_ticks;
	short escape_ticks;
	short escape_side;
	long last_repath_time;
	real_point3d anchor_pos;
};

static struct recast_nav_context *s_ctx = NULL;
static boolean s_map_initialized = FALSE;
static boolean s_enabled = FALSE;
static boolean s_baking = FALSE;
static boolean s_dirty_rebaking = FALSE;
static boolean s_built = FALSE;
static boolean s_static_extracted = FALSE;
static boolean s_forge_dirty_hint = FALSE;
static long s_last_forge_scan_time = 0;
static long s_last_tick_time = NONE;
static boolean s_debug_draw_override = FALSE;
static boolean s_use_vehicle_mesh = TRUE;
static boolean s_use_cache = TRUE;
static boolean s_smart_follow = TRUE;
static boolean s_cliff_guard = TRUE;
static boolean s_offmesh_links = TRUE;
static unsigned int s_map_crc = 0;
static unsigned int s_forge_crc = 0;
static short s_bsp_index = 0;
static struct recast_debug_path_entry s_debug_paths[RECAST_HALO_DEBUG_MAX_PATHS];
static struct recast_debug_cover_entry s_debug_cover[RECAST_HALO_DEBUG_MAX_COVER];
static int s_debug_cover_cursor = 0;
static struct recast_tracked_obj_entry s_tracked_objects[RECAST_HALO_MAX_TRACKED_OBJS];
static int s_tracked_count = 0;
static struct recast_actor_stuck_state s_stuck_state[HALO_PORT_MAXIMUM_ACTORS];
static long s_follow_sprint_until[HALO_PORT_MAXIMUM_ACTORS];
static unsigned short s_follow_sprint_id[HALO_PORT_MAXIMUM_ACTORS];
static long s_teleport_cooldown[HALO_PORT_MAXIMUM_ACTORS];
static unsigned short s_teleport_cooldown_id[HALO_PORT_MAXIMUM_ACTORS];

static unsigned int crc32_update(unsigned int crc, void const *data, size_t len)
{
	unsigned char const *p = (unsigned char const *)data;
	size_t i;
	int bit;

	crc = ~crc;
	for (i = 0; i < len; i++)
	{
		crc ^= (unsigned int)p[i];
		for (bit = 0; bit < 8; bit++)
		{
			if (crc & 1u)
				crc = (crc >> 1) ^ 0xEDB88320u;
			else
				crc >>= 1;
		}
	}
	return ~crc;
}

static void recast_halo_read_settings(boolean *out_enabled)
{
	int enabled = config_boolean("ai.recast.enabled");
	s_enabled = enabled ? TRUE : FALSE;
	s_use_vehicle_mesh = config_boolean("ai.recast.vehicle_mesh") ? TRUE : FALSE;
	s_use_cache = config_boolean("ai.recast.cache") ? TRUE : FALSE;
	s_smart_follow = config_boolean("ai.recast.smart_follow") ? TRUE : FALSE;
	s_cliff_guard = config_boolean("ai.recast.cliff_guard") ? TRUE : FALSE;
	s_offmesh_links = config_boolean("ai.recast.offmesh_links") ? TRUE : FALSE;
	if (!s_debug_draw_override)
		s_debug_draw_override = config_boolean("ai.recast.debug_draw") ? TRUE : FALSE;
	if (out_enabled)
		*out_enabled = s_enabled;
}

static void debug_sidecar_clear(void)
{
	memset(s_debug_paths, 0, sizeof(s_debug_paths));
	memset(s_debug_cover, 0, sizeof(s_debug_cover));
	s_debug_cover_cursor = 0;
	memset(s_tracked_objects, 0, sizeof(s_tracked_objects));
	s_tracked_count = 0;
	memset(s_stuck_state, 0, sizeof(s_stuck_state));
	memset(s_follow_sprint_until, 0, sizeof(s_follow_sprint_until));
	memset(s_follow_sprint_id, 0, sizeof(s_follow_sprint_id));
	memset(s_teleport_cooldown, 0, sizeof(s_teleport_cooldown));
	memset(s_teleport_cooldown_id, 0, sizeof(s_teleport_cooldown_id));
}

static void debug_path_record(long key, float const *pts_halo, int count)
{
	long now;
	int i, slot_idx = -1, oldest_idx = 0;
	long oldest_expire = 0x7FFFFFFFL;
	struct recast_debug_path_entry *entry;
	int copy_count;

	if (!s_debug_draw_override || !pts_halo || count <= 0)
		return;
	now = game_time_get();
	for (i = 0; i < RECAST_HALO_DEBUG_MAX_PATHS; i++)
	{
		if (s_debug_paths[i].point_count > 0 && s_debug_paths[i].key == key)
		{
			slot_idx = i;
			break;
		}
		if (s_debug_paths[i].point_count <= 0 || now > s_debug_paths[i].expire_time)
		{
			if (slot_idx < 0)
				slot_idx = i;
		}
		else if (s_debug_paths[i].expire_time < oldest_expire)
		{
			oldest_expire = s_debug_paths[i].expire_time;
			oldest_idx = i;
		}
	}
	if (slot_idx < 0)
		slot_idx = oldest_idx;
	entry = &s_debug_paths[slot_idx];
	entry->key = key;
	entry->expire_time = now + 60;
	copy_count = count > RECAST_HALO_DEBUG_MAX_PATH_PTS ? RECAST_HALO_DEBUG_MAX_PATH_PTS : count;
	entry->point_count = (short)copy_count;
	for (i = 0; i < copy_count; i++)
	{
		entry->points[i].x = pts_halo[i * 3 + 0];
		entry->points[i].y = pts_halo[i * 3 + 1];
		entry->points[i].z = pts_halo[i * 3 + 2];
	}
}

static void debug_cover_record(real_point3d const *pt, int score)
{
	long now;
	int i;

	if (!s_debug_draw_override || !pt || score < 1)
		return;
	now = game_time_get();
	for (i = 0; i < RECAST_HALO_DEBUG_MAX_COVER; i++)
	{
		if (s_debug_cover[i].score > 0 && now <= s_debug_cover[i].expire_time)
		{
			real dx = s_debug_cover[i].point.x - pt->x;
			real dy = s_debug_cover[i].point.y - pt->y;
			real dz = s_debug_cover[i].point.z - pt->z;
			if (dx * dx + dy * dy + dz * dz < (0.8f * 0.8f))
			{
				s_debug_cover[i].point = *pt;
				s_debug_cover[i].score = score;
				s_debug_cover[i].expire_time = now + 90;
				return;
			}
		}
	}
	i = s_debug_cover_cursor;
	s_debug_cover_cursor = (s_debug_cover_cursor + 1) % RECAST_HALO_DEBUG_MAX_COVER;
	s_debug_cover[i].point = *pt;
	s_debug_cover[i].score = score;
	s_debug_cover[i].expire_time = now + 90;
}

static boolean recast_halo_host_allowed(void)
{
	struct scenario *scen;

	if (network_game_distributed_client() ||
		game_connection() == _game_connection_film_playback)
	{
		return FALSE;
	}
	scen = global_scenario_get();
	if (!scen || scen->type == _scenario_type_main_menu)
		return FALSE;
	if (!global_structure_bsp_get())
		return FALSE;
	return TRUE;
}

static void build_cache_path(int mesh_kind, char *out_path, size_t out_size)
{
	char folder[1024];
	char dir[1024];

	out_path[0] = 0;
	config_folder(folder, sizeof(folder));
	snprintf(dir, sizeof(dir), "%sFaber_data", folder);
	posix_make_directory(dir);
	snprintf(dir, sizeof(dir), "%sFaber_data/navcache", folder);
	posix_make_directory(dir);

	snprintf(out_path, out_size, "%sFaber_data/navcache/nav_%08x_%d_%08x_%s.bin",
		folder,
		s_map_crc,
		(int)s_bsp_index,
		s_forge_crc,
		mesh_kind == RECAST_MESH_VEHICLE ? "veh" : "inf");
}

static void save_cache_files(void)
{
	char path[1024];

	if (!s_ctx || !s_use_cache)
		return;
	if (recast_nav_is_ready(s_ctx, RECAST_MESH_INFANTRY))
	{
		build_cache_path(RECAST_MESH_INFANTRY, path, sizeof(path));
		recast_nav_save_binary(s_ctx, RECAST_MESH_INFANTRY, path, s_map_crc, s_forge_crc);
	}
	if (s_use_vehicle_mesh && recast_nav_is_ready(s_ctx, RECAST_MESH_VEHICLE))
	{
		build_cache_path(RECAST_MESH_VEHICLE, path, sizeof(path));
		recast_nav_save_binary(s_ctx, RECAST_MESH_VEHICLE, path, s_map_crc, s_forge_crc);
	}
}

/* Unified triangle extractor for BOTH global Structure BSP and scenery/machine
collision models (both use struct collision_bsp). Handles winding verification
against plane_designator, negative-determinant mirrored matrices, and two-sided
thin ramps/bridges. */
static void extract_collision_bsp_triangles(
	struct recast_nav_context *ctx,
	struct collision_bsp const *cbsp,
	real_matrix4x3 const *matrix,
	unsigned char area,
	byte const *breakable_flags,
	boolean check_broken,
	real *io_aabb_min,
	real *io_aabb_max)
{
	boolean flipped_matrix = FALSE;
	long surface_index;

	if (!cbsp || cbsp->surfaces.count <= 0 || cbsp->edges.count <= 0 || cbsp->vertices.count <= 0)
		return;

	if (matrix)
	{
		real_vector3d cross_fl;
		real det;

		cross_product3d(&matrix->forward, &matrix->left, &cross_fl);
		det = dot_product3d(&cross_fl, &matrix->up) * matrix->scale * matrix->scale * matrix->scale;
		if (det < 0.0f)
			flipped_matrix = TRUE;
	}

	for (surface_index = 0; surface_index < cbsp->surfaces.count; surface_index++)
	{
		struct collision_surface const *surface = TAG_BLOCK_GET_ELEMENT(
			&cbsp->surfaces, surface_index, struct collision_surface);
		real_point3d local_pts[MAXIMUM_VERTICES_PER_COLLISION_SURFACE];
		float world_pts[MAXIMUM_VERTICES_PER_COLLISION_SURFACE][3];
		long first_edge_index;
		long edge_index;
		short point_count = 0;
		boolean two_sided;
		boolean have_plane = FALSE;
		real_plane3d plane;
		long plane_index;
		short i;

		if (check_broken && breakable_flags &&
			TEST_FLAG(surface->flags, RECAST_COLLISION_SURFACE_BREAKABLE_BIT))
		{
			byte bidx = surface->breakable_surface_index;
			if (bidx < MAXIMUM_BREAKABLE_SURFACES_PER_MAP &&
				((breakable_flags[bidx >> 3] >> (bidx & 7)) & 1))
			{
				continue;
			}
		}

		first_edge_index = surface->first_edge_index;
		edge_index = first_edge_index;
		if (edge_index < 0 || edge_index >= cbsp->edges.count)
			continue;

		do
		{
			struct collision_edge const *edge = TAG_BLOCK_GET_ELEMENT(
				&cbsp->edges, edge_index, struct collision_edge);
			boolean const reverse = (edge->surface_indices[1] == surface_index);
			long v_index = edge->vertex_indices[reverse ? 1 : 0];
			struct collision_vertex const *vertex;

			if (v_index < 0 || v_index >= cbsp->vertices.count)
			{
				point_count = 0;
				break;
			}
			vertex = TAG_BLOCK_GET_ELEMENT(&cbsp->vertices, v_index, struct collision_vertex);
			local_pts[point_count++] = vertex->point;
			edge_index = edge->edge_indices[reverse ? 1 : 0];
		}
		while (point_count < MAXIMUM_VERTICES_PER_COLLISION_SURFACE &&
			edge_index != first_edge_index &&
			edge_index >= 0 &&
			edge_index < cbsp->edges.count);

		if (point_count < 3)
			continue;

		plane_index = surface->plane_designator & LONG_MAX;
		if (plane_index >= 0 && plane_index < cbsp->bsp3d.planes.count)
		{
			bsp3d_get_plane_from_designator(&cbsp->bsp3d, surface->plane_designator, &plane);
			have_plane = TRUE;
		}

		for (i = 0; i < point_count; i++)
		{
			real_point3d wp;
			if (matrix)
				matrix4x3_transform_point(matrix, &local_pts[i], &wp);
			else
				wp = local_pts[i];
			world_pts[i][0] = wp.x;
			world_pts[i][1] = wp.y;
			world_pts[i][2] = wp.z;
			if (io_aabb_min && io_aabb_max)
			{
				if (wp.x < io_aabb_min[0]) io_aabb_min[0] = wp.x;
				if (wp.y < io_aabb_min[1]) io_aabb_min[1] = wp.y;
				if (wp.z < io_aabb_min[2]) io_aabb_min[2] = wp.z;
				if (wp.x > io_aabb_max[0]) io_aabb_max[0] = wp.x;
				if (wp.y > io_aabb_max[1]) io_aabb_max[1] = wp.y;
				if (wp.z > io_aabb_max[2]) io_aabb_max[2] = wp.z;
			}
		}

		if (!ctx)
			continue;

		two_sided = TEST_FLAG(surface->flags, RECAST_COLLISION_SURFACE_TWO_SIDED_BIT) ? TRUE : FALSE;

		for (i = 1; i < point_count - 1; i++)
		{
			boolean swap_winding = FALSE;

			if (have_plane)
			{
				real_vector3d e1, e2, tri_n;
				vector_from_points3d(&local_pts[0], &local_pts[i], &e1);
				vector_from_points3d(&local_pts[0], &local_pts[i + 1], &e2);
				cross_product3d(&e1, &e2, &tri_n);
				if (dot_product3d(&tri_n, &plane.n) < 0.0f)
					swap_winding = !swap_winding;
			}
			if (flipped_matrix)
				swap_winding = !swap_winding;

			if (swap_winding)
				recast_nav_add_triangle_halo(ctx, world_pts[0], world_pts[i + 1], world_pts[i], area);
			else
				recast_nav_add_triangle_halo(ctx, world_pts[0], world_pts[i], world_pts[i + 1], area);

			if (two_sided)
			{
				if (swap_winding)
					recast_nav_add_triangle_halo(ctx, world_pts[0], world_pts[i], world_pts[i + 1], area);
				else
					recast_nav_add_triangle_halo(ctx, world_pts[0], world_pts[i + 1], world_pts[i], area);
			}
		}
	}
}

static unsigned int compute_scene_hashes(unsigned int *out_map_crc, unsigned int *out_forge_crc)
{
	char const *raw_map = main_get_map_name();
	char const *map_name = raw_map ? raw_map : "";
	struct object_iterator iter;
	struct object_datum *obj;
	unsigned int map_crc = 0u;
	unsigned int forge_crc = 0u;
	int bsp_idx = (int)global_structure_bsp_index_get();

	map_crc = crc32_update(map_crc, map_name, strlen(map_name));
	map_crc = crc32_update(map_crc, &bsp_idx, sizeof(bsp_idx));

	object_iterator_new(&iter, _object_mask_scenery | _object_mask_machine, 0);
	while ((obj = (struct object_datum *)object_iterator_next(&iter)) != NULL)
	{
		struct object_definition const *odef;
		if (TEST_FLAG(obj->object.flags, _object_invisible_bit) ||
			TEST_FLAG(obj->object.flags, _object_outside_of_map_bit))
			continue;
		odef = object_definition_get(obj->definition_index);
		if (!odef || TEST_FLAG(odef->object.flags, _object_not_pathfinding_obstacle_bit))
			continue;
		if (obj->object.type == _object_type_machine &&
			TEST_FLAG(((struct machine_definition const *)odef)->machine.flags, _machine_is_not_pathfinding_obstacle_when_open_bit))
			continue;
		if (odef->object.collision_model.index == NONE)
			continue;
		forge_crc = crc32_update(forge_crc, &obj->definition_index, sizeof(obj->definition_index));
		forge_crc = crc32_update(forge_crc, &obj->object.position, sizeof(obj->object.position));
		forge_crc = crc32_update(forge_crc, &obj->object.forward, sizeof(obj->object.forward));
		forge_crc = crc32_update(forge_crc, &obj->object.up, sizeof(obj->object.up));
		forge_crc = crc32_update(forge_crc, &obj->object.scale, sizeof(obj->object.scale));
	}
	{
		unsigned char offmesh_flag = s_offmesh_links ? 1u : 0u;
		forge_crc = crc32_update(forge_crc, &offmesh_flag, sizeof(offmesh_flag));
		if (s_offmesh_links)
		{
			struct scenario const *scen = global_scenario_get();
			if (scen && scen->netgame_flags.count > 0)
			{
				long fi;
				for (fi = 0; fi < scen->netgame_flags.count; fi++)
				{
					struct scenario_netgame_flag const *fl =
						TAG_BLOCK_GET_ELEMENT(&scen->netgame_flags, fi, struct scenario_netgame_flag);
					if (fl && (fl->type == _netgame_flag_teleporter_source || fl->type == _netgame_flag_teleporter_target))
					{
						forge_crc = crc32_update(forge_crc, &fl->type, sizeof(fl->type));
						forge_crc = crc32_update(forge_crc, &fl->team_index, sizeof(fl->team_index));
						forge_crc = crc32_update(forge_crc, &fl->position, sizeof(fl->position));
					}
				}
			}
		}
	}

	*out_map_crc = map_crc;
	*out_forge_crc = forge_crc;
	return forge_crc;
}

static void extract_static_bsp_geometry(void)
{
	struct structure_bsp const *structure = global_structure_bsp_get();
	byte const *breakable_flags = breakable_surface_flags_get();

	if (!s_ctx)
		return;
	if (structure && structure->collision_bsp.count > 0)
	{
		struct collision_bsp const *bsp = TAG_BLOCK_GET_ELEMENT(
			&structure->collision_bsp, 0, struct collision_bsp);
		extract_collision_bsp_triangles(
			s_ctx, bsp, NULL, RECAST_AREA_STATIC_BSP, breakable_flags, TRUE, NULL, NULL);
	}
	recast_nav_mark_static_end(s_ctx);
	s_static_extracted = TRUE;
}

static void extract_dynamic_forge_geometry(boolean emit_triangles)
{
	struct object_iterator iter;
	struct object_datum *obj;
	struct recast_nav_context *tri_ctx = emit_triangles ? s_ctx : NULL;

	s_tracked_count = 0;
	object_iterator_new(&iter, _object_mask_scenery | _object_mask_machine, 0);
	while ((obj = (struct object_datum *)object_iterator_next(&iter)) != NULL)
	{
		struct object_definition const *odef;
		struct collision_model_instance inst;
		short node_idx;
		real bmin[3], bmax[3];
		boolean have_bounds = FALSE;

		if (TEST_FLAG(obj->object.flags, _object_invisible_bit) ||
			TEST_FLAG(obj->object.flags, _object_outside_of_map_bit))
			continue;
		odef = object_definition_get(obj->definition_index);
		if (!odef || TEST_FLAG(odef->object.flags, _object_not_pathfinding_obstacle_bit))
			continue;
		if (odef->object.type == _object_type_machine)
		{
			struct machine_definition const *mdef = machine_definition_get(obj->definition_index);
			if (mdef && TEST_FLAG(mdef->machine.flags, _machine_is_not_pathfinding_obstacle_when_open_bit))
				continue;
		}
		if (!collision_model_instance_new(&inst, iter.index))
			continue;

		bmin[0] = bmin[1] = bmin[2] = 1e30f;
		bmax[0] = bmax[1] = bmax[2] = -1e30f;

		for (node_idx = 0; node_idx < inst.node_count; node_idx++)
		{
			struct collision_node const *node = TAG_BLOCK_GET_ELEMENT(
				&inst.model->nodes, node_idx, struct collision_node);
			short perm;
			struct collision_bsp const *cbsp;

			if (!node || node->region_index < 0 || node->region_index >= MAXIMUM_REGIONS_PER_MODEL)
				continue;
			perm = inst.region_permutation_indices[node->region_index];
			if (perm == NONE || node->bsps.count <= 0)
				continue;
			perm = (short)PIN(perm, 0, node->bsps.count - 1);
			cbsp = TAG_BLOCK_GET_ELEMENT(&node->bsps, perm, struct collision_bsp);
			extract_collision_bsp_triangles(
				tri_ctx, cbsp, &inst.matrices[node_idx], RECAST_AREA_FORGE_SCENERY,
				NULL, FALSE, bmin, bmax);
			have_bounds = TRUE;
		}

		if (have_bounds && bmin[0] <= bmax[0] && s_tracked_count < RECAST_HALO_MAX_TRACKED_OBJS)
		{
			struct recast_tracked_obj_entry *tr = &s_tracked_objects[s_tracked_count++];
			tr->object_index = iter.index;
			tr->definition_index = obj->definition_index;
			tr->position = obj->object.position;
			tr->forward = obj->object.forward;
			tr->up = obj->object.up;
			tr->scale = obj->object.scale;
			tr->aabb_min[0] = bmin[0]; tr->aabb_min[1] = bmin[1]; tr->aabb_min[2] = bmin[2];
			tr->aabb_max[0] = bmax[0]; tr->aabb_max[1] = bmax[1]; tr->aabb_max[2] = bmax[2];
			tr->seen = 1;
		}
	}
}

static void extract_teleporter_offmesh_links(void)
{
	struct scenario *scen = global_scenario_get();
	long i, j;

	if (!s_ctx || !s_offmesh_links)
		return;
	recast_nav_clear_offmesh_links(s_ctx);
	if (!scen || scen->netgame_flags.count <= 0)
		return;

	for (i = 0; i < scen->netgame_flags.count; i++)
	{
		struct scenario_netgame_flag const *src = TAG_BLOCK_GET_ELEMENT(
			&scen->netgame_flags, i, struct scenario_netgame_flag);
		real_point3d dst_pos;
		boolean found_dst = FALSE;

		if (!src || src->type != _netgame_flag_teleporter_source)
			continue;
		for (j = 0; j < scen->netgame_flags.count; j++)
		{
			struct scenario_netgame_flag const *dst = TAG_BLOCK_GET_ELEMENT(
				&scen->netgame_flags, j, struct scenario_netgame_flag);
			if (dst && dst->type == _netgame_flag_teleporter_target &&
				dst->team_index == src->team_index)
			{
				dst_pos = dst->position;
				found_dst = TRUE;
				break;
			}
		}
		if (found_dst)
		{
			float h_src[3], h_dst[3];
			h_src[0] = src->position.x; h_src[1] = src->position.y; h_src[2] = src->position.z;
			h_dst[0] = dst_pos.x;       h_dst[1] = dst_pos.y;       h_dst[2] = dst_pos.z;
			recast_nav_add_offmesh_link_halo(
				s_ctx, h_src, h_dst, 0.75f, 0, RECAST_OFFMESH_TELEPORTER);
		}
	}
}

static boolean start_build_or_load(boolean immediate)
{
	if (!recast_halo_host_allowed())
		return FALSE;

	if (!s_ctx)
	{
		s_ctx = recast_nav_create();
		if (!s_ctx)
			return FALSE;
	}
	else
	{
		recast_nav_clear(s_ctx);
	}

	s_baking = FALSE;
	s_dirty_rebaking = FALSE;
	s_built = FALSE;
	s_static_extracted = FALSE;
	s_forge_dirty_hint = FALSE;
	s_last_forge_scan_time = game_time_get();
	s_bsp_index = global_structure_bsp_index_get();
	compute_scene_hashes(&s_map_crc, &s_forge_crc);

	if (s_use_cache)
	{
		char inf_path[1024];
		char veh_path[1024];
		int inf_ok;
		int veh_ok = 1;

		build_cache_path(RECAST_MESH_INFANTRY, inf_path, sizeof(inf_path));
		inf_ok = recast_nav_load_binary(s_ctx, RECAST_MESH_INFANTRY, inf_path, s_map_crc, s_forge_crc);
		if (inf_ok && s_use_vehicle_mesh)
		{
			build_cache_path(RECAST_MESH_VEHICLE, veh_path, sizeof(veh_path));
			veh_ok = recast_nav_load_binary(s_ctx, RECAST_MESH_VEHICLE, veh_path, s_map_crc, s_forge_crc);
		}
		if (inf_ok && veh_ok)
		{
			extract_dynamic_forge_geometry(FALSE);
			if (s_offmesh_links)
				extract_teleporter_offmesh_links();
			s_built = TRUE;
			return TRUE;
		}
		recast_nav_clear(s_ctx);
	}

	recast_nav_begin_geometry(s_ctx);
	extract_static_bsp_geometry();
	extract_dynamic_forge_geometry(TRUE);
	if (s_offmesh_links)
		extract_teleporter_offmesh_links();

	if (!recast_nav_build_init(s_ctx, s_use_vehicle_mesh ? 1 : 0))
		return FALSE;

	s_baking = TRUE;
	if (immediate)
	{
		if (recast_nav_build_tiles_step(s_ctx, 0) == 0)
		{
			if (s_offmesh_links)
				recast_nav_generate_dropdown_links(s_ctx, RECAST_MESH_INFANTRY, 0.35f, 1.80f, 48);
			s_baking = FALSE;
			s_built = TRUE;
			save_cache_files();
		}
	}
	return TRUE;
}

static void recast_debug_edge_cb(
	float const p0_halo[3],
	float const p1_halo[3],
	unsigned char area,
	int is_boundary,
	void *user)
{
	real_point3d a, b;
	real_argb_color color;

	(void)user;
	a.x = p0_halo[0];
	a.y = p0_halo[1];
	a.z = p0_halo[2] + 0.03f;
	b.x = p1_halo[0];
	b.y = p1_halo[1];
	b.z = p1_halo[2] + 0.03f;

	color.alpha = 1.0f;
	if (area == RECAST_AREA_OFFMESH)
	{
		color.red = 1.0f;
		color.green = 0.20f;
		color.blue = 0.95f;
	}
	else if (area == RECAST_AREA_FORGE_SCENERY)
	{
		if (is_boundary)
		{
			color.red = 1.0f;
			color.green = 0.82f;
			color.blue = 0.15f;
		}
		else
		{
			color.red = 0.72f;
			color.green = 0.52f;
			color.blue = 0.08f;
		}
	}
	else
	{
		if (is_boundary)
		{
			color.red = 0.0f;
			color.green = 0.95f;
			color.blue = 1.0f;
		}
		else
		{
			color.red = 0.0f;
			color.green = 0.50f;
			color.blue = 0.65f;
		}
	}

	render_debug_line(TRUE, &a, &b, &color);
}

void recast_halo_initialize_for_new_map(void)
{
	boolean enabled = FALSE;

	s_map_initialized = TRUE;
	s_baking = FALSE;
	s_dirty_rebaking = FALSE;
	s_built = FALSE;
	s_static_extracted = FALSE;
	s_forge_dirty_hint = FALSE;
	s_last_forge_scan_time = 0;
	s_last_tick_time = NONE;
	debug_sidecar_clear();
	s_debug_draw_override = config_boolean("ai.recast.debug_draw") ? TRUE : FALSE;
	recast_halo_read_settings(&enabled);

	if ((enabled || s_debug_draw_override) && recast_halo_host_allowed())
		start_build_or_load(FALSE);
}

void recast_halo_dispose_from_old_map(void)
{
	s_map_initialized = FALSE;
	s_baking = FALSE;
	s_dirty_rebaking = FALSE;
	s_built = FALSE;
	s_static_extracted = FALSE;
	s_forge_dirty_hint = FALSE;
	s_last_tick_time = NONE;
	debug_sidecar_clear();
	if (s_ctx)
	{
		recast_nav_destroy(s_ctx);
		s_ctx = NULL;
	}
}

void recast_halo_structure_bsp_loaded(void)
{
	boolean enabled = FALSE;

	if (!s_map_initialized)
		return;
	debug_sidecar_clear();
	recast_halo_read_settings(&enabled);
	if ((enabled || s_debug_draw_override) && recast_halo_host_allowed())
		start_build_or_load(FALSE);
}

static boolean obj_transform_changed(
	struct recast_tracked_obj_entry const *tr,
	struct object_datum const *obj)
{
	if (tr->definition_index != obj->definition_index)
		return TRUE;
	if (ABS(tr->position.x - obj->object.position.x) > 0.05f ||
		ABS(tr->position.y - obj->object.position.y) > 0.05f ||
		ABS(tr->position.z - obj->object.position.z) > 0.05f)
		return TRUE;
	if (ABS(tr->forward.i - obj->object.forward.i) > 0.02f ||
		ABS(tr->forward.j - obj->object.forward.j) > 0.02f ||
		ABS(tr->forward.k - obj->object.forward.k) > 0.02f)
		return TRUE;
	if (ABS(tr->up.i - obj->object.up.i) > 0.02f ||
		ABS(tr->up.j - obj->object.up.j) > 0.02f ||
		ABS(tr->up.k - obj->object.up.k) > 0.02f)
		return TRUE;
	if (ABS(tr->scale - obj->object.scale) > 0.01f)
		return TRUE;
	return FALSE;
}

static void scan_and_queue_forge_dirty_tiles(long now)
{
	struct object_iterator iter;
	struct object_datum *obj;
	float dirty_mins[RECAST_HALO_MAX_DIRTY_BOXES][3];
	float dirty_maxs[RECAST_HALO_MAX_DIRTY_BOXES][3];
	int dirty_count = 0;
	int i;
	boolean need_full_rebuild = FALSE;

	s_last_forge_scan_time = now;
	s_forge_dirty_hint = FALSE;

	for (i = 0; i < s_tracked_count; i++)
		s_tracked_objects[i].seen = 0;

	object_iterator_new(&iter, _object_mask_scenery | _object_mask_machine, 0);
	while ((obj = (struct object_datum *)object_iterator_next(&iter)) != NULL)
	{
		struct object_definition const *odef;
		int match_idx = -1;
		float rad;

		if (TEST_FLAG(obj->object.flags, _object_invisible_bit) ||
			TEST_FLAG(obj->object.flags, _object_outside_of_map_bit))
			continue;
		odef = object_definition_get(obj->definition_index);
		if (!odef || TEST_FLAG(odef->object.flags, _object_not_pathfinding_obstacle_bit))
			continue;
		if (odef->object.type == _object_type_machine)
		{
			struct machine_definition const *mdef = machine_definition_get(obj->definition_index);
			if (mdef && TEST_FLAG(mdef->machine.flags, _machine_is_not_pathfinding_obstacle_when_open_bit))
				continue;
		}
		if (odef->object.collision_model.index == NONE)
			continue;

		for (i = 0; i < s_tracked_count; i++)
		{
			if (s_tracked_objects[i].object_index == iter.index)
			{
				match_idx = i;
				break;
			}
		}

		rad = obj->object.bounding_sphere_radius > 0.5f ? obj->object.bounding_sphere_radius + 0.5f : 2.5f;
		if (match_idx >= 0)
		{
			s_tracked_objects[match_idx].seen = 1;
			if (obj_transform_changed(&s_tracked_objects[match_idx], obj))
			{
				float pt_h[3];
				pt_h[0] = obj->object.position.x;
				pt_h[1] = obj->object.position.y;
				pt_h[2] = obj->object.position.z;
				if (!recast_nav_point_in_bounds_halo(s_ctx, pt_h))
				{
					need_full_rebuild = TRUE;
					break;
				}
				if (dirty_count < RECAST_HALO_MAX_DIRTY_BOXES)
				{
					dirty_mins[dirty_count][0] = s_tracked_objects[match_idx].aabb_min[0] - 0.5f;
					dirty_mins[dirty_count][1] = s_tracked_objects[match_idx].aabb_min[1] - 0.5f;
					dirty_mins[dirty_count][2] = s_tracked_objects[match_idx].aabb_min[2] - 0.5f;
					dirty_maxs[dirty_count][0] = s_tracked_objects[match_idx].aabb_max[0] + 0.5f;
					dirty_maxs[dirty_count][1] = s_tracked_objects[match_idx].aabb_max[1] + 0.5f;
					dirty_maxs[dirty_count][2] = s_tracked_objects[match_idx].aabb_max[2] + 0.5f;
					dirty_count++;
				}
				else
				{
					need_full_rebuild = TRUE;
					break;
				}
				if (dirty_count < RECAST_HALO_MAX_DIRTY_BOXES)
				{
					dirty_mins[dirty_count][0] = obj->object.position.x - rad;
					dirty_mins[dirty_count][1] = obj->object.position.y - rad;
					dirty_mins[dirty_count][2] = obj->object.position.z - rad;
					dirty_maxs[dirty_count][0] = obj->object.position.x + rad;
					dirty_maxs[dirty_count][1] = obj->object.position.y + rad;
					dirty_maxs[dirty_count][2] = obj->object.position.z + rad;
					dirty_count++;
				}
				else
				{
					need_full_rebuild = TRUE;
					break;
				}
			}
		}
		else
		{
			float pt_h[3];
			pt_h[0] = obj->object.position.x;
			pt_h[1] = obj->object.position.y;
			pt_h[2] = obj->object.position.z;
			if (!recast_nav_point_in_bounds_halo(s_ctx, pt_h))
			{
				need_full_rebuild = TRUE;
				break;
			}
			if (dirty_count < RECAST_HALO_MAX_DIRTY_BOXES)
			{
				dirty_mins[dirty_count][0] = obj->object.position.x - rad;
				dirty_mins[dirty_count][1] = obj->object.position.y - rad;
				dirty_mins[dirty_count][2] = obj->object.position.z - rad;
				dirty_maxs[dirty_count][0] = obj->object.position.x + rad;
				dirty_maxs[dirty_count][1] = obj->object.position.y + rad;
				dirty_maxs[dirty_count][2] = obj->object.position.z + rad;
				dirty_count++;
			}
			else
			{
				need_full_rebuild = TRUE;
				break;
			}
		}
	}

	if (!need_full_rebuild)
	{
		for (i = 0; i < s_tracked_count; i++)
		{
			if (!s_tracked_objects[i].seen)
			{
				if (dirty_count < RECAST_HALO_MAX_DIRTY_BOXES)
				{
					dirty_mins[dirty_count][0] = s_tracked_objects[i].aabb_min[0] - 0.5f;
					dirty_mins[dirty_count][1] = s_tracked_objects[i].aabb_min[1] - 0.5f;
					dirty_mins[dirty_count][2] = s_tracked_objects[i].aabb_min[2] - 0.5f;
					dirty_maxs[dirty_count][0] = s_tracked_objects[i].aabb_max[0] + 0.5f;
					dirty_maxs[dirty_count][1] = s_tracked_objects[i].aabb_max[1] + 0.5f;
					dirty_maxs[dirty_count][2] = s_tracked_objects[i].aabb_max[2] + 0.5f;
					dirty_count++;
				}
				else
				{
					need_full_rebuild = TRUE;
					break;
				}
			}
		}
	}

	if (need_full_rebuild)
	{
		boolean saved_cache = s_use_cache;
		s_use_cache = FALSE;
		start_build_or_load(FALSE);
		s_use_cache = saved_cache;
		return;
	}

	if (dirty_count <= 0)
		return;

	if (!s_static_extracted)
	{
		recast_nav_begin_geometry(s_ctx);
		extract_static_bsp_geometry();
	}
	recast_nav_reset_dynamic_geometry(s_ctx);
	extract_dynamic_forge_geometry(TRUE);
	recast_nav_clear_offmesh_links(s_ctx);
	if (s_offmesh_links)
		extract_teleporter_offmesh_links();

	recast_nav_rebuild_tile_index_keep_dirty(s_ctx);
	for (i = 0; i < dirty_count; i++)
		recast_nav_mark_dirty_bounds_halo(s_ctx, dirty_mins[i], dirty_maxs[i]);
	s_dirty_rebaking = TRUE;
}

static void update_ai_teleporters(long now)
{
	struct scenario *scen = global_scenario_get();
	short abs_idx;

	if (!s_offmesh_links || !recast_halo_is_ready(RECAST_MESH_INFANTRY))
		return;
	if (!scen || scen->netgame_flags.count <= 0 || !actor_data || !actor_data->valid)
		return;

	for (abs_idx = 0; abs_idx < actor_data->count && abs_idx < HALO_PORT_MAXIMUM_ACTORS; abs_idx++)
	{
		struct actor_datum *actor = (struct actor_datum *)((byte *)actor_data->data + actor_data->size * abs_idx);
		struct unit_datum *unit;
		long src_idx = NONE;
		long dst_idx = NONE;
		struct scenario_netgame_flag const *src_flag;
		struct scenario_netgame_flag const *dst_flag;
		long actor_index;

		if (!actor->identifier || actor->state.flying || actor->input.vehicle_index != NONE ||
			!actor->control.moving ||
			(s_teleport_cooldown_id[abs_idx] == (unsigned short)actor->identifier && now < s_teleport_cooldown[abs_idx]))
			continue;
		unit = (struct unit_datum *)object_try_and_get_and_verify_type(actor->meta.unit_index, _object_mask_unit);
		if (!unit || unit->object.body_vitality <= 0.0f)
			continue;

		find_netgame_flags(
			&unit->object.position, 0.70f, 0.0f, _netgame_flag_teleporter_source, NONE, 1, &src_idx);
		if (src_idx == NONE)
			continue;
		src_flag = TAG_BLOCK_GET_ELEMENT(&scen->netgame_flags, src_idx, struct scenario_netgame_flag);
		if (!src_flag)
			continue;

		find_netgame_flags(
			NULL, 0.0f, 0.0f, _netgame_flag_teleporter_target, src_flag->team_index, 1, &dst_idx);
		if (dst_idx == NONE)
			continue;
		dst_flag = TAG_BLOCK_GET_ELEMENT(&scen->netgame_flags, dst_idx, struct scenario_netgame_flag);
		if (!dst_flag)
			continue;

		unit->object.translational_velocity.i = 0.0f;
		unit->object.translational_velocity.j = 0.0f;
		unit->object.translational_velocity.k = 0.0f;
		object_set_position(actor->meta.unit_index, &dst_flag->position, NULL, NULL);
		actor->input.position.body_position = dst_flag->position;
		actor->input.pathfinding_surface_index = NONE;
		s_teleport_cooldown[abs_idx] = now + 60;
		s_teleport_cooldown_id[abs_idx] = (unsigned short)actor->identifier;
		actor_index = (long)(((unsigned long)(unsigned short)actor->identifier << 16) |
			(unsigned long)(unsigned short)abs_idx);
		actor_path_refresh(actor_index, FALSE, NULL);
	}
}

void recast_halo_game_tick(void)
{
	long now;

	if (!s_map_initialized || !s_ctx || (!s_enabled && !s_debug_draw_override) || !recast_halo_host_allowed())
		return;

	now = game_time_get();
	/* Reset tick-based timers if game clock jumped backward after a checkpoint revert */
	if (s_last_tick_time != NONE && now < s_last_tick_time)
	{
		memset(s_stuck_state, 0, sizeof(s_stuck_state));
		memset(s_follow_sprint_until, 0, sizeof(s_follow_sprint_until));
		memset(s_follow_sprint_id, 0, sizeof(s_follow_sprint_id));
		memset(s_teleport_cooldown, 0, sizeof(s_teleport_cooldown));
		memset(s_teleport_cooldown_id, 0, sizeof(s_teleport_cooldown_id));
		memset(s_debug_paths, 0, sizeof(s_debug_paths));
		memset(s_debug_cover, 0, sizeof(s_debug_cover));
		s_last_forge_scan_time = now;
		s_forge_dirty_hint = TRUE;
	}
	s_last_tick_time = now;

	if (s_baking)
	{
		if (recast_nav_build_tiles_step(s_ctx, RECAST_HALO_TILES_PER_TICK) == 0)
		{
			if (s_offmesh_links)
				recast_nav_generate_dropdown_links(s_ctx, RECAST_MESH_INFANTRY, 0.35f, 1.80f, 48);
			s_baking = FALSE;
			s_built = TRUE;
			save_cache_files();
		}
		return;
	}

	if (s_dirty_rebaking)
	{
		if (recast_nav_step_dirty_tiles(s_ctx, RECAST_HALO_DIRTY_TILES_PER_TICK) == 0)
		{
			if (s_offmesh_links)
				recast_nav_generate_dropdown_links(s_ctx, RECAST_MESH_INFANTRY, 0.35f, 1.80f, 48);
			s_dirty_rebaking = FALSE;
			compute_scene_hashes(&s_map_crc, &s_forge_crc);
			save_cache_files();
		}
		return;
	}

	if (s_built && (s_forge_dirty_hint || (now - s_last_forge_scan_time) >= 10))
		scan_and_queue_forge_dirty_tiles(now);

	if (s_built && s_enabled)
		update_ai_teleporters(now);
}

void recast_halo_render_debug(void)
{
	float cam_pos[3];
	long now;
	int i, j;

	if (!s_debug_draw_override || !s_map_initialized || !recast_halo_host_allowed())
		return;

	if (!s_ctx && !s_baking)
		start_build_or_load(TRUE);
	if (!s_ctx)
		return;

	cam_pos[0] = render.camera.position.x;
	cam_pos[1] = render.camera.position.y;
	cam_pos[2] = render.camera.position.z;
	recast_nav_iterate_debug_edges_halo(
		s_ctx,
		RECAST_MESH_INFANTRY,
		cam_pos,
		32.0f,
		RECAST_HALO_DEBUG_MAX_EDGES,
		recast_debug_edge_cb,
		NULL);

	now = game_time_get();

	/* Active Detour actor/vehicle paths (Green) */
	for (i = 0; i < RECAST_HALO_DEBUG_MAX_PATHS; i++)
	{
		struct recast_debug_path_entry const *entry = &s_debug_paths[i];
		real_argb_color green;

		if (entry->point_count < 2 || now > entry->expire_time)
			continue;
		green.alpha = 1.0f;
		green.red = 0.15f;
		green.green = 1.0f;
		green.blue = 0.25f;
		for (j = 0; j + 1 < entry->point_count; j++)
		{
			real_point3d a = entry->points[j];
			real_point3d b = entry->points[j + 1];
			a.z += 0.12f;
			b.z += 0.12f;
			render_debug_line(TRUE, &a, &b, &green);
		}
	}

	/* Synthetic Forge cover points (Orange) */
	for (i = 0; i < RECAST_HALO_DEBUG_MAX_COVER; i++)
	{
		struct recast_debug_cover_entry const *cov = &s_debug_cover[i];
		real_argb_color orange;
		real_point3d top, a, b;

		if (cov->score <= 0 || now > cov->expire_time)
			continue;
		orange.alpha = 1.0f;
		if (cov->score >= 2)
		{
			orange.red = 1.0f;
			orange.green = 0.55f;
			orange.blue = 0.05f;
		}
		else
		{
			orange.red = 0.90f;
			orange.green = 0.38f;
			orange.blue = 0.02f;
		}
		top = cov->point;
		top.z += (cov->score >= 2) ? 1.2f : 0.6f;
		render_debug_line(TRUE, &cov->point, &top, &orange);

		a = top;
		b = top;
		a.x -= 0.22f;
		b.x += 0.22f;
		render_debug_line(TRUE, &a, &b, &orange);

		a = top;
		b = top;
		a.y -= 0.22f;
		b.y += 0.22f;
		render_debug_line(TRUE, &a, &b, &orange);
	}
}

void recast_halo_settings_changed(void)
{
	boolean enabled = FALSE;
	boolean cfg_debug = config_boolean("ai.recast.debug_draw") ? TRUE : FALSE;

	s_debug_draw_override = cfg_debug;
	recast_halo_read_settings(&enabled);
	if (s_map_initialized && (enabled || s_debug_draw_override) && !s_ctx && !s_baking)
		start_build_or_load(FALSE);
}

boolean recast_halo_debug_draw_get(void)
{
	return s_debug_draw_override;
}

void recast_halo_debug_draw_set(boolean enabled)
{
	s_debug_draw_override = enabled ? TRUE : FALSE;
	if (s_debug_draw_override && s_map_initialized && !s_ctx && !s_baking)
		start_build_or_load(TRUE);
}

boolean recast_halo_rebuild_now(void)
{
	boolean saved_cache = s_use_cache;
	boolean ok;

	s_use_cache = FALSE;
	ok = start_build_or_load(TRUE);
	s_use_cache = saved_cache;
	if (ok)
		save_cache_files();
	return ok;
}

void recast_halo_rebake_aabb(real_point3d const *bmin, real_point3d const *bmax)
{
	float hmin[3], hmax[3];

	if (!s_ctx || !s_built || !bmin || !bmax)
		return;
	if (!s_static_extracted)
	{
		recast_nav_begin_geometry(s_ctx);
		extract_static_bsp_geometry();
		extract_dynamic_forge_geometry(TRUE);
		if (s_offmesh_links)
			extract_teleporter_offmesh_links();
	}
	hmin[0] = bmin->x; hmin[1] = bmin->y; hmin[2] = bmin->z;
	hmax[0] = bmax->x; hmax[1] = bmax->y; hmax[2] = bmax->z;
	recast_nav_rebake_bounds_halo(s_ctx, hmin, hmax);
}

void recast_halo_get_stats(int mesh_kind, struct recast_nav_stats *out_stats)
{
	if (!out_stats)
		return;
	if (!s_ctx)
	{
		memset(out_stats, 0, sizeof(*out_stats));
		return;
	}
	recast_nav_get_stats(s_ctx, mesh_kind, out_stats);
}

struct recast_nav_context *recast_halo_context_get(void)
{
	return s_ctx;
}

boolean recast_halo_is_ready(int mesh_kind)
{
	if (!s_enabled || !s_map_initialized || !s_ctx || !recast_halo_host_allowed())
		return FALSE;
	if (mesh_kind == RECAST_MESH_VEHICLE && !s_use_vehicle_mesh)
		return FALSE;
	return recast_nav_is_ready(s_ctx, mesh_kind) ? TRUE : FALSE;
}

boolean recast_halo_point_on_mesh(
	real_point3d const *pos,
	real xy_ext,
	real z_ext,
	boolean is_vehicle,
	real_point3d *out_nearest)
{
	int mesh_kind = is_vehicle ? RECAST_MESH_VEHICLE : RECAST_MESH_INFANTRY;
	float p[3], ext[3], out[3];

	if (!pos || !out_nearest || !recast_halo_is_ready(mesh_kind))
		return FALSE;

	p[0] = pos->x;
	p[1] = pos->y;
	p[2] = pos->z;
	ext[0] = xy_ext;
	ext[1] = xy_ext;
	ext[2] = z_ext;
	if (!recast_nav_point_on_mesh_halo(s_ctx, mesh_kind, p, ext, out))
		return FALSE;

	out_nearest->x = out[0];
	out_nearest->y = out[1];
	out_nearest->z = out[2];
	return TRUE;
}

boolean recast_halo_build_path_result(
	long actor_index,
	real_point3d const *start,
	real_point3d const *dest,
	boolean is_vehicle,
	real accept_radius,
	struct path_result *out_path)
{
	int mesh_kind = is_vehicle ? RECAST_MESH_VEHICLE : RECAST_MESH_INFANTRY;
	float h_start[3], h_dest[3];
	float pts[64 * 3];
	int partial = 0;
	int npts;
	int first_idx = 0;
	int rem;
	int step_count;
	int k;
	real_point3d end_pt;
	real residual = 0.0f;

	if (!start || !dest || !out_path || !recast_halo_is_ready(mesh_kind))
		return FALSE;

	h_start[0] = start->x; h_start[1] = start->y; h_start[2] = start->z;
	h_dest[0] = dest->x;   h_dest[1] = dest->y;   h_dest[2] = dest->z;
	npts = recast_nav_find_path_halo(s_ctx, mesh_kind, h_start, h_dest, pts, 64, &partial);
	if (npts <= 0)
		return FALSE;

	end_pt.x = pts[(npts - 1) * 3 + 0];
	end_pt.y = pts[(npts - 1) * 3 + 1];
	end_pt.z = pts[(npts - 1) * 3 + 2];
	if (partial)
	{
		real max_gap = (accept_radius > 0.0f) ? MAX(accept_radius, 0.75f) : 0.75f;
		residual = distance3d(&end_pt, dest);
		if (residual > max_gap)
			return FALSE;
	}

	while (first_idx + 1 < npts)
	{
		real dx = pts[first_idx * 3 + 0] - start->x;
		real dy = pts[first_idx * 3 + 1] - start->y;
		real dz = pts[first_idx * 3 + 2] - start->z;
		if (dx * dx + dy * dy + dz * dz >= (0.10f * 0.10f))
			break;
		first_idx++;
	}

	rem = npts - first_idx;
	step_count = rem > MAXIMUM_SMOOTHED_PATH_STEPS ? MAXIMUM_SMOOTHED_PATH_STEPS : rem;

	memset(out_path, 0, sizeof(*out_path));
	out_path->valid = TRUE;
	out_path->step_index = 0;
	out_path->step_count = (char)step_count;
	out_path->steps_finish_path = (rem <= MAXIMUM_SMOOTHED_PATH_STEPS) ? TRUE : FALSE;

	for (k = 0; k < step_count; k++)
	{
		out_path->steps[k].point.x = pts[(first_idx + k) * 3 + 0];
		out_path->steps[k].point.y = pts[(first_idx + k) * 3 + 1];
		out_path->steps[k].point.z = pts[(first_idx + k) * 3 + 2];
		out_path->steps[k].surface_index = NONE;
	}

	out_path->endpoint.point = end_pt;
	out_path->endpoint.surface_index = NONE;
	out_path->endpoint.target_radius = partial ? residual : 0.0f;

	debug_path_record(actor_index, &pts[first_idx * 3], rem);
	return TRUE;
}

boolean recast_halo_plan_go_waypoint(
	long actor_index,
	real_point3d const *start,
	real_point3d const *goal,
	real_point3d *out_endpoint,
	boolean *out_partial)
{
	float h_start[3], h_goal[3];
	float pts[64 * 3];
	int partial = 0;
	int npts;

	if (!start || !goal || !out_endpoint || !recast_halo_is_ready(RECAST_MESH_INFANTRY))
		return FALSE;

	h_start[0] = start->x; h_start[1] = start->y; h_start[2] = start->z;
	h_goal[0] = goal->x;   h_goal[1] = goal->y;   h_goal[2] = goal->z;
	npts = recast_nav_find_path_halo(s_ctx, RECAST_MESH_INFANTRY, h_start, h_goal, pts, 64, &partial);
	if (npts <= 0)
		return FALSE;

	out_endpoint->x = pts[(npts - 1) * 3 + 0];
	out_endpoint->y = pts[(npts - 1) * 3 + 1];
	out_endpoint->z = pts[(npts - 1) * 3 + 2];
	if (out_partial)
		*out_partial = partial ? TRUE : FALSE;

	debug_path_record(actor_index, pts, npts);
	return TRUE;
}

boolean recast_halo_find_vehicle_waypoint(
	long debug_key,
	real_point3d const *start,
	real_point3d const *goal,
	real_point3d *out_waypoint)
{
	float h_start[3], h_goal[3];
	float pts[32 * 3];
	int partial = 0;
	int npts;
	int chosen;
	int k;

	if (!start || !goal || !out_waypoint || !recast_halo_is_ready(RECAST_MESH_VEHICLE))
		return FALSE;

	h_start[0] = start->x; h_start[1] = start->y; h_start[2] = start->z;
	h_goal[0] = goal->x;   h_goal[1] = goal->y;   h_goal[2] = goal->z;
	npts = recast_nav_find_path_halo(s_ctx, RECAST_MESH_VEHICLE, h_start, h_goal, pts, 32, &partial);
	if (npts <= 0)
		return FALSE;

	chosen = npts - 1;
	for (k = 0; k < npts; k++)
	{
		real dx = pts[k * 3 + 0] - start->x;
		real dy = pts[k * 3 + 1] - start->y;
		if (dx * dx + dy * dy >= (1.5f * 1.5f))
		{
			chosen = k;
			break;
		}
	}

	out_waypoint->x = pts[chosen * 3 + 0];
	out_waypoint->y = pts[chosen * 3 + 1];
	out_waypoint->z = pts[chosen * 3 + 2];
	debug_path_record(debug_key, pts, npts);
	return TRUE;
}

static boolean cover_ray_blocked(real_point3d const *from, real_point3d const *to)
{
	real_vector3d vec;
	struct collision_result collision;

	vec.i = to->x - from->x;
	vec.j = to->y - from->y;
	vec.k = to->z - from->z;
	return collision_test_vector(RECAST_COVER_COLLISION_FLAGS, from, &vec, NONE, &collision) ? TRUE : FALSE;
}

int recast_halo_find_synthetic_cover(
	real_point3d const *center,
	real_point3d const *threat,
	real radius,
	real_point3d *out_points,
	int *out_scores,
	int max_out)
{
	struct recast_cover_candidate cands[48];
	int scores[48];
	int order[48];
	float h_center[3];
	int count;
	int i, j;
	int written;

	if (!center || !threat || !out_points || !out_scores || max_out <= 0)
		return 0;
	if (!recast_halo_is_ready(RECAST_MESH_INFANTRY) || !global_structure_bsp_get() ||
		global_current_collision_user_depth < 1)
		return 0;

	h_center[0] = center->x;
	h_center[1] = center->y;
	h_center[2] = center->z;
	count = recast_nav_sample_cover_candidates_halo(
		s_ctx, RECAST_MESH_INFANTRY, h_center, radius, cands, 48);
	if (count <= 0)
		return 0;

	for (i = 0; i < count; i++)
	{
		real_point3d pos, crouched, standing;
		boolean crouch_blocked, stand_blocked;

		pos.x = cands[i].pos_halo[0];
		pos.y = cands[i].pos_halo[1];
		pos.z = cands[i].pos_halo[2];
		crouched = pos;
		crouched.z += 0.6f;
		standing = pos;
		standing.z += 1.2f;

		crouch_blocked = cover_ray_blocked(threat, &crouched);
		if (!crouch_blocked)
		{
			scores[i] = 0;
		}
		else
		{
			stand_blocked = cover_ray_blocked(threat, &standing);
			scores[i] = stand_blocked ? 1 : 2;
		}
		order[i] = i;
	}

	for (i = 1; i < count; i++)
	{
		int key_idx = order[i];
		int key_score = scores[key_idx];
		int key_forge = (cands[key_idx].area == RECAST_AREA_FORGE_SCENERY) ? 1 : 0;
		float key_wdist = cands[key_idx].wall_dist;
		j = i - 1;
		while (j >= 0)
		{
			int ji = order[j];
			int j_score = scores[ji];
			int j_forge = (cands[ji].area == RECAST_AREA_FORGE_SCENERY) ? 1 : 0;
			if (j_score > key_score)
				break;
			if (j_score == key_score)
			{
				if (j_forge > key_forge)
					break;
				if (j_forge == key_forge && cands[ji].wall_dist <= key_wdist)
					break;
			}
			order[j + 1] = order[j];
			j--;
		}
		order[j + 1] = key_idx;
	}

	written = count < max_out ? count : max_out;
	for (i = 0; i < written; i++)
	{
		int idx = order[i];
		out_points[i].x = cands[idx].pos_halo[0];
		out_points[i].y = cands[idx].pos_halo[1];
		out_points[i].z = cands[idx].pos_halo[2];
		out_scores[i] = scores[idx];
		if (scores[idx] >= 1)
			debug_cover_record(&out_points[i], scores[idx]);
	}
	return written;
}

void recast_halo_notify_forge_dirty(void)
{
	s_forge_dirty_hint = TRUE;
}

boolean recast_halo_smart_follow_enabled(void)
{
	return (s_smart_follow && recast_halo_is_ready(RECAST_MESH_INFANTRY)) ? TRUE : FALSE;
}

boolean recast_halo_cliff_guard_enabled(void)
{
	return (s_cliff_guard && recast_halo_is_ready(RECAST_MESH_INFANTRY)) ? TRUE : FALSE;
}

boolean recast_halo_point_has_walkable_floor(
	real_point3d const *pos,
	boolean is_vehicle,
	real *out_floor_z)
{
	real_point3d from;
	real_vector3d down;
	struct collision_result collision;
	real max_drop;
	real min_nk;

	if (!pos || !global_structure_bsp_get() || global_current_collision_user_depth < 1)
		return FALSE;

	max_drop = is_vehicle ? 1.35f : 1.15f;
	min_nk = is_vehicle ? 0.65f : 0.52f;
	from.x = pos->x;
	from.y = pos->y;
	from.z = pos->z + 0.45f;
	down.i = 0.0f;
	down.j = 0.0f;
	down.k = -(max_drop + 0.45f);

	if (!collision_test_vector(RECAST_FLOOR_COLLISION_FLAGS, &from, &down, NONE, &collision))
		return FALSE;
	if (collision.plane.n.k < min_nk)
		return FALSE;
	if ((pos->z - collision.point.z) > max_drop)
		return FALSE;

	if (out_floor_z)
		*out_floor_z = collision.point.z;
	return TRUE;
}

boolean recast_halo_clamp_step_safe(
	real_point3d const *from,
	real_point3d const *desired,
	boolean is_vehicle,
	real_point3d *out_safe)
{
	int mesh_kind = is_vehicle ? RECAST_MESH_VEHICLE : RECAST_MESH_INFANTRY;
	float h_from[3], h_des[3], h_res[3];
	real_point3d candidate;
	real floor_z = 0.0f;

	if (!from || !desired || !out_safe)
		return FALSE;

	candidate = *desired;
	if (recast_halo_is_ready(mesh_kind))
	{
		h_from[0] = from->x;    h_from[1] = from->y;    h_from[2] = from->z;
		h_des[0]  = desired->x; h_des[1]  = desired->y; h_des[2]  = desired->z;
		if (!recast_nav_move_along_surface_halo(s_ctx, mesh_kind, h_from, h_des, h_res))
			return FALSE;
		candidate.x = h_res[0];
		candidate.y = h_res[1];
		candidate.z = h_res[2];
	}

	if (!recast_halo_point_has_walkable_floor(&candidate, is_vehicle, &floor_z))
		return FALSE;

	candidate.z = floor_z;
	*out_safe = candidate;
	return TRUE;
}

boolean recast_halo_evasion_vector_safe(
	real_point3d const *start,
	real_point3d const *target,
	real evade_distance,
	real max_ledge_drop,
	real *out_floor_z)
{
	real_point3d wall_from;
	real_vector3d wall_vec;
	struct collision_result collision;
	real_point3d probe;
	real floor_z = 0.0f;
	float h_from[3], h_to[3], h_res[3];
	real mvx, mvy, mv_dist, drop;

	if (!start || !target || evade_distance <= 0.05f ||
		!global_structure_bsp_get() || global_current_collision_user_depth < 1)
		return FALSE;

	wall_from = *start;
	wall_from.z += 0.45f;
	wall_vec.i = target->x - start->x;
	wall_vec.j = target->y - start->y;
	wall_vec.k = 0.0f;
	if (collision_test_vector(RECAST_SOLID_WORLD_FLAGS, &wall_from, &wall_vec, NONE, &collision))
		return FALSE;

	probe = *target;
	if (recast_halo_is_ready(RECAST_MESH_INFANTRY))
	{
		h_from[0] = start->x;  h_from[1] = start->y;  h_from[2] = start->z;
		h_to[0]   = target->x; h_to[1]   = target->y; h_to[2]   = target->z;
		if (!recast_nav_move_along_surface_halo(s_ctx, RECAST_MESH_INFANTRY, h_from, h_to, h_res))
			return FALSE;
		mvx = h_res[0] - start->x;
		mvy = h_res[1] - start->y;
		mv_dist = square_root(mvx * mvx + mvy * mvy);
		if (mv_dist < evade_distance * 0.75f)
			return FALSE;
		probe.x = h_res[0];
		probe.y = h_res[1];
		probe.z = h_res[2];
	}

	if (!recast_halo_point_has_walkable_floor(&probe, FALSE, &floor_z))
		return FALSE;
	drop = start->z - floor_z;
	{
		real allowed_drop = (max_ledge_drop > 0.0f) ? MIN(max_ledge_drop, 1.15f) : MIN(evade_distance * 0.5f, 1.15f);
		if (drop > allowed_drop || (floor_z - start->z) > evade_distance * 0.5f)
			return FALSE;
	}

	if (out_floor_z)
		*out_floor_z = floor_z;
	return TRUE;
}

boolean recast_halo_actor_should_sprint(long actor_index)
{
	short abs_idx;
	unsigned short id;

	if (!s_smart_follow || actor_index == NONE || !recast_halo_is_ready(RECAST_MESH_INFANTRY))
		return FALSE;
	abs_idx = DATUM_INDEX_TO_ABSOLUTE_INDEX(actor_index);
	id = (unsigned short)((unsigned long)actor_index >> 16);
	if (abs_idx < 0 || abs_idx >= HALO_PORT_MAXIMUM_ACTORS)
		return FALSE;
	return (s_follow_sprint_id[abs_idx] == id && game_time_get() <= s_follow_sprint_until[abs_idx]) ? TRUE : FALSE;
}

void recast_halo_mark_actor_following(long actor_index, boolean active)
{
	short abs_idx;
	unsigned short id;

	if (actor_index == NONE)
		return;
	abs_idx = DATUM_INDEX_TO_ABSOLUTE_INDEX(actor_index);
	id = (unsigned short)((unsigned long)actor_index >> 16);
	if (abs_idx < 0 || abs_idx >= HALO_PORT_MAXIMUM_ACTORS)
		return;
	s_follow_sprint_id[abs_idx] = active ? id : 0;
	s_follow_sprint_until[abs_idx] = active ? (game_time_get() + 15) : 0;
}

void recast_halo_apply_follow_catchup(
	long actor_index,
	real_point3d const *leader_pos,
	real dist_to_leader,
	boolean in_combat)
{
	struct actor_datum *actor;
	struct unit_datum *unit;
	real_vector2d dir;
	real dir_len;
	real boost;
	real_point3d cur, desired, safe;
	real_point3d ray_from;
	real_vector3d ray_vec;
	struct collision_result collision;
	real moved_x, moved_y;

	(void)leader_pos;
	if (!s_smart_follow || in_combat || dist_to_leader <= 2.5f ||
		actor_index == NONE || !recast_halo_is_ready(RECAST_MESH_INFANTRY) ||
		!actor_data || !actor_data->valid || global_current_collision_user_depth < 1)
		return;

	actor = (struct actor_datum *)datum_try_and_get(actor_data, actor_index);
	if (!actor || !actor->control.moving || actor->control.movement_complete ||
		actor->state.flying || actor->input.in_midair || actor->input.vehicle_index != NONE)
		return;

	unit = (struct unit_datum *)object_try_and_get_and_verify_type(actor->meta.unit_index, _object_mask_unit);
	if (!unit || unit->object.body_vitality <= 0.0f)
		return;

	dir.i = actor->control.moving_towards_vector.i;
	dir.j = actor->control.moving_towards_vector.j;
	dir_len = square_root(dir.i * dir.i + dir.j * dir.j);
	if (dir_len < 0.05f)
		return;
	dir.i /= dir_len;
	dir.j /= dir_len;

	if (dist_to_leader <= 6.0f)
		boost = ((dist_to_leader - 2.5f) / 3.5f) * 0.028f;
	else if (dist_to_leader <= 16.0f)
		boost = 0.028f + ((dist_to_leader - 6.0f) / 10.0f) * 0.057f;
	else
		boost = 0.090f;

	if (boost <= 0.002f)
		return;

	cur = unit->object.position;
	ray_vec.i = dir.i * (boost + 0.34f);
	ray_vec.j = dir.j * (boost + 0.34f);
	ray_vec.k = 0.0f;

	ray_from = cur;
	ray_from.z += 0.35f;
	if (collision_test_vector(RECAST_SOLID_WORLD_FLAGS, &ray_from, &ray_vec, actor->meta.unit_index, &collision))
		return;

	ray_from = cur;
	ray_from.z += 0.65f;
	if (collision_test_vector(RECAST_SOLID_WORLD_FLAGS, &ray_from, &ray_vec, actor->meta.unit_index, &collision))
		return;

	desired.x = cur.x + dir.i * boost;
	desired.y = cur.y + dir.j * boost;
	desired.z = cur.z;

	if (!recast_halo_clamp_step_safe(&cur, &desired, FALSE, &safe))
		return;

	moved_x = safe.x - cur.x;
	moved_y = safe.y - cur.y;
	if ((moved_x * moved_x + moved_y * moved_y) < (0.005f * 0.005f))
		return;
	if (ABS(safe.z - cur.z) > 0.35f)
		return;

	object_set_position(actor->meta.unit_index, &safe, NULL, NULL);
}

void recast_halo_guard_actor_step(long actor_index)
{
	struct actor_datum *actor;
	boolean is_vehicle;
	boolean intentional_dropdown;
	int mesh_kind;
	short abs_idx;
	real_point3d cur, probe;
	real fx, fy, flen, lx, ly;
	real wx, wy, wlen;
	real probe_dist;
	real floor_z = 0.0f;
	struct recast_actor_stuck_state *st;
	real anchor_dx, anchor_dy;
	long now;

	if (!s_cliff_guard || actor_index == NONE || !actor_data || !actor_data->valid ||
		global_current_collision_user_depth < 1)
		return;

	actor = (struct actor_datum *)datum_try_and_get(actor_data, actor_index);
	if (!actor || actor->state.flying || actor->input.vehicle_passenger ||
		!actor->control.moving || actor->control.movement_complete || actor->input.in_midair)
		return;

	is_vehicle = (actor->input.vehicle_index != NONE) ? TRUE : FALSE;
	mesh_kind = is_vehicle ? RECAST_MESH_VEHICLE : RECAST_MESH_INFANTRY;
	if (!recast_halo_is_ready(mesh_kind))
		return;

	abs_idx = DATUM_INDEX_TO_ABSOLUTE_INDEX(actor_index);
	if (abs_idx < 0 || abs_idx >= HALO_PORT_MAXIMUM_ACTORS)
		return;

	cur = actor->input.position.body_position;
	if (is_vehicle)
	{
		struct unit_datum *veh = (struct unit_datum *)object_try_and_get_and_verify_type(
			actor->input.vehicle_index, _object_mask_vehicle);
		if (veh)
			cur = veh->object.position;
	}

	fx = actor->control.desired_facing_vector.i;
	fy = actor->control.desired_facing_vector.j;
	flen = square_root(fx * fx + fy * fy);
	if (flen < 0.001f)
		return;
	fx /= flen;
	fy /= flen;
	lx = -fy;
	ly = fx;

	wx = fx * actor->output.throttle.i + lx * actor->output.throttle.j;
	wy = fy * actor->output.throttle.i + ly * actor->output.throttle.j;
	wlen = square_root(wx * wx + wy * wy);

	intentional_dropdown = (!is_vehicle && actor->control.path.path.valid &&
		(cur.z - actor->control.moving_towards_point.z) >= 0.35f &&
		(cur.z - actor->control.moving_towards_point.z) <= 1.95f) ? TRUE : FALSE;

	/* 1. Edge/cliff guard on current throttle vector */
	if (wlen >= 0.10f && !intentional_dropdown)
	{
		wx /= wlen;
		wy /= wlen;
		probe_dist = is_vehicle ? 1.45f : 0.55f;
		probe.x = cur.x + wx * probe_dist;
		probe.y = cur.y + wy * probe_dist;
		probe.z = cur.z;

		if (!recast_halo_point_has_walkable_floor(&probe, is_vehicle, &floor_z))
		{
			float h_cur[3], h_probe[3], h_clamped[3];
			boolean slid = FALSE;

			h_cur[0]   = cur.x;   h_cur[1]   = cur.y;   h_cur[2]   = cur.z;
			h_probe[0] = probe.x; h_probe[1] = probe.y; h_probe[2] = probe.z;
			if (recast_nav_move_along_surface_halo(s_ctx, mesh_kind, h_cur, h_probe, h_clamped))
			{
				real sx = h_clamped[0] - cur.x;
				real sy = h_clamped[1] - cur.y;
				real slen = square_root(sx * sx + sy * sy);
				real_point3d slide_pt;

				slide_pt.x = h_clamped[0];
				slide_pt.y = h_clamped[1];
				slide_pt.z = h_clamped[2];
				if (slen >= 0.18f && recast_halo_point_has_walkable_floor(&slide_pt, is_vehicle, &floor_z))
				{
					real ux = sx / slen;
					real uy = sy / slen;
					real ti = ux * fx + uy * fy;
					real tj = ux * lx + uy * ly;
					actor->output.throttle.i = (real)PIN(ti, -1.0f, 1.0f);
					actor->output.throttle.j = (real)PIN(tj, -1.0f, 1.0f);
					slid = TRUE;
				}
			}
			if (!slid)
			{
				actor->output.throttle.i = 0.0f;
				actor->output.throttle.j = 0.0f;
			}
		}
	}

	/* 2. Stuck detection (> 18 ticks without 0.35u horizontal progress) + escape */
	st = &s_stuck_state[abs_idx];
	now = game_time_get();
	if (st->identifier != actor->identifier)
	{
		memset(st, 0, sizeof(*st));
		st->identifier = actor->identifier;
		st->escape_side = 1;
		st->anchor_pos = cur;
		return;
	}

	if (st->escape_ticks > 0)
	{
		st->escape_ticks--;
		if (is_vehicle)
		{
			real_point3d back_probe;
			back_probe.x = cur.x - fx * 1.8f;
			back_probe.y = cur.y - fy * 1.8f;
			back_probe.z = cur.z;
			if (!s_cliff_guard || recast_halo_point_has_walkable_floor(&back_probe, TRUE, &floor_z))
			{
				actor->output.throttle.i = -0.85f;
				actor->output.throttle.j = 0.0f;
			}
			else
			{
				actor->output.throttle.i = 0.0f;
				actor->output.throttle.j = 0.0f;
				st->escape_ticks = 0;
			}
		}
		else
		{
			real side = (real)(st->escape_side >= 0 ? 1 : -1);
			real_point3d side_probe;
			side_probe.x = cur.x + lx * side * 0.65f;
			side_probe.y = cur.y + ly * side * 0.65f;
			side_probe.z = cur.z;
			if (recast_halo_point_has_walkable_floor(&side_probe, FALSE, &floor_z))
			{
				actor->output.throttle.i = 0.25f;
				actor->output.throttle.j = 0.75f * side;
			}
		}
		return;
	}

	anchor_dx = cur.x - st->anchor_pos.x;
	anchor_dy = cur.y - st->anchor_pos.y;
	if ((anchor_dx * anchor_dx + anchor_dy * anchor_dy) >= (0.35f * 0.35f))
	{
		st->anchor_pos = cur;
		st->stuck_ticks = 0;
	}
	else if (wlen >= 0.15f)
	{
		st->stuck_ticks++;
		if (st->stuck_ticks > 18)
		{
			st->stuck_ticks = 0;
			st->escape_ticks = 12;
			st->escape_side = (short)-st->escape_side;
			st->anchor_pos = cur;
			if (now - st->last_repath_time >= 15)
			{
				st->last_repath_time = now;
				actor_path_refresh(actor_index, FALSE, NULL);
			}
		}
	}
}
