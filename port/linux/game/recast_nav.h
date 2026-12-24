/*
RECAST_NAV.H

Pure C ABI wrapper around Recast & Detour tiled NavMesh baking and path queries
for Halo: CE static Structure BSP + Forge scenery/machines (port/linux/game).
*/

#ifndef HALO_RECAST_NAV_H
#define HALO_RECAST_NAV_H

#ifdef __cplusplus
extern "C" {
#endif

enum
{
	RECAST_MESH_INFANTRY = 0,
	RECAST_MESH_VEHICLE = 1,
	RECAST_MESH_COUNT = 2
};

enum
{
	RECAST_AREA_NULL = 0,
	RECAST_AREA_STATIC_BSP = 1,
	RECAST_AREA_FORGE_SCENERY = 2,
	RECAST_AREA_OFFMESH = 3
};

enum
{
	RECAST_POLYFLAG_WALK = 0x01,
	RECAST_POLYFLAG_FORGE = 0x02,
	RECAST_POLYFLAG_OFFMESH = 0x04
};

enum
{
	RECAST_OFFMESH_DROPDOWN = 1,
	RECAST_OFFMESH_TELEPORTER = 2
};

struct recast_nav_stats
{
	int ready;
	int grid_w;
	int grid_h;
	int total_tiles;
	int baked_tiles;
	int pending_tiles;
	int poly_count;
	int static_poly_count;
	int forge_poly_count;
	int input_verts;
	int input_tris;
	float cell_size;
};

struct recast_cover_candidate
{
	float pos_halo[3];
	float wall_normal_halo[3];
	float wall_dist;
	unsigned char area;
	unsigned char pad[3];
};

typedef void (*recast_debug_edge_fn)(
	float const p0_halo[3],
	float const p1_halo[3],
	unsigned char area,
	int is_boundary,
	void *user);

struct recast_nav_context;

struct recast_nav_context *recast_nav_create(void);
void recast_nav_destroy(struct recast_nav_context *ctx);
void recast_nav_clear(struct recast_nav_context *ctx);

void recast_nav_begin_geometry(struct recast_nav_context *ctx);
int recast_nav_add_triangle_halo(
	struct recast_nav_context *ctx,
	float const v0[3],
	float const v1[3],
	float const v2[3],
	unsigned char area);

int recast_nav_build_init(struct recast_nav_context *ctx, int build_vehicle_mesh);
int recast_nav_build_tiles_step(struct recast_nav_context *ctx, int max_tiles);
int recast_nav_rebake_bounds_halo(
	struct recast_nav_context *ctx,
	float const bmin_halo[3],
	float const bmax_halo[3]);

void recast_nav_mark_static_end(struct recast_nav_context *ctx);
void recast_nav_reset_dynamic_geometry(struct recast_nav_context *ctx);
int recast_nav_rebuild_tile_index_keep_dirty(struct recast_nav_context *ctx);
int recast_nav_mark_dirty_bounds_halo(
	struct recast_nav_context *ctx,
	float const bmin_halo[3],
	float const bmax_halo[3]);
int recast_nav_step_dirty_tiles(struct recast_nav_context *ctx, int max_tiles);
int recast_nav_point_in_bounds_halo(struct recast_nav_context const *ctx, float const pt_halo[3]);

void recast_nav_clear_offmesh_links(struct recast_nav_context *ctx);
int recast_nav_add_offmesh_link_halo(
	struct recast_nav_context *ctx,
	float const start_halo[3],
	float const end_halo[3],
	float radius,
	int bidirectional,
	unsigned int link_kind);
int recast_nav_get_offmesh_link_count(struct recast_nav_context const *ctx);
int recast_nav_generate_dropdown_links(
	struct recast_nav_context *ctx,
	int mesh_kind,
	float min_drop,
	float max_drop,
	int max_links);

int recast_nav_is_ready(struct recast_nav_context const *ctx, int mesh_kind);
void recast_nav_get_stats(
	struct recast_nav_context const *ctx,
	int mesh_kind,
	struct recast_nav_stats *out_stats);

int recast_nav_find_path_halo(
	struct recast_nav_context *ctx,
	int mesh_kind,
	float const start_halo[3],
	float const end_halo[3],
	float *out_points_halo,
	int max_points,
	int *out_partial);

int recast_nav_point_on_mesh_halo(
	struct recast_nav_context *ctx,
	int mesh_kind,
	float const pos_halo[3],
	float const extents_halo[3],
	float out_nearest_halo[3]);

int recast_nav_move_along_surface_halo(
	struct recast_nav_context *ctx,
	int mesh_kind,
	float const start_halo[3],
	float const end_halo[3],
	float out_result_halo[3]);

int recast_nav_sample_cover_candidates_halo(
	struct recast_nav_context *ctx,
	int mesh_kind,
	float const center_halo[3],
	float radius,
	struct recast_cover_candidate *out_candidates,
	int max_candidates);

int recast_nav_iterate_debug_edges_halo(
	struct recast_nav_context const *ctx,
	int mesh_kind,
	float const center_halo[3],
	float radius,
	int max_edges,
	recast_debug_edge_fn cb,
	void *user);

int recast_nav_save_binary(
	struct recast_nav_context const *ctx,
	int mesh_kind,
	char const *path,
	unsigned int map_crc,
	unsigned int forge_crc);

int recast_nav_load_binary(
	struct recast_nav_context *ctx,
	int mesh_kind,
	char const *path,
	unsigned int map_crc,
	unsigned int forge_crc);

#ifdef __cplusplus
}
#endif

#endif /* HALO_RECAST_NAV_H */
