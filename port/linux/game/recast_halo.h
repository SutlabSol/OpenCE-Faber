/*
RECAST_HALO.H

Halo: CE engine bridge for Recast & Detour tiled NavMesh generation:
extracts unified collision_bsp geometry (static Structure BSP + Forge
scenery/machines), manages incremental baking + disk cache, and draws
the toggleable ai.recast.debug_draw NavMesh overlay.
*/

#ifndef HALO_RECAST_HALO_H
#define HALO_RECAST_HALO_H

#include "cseries/cseries.h"
#include "recast_nav.h"

struct path_result;

void recast_halo_initialize_for_new_map(void);
void recast_halo_dispose_from_old_map(void);
void recast_halo_structure_bsp_loaded(void);
void recast_halo_game_tick(void);
void recast_halo_render_debug(void);
void recast_halo_settings_changed(void);

boolean recast_halo_debug_draw_get(void);
void recast_halo_debug_draw_set(boolean enabled);
boolean recast_halo_rebuild_now(void);
void recast_halo_rebake_aabb(real_point3d const *bmin, real_point3d const *bmax);
void recast_halo_get_stats(int mesh_kind, struct recast_nav_stats *out_stats);
struct recast_nav_context *recast_halo_context_get(void);

boolean recast_halo_is_ready(int mesh_kind);
boolean recast_halo_point_on_mesh(
	real_point3d const *pos,
	real xy_ext,
	real z_ext,
	boolean is_vehicle,
	real_point3d *out_nearest);
boolean recast_halo_build_path_result(
	long actor_index,
	real_point3d const *start,
	real_point3d const *dest,
	boolean is_vehicle,
	real accept_radius,
	struct path_result *out_path);
boolean recast_halo_plan_go_waypoint(
	long actor_index,
	real_point3d const *start,
	real_point3d const *goal,
	real_point3d *out_endpoint,
	boolean *out_partial);
boolean recast_halo_find_vehicle_waypoint(
	long debug_key,
	real_point3d const *start,
	real_point3d const *goal,
	real_point3d *out_waypoint);
int recast_halo_find_synthetic_cover(
	real_point3d const *center,
	real_point3d const *threat,
	real radius,
	real_point3d *out_points,
	int *out_scores,
	int max_out);

void recast_halo_notify_forge_dirty(void);
boolean recast_halo_smart_follow_enabled(void);
boolean recast_halo_cliff_guard_enabled(void);
boolean recast_halo_point_has_walkable_floor(
	real_point3d const *pos,
	boolean is_vehicle,
	real *out_floor_z);
boolean recast_halo_clamp_step_safe(
	real_point3d const *from,
	real_point3d const *desired,
	boolean is_vehicle,
	real_point3d *out_safe);
boolean recast_halo_evasion_vector_safe(
	real_point3d const *start,
	real_point3d const *target,
	real evade_distance,
	real max_ledge_drop,
	real *out_floor_z);
boolean recast_halo_actor_should_sprint(long actor_index);
void recast_halo_mark_actor_following(long actor_index, boolean active);
void recast_halo_apply_follow_catchup(
	long actor_index,
	real_point3d const *leader_pos,
	real dist_to_leader,
	boolean in_combat);
void recast_halo_guard_actor_step(long actor_index);

#endif /* HALO_RECAST_HALO_H */
