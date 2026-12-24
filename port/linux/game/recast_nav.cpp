/*
RECAST_NAV.CPP

Pure C++11 (no STL, no exceptions, no RTTI) implementation of recast_nav.h.
Converts Halo Z-up world geometry into tiled Recast/Detour NavMeshes
(infantry + optional vehicle) with incremental dirty-tile baking and caching.
*/

#include "recast_nav.h"

#include "DetourAlloc.h"
#include "DetourCommon.h"
#include "DetourNavMesh.h"
#include "DetourNavMeshBuilder.h"
#include "DetourNavMeshQuery.h"
#include "Recast.h"

#include <float.h>
#include <math.h>
#include <new>
#include <stddef.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

/* Provide minimal operator new/delete on non-MSVC toolchains so Linux, Android
and Web link with pure C toolchains without pulling libstdc++/libc++. */
#if !defined(_MSC_VER)
void *operator new(size_t size)
{
	return malloc(size ? size : 1);
}
void operator delete(void *ptr) noexcept
{
	free(ptr);
}
void operator delete(void *ptr, size_t) noexcept
{
	free(ptr);
}
#endif

namespace
{

enum
{
	RECAST_CACHE_MAGIC = 0x52434E56u, /* 'RCNV' */
	RECAST_CACHE_VERSION = 2u,
	RECAST_MAX_TILES = 2048,
	RECAST_MAX_PATH_POLYS = 512,
	RECAST_MAX_OFFMESH_LINKS = 256,
	RECAST_MAX_TILE_OFFMESH = 64
};

struct OffMeshLink
{
	float start_rc[3];
	float end_rc[3];
	float radius;
	unsigned char bidir;
	unsigned char area;
	unsigned short flags;
	unsigned int user_id;
};

struct MeshSlot
{
	bool enabled;
	bool initialized;
	bool ready;
	dtNavMesh *nav_mesh;
	dtNavMeshQuery *nav_query;
	rcConfig cfg;
	float bmin[3];
	float bmax[3];
	int grid_w;
	int grid_h;
	int total_tiles;
	int baked_tiles;
	int next_tile;
	unsigned char *tile_dirty;
	int *tile_tri_offsets;
	int *tile_tri_indices;
	int tile_tri_count;
};

struct BuildTemp
{
	rcHeightfield *solid;
	rcCompactHeightfield *chf;
	rcContourSet *cset;
	rcPolyMesh *pmesh;
	rcPolyMeshDetail *dmesh;
	unsigned char *tri_areas;
	int *tri_indices;
	int tri_cap;

	BuildTemp()
		: solid(NULL), chf(NULL), cset(NULL), pmesh(NULL), dmesh(NULL),
		  tri_areas(NULL), tri_indices(NULL), tri_cap(0)
	{
	}

	void release_tile()
	{
		rcFreeHeightField(solid);
		solid = NULL;
		rcFreeCompactHeightfield(chf);
		chf = NULL;
		rcFreeContourSet(cset);
		cset = NULL;
		rcFreePolyMesh(pmesh);
		pmesh = NULL;
		rcFreePolyMeshDetail(dmesh);
		dmesh = NULL;
	}

	~BuildTemp()
	{
		release_tile();
		free(tri_areas);
		free(tri_indices);
	}
};

struct NavCacheHeader
{
	unsigned int magic;
	unsigned int version;
	int mesh_kind;
	unsigned int map_crc;
	unsigned int forge_crc;
	int grid_w;
	int grid_h;
	float cs;
	float bmin[3];
	float bmax[3];
	dtNavMeshParams params;
	int num_tiles;
};

struct NavCacheTileHeader
{
	dtTileRef tile_ref;
	int data_size;
};

static inline void halo_to_recast(float const h[3], float r[3])
{
	/* Right-handed determinant +1 rotation: Halo (X, Y, Z-up) -> Recast (X, Z, -Y) */
	r[0] = h[0];
	r[1] = h[2];
	r[2] = -h[1];
}

static inline void recast_to_halo(float const r[3], float h[3])
{
	h[0] = r[0];
	h[1] = -r[2];
	h[2] = r[1];
}

static int ilog2_pow2(unsigned int v)
{
	unsigned int p = 1u;
	int bits = 0;
	while (p < v && bits < 30)
	{
		p <<= 1u;
		bits++;
	}
	return bits;
}

static bool compute_mesh_grid(
	int mesh_kind,
	float const geom_bmin[3],
	float const geom_bmax[3],
	MeshSlot *slot)
{
	float dx = geom_bmax[0] - geom_bmin[0];
	float dz = geom_bmax[2] - geom_bmin[2];
	float cs = (mesh_kind == RECAST_MESH_VEHICLE) ? 0.18f : 0.12f;
	float ch = (mesh_kind == RECAST_MESH_VEHICLE) ? 0.08f : 0.06f;
	const int tile_size = 64;
	int gw = 0;
	int gh = 0;

	if (!isfinite(geom_bmin[0]) || !isfinite(geom_bmin[1]) || !isfinite(geom_bmin[2]) ||
		!isfinite(geom_bmax[0]) || !isfinite(geom_bmax[1]) || !isfinite(geom_bmax[2]) ||
		!isfinite(cs) || cs <= 0.0f)
	{
		cs = 0.25f;
		dx = 1.0f;
		dz = 1.0f;
	}
	if (dx < 1.0f) dx = 1.0f;
	if (dz < 1.0f) dz = 1.0f;

	/* Scale cell size up cleanly on huge BTB/SPV3 worlds so tile count <= RECAST_MAX_TILES. */
	for (int iter = 0; iter < 32; iter++)
	{
		float tw = tile_size * cs;
		gw = (int)ceilf(dx / tw);
		gh = (int)ceilf(dz / tw);
		if (gw < 1) gw = 1;
		if (gh < 1) gh = 1;
		if ((long long)gw * (long long)gh <= RECAST_MAX_TILES)
			break;
		cs *= 1.15f;
	}

	memset(&slot->cfg, 0, sizeof(slot->cfg));
	slot->cfg.cs = cs;
	slot->cfg.ch = ch;
	slot->cfg.tileSize = tile_size;
	slot->cfg.width = tile_size;
	slot->cfg.height = tile_size;

	if (mesh_kind == RECAST_MESH_VEHICLE)
	{
		slot->cfg.walkableSlopeAngle = 38.0f;
		slot->cfg.walkableHeight = (int)ceilf(1.15f / ch);
		slot->cfg.walkableClimb = (int)ceilf(0.25f / ch);
		slot->cfg.walkableRadius = (int)ceilf(0.95f / cs);
	}
	else
	{
		slot->cfg.walkableSlopeAngle = 45.0f;
		slot->cfg.walkableHeight = (int)ceilf(0.75f / ch);
		slot->cfg.walkableClimb = (int)ceilf(0.28f / ch);
		slot->cfg.walkableRadius = (int)ceilf(0.28f / cs);
	}
	if (slot->cfg.walkableRadius < 1)
		slot->cfg.walkableRadius = 1;

	slot->cfg.borderSize = slot->cfg.walkableRadius + 3;
	slot->cfg.width = tile_size + slot->cfg.borderSize * 2;
	slot->cfg.height = tile_size + slot->cfg.borderSize * 2;
	slot->cfg.maxEdgeLen = (int)(12.0f / cs);
	if (slot->cfg.maxEdgeLen < 8)
		slot->cfg.maxEdgeLen = 8;
	slot->cfg.maxSimplificationError = 1.1f;
	slot->cfg.minRegionArea = 4;
	slot->cfg.mergeRegionArea = 16;
	slot->cfg.maxVertsPerPoly = 6;
	slot->cfg.detailSampleDist = 0.5f;
	slot->cfg.detailSampleMaxError = 0.08f;

	rcVcopy(slot->bmin, geom_bmin);
	rcVcopy(slot->bmax, geom_bmax);
	rcVcopy(slot->cfg.bmin, geom_bmin);
	rcVcopy(slot->cfg.bmax, geom_bmax);
	slot->grid_w = gw;
	slot->grid_h = gh;
	slot->total_tiles = gw * gh;
	slot->baked_tiles = 0;
	slot->next_tile = 0;
	return true;
}

static bool init_detour_mesh(MeshSlot *slot)
{
	dtNavMeshParams params;
	int tile_bits;
	int poly_bits;

	dtFreeNavMesh(slot->nav_mesh);
	dtFreeNavMeshQuery(slot->nav_query);
	slot->nav_mesh = dtAllocNavMesh();
	slot->nav_query = dtAllocNavMeshQuery();
	if (!slot->nav_mesh || !slot->nav_query)
		return false;

	memset(&params, 0, sizeof(params));
	rcVcopy(params.orig, slot->bmin);
	params.tileWidth = slot->cfg.tileSize * slot->cfg.cs;
	params.tileHeight = slot->cfg.tileSize * slot->cfg.cs;
	params.maxTiles = slot->total_tiles > 0 ? slot->total_tiles : 1;

	/* Detour 32-bit dtPolyRef requires tileBits + polyBits <= 22 (m_saltBits >= 10). */
	tile_bits = ilog2_pow2((unsigned int)params.maxTiles);
	poly_bits = 22 - tile_bits;
	if (poly_bits > 11) poly_bits = 11;
	if (poly_bits < 1) poly_bits = 1;
	params.maxPolys = 1 << poly_bits;

	if (dtStatusFailed(slot->nav_mesh->init(&params)))
		return false;
	if (dtStatusFailed(slot->nav_query->init(slot->nav_mesh, 2048)))
		return false;
	return true;
}

static void release_slot(MeshSlot *slot)
{
	dtFreeNavMeshQuery(slot->nav_query);
	dtFreeNavMesh(slot->nav_mesh);
	slot->nav_query = NULL;
	slot->nav_mesh = NULL;
	free(slot->tile_dirty);
	slot->tile_dirty = NULL;
	free(slot->tile_tri_offsets);
	slot->tile_tri_offsets = NULL;
	free(slot->tile_tri_indices);
	slot->tile_tri_indices = NULL;
	slot->tile_tri_count = 0;
	slot->enabled = false;
	slot->initialized = false;
	slot->ready = false;
	slot->grid_w = 0;
	slot->grid_h = 0;
	slot->total_tiles = 0;
	slot->baked_tiles = 0;
	slot->next_tile = 0;
}

} /* namespace */

struct recast_nav_context
{
	rcContext ctx;
	float *verts;
	int nverts;
	int verts_cap;
	int *tris;
	unsigned char *tri_areas;
	float *tri_xz_bounds; /* [minX, minZ, maxX, maxZ] per tri */
	int ntris;
	int tris_cap;
	int static_nverts;
	int static_ntris;
	OffMeshLink offmesh_links[RECAST_MAX_OFFMESH_LINKS];
	int offmesh_count;
	float geom_bmin[3];
	float geom_bmax[3];
	MeshSlot slots[RECAST_MESH_COUNT];
	dtQueryFilter filter;
};

static bool ensure_vert_capacity(struct recast_nav_context *ctx, int need)
{
	if (need <= ctx->verts_cap)
		return true;
	int next = ctx->verts_cap ? ctx->verts_cap * 2 : 4096;
	while (next < need)
		next *= 2;
	float *nv = (float *)realloc(ctx->verts, (size_t)next * 3u * sizeof(float));
	if (!nv)
		return false;
	ctx->verts = nv;
	ctx->verts_cap = next;
	return true;
}

static bool ensure_tri_capacity(struct recast_nav_context *ctx, int need)
{
	if (need <= ctx->tris_cap)
		return true;
	int next = ctx->tris_cap ? ctx->tris_cap * 2 : 2048;
	while (next < need)
		next *= 2;
	int *nt = (int *)realloc(ctx->tris, (size_t)next * 3u * sizeof(int));
	if (!nt)
		return false;
	ctx->tris = nt;
	unsigned char *na = (unsigned char *)realloc(ctx->tri_areas, (size_t)next * sizeof(unsigned char));
	if (!na)
		return false;
	ctx->tri_areas = na;
	float *nb = (float *)realloc(ctx->tri_xz_bounds, (size_t)next * 4u * sizeof(float));
	if (!nb)
		return false;
	ctx->tri_xz_bounds = nb;
	ctx->tris_cap = next;
	return true;
}

static bool build_tile_index(struct recast_nav_context const *ctx, MeshSlot *slot, bool preserve_dirty)
{
	int gw = slot->grid_w;
	int gh = slot->grid_h;
	int total_tiles = gw * gh;
	float tile_world = slot->cfg.tileSize * slot->cfg.cs;
	float border_world = slot->cfg.borderSize * slot->cfg.cs;
	int *counts = NULL;
	unsigned char *prev_dirty = slot->tile_dirty;
	int i;

	if (!preserve_dirty)
	{
		free(prev_dirty);
		prev_dirty = NULL;
	}
	free(slot->tile_tri_offsets);
	free(slot->tile_tri_indices);
	slot->tile_dirty = NULL;
	slot->tile_tri_offsets = NULL;
	slot->tile_tri_indices = NULL;
	slot->tile_tri_count = 0;

	if (total_tiles <= 0)
	{
		free(prev_dirty);
		return false;
	}

	if (preserve_dirty && prev_dirty != NULL)
	{
		slot->tile_dirty = prev_dirty;
	}
	else
	{
		slot->tile_dirty = (unsigned char *)malloc((size_t)total_tiles);
		if (!slot->tile_dirty)
			return false;
		memset(slot->tile_dirty, preserve_dirty ? 0 : 1, (size_t)total_tiles);
	}

	slot->tile_tri_offsets = (int *)calloc((size_t)(total_tiles + 1), sizeof(int));
	counts = (int *)calloc((size_t)total_tiles, sizeof(int));
	if (!slot->tile_tri_offsets || !counts)
	{
		free(counts);
		return false;
	}

	for (i = 0; i < ctx->ntris; i++)
	{
		float const *b = &ctx->tri_xz_bounds[i * 4];
		int tx0 = (int)floorf((b[0] - border_world - slot->bmin[0]) / tile_world);
		int tz0 = (int)floorf((b[1] - border_world - slot->bmin[2]) / tile_world);
		int tx1 = (int)floorf((b[2] + border_world - slot->bmin[0]) / tile_world);
		int tz1 = (int)floorf((b[3] + border_world - slot->bmin[2]) / tile_world);
		int tx, tz;

		if (tx0 < 0) tx0 = 0;
		if (tz0 < 0) tz0 = 0;
		if (tx1 >= gw) tx1 = gw - 1;
		if (tz1 >= gh) tz1 = gh - 1;
		for (tz = tz0; tz <= tz1; tz++)
		{
			for (tx = tx0; tx <= tx1; tx++)
				counts[tz * gw + tx]++;
		}
	}

	for (i = 0; i < total_tiles; i++)
		slot->tile_tri_offsets[i + 1] = slot->tile_tri_offsets[i] + counts[i];

	slot->tile_tri_count = slot->tile_tri_offsets[total_tiles];
	if (slot->tile_tri_count > 0)
	{
		slot->tile_tri_indices = (int *)malloc((size_t)slot->tile_tri_count * sizeof(int));
		if (!slot->tile_tri_indices)
		{
			free(slot->tile_tri_offsets);
			slot->tile_tri_offsets = NULL;
			slot->tile_tri_count = 0;
			free(counts);
			return false;
		}
		memcpy(counts, slot->tile_tri_offsets, (size_t)total_tiles * sizeof(int));
		for (i = 0; i < ctx->ntris; i++)
		{
			float const *b = &ctx->tri_xz_bounds[i * 4];
			int tx0 = (int)floorf((b[0] - border_world - slot->bmin[0]) / tile_world);
			int tz0 = (int)floorf((b[1] - border_world - slot->bmin[2]) / tile_world);
			int tx1 = (int)floorf((b[2] + border_world - slot->bmin[0]) / tile_world);
			int tz1 = (int)floorf((b[3] + border_world - slot->bmin[2]) / tile_world);
			int tx, tz;

			if (tx0 < 0) tx0 = 0;
			if (tz0 < 0) tz0 = 0;
			if (tx1 >= gw) tx1 = gw - 1;
			if (tz1 >= gh) tz1 = gh - 1;
			for (tz = tz0; tz <= tz1; tz++)
			{
				for (tx = tx0; tx <= tx1; tx++)
				{
					int tile_idx = tz * gw + tx;
					slot->tile_tri_indices[counts[tile_idx]++] = i;
				}
			}
		}
	}

	free(counts);
	return true;
}

static void bake_single_tile(
	struct recast_nav_context *ctx,
	MeshSlot *slot,
	int mesh_kind,
	int tx,
	int tz,
	BuildTemp *tmp)
{
	int tile_idx = tz * slot->grid_w + tx;
	int tri_begin = slot->tile_tri_offsets[tile_idx];
	int tri_end = slot->tile_tri_offsets[tile_idx + 1];
	int tile_ntris = tri_end - tri_begin;
	float tile_world = slot->cfg.tileSize * slot->cfg.cs;
	rcConfig cfg = slot->cfg;
	unsigned char *nav_data = NULL;
	int nav_data_size = 0;
	dtNavMeshCreateParams params;
	float offmesh_verts[RECAST_MAX_TILE_OFFMESH * 6];
	float offmesh_rad[RECAST_MAX_TILE_OFFMESH];
	unsigned short offmesh_flags[RECAST_MAX_TILE_OFFMESH];
	unsigned char offmesh_areas[RECAST_MAX_TILE_OFFMESH];
	unsigned char offmesh_dir[RECAST_MAX_TILE_OFFMESH];
	unsigned int offmesh_uid[RECAST_MAX_TILE_OFFMESH];
	int offmesh_count = 0;
	int i;

	slot->nav_mesh->removeTile(slot->nav_mesh->getTileRefAt(tx, tz, 0), NULL, NULL);

	if (tile_ntris <= 0)
		return;

	if (tile_ntris > tmp->tri_cap)
	{
		int next = tile_ntris * 2;
		unsigned char *na = (unsigned char *)realloc(tmp->tri_areas, (size_t)next);
		int *ni = (int *)realloc(tmp->tri_indices, (size_t)next * 3u * sizeof(int));
		if (!na || !ni)
		{
			if (na) tmp->tri_areas = na;
			if (ni) tmp->tri_indices = ni;
			return;
		}
		tmp->tri_areas = na;
		tmp->tri_indices = ni;
		tmp->tri_cap = next;
	}

	cfg.bmin[0] = slot->bmin[0] + tx * tile_world - cfg.borderSize * cfg.cs;
	cfg.bmin[1] = slot->bmin[1];
	cfg.bmin[2] = slot->bmin[2] + tz * tile_world - cfg.borderSize * cfg.cs;
	cfg.bmax[0] = slot->bmin[0] + (tx + 1) * tile_world + cfg.borderSize * cfg.cs;
	cfg.bmax[1] = slot->bmax[1];
	cfg.bmax[2] = slot->bmin[2] + (tz + 1) * tile_world + cfg.borderSize * cfg.cs;

	tmp->release_tile();
	tmp->solid = rcAllocHeightfield();
	if (!tmp->solid || !rcCreateHeightfield(&ctx->ctx, *tmp->solid, cfg.width, cfg.height,
			cfg.bmin, cfg.bmax, cfg.cs, cfg.ch))
	{
		tmp->release_tile();
		return;
	}

	for (i = 0; i < tile_ntris; i++)
	{
		int tri_id = slot->tile_tri_indices[tri_begin + i];
		tmp->tri_indices[i * 3 + 0] = ctx->tris[tri_id * 3 + 0];
		tmp->tri_indices[i * 3 + 1] = ctx->tris[tri_id * 3 + 1];
		tmp->tri_indices[i * 3 + 2] = ctx->tris[tri_id * 3 + 2];
	}
	memset(tmp->tri_areas, 0, (size_t)tile_ntris);
	rcMarkWalkableTriangles(&ctx->ctx, cfg.walkableSlopeAngle, ctx->verts, ctx->nverts,
		tmp->tri_indices, tile_ntris, tmp->tri_areas);

	/* Preserve caller-supplied area tag (static BSP vs Forge scenery) on walkable triangles. */
	for (i = 0; i < tile_ntris; i++)
	{
		if (tmp->tri_areas[i] == RC_WALKABLE_AREA)
		{
			int tri_id = slot->tile_tri_indices[tri_begin + i];
			unsigned char src_area = ctx->tri_areas[tri_id];
			tmp->tri_areas[i] = src_area ? src_area : (unsigned char)RECAST_AREA_STATIC_BSP;
		}
	}

	if (!rcRasterizeTriangles(&ctx->ctx, ctx->verts, ctx->nverts, tmp->tri_indices,
			tmp->tri_areas, tile_ntris, *tmp->solid, cfg.walkableClimb))
	{
		tmp->release_tile();
		return;
	}

	rcFilterLowHangingWalkableObstacles(&ctx->ctx, cfg.walkableClimb, *tmp->solid);
	rcFilterLedgeSpans(&ctx->ctx, cfg.walkableHeight, cfg.walkableClimb, *tmp->solid);
	rcFilterWalkableLowHeightSpans(&ctx->ctx, cfg.walkableHeight, *tmp->solid);

	tmp->chf = rcAllocCompactHeightfield();
	if (!tmp->chf || !rcBuildCompactHeightfield(&ctx->ctx, cfg.walkableHeight, cfg.walkableClimb,
			*tmp->solid, *tmp->chf))
	{
		tmp->release_tile();
		return;
	}
	rcFreeHeightField(tmp->solid);
	tmp->solid = NULL;

	if (!rcErodeWalkableArea(&ctx->ctx, cfg.walkableRadius, *tmp->chf))
	{
		tmp->release_tile();
		return;
	}
	if (!rcBuildDistanceField(&ctx->ctx, *tmp->chf))
	{
		tmp->release_tile();
		return;
	}
	if (!rcBuildRegions(&ctx->ctx, *tmp->chf, cfg.borderSize, cfg.minRegionArea, cfg.mergeRegionArea))
	{
		tmp->release_tile();
		return;
	}

	tmp->cset = rcAllocContourSet();
	if (!tmp->cset || !rcBuildContours(&ctx->ctx, *tmp->chf, cfg.maxSimplificationError,
			cfg.maxEdgeLen, *tmp->cset))
	{
		tmp->release_tile();
		return;
	}

	tmp->pmesh = rcAllocPolyMesh();
	if (!tmp->pmesh || !rcBuildPolyMesh(&ctx->ctx, *tmp->cset, cfg.maxVertsPerPoly, *tmp->pmesh))
	{
		tmp->release_tile();
		return;
	}

	tmp->dmesh = rcAllocPolyMeshDetail();
	if (!tmp->dmesh || !rcBuildPolyMeshDetail(&ctx->ctx, *tmp->pmesh, *tmp->chf,
			cfg.detailSampleDist, cfg.detailSampleMaxError, *tmp->dmesh))
	{
		tmp->release_tile();
		return;
	}
	rcFreeCompactHeightfield(tmp->chf);
	tmp->chf = NULL;
	rcFreeContourSet(tmp->cset);
	tmp->cset = NULL;

	if (tmp->pmesh->npolys <= 0 || tmp->pmesh->nverts <= 0)
	{
		tmp->release_tile();
		return;
	}

	for (i = 0; i < tmp->pmesh->npolys; i++)
	{
		unsigned char area = tmp->pmesh->areas[i];
		if (area == RECAST_AREA_FORGE_SCENERY)
			tmp->pmesh->flags[i] = RECAST_POLYFLAG_WALK | RECAST_POLYFLAG_FORGE;
		else if (area == RECAST_AREA_OFFMESH)
			tmp->pmesh->flags[i] = RECAST_POLYFLAG_WALK | RECAST_POLYFLAG_OFFMESH;
		else if (area != RECAST_AREA_NULL)
			tmp->pmesh->flags[i] = RECAST_POLYFLAG_WALK;
	}

	memset(&params, 0, sizeof(params));
	params.verts = tmp->pmesh->verts;
	params.vertCount = tmp->pmesh->nverts;
	params.polys = tmp->pmesh->polys;
	params.polyAreas = tmp->pmesh->areas;
	params.polyFlags = tmp->pmesh->flags;
	params.polyCount = tmp->pmesh->npolys;
	params.nvp = tmp->pmesh->nvp;
	params.detailMeshes = tmp->dmesh->meshes;
	params.detailVerts = tmp->dmesh->verts;
	params.detailVertsCount = tmp->dmesh->nverts;
	params.detailTris = tmp->dmesh->tris;
	params.detailTriCount = tmp->dmesh->ntris;
	params.walkableHeight = (cfg.walkableHeight * cfg.ch);
	params.walkableRadius = (cfg.walkableRadius * cfg.cs);
	params.walkableClimb = (cfg.walkableClimb * cfg.ch);
	params.tileX = tx;
	params.tileY = tz;
	params.tileLayer = 0;
	rcVcopy(params.bmin, tmp->pmesh->bmin);
	rcVcopy(params.bmax, tmp->pmesh->bmax);
	params.cs = cfg.cs;
	params.ch = cfg.ch;
	params.buildBvTree = true;

	if (mesh_kind == RECAST_MESH_INFANTRY && ctx->offmesh_count > 0 && tile_world > 0.0f)
	{
		for (i = 0; i < ctx->offmesh_count && offmesh_count < RECAST_MAX_TILE_OFFMESH; i++)
		{
			OffMeshLink const *lnk = &ctx->offmesh_links[i];
			int ltx = (int)floorf((lnk->start_rc[0] - slot->bmin[0]) / tile_world);
			int ltz = (int)floorf((lnk->start_rc[2] - slot->bmin[2]) / tile_world);

			if (ltx < 0) ltx = 0;
			if (ltz < 0) ltz = 0;
			if (ltx >= slot->grid_w) ltx = slot->grid_w - 1;
			if (ltz >= slot->grid_h) ltz = slot->grid_h - 1;
			if (ltx != tx || ltz != tz)
				continue;

			memcpy(&offmesh_verts[offmesh_count * 6 + 0], lnk->start_rc, sizeof(float) * 3u);
			memcpy(&offmesh_verts[offmesh_count * 6 + 3], lnk->end_rc, sizeof(float) * 3u);
			offmesh_rad[offmesh_count] = lnk->radius;
			offmesh_flags[offmesh_count] = lnk->flags;
			offmesh_areas[offmesh_count] = lnk->area;
			offmesh_dir[offmesh_count] = lnk->bidir;
			offmesh_uid[offmesh_count] = lnk->user_id;
			offmesh_count++;
		}
		if (offmesh_count > 0)
		{
			params.offMeshConVerts = offmesh_verts;
			params.offMeshConRad = offmesh_rad;
			params.offMeshConFlags = offmesh_flags;
			params.offMeshConAreas = offmesh_areas;
			params.offMeshConDir = offmesh_dir;
			params.offMeshConUserID = offmesh_uid;
			params.offMeshConCount = offmesh_count;
		}
	}

	if (dtCreateNavMeshData(&params, &nav_data, &nav_data_size))
	{
		if (dtStatusFailed(slot->nav_mesh->addTile(nav_data, nav_data_size, DT_TILE_FREE_DATA, 0, NULL)))
			dtFree(nav_data);
	}
	tmp->release_tile();
}

extern "C" {

struct recast_nav_context *recast_nav_create(void)
{
	struct recast_nav_context *ctx = (struct recast_nav_context *)calloc(1, sizeof(struct recast_nav_context));
	if (!ctx)
		return NULL;
	new (&ctx->ctx) rcContext(false);
	new (&ctx->filter) dtQueryFilter();
	ctx->filter.setIncludeFlags(RECAST_POLYFLAG_WALK | RECAST_POLYFLAG_OFFMESH);
	ctx->filter.setExcludeFlags(0);
	recast_nav_begin_geometry(ctx);
	return ctx;
}

void recast_nav_destroy(struct recast_nav_context *ctx)
{
	int i;
	if (!ctx)
		return;
	for (i = 0; i < RECAST_MESH_COUNT; i++)
		release_slot(&ctx->slots[i]);
	free(ctx->verts);
	free(ctx->tris);
	free(ctx->tri_areas);
	free(ctx->tri_xz_bounds);
	free(ctx);
}

void recast_nav_clear(struct recast_nav_context *ctx)
{
	int i;
	if (!ctx)
		return;
	for (i = 0; i < RECAST_MESH_COUNT; i++)
		release_slot(&ctx->slots[i]);
	recast_nav_begin_geometry(ctx);
}

void recast_nav_begin_geometry(struct recast_nav_context *ctx)
{
	if (!ctx)
		return;
	ctx->nverts = 0;
	ctx->ntris = 0;
	ctx->static_nverts = 0;
	ctx->static_ntris = 0;
	ctx->offmesh_count = 0;
	ctx->geom_bmin[0] = ctx->geom_bmin[1] = ctx->geom_bmin[2] = FLT_MAX;
	ctx->geom_bmax[0] = ctx->geom_bmax[1] = ctx->geom_bmax[2] = -FLT_MAX;
}

int recast_nav_add_triangle_halo(
	struct recast_nav_context *ctx,
	float const v0[3],
	float const v1[3],
	float const v2[3],
	unsigned char area)
{
	float r0[3], r1[3], r2[3];
	int base_v;
	int t;

	if (!ctx || !v0 || !v1 || !v2)
		return 0;

	halo_to_recast(v0, r0);
	halo_to_recast(v1, r1);
	halo_to_recast(v2, r2);

	if (!isfinite(r0[0]) || !isfinite(r0[1]) || !isfinite(r0[2]) ||
		!isfinite(r1[0]) || !isfinite(r1[1]) || !isfinite(r1[2]) ||
		!isfinite(r2[0]) || !isfinite(r2[1]) || !isfinite(r2[2]))
	{
		return 0;
	}

	if (!ensure_vert_capacity(ctx, ctx->nverts + 3) || !ensure_tri_capacity(ctx, ctx->ntris + 1))
		return 0;

	base_v = ctx->nverts;
	rcVcopy(&ctx->verts[(base_v + 0) * 3], r0);
	rcVcopy(&ctx->verts[(base_v + 1) * 3], r1);
	rcVcopy(&ctx->verts[(base_v + 2) * 3], r2);
	ctx->nverts += 3;

	t = ctx->ntris++;
	ctx->tris[t * 3 + 0] = base_v + 0;
	ctx->tris[t * 3 + 1] = base_v + 1;
	ctx->tris[t * 3 + 2] = base_v + 2;
	ctx->tri_areas[t] = area;

	float min_x = r0[0], max_x = r0[0];
	float min_y = r0[1], max_y = r0[1];
	float min_z = r0[2], max_z = r0[2];
	if (r1[0] < min_x) min_x = r1[0];
	if (r1[0] > max_x) max_x = r1[0];
	if (r1[1] < min_y) min_y = r1[1];
	if (r1[1] > max_y) max_y = r1[1];
	if (r1[2] < min_z) min_z = r1[2];
	if (r1[2] > max_z) max_z = r1[2];
	if (r2[0] < min_x) min_x = r2[0];
	if (r2[0] > max_x) max_x = r2[0];
	if (r2[1] < min_y) min_y = r2[1];
	if (r2[1] > max_y) max_y = r2[1];
	if (r2[2] < min_z) min_z = r2[2];
	if (r2[2] > max_z) max_z = r2[2];

	ctx->tri_xz_bounds[t * 4 + 0] = min_x;
	ctx->tri_xz_bounds[t * 4 + 1] = min_z;
	ctx->tri_xz_bounds[t * 4 + 2] = max_x;
	ctx->tri_xz_bounds[t * 4 + 3] = max_z;

	if (min_x < ctx->geom_bmin[0]) ctx->geom_bmin[0] = min_x;
	if (min_y < ctx->geom_bmin[1]) ctx->geom_bmin[1] = min_y;
	if (min_z < ctx->geom_bmin[2]) ctx->geom_bmin[2] = min_z;
	if (max_x > ctx->geom_bmax[0]) ctx->geom_bmax[0] = max_x;
	if (max_y > ctx->geom_bmax[1]) ctx->geom_bmax[1] = max_y;
	if (max_z > ctx->geom_bmax[2]) ctx->geom_bmax[2] = max_z;
	return 1;
}

int recast_nav_build_init(struct recast_nav_context *ctx, int build_vehicle_mesh)
{
	int kind;

	if (!ctx || ctx->ntris <= 0)
		return 0;

	for (kind = 0; kind < RECAST_MESH_COUNT; kind++)
		release_slot(&ctx->slots[kind]);

	for (kind = 0; kind < RECAST_MESH_COUNT; kind++)
	{
		MeshSlot *slot = &ctx->slots[kind];
		if (kind == RECAST_MESH_VEHICLE && !build_vehicle_mesh)
			continue;
		slot->enabled = true;
		if (!compute_mesh_grid(kind, ctx->geom_bmin, ctx->geom_bmax, slot) ||
			!init_detour_mesh(slot) ||
			!build_tile_index(ctx, slot, false))
		{
			release_slot(slot);
			return 0;
		}
		slot->initialized = true;
	}
	return 1;
}

int recast_nav_build_tiles_step(struct recast_nav_context *ctx, int max_tiles)
{
	BuildTemp tmp;
	int baked_now = 0;
	int remaining = 0;
	int kind;

	if (!ctx)
		return 0;

	for (kind = 0; kind < RECAST_MESH_COUNT; kind++)
	{
		MeshSlot *slot = &ctx->slots[kind];
		if (!slot->enabled || !slot->initialized || !slot->tile_dirty)
			continue;

		while (slot->next_tile < slot->total_tiles)
		{
			int idx = slot->next_tile;
			if (slot->tile_dirty[idx])
			{
				int tx = idx % slot->grid_w;
				int tz = idx / slot->grid_w;
				if (max_tiles > 0 && baked_now >= max_tiles)
					break;
				bake_single_tile(ctx, slot, kind, tx, tz, &tmp);
				slot->tile_dirty[idx] = 0;
				slot->baked_tiles++;
				baked_now++;
			}
			slot->next_tile++;
		}
		if (slot->next_tile >= slot->total_tiles)
			slot->ready = true;
		remaining += (slot->total_tiles - slot->baked_tiles);
	}
	return remaining;
}

int recast_nav_rebake_bounds_halo(
	struct recast_nav_context *ctx,
	float const bmin_halo[3],
	float const bmax_halo[3])
{
	float ra[3], rb[3];
	float xmin, xmax, zmin, zmax;
	BuildTemp tmp;
	int rebaked = 0;
	int kind;

	if (!ctx || ctx->ntris <= 0 || !bmin_halo || !bmax_halo)
		return 0;

	halo_to_recast(bmin_halo, ra);
	halo_to_recast(bmax_halo, rb);
	xmin = ra[0] < rb[0] ? ra[0] : rb[0];
	xmax = ra[0] > rb[0] ? ra[0] : rb[0];
	zmin = ra[2] < rb[2] ? ra[2] : rb[2];
	zmax = ra[2] > rb[2] ? ra[2] : rb[2];

	for (kind = 0; kind < RECAST_MESH_COUNT; kind++)
	{
		MeshSlot *slot = &ctx->slots[kind];
		float tile_world, border_world;
		int tx0, tz0, tx1, tz1, tx, tz;

		if (!slot->enabled || !slot->initialized || !build_tile_index(ctx, slot, true))
			continue;

		tile_world = slot->cfg.tileSize * slot->cfg.cs;
		border_world = slot->cfg.borderSize * slot->cfg.cs;
		tx0 = (int)floorf((xmin - border_world - slot->bmin[0]) / tile_world);
		tz0 = (int)floorf((zmin - border_world - slot->bmin[2]) / tile_world);
		tx1 = (int)floorf((xmax + border_world - slot->bmin[0]) / tile_world);
		tz1 = (int)floorf((zmax + border_world - slot->bmin[2]) / tile_world);

		if (tx0 < 0) tx0 = 0;
		if (tz0 < 0) tz0 = 0;
		if (tx1 >= slot->grid_w) tx1 = slot->grid_w - 1;
		if (tz1 >= slot->grid_h) tz1 = slot->grid_h - 1;

		for (tz = tz0; tz <= tz1; tz++)
		{
			for (tx = tx0; tx <= tx1; tx++)
			{
				bake_single_tile(ctx, slot, kind, tx, tz, &tmp);
				slot->tile_dirty[tz * slot->grid_w + tx] = 0;
				rebaked++;
			}
		}
		slot->ready = true;
	}
	return rebaked;
}

void recast_nav_mark_static_end(struct recast_nav_context *ctx)
{
	if (!ctx)
		return;
	ctx->static_nverts = ctx->nverts;
	ctx->static_ntris = ctx->ntris;
}

void recast_nav_reset_dynamic_geometry(struct recast_nav_context *ctx)
{
	int i;
	if (!ctx)
		return;
	ctx->nverts = ctx->static_nverts;
	ctx->ntris = ctx->static_ntris;
	ctx->geom_bmin[0] = ctx->geom_bmin[1] = ctx->geom_bmin[2] = FLT_MAX;
	ctx->geom_bmax[0] = ctx->geom_bmax[1] = ctx->geom_bmax[2] = -FLT_MAX;
	for (i = 0; i < ctx->nverts; i++)
	{
		float const *v = &ctx->verts[i * 3];
		if (v[0] < ctx->geom_bmin[0]) ctx->geom_bmin[0] = v[0];
		if (v[1] < ctx->geom_bmin[1]) ctx->geom_bmin[1] = v[1];
		if (v[2] < ctx->geom_bmin[2]) ctx->geom_bmin[2] = v[2];
		if (v[0] > ctx->geom_bmax[0]) ctx->geom_bmax[0] = v[0];
		if (v[1] > ctx->geom_bmax[1]) ctx->geom_bmax[1] = v[1];
		if (v[2] > ctx->geom_bmax[2]) ctx->geom_bmax[2] = v[2];
	}
}

int recast_nav_rebuild_tile_index_keep_dirty(struct recast_nav_context *ctx)
{
	int kind;
	int ok = 0;

	if (!ctx)
		return 0;
	for (kind = 0; kind < RECAST_MESH_COUNT; kind++)
	{
		MeshSlot *slot = &ctx->slots[kind];
		if (!slot->enabled || !slot->initialized)
			continue;
		if (build_tile_index(ctx, slot, true))
			ok = 1;
	}
	return ok;
}

int recast_nav_mark_dirty_bounds_halo(
	struct recast_nav_context *ctx,
	float const bmin_halo[3],
	float const bmax_halo[3])
{
	float ra[3], rb[3];
	float xmin, xmax, zmin, zmax;
	int marked = 0;
	int kind;

	if (!ctx || ctx->ntris <= 0 || !bmin_halo || !bmax_halo)
		return 0;

	halo_to_recast(bmin_halo, ra);
	halo_to_recast(bmax_halo, rb);
	xmin = ra[0] < rb[0] ? ra[0] : rb[0];
	xmax = ra[0] > rb[0] ? ra[0] : rb[0];
	zmin = ra[2] < rb[2] ? ra[2] : rb[2];
	zmax = ra[2] > rb[2] ? ra[2] : rb[2];

	for (kind = 0; kind < RECAST_MESH_COUNT; kind++)
	{
		MeshSlot *slot = &ctx->slots[kind];
		float tile_world, border_world;
		int tx0, tz0, tx1, tz1, tx, tz;

		if (!slot->enabled || !slot->initialized || slot->total_tiles <= 0)
			continue;
		if (!slot->tile_dirty)
		{
			slot->tile_dirty = (unsigned char *)calloc((size_t)slot->total_tiles, 1);
			if (!slot->tile_dirty)
				continue;
		}
		tile_world = slot->cfg.tileSize * slot->cfg.cs;
		if (tile_world <= 0.0f)
			continue;
		border_world = slot->cfg.borderSize * slot->cfg.cs;
		tx0 = (int)floorf((xmin - border_world - slot->bmin[0]) / tile_world);
		tz0 = (int)floorf((zmin - border_world - slot->bmin[2]) / tile_world);
		tx1 = (int)floorf((xmax + border_world - slot->bmin[0]) / tile_world);
		tz1 = (int)floorf((zmax + border_world - slot->bmin[2]) / tile_world);

		if (tx0 < 0) tx0 = 0;
		if (tz0 < 0) tz0 = 0;
		if (tx1 >= slot->grid_w) tx1 = slot->grid_w - 1;
		if (tz1 >= slot->grid_h) tz1 = slot->grid_h - 1;

		for (tz = tz0; tz <= tz1; tz++)
		{
			for (tx = tx0; tx <= tx1; tx++)
			{
				int idx = tz * slot->grid_w + tx;
				if (!slot->tile_dirty[idx])
				{
					slot->tile_dirty[idx] = 1;
					marked++;
				}
			}
		}
	}
	return marked;
}

int recast_nav_step_dirty_tiles(struct recast_nav_context *ctx, int max_tiles)
{
	BuildTemp tmp;
	int baked_now = 0;
	int remaining = 0;
	int kind;

	if (!ctx)
		return 0;

	for (kind = 0; kind < RECAST_MESH_COUNT; kind++)
	{
		MeshSlot *slot = &ctx->slots[kind];
		int idx;

		if (!slot->enabled || !slot->initialized || !slot->tile_dirty || !slot->tile_tri_offsets ||
			(slot->tile_tri_count > 0 && !slot->tile_tri_indices))
			continue;

		for (idx = 0; idx < slot->total_tiles; idx++)
		{
			if (!slot->tile_dirty[idx])
				continue;
			if (max_tiles <= 0 || baked_now < max_tiles)
			{
				int tx = idx % slot->grid_w;
				int tz = idx / slot->grid_w;
				bake_single_tile(ctx, slot, kind, tx, tz, &tmp);
				slot->tile_dirty[idx] = 0;
				baked_now++;
			}
			else
			{
				remaining++;
			}
		}
		slot->ready = true;
	}
	return remaining;
}

int recast_nav_point_in_bounds_halo(struct recast_nav_context const *ctx, float const pt_halo[3])
{
	MeshSlot const *slot;
	float r_pt[3];

	if (!ctx || !pt_halo)
		return 0;
	slot = &ctx->slots[RECAST_MESH_INFANTRY];
	if (!slot->initialized)
		return 0;
	halo_to_recast(pt_halo, r_pt);
	return (r_pt[0] >= slot->bmin[0] - 0.5f && r_pt[0] <= slot->bmax[0] + 0.5f &&
		r_pt[2] >= slot->bmin[2] - 0.5f && r_pt[2] <= slot->bmax[2] + 0.5f &&
		r_pt[1] >= slot->bmin[1] - 2.0f && r_pt[1] <= slot->bmax[1] + 2.0f) ? 1 : 0;
}

void recast_nav_clear_offmesh_links(struct recast_nav_context *ctx)
{
	if (!ctx)
		return;
	ctx->offmesh_count = 0;
}

int recast_nav_add_offmesh_link_halo(
	struct recast_nav_context *ctx,
	float const start_halo[3],
	float const end_halo[3],
	float radius,
	int bidirectional,
	unsigned int link_kind)
{
	OffMeshLink *lnk;

	if (!ctx || !start_halo || !end_halo || ctx->offmesh_count >= RECAST_MAX_OFFMESH_LINKS)
		return 0;
	lnk = &ctx->offmesh_links[ctx->offmesh_count++];
	halo_to_recast(start_halo, lnk->start_rc);
	halo_to_recast(end_halo, lnk->end_rc);
	lnk->radius = radius > 0.1f ? radius : 0.45f;
	lnk->bidir = bidirectional ? 1 : 0;
	lnk->area = RECAST_AREA_OFFMESH;
	lnk->flags = RECAST_POLYFLAG_WALK | RECAST_POLYFLAG_OFFMESH;
	lnk->user_id = (link_kind << 16) | (unsigned int)(ctx->offmesh_count & 0xFFFF);
	return 1;
}

int recast_nav_get_offmesh_link_count(struct recast_nav_context const *ctx)
{
	return ctx ? ctx->offmesh_count : 0;
}

static void clear_offmesh_by_kind(struct recast_nav_context *ctx, unsigned int link_kind)
{
	int write_idx = 0;
	int i;

	for (i = 0; i < ctx->offmesh_count; i++)
	{
		unsigned int k = (ctx->offmesh_links[i].user_id >> 16) & 0xFFFFu;
		if (k != link_kind)
			ctx->offmesh_links[write_idx++] = ctx->offmesh_links[i];
	}
	ctx->offmesh_count = write_idx;
}

int recast_nav_generate_dropdown_links(
	struct recast_nav_context *ctx,
	int mesh_kind,
	float min_drop,
	float max_drop,
	int max_links)
{
	MeshSlot *slot;
	dtNavMesh const *nav;
	int added = 0;
	int pass;
	int max_tiles;

	if (!ctx || mesh_kind != RECAST_MESH_INFANTRY || max_links <= 0 || max_drop <= min_drop)
		return 0;
	slot = &ctx->slots[mesh_kind];
	if (!slot->ready || !slot->nav_mesh || !slot->nav_query)
		return 0;
	if (!slot->tile_dirty && slot->total_tiles > 0)
	{
		slot->tile_dirty = (unsigned char *)calloc((size_t)slot->total_tiles, 1);
		if (!slot->tile_dirty)
			return 0;
	}

	int removed = 0;
	for (int k = 0; k < ctx->offmesh_count; k++)
	{
		if (((ctx->offmesh_links[k].user_id >> 16) & 0xFFFFu) == RECAST_OFFMESH_DROPDOWN)
		{
			float h_old[3], bmin_old[3], bmax_old[3];
			recast_to_halo(ctx->offmesh_links[k].start_rc, h_old);
			bmin_old[0] = h_old[0] - 0.1f; bmin_old[1] = h_old[1] - 0.1f; bmin_old[2] = h_old[2] - 0.1f;
			bmax_old[0] = h_old[0] + 0.1f; bmax_old[1] = h_old[1] + 0.1f; bmax_old[2] = h_old[2] + 0.1f;
			{
				float ra[3], rb[3], tile_world, border_world;
				int tx0, tz0, tx1, tz1, tx, tz;
				halo_to_recast(bmin_old, ra);
				halo_to_recast(bmax_old, rb);
				tile_world = slot->cfg.tileSize * slot->cfg.cs;
				border_world = slot->cfg.borderSize * slot->cfg.cs;
				tx0 = (int)floorf(((ra[0] < rb[0] ? ra[0] : rb[0]) - border_world - slot->bmin[0]) / tile_world);
				tz0 = (int)floorf(((ra[2] < rb[2] ? ra[2] : rb[2]) - border_world - slot->bmin[2]) / tile_world);
				tx1 = (int)floorf(((ra[0] > rb[0] ? ra[0] : rb[0]) + border_world - slot->bmin[0]) / tile_world);
				tz1 = (int)floorf(((ra[2] > rb[2] ? ra[2] : rb[2]) + border_world - slot->bmin[2]) / tile_world);
				if (tx0 < 0) tx0 = 0;
				if (tz0 < 0) tz0 = 0;
				if (tx1 >= slot->grid_w) tx1 = slot->grid_w - 1;
				if (tz1 >= slot->grid_h) tz1 = slot->grid_h - 1;
				if (slot->tile_dirty)
				{
					for (tz = tz0; tz <= tz1; tz++)
						for (tx = tx0; tx <= tx1; tx++)
							slot->tile_dirty[tz * slot->grid_w + tx] = 1;
				}
			}
			removed++;
		}
	}
	clear_offmesh_by_kind(ctx, RECAST_OFFMESH_DROPDOWN);
	nav = slot->nav_mesh;
	max_tiles = nav->getMaxTiles();

	for (pass = 0; pass < 2 && added < max_links; pass++)
	{
		unsigned char wanted_area = (pass == 0) ? RECAST_AREA_FORGE_SCENERY : RECAST_AREA_STATIC_BSP;
		int ti;

		for (ti = 0; ti < max_tiles && added < max_links; ti++)
		{
			dtMeshTile const *tile = nav->getTile(ti);
			dtPolyRef base_ref;
			int p;

			if (!tile || !tile->header)
				continue;
			base_ref = nav->getTileRef(tile);

			for (p = 0; p < tile->header->polyCount && added < max_links; p++)
			{
				dtPoly const *poly = &tile->polys[p];
				dtPolyRef poly_ref;
				float cent[3] = { 0.0f, 0.0f, 0.0f };
				int nv = (int)poly->vertCount;
				int j;

				if (poly->getType() == DT_POLYTYPE_OFFMESH_CONNECTION ||
					poly->getArea() != wanted_area || nv < 3)
					continue;
				poly_ref = base_ref | (dtPolyRef)p;

				for (j = 0; j < nv; j++)
				{
					float const *pv = &tile->verts[poly->verts[j] * 3];
					cent[0] += pv[0];
					cent[1] += pv[1];
					cent[2] += pv[2];
				}
				cent[0] /= (float)nv;
				cent[1] /= (float)nv;
				cent[2] /= (float)nv;

				for (j = 0; j < nv && added < max_links; j++)
				{
					float const *va;
					float const *vb;
					float ex, ez, elen, nx, nz;
					float mid[3], start_rc[3], probe_rc[3], land_rc[3];
					float ext[3];
					dtPolyRef land_ref = 0;
					float sy, ly, drop, gx, gz;
					float h_start[3], h_end[3], bmin_h[3], bmax_h[3];
					int k;
					int dup = 0;

					if (poly->neis[j] != 0)
						continue;
					va = &tile->verts[poly->verts[j] * 3];
					vb = &tile->verts[poly->verts[(j + 1) % nv] * 3];
					ex = vb[0] - va[0];
					ez = vb[2] - va[2];
					elen = sqrtf(ex * ex + ez * ez);
					if (elen < 0.35f)
						continue;

					mid[0] = 0.5f * (va[0] + vb[0]);
					mid[1] = 0.5f * (va[1] + vb[1]);
					mid[2] = 0.5f * (va[2] + vb[2]);

					nx = ez / elen;
					nz = -ex / elen;
					if (nx * (mid[0] - cent[0]) + nz * (mid[2] - cent[2]) < 0.0f)
					{
						nx = -nx;
						nz = -nz;
					}

					start_rc[0] = mid[0] - nx * 0.25f;
					start_rc[1] = mid[1];
					start_rc[2] = mid[2] - nz * 0.25f;
					if (dtStatusSucceed(slot->nav_query->getPolyHeight(poly_ref, start_rc, &sy)))
						start_rc[1] = sy;

					probe_rc[0] = mid[0] + nx * 0.70f;
					probe_rc[1] = start_rc[1] - 0.5f * (min_drop + max_drop);
					probe_rc[2] = mid[2] + nz * 0.70f;
					ext[0] = 0.50f;
					ext[1] = 0.5f * (max_drop - min_drop) + 0.35f;
					ext[2] = 0.50f;

					if (dtStatusFailed(slot->nav_query->findNearestPoly(probe_rc, ext, &ctx->filter,
							&land_ref, land_rc)) || !land_ref || land_ref == poly_ref)
						continue;

					if (dtStatusSucceed(slot->nav_query->getPolyHeight(land_ref, land_rc, &ly)))
						land_rc[1] = ly;
					drop = start_rc[1] - land_rc[1];
					if (drop < min_drop || drop > max_drop)
						continue;

					gx = land_rc[0] - start_rc[0];
					gz = land_rc[2] - start_rc[2];
					if (gx * gx + gz * gz > (1.65f * 1.65f))
						continue;

					for (k = 0; k < ctx->offmesh_count; k++)
					{
						float dx = ctx->offmesh_links[k].start_rc[0] - start_rc[0];
						float dy = ctx->offmesh_links[k].start_rc[1] - start_rc[1];
						float dz = ctx->offmesh_links[k].start_rc[2] - start_rc[2];
						if (dx * dx + dy * dy + dz * dz < (2.0f * 2.0f))
						{
							dup = 1;
							break;
						}
					}
					if (dup)
						continue;

					recast_to_halo(start_rc, h_start);
					recast_to_halo(land_rc, h_end);
					if (recast_nav_add_offmesh_link_halo(ctx, h_start, h_end, 0.45f, 0, RECAST_OFFMESH_DROPDOWN))
					{
						float ra[3], rb[3], tile_world, border_world;
						int tx0, tz0, tx1, tz1, tx, tz;
						bmin_h[0] = h_start[0] - 0.1f; bmin_h[1] = h_start[1] - 0.1f; bmin_h[2] = h_start[2] - 0.1f;
						bmax_h[0] = h_start[0] + 0.1f; bmax_h[1] = h_start[1] + 0.1f; bmax_h[2] = h_start[2] + 0.1f;
						halo_to_recast(bmin_h, ra);
						halo_to_recast(bmax_h, rb);
						tile_world = slot->cfg.tileSize * slot->cfg.cs;
						border_world = slot->cfg.borderSize * slot->cfg.cs;
						tx0 = (int)floorf(((ra[0] < rb[0] ? ra[0] : rb[0]) - border_world - slot->bmin[0]) / tile_world);
						tz0 = (int)floorf(((ra[2] < rb[2] ? ra[2] : rb[2]) - border_world - slot->bmin[2]) / tile_world);
						tx1 = (int)floorf(((ra[0] > rb[0] ? ra[0] : rb[0]) + border_world - slot->bmin[0]) / tile_world);
						tz1 = (int)floorf(((ra[2] > rb[2] ? ra[2] : rb[2]) + border_world - slot->bmin[2]) / tile_world);
						if (tx0 < 0) tx0 = 0;
						if (tz0 < 0) tz0 = 0;
						if (tx1 >= slot->grid_w) tx1 = slot->grid_w - 1;
						if (tz1 >= slot->grid_h) tz1 = slot->grid_h - 1;
						if (slot->tile_dirty)
						{
							for (tz = tz0; tz <= tz1; tz++)
								for (tx = tx0; tx <= tx1; tx++)
									slot->tile_dirty[tz * slot->grid_w + tx] = 1;
						}
						added++;
					}
				}
			}
		}
	}

	if (added > 0 || removed > 0)
	{
		if (!slot->tile_tri_offsets && ctx->ntris > 0)
			build_tile_index(ctx, slot, true);
		if (slot->tile_tri_offsets && slot->tile_dirty &&
			(slot->tile_tri_count == 0 || slot->tile_tri_indices))
		{
			BuildTemp tmp;
			for (int idx = 0; idx < slot->total_tiles; idx++)
			{
				if (!slot->tile_dirty[idx])
					continue;
				bake_single_tile(ctx, slot, mesh_kind, idx % slot->grid_w, idx / slot->grid_w, &tmp);
				slot->tile_dirty[idx] = 0;
			}
		}
	}
	return added;
}

int recast_nav_is_ready(struct recast_nav_context const *ctx, int mesh_kind)
{
	if (!ctx || mesh_kind < 0 || mesh_kind >= RECAST_MESH_COUNT)
		return 0;
	return ctx->slots[mesh_kind].ready ? 1 : 0;
}

void recast_nav_get_stats(
	struct recast_nav_context const *ctx,
	int mesh_kind,
	struct recast_nav_stats *out_stats)
{
	MeshSlot const *slot;
	int i;

	if (!out_stats)
		return;
	memset(out_stats, 0, sizeof(*out_stats));
	if (!ctx || mesh_kind < 0 || mesh_kind >= RECAST_MESH_COUNT)
		return;

	out_stats->input_verts = ctx->nverts;
	out_stats->input_tris = ctx->ntris;
	slot = &ctx->slots[mesh_kind];
	if (!slot->enabled || !slot->initialized)
		return;

	out_stats->ready = slot->ready ? 1 : 0;
	out_stats->grid_w = slot->grid_w;
	out_stats->grid_h = slot->grid_h;
	out_stats->total_tiles = slot->total_tiles;
	out_stats->baked_tiles = slot->baked_tiles;
	out_stats->pending_tiles = slot->total_tiles - slot->baked_tiles;
	out_stats->cell_size = slot->cfg.cs;

	if (slot->nav_mesh)
	{
		dtNavMesh const *nav = slot->nav_mesh;
		int max_tiles = nav->getMaxTiles();
		for (i = 0; i < max_tiles; i++)
		{
			dtMeshTile const *tile = nav->getTile(i);
			int p;
			if (!tile || !tile->header)
				continue;
			out_stats->poly_count += tile->header->polyCount;
			for (p = 0; p < tile->header->polyCount; p++)
			{
				unsigned char area = tile->polys[p].getArea();
				if (area == RECAST_AREA_FORGE_SCENERY)
					out_stats->forge_poly_count++;
				else if (area == RECAST_AREA_STATIC_BSP)
					out_stats->static_poly_count++;
			}
		}
	}
}

static float polyline_length_rc(float const *pts, int count)
{
	float total = 0.0f;
	int i;
	for (i = 0; i + 1 < count; i++)
	{
		float dx = pts[(i + 1) * 3 + 0] - pts[i * 3 + 0];
		float dy = pts[(i + 1) * 3 + 1] - pts[i * 3 + 1];
		float dz = pts[(i + 1) * 3 + 2] - pts[i * 3 + 2];
		total += sqrtf(dx * dx + dy * dy + dz * dz);
	}
	return total;
}

static int find_raw_straight_path(
	MeshSlot *slot,
	dtQueryFilter const *filter,
	float const r_start[3],
	float const r_end[3],
	float *out_straight_rc,
	int max_straight,
	int *out_partial,
	float *out_length)
{
	float start_nearest[3], end_nearest[3];
	float const half_extents[3] = { 1.5f, 3.0f, 1.5f };
	dtPolyRef start_ref = 0, end_ref = 0;
	dtPolyRef polys[RECAST_MAX_PATH_POLYS];
	int npolys = 0;
	int nstraight = 0;
	int partial = 0;
	float target_pos[3];
	dtStatus st;

	if (out_partial) *out_partial = 0;
	if (out_length) *out_length = 0.0f;

	if (dtStatusFailed(slot->nav_query->findNearestPoly(r_start, half_extents, filter,
			&start_ref, start_nearest)) || !start_ref)
		return 0;
	if (dtStatusFailed(slot->nav_query->findNearestPoly(r_end, half_extents, filter,
			&end_ref, end_nearest)) || !end_ref)
		return 0;

	st = slot->nav_query->findPath(start_ref, end_ref, start_nearest, end_nearest,
		filter, polys, &npolys, RECAST_MAX_PATH_POLYS);
	if (dtStatusFailed(st) || npolys <= 0)
		return 0;

	if ((st & DT_PARTIAL_RESULT) != 0 || polys[npolys - 1] != end_ref)
		partial = 1;

	dtVcopy(target_pos, end_nearest);
	if (polys[npolys - 1] != end_ref)
	{
		slot->nav_query->closestPointOnPoly(polys[npolys - 1], end_nearest, target_pos, NULL);
		partial = 1;
	}

	if (dtStatusFailed(slot->nav_query->findStraightPath(start_nearest, target_pos, polys, npolys,
			out_straight_rc, NULL, NULL, &nstraight, max_straight)) || nstraight <= 0)
		return 0;

	if (out_partial) *out_partial = partial;
	if (out_length) *out_length = polyline_length_rc(out_straight_rc, nstraight);
	return nstraight;
}

int recast_nav_find_path_halo(
	struct recast_nav_context *ctx,
	int mesh_kind,
	float const start_halo[3],
	float const end_halo[3],
	float *out_points_halo,
	int max_points,
	int *out_partial)
{
	MeshSlot *slot;
	float r_start[3], r_end[3];
	float straight[RECAST_MAX_PATH_POLYS * 3];
	int max_straight;
	int nstraight = 0;
	int direct_partial = 0;
	float direct_len = 0.0f;
	int count = 0;
	int i;

	if (out_partial)
		*out_partial = 0;
	if (!ctx || !start_halo || !end_halo || !out_points_halo || max_points <= 0 ||
		mesh_kind < 0 || mesh_kind >= RECAST_MESH_COUNT)
		return 0;

	slot = &ctx->slots[mesh_kind];
	if (!slot->ready || !slot->nav_query)
		return 0;

	halo_to_recast(start_halo, r_start);
	halo_to_recast(end_halo, r_end);

	max_straight = max_points < RECAST_MAX_PATH_POLYS ? max_points : RECAST_MAX_PATH_POLYS;
	nstraight = find_raw_straight_path(
		slot, &ctx->filter, r_start, r_end, straight, max_straight, &direct_partial, &direct_len);

	/* 2-hop teleporter evaluation for arbitrary long-range/island off-mesh teleporters */
	if (mesh_kind == RECAST_MESH_INFANTRY && ctx->offmesh_count > 0)
	{
		float best_len = (nstraight > 0 && direct_partial == 0) ? (direct_len - 8.0f) : FLT_MAX;
		float best_pts[128 * 3];
		int best_n = 0;
		int max_leg = max_straight < 64 ? max_straight : 64;

		for (i = 0; i < ctx->offmesh_count; i++)
		{
			OffMeshLink const *lnk = &ctx->offmesh_links[i];
			unsigned int kind = (lnk->user_id >> 16) & 0xFFFFu;
			int pass, passes;

			if (kind != RECAST_OFFMESH_TELEPORTER)
				continue;

			passes = lnk->bidir ? 2 : 1;
			for (pass = 0; pass < passes; pass++)
			{
				float const *tp_in = (pass == 0) ? lnk->start_rc : lnk->end_rc;
				float const *tp_out = (pass == 0) ? lnk->end_rc : lnk->start_rc;
				float leg1[64 * 3], leg2[64 * 3];
				int n1, n2, p1 = 0, p2 = 0, k;
				float len1 = 0.0f, len2 = 0.0f;

				n1 = find_raw_straight_path(slot, &ctx->filter, r_start, tp_in, leg1, max_leg, &p1, &len1);
				if (n1 <= 0 || p1 != 0 || len1 >= best_len)
					continue;
				n2 = find_raw_straight_path(slot, &ctx->filter, tp_out, r_end, leg2, max_leg, &p2, &len2);
				if (n2 <= 0 || p2 != 0 || (len1 + len2) >= best_len)
					continue;

				best_len = len1 + len2;
				best_n = 0;
				for (k = 0; k < n1 && best_n < 128; k++)
				{
					rcVcopy(&best_pts[best_n * 3], &leg1[k * 3]);
					best_n++;
				}
				for (k = 0; k < n2 && best_n < 128; k++)
				{
					rcVcopy(&best_pts[best_n * 3], &leg2[k * 3]);
					best_n++;
				}
			}
		}

		if (best_n > 0)
		{
			for (i = 0; i < best_n && count < max_points; i++)
			{
				recast_to_halo(&best_pts[i * 3], &out_points_halo[count * 3]);
				count++;
			}
			if (out_partial)
				*out_partial = 0;
			return count;
		}
	}

	if (nstraight <= 0)
		return 0;
	if (out_partial)
		*out_partial = direct_partial;

	for (i = 0; i < nstraight && count < max_points; i++)
	{
		recast_to_halo(&straight[i * 3], &out_points_halo[count * 3]);
		count++;
	}
	return count;
}

int recast_nav_point_on_mesh_halo(
	struct recast_nav_context *ctx,
	int mesh_kind,
	float const pos_halo[3],
	float const extents_halo[3],
	float out_nearest_halo[3])
{
	MeshSlot *slot;
	float r_pos[3], r_ext[3], r_out[3];
	dtPolyRef ref = 0;

	if (!ctx || !pos_halo || !extents_halo || !out_nearest_halo ||
		mesh_kind < 0 || mesh_kind >= RECAST_MESH_COUNT)
		return 0;
	slot = &ctx->slots[mesh_kind];
	if (!slot->ready || !slot->nav_query)
		return 0;

	halo_to_recast(pos_halo, r_pos);
	r_ext[0] = extents_halo[0];
	r_ext[1] = extents_halo[2];
	r_ext[2] = extents_halo[1];

	if (dtStatusFailed(slot->nav_query->findNearestPoly(r_pos, r_ext, &ctx->filter, &ref, r_out)) || !ref)
		return 0;

	recast_to_halo(r_out, out_nearest_halo);
	return 1;
}

int recast_nav_move_along_surface_halo(
	struct recast_nav_context *ctx,
	int mesh_kind,
	float const start_halo[3],
	float const end_halo[3],
	float out_result_halo[3])
{
	MeshSlot *slot;
	float r_start[3], r_end[3], r_nearest[3], r_result[3];
	float const ext[3] = { 1.0f, 2.0f, 1.0f };
	dtPolyRef start_ref = 0;
	dtPolyRef visited[16];
	int nvisited = 0;

	if (!ctx || !start_halo || !end_halo || !out_result_halo ||
		mesh_kind < 0 || mesh_kind >= RECAST_MESH_COUNT)
		return 0;
	slot = &ctx->slots[mesh_kind];
	if (!slot->ready || !slot->nav_query)
		return 0;

	halo_to_recast(start_halo, r_start);
	halo_to_recast(end_halo, r_end);

	if (dtStatusFailed(slot->nav_query->findNearestPoly(r_start, ext, &ctx->filter,
			&start_ref, r_nearest)) || !start_ref)
		return 0;

	if (dtStatusFailed(slot->nav_query->moveAlongSurface(start_ref, r_nearest, r_end,
			&ctx->filter, r_result, visited, &nvisited, 16)))
		return 0;

	if (nvisited > 0)
	{
		float h = r_result[1];
		if (dtStatusSucceed(slot->nav_query->getPolyHeight(visited[nvisited - 1], r_result, &h)))
			r_result[1] = h;
	}
	recast_to_halo(r_result, out_result_halo);
	return 1;
}

static int cover_candidate_rank(struct recast_cover_candidate const *c)
{
	int rank = 0;
	if (c->wall_dist <= 1.2f)
		rank += 2;
	if (c->area == RECAST_AREA_FORGE_SCENERY)
		rank += 1;
	return rank;
}

int recast_nav_sample_cover_candidates_halo(
	struct recast_nav_context *ctx,
	int mesh_kind,
	float const center_halo[3],
	float radius,
	struct recast_cover_candidate *out_candidates,
	int max_candidates)
{
	enum
	{
		COVER_MAX_POLYS = 192,
		COVER_MAX_POOL = 96
	};
	MeshSlot *slot;
	float r_center[3], r_start[3];
	float const ext[3] = { 3.0f, 4.0f, 3.0f };
	dtPolyRef start_ref = 0;
	dtPolyRef poly_refs[COVER_MAX_POLYS];
	float poly_costs[COVER_MAX_POLYS];
	int poly_count = 0;
	struct recast_cover_candidate pool[COVER_MAX_POOL];
	int pool_count = 0;
	dtNavMesh const *nav;
	int i, j;

	if (!ctx || !center_halo || !out_candidates || max_candidates <= 0 || radius <= 0.5f ||
		mesh_kind < 0 || mesh_kind >= RECAST_MESH_COUNT)
		return 0;

	slot = &ctx->slots[mesh_kind];
	if (!slot->ready || !slot->nav_query || !slot->nav_mesh)
		return 0;

	halo_to_recast(center_halo, r_center);
	if (dtStatusFailed(slot->nav_query->findNearestPoly(r_center, ext, &ctx->filter,
			&start_ref, r_start)) || !start_ref)
		return 0;

	if (dtStatusFailed(slot->nav_query->findPolysAroundCircle(start_ref, r_start, radius,
			&ctx->filter, poly_refs, NULL, poly_costs, &poly_count, COVER_MAX_POLYS)) || poly_count <= 0)
		return 0;

	nav = slot->nav_mesh;
	for (i = 0; i < poly_count; i++)
	{
		dtMeshTile const *tile = NULL;
		dtPoly const *poly = NULL;
		float centroid[3] = { 0.0f, 0.0f, 0.0f };
		float sample_pos[3];
		float hit_dist = 999.0f;
		float hit_pos[3] = { 0.0f, 0.0f, 0.0f };
		float hit_norm[3] = { 0.0f, 0.0f, 0.0f };
		float h;
		int v;
		struct recast_cover_candidate cand;
		int dup_idx = -1;

		if (dtStatusFailed(nav->getTileAndPolyByRef(poly_refs[i], &tile, &poly)) ||
			!tile || !poly || poly->getType() == DT_POLYTYPE_OFFMESH_CONNECTION || poly->vertCount < 3)
			continue;

		for (v = 0; v < (int)poly->vertCount; v++)
		{
			float const *pv = &tile->verts[poly->verts[v] * 3];
			centroid[0] += pv[0];
			centroid[1] += pv[1];
			centroid[2] += pv[2];
		}
		centroid[0] /= (float)poly->vertCount;
		centroid[1] /= (float)poly->vertCount;
		centroid[2] /= (float)poly->vertCount;

		if (dtStatusSucceed(slot->nav_query->getPolyHeight(poly_refs[i], centroid, &h)))
			centroid[1] = h;

		rcVcopy(sample_pos, centroid);
		if (dtStatusSucceed(slot->nav_query->findDistanceToWall(
				poly_refs[i], centroid, 2.5f, &ctx->filter, &hit_dist, hit_pos, hit_norm)) &&
			hit_dist < 2.2f)
		{
			float tucked[3];
			float clamped[3];
			float ch;

			tucked[0] = hit_pos[0] + hit_norm[0] * 0.35f;
			tucked[1] = centroid[1];
			tucked[2] = hit_pos[2] + hit_norm[2] * 0.35f;
			if (dtStatusSucceed(slot->nav_query->closestPointOnPoly(poly_refs[i], tucked, clamped, NULL)))
			{
				if (dtStatusSucceed(slot->nav_query->getPolyHeight(poly_refs[i], clamped, &ch)))
					clamped[1] = ch;
				rcVcopy(sample_pos, clamped);
				float ddx = clamped[0] - hit_pos[0];
				float ddz = clamped[2] - hit_pos[2];
				hit_dist = sqrtf(ddx * ddx + ddz * ddz);
			}
			else
			{
				float ddx = sample_pos[0] - hit_pos[0];
				float ddz = sample_pos[2] - hit_pos[2];
				hit_dist = sqrtf(ddx * ddx + ddz * ddz);
			}
		}
		else
		{
			hit_dist = 999.0f;
			hit_norm[0] = hit_norm[1] = hit_norm[2] = 0.0f;
		}

		memset(&cand, 0, sizeof(cand));
		recast_to_halo(sample_pos, cand.pos_halo);
		recast_to_halo(hit_norm, cand.wall_normal_halo);
		cand.wall_dist = hit_dist;
		cand.area = poly->getArea();

		for (j = 0; j < pool_count; j++)
		{
			float dx = pool[j].pos_halo[0] - cand.pos_halo[0];
			float dy = pool[j].pos_halo[1] - cand.pos_halo[1];
			float dz = pool[j].pos_halo[2] - cand.pos_halo[2];
			if (dx * dx + dy * dy + dz * dz < (1.25f * 1.25f))
			{
				dup_idx = j;
				break;
			}
		}

		if (dup_idx >= 0)
		{
			int new_rank = cover_candidate_rank(&cand);
			int old_rank = cover_candidate_rank(&pool[dup_idx]);
			if (new_rank > old_rank || (new_rank == old_rank && cand.wall_dist < pool[dup_idx].wall_dist))
				pool[dup_idx] = cand;
		}
		else if (pool_count < COVER_MAX_POOL)
		{
			pool[pool_count++] = cand;
		}
	}

	for (i = 1; i < pool_count; i++)
	{
		struct recast_cover_candidate key = pool[i];
		int key_rank = cover_candidate_rank(&key);
		j = i - 1;
		while (j >= 0)
		{
			int j_rank = cover_candidate_rank(&pool[j]);
			if (j_rank > key_rank)
				break;
			if (j_rank == key_rank && pool[j].wall_dist <= key.wall_dist)
				break;
			pool[j + 1] = pool[j];
			j--;
		}
		pool[j + 1] = key;
	}

	int out_count = pool_count < max_candidates ? pool_count : max_candidates;
	for (i = 0; i < out_count; i++)
		out_candidates[i] = pool[i];
	return out_count;
}

int recast_nav_iterate_debug_edges_halo(
	struct recast_nav_context const *ctx,
	int mesh_kind,
	float const center_halo[3],
	float radius,
	int max_edges,
	recast_debug_edge_fn cb,
	void *user)
{
	MeshSlot const *slot;
	float r_center[3];
	int emitted = 0;
	int i;

	if (!ctx || !cb || max_edges <= 0 || mesh_kind < 0 || mesh_kind >= RECAST_MESH_COUNT)
		return 0;
	slot = &ctx->slots[mesh_kind];
	if (!slot->nav_mesh || !slot->initialized)
		return 0;

	if (center_halo)
		halo_to_recast(center_halo, r_center);

	dtNavMesh const *nav = slot->nav_mesh;
	int max_tiles = nav->getMaxTiles();
	for (i = 0; i < max_tiles && emitted < max_edges; i++)
	{
		dtMeshTile const *tile = nav->getTile(i);
		int p;
		if (!tile || !tile->header)
			continue;

		if (center_halo && radius > 0.0f)
		{
			if (tile->header->bmax[0] < r_center[0] - radius ||
				tile->header->bmin[0] > r_center[0] + radius ||
				tile->header->bmax[2] < r_center[2] - radius ||
				tile->header->bmin[2] > r_center[2] + radius)
				continue;
		}

		for (p = 0; p < tile->header->polyCount && emitted < max_edges; p++)
		{
			dtPoly const *poly = &tile->polys[p];
			unsigned char area = poly->getArea();
			int nv = (int)poly->vertCount;
			int j;

			if (poly->getType() == DT_POLYTYPE_OFFMESH_CONNECTION)
			{
				if (nv >= 2)
				{
					float h0[3], h1[3];
					recast_to_halo(&tile->verts[poly->verts[0] * 3], h0);
					recast_to_halo(&tile->verts[poly->verts[1] * 3], h1);
					cb(h0, h1, RECAST_AREA_OFFMESH, 1, user);
					emitted++;
				}
				continue;
			}

			for (j = 0; j < nv && emitted < max_edges; j++)
			{
				int is_boundary = (poly->neis[j] == 0) || ((poly->neis[j] & DT_EXT_LINK) != 0);
				if (!is_boundary)
				{
					unsigned short nei_poly = (unsigned short)(poly->neis[j] - 1);
					if (nei_poly < (unsigned short)p)
						continue;
				}
				float const *va = &tile->verts[poly->verts[j] * 3];
				float const *vb = &tile->verts[poly->verts[(j + 1) % nv] * 3];
				float h0[3], h1[3];
				recast_to_halo(va, h0);
				recast_to_halo(vb, h1);
				cb(h0, h1, area, is_boundary ? 1 : 0, user);
				emitted++;
			}
		}
	}
	return emitted;
}

int recast_nav_save_binary(
	struct recast_nav_context const *ctx,
	int mesh_kind,
	char const *path,
	unsigned int map_crc,
	unsigned int forge_crc)
{
	MeshSlot const *slot;
	NavCacheHeader hdr;
	FILE *fp;
	int i;

	if (!ctx || !path || !path[0] || mesh_kind < 0 || mesh_kind >= RECAST_MESH_COUNT)
		return 0;
	slot = &ctx->slots[mesh_kind];
	if (!slot->ready || !slot->nav_mesh)
		return 0;

	memset(&hdr, 0, sizeof(hdr));
	hdr.magic = RECAST_CACHE_MAGIC;
	hdr.version = RECAST_CACHE_VERSION;
	hdr.mesh_kind = mesh_kind;
	hdr.map_crc = map_crc;
	hdr.forge_crc = forge_crc;
	hdr.grid_w = slot->grid_w;
	hdr.grid_h = slot->grid_h;
	hdr.cs = slot->cfg.cs;
	rcVcopy(hdr.bmin, slot->bmin);
	rcVcopy(hdr.bmax, slot->bmax);
	hdr.params = *slot->nav_mesh->getParams();

	dtNavMesh const *nav = slot->nav_mesh;
	int max_tiles = nav->getMaxTiles();
	for (i = 0; i < max_tiles; i++)
	{
		dtMeshTile const *tile = nav->getTile(i);
		if (tile && tile->header && tile->dataSize > 0)
			hdr.num_tiles++;
	}

	fp = fopen(path, "wb");
	if (!fp)
		return 0;
	if (fwrite(&hdr, sizeof(hdr), 1, fp) != 1)
	{
		fclose(fp);
		return 0;
	}

	for (i = 0; i < max_tiles; i++)
	{
		dtMeshTile const *tile = nav->getTile(i);
		NavCacheTileHeader thdr;
		if (!tile || !tile->header || tile->dataSize <= 0)
			continue;
		thdr.tile_ref = nav->getTileRef(tile);
		thdr.data_size = tile->dataSize;
		if (fwrite(&thdr, sizeof(thdr), 1, fp) != 1 ||
			fwrite(tile->data, (size_t)tile->dataSize, 1, fp) != 1)
		{
			fclose(fp);
			return 0;
		}
	}
	fclose(fp);
	return 1;
}

int recast_nav_load_binary(
	struct recast_nav_context *ctx,
	int mesh_kind,
	char const *path,
	unsigned int map_crc,
	unsigned int forge_crc)
{
	NavCacheHeader hdr;
	MeshSlot *slot;
	FILE *fp;
	int i;

	if (!ctx || !path || !path[0] || mesh_kind < 0 || mesh_kind >= RECAST_MESH_COUNT)
		return 0;

	fp = fopen(path, "rb");
	if (!fp)
		return 0;
	if (fread(&hdr, sizeof(hdr), 1, fp) != 1)
	{
		fclose(fp);
		return 0;
	}

	if (hdr.magic != RECAST_CACHE_MAGIC ||
		hdr.version != RECAST_CACHE_VERSION ||
		hdr.mesh_kind != mesh_kind ||
		hdr.map_crc != map_crc ||
		hdr.forge_crc != forge_crc ||
		!isfinite(hdr.bmin[0]) || !isfinite(hdr.bmin[1]) || !isfinite(hdr.bmin[2]) ||
		!isfinite(hdr.bmax[0]) || !isfinite(hdr.bmax[1]) || !isfinite(hdr.bmax[2]) ||
		hdr.bmin[0] > hdr.bmax[0] || hdr.bmin[1] > hdr.bmax[1] || hdr.bmin[2] > hdr.bmax[2] ||
		!isfinite(hdr.cs) || hdr.cs < 0.02f || hdr.cs > 50.0f ||
		hdr.grid_w <= 0 || hdr.grid_h <= 0 ||
		hdr.grid_w > RECAST_MAX_TILES || hdr.grid_h > RECAST_MAX_TILES ||
		(long long)hdr.grid_w * (long long)hdr.grid_h > RECAST_MAX_TILES ||
		hdr.num_tiles < 0 || hdr.num_tiles > RECAST_MAX_TILES * 2)
	{
		fclose(fp);
		return 0;
	}

	slot = &ctx->slots[mesh_kind];
	release_slot(slot);
	slot->enabled = true;
	compute_mesh_grid(mesh_kind, hdr.bmin, hdr.bmax, slot);
	slot->grid_w = hdr.grid_w;
	slot->grid_h = hdr.grid_h;
	slot->total_tiles = hdr.grid_w * hdr.grid_h;
	slot->baked_tiles = slot->total_tiles;
	slot->next_tile = slot->total_tiles;
	slot->cfg.cs = hdr.cs;
	if (mesh_kind == RECAST_MESH_VEHICLE)
		slot->cfg.walkableRadius = (int)ceilf(0.95f / hdr.cs);
	else
		slot->cfg.walkableRadius = (int)ceilf(0.28f / hdr.cs);
	slot->cfg.borderSize = slot->cfg.walkableRadius + 3;
	slot->cfg.width = slot->cfg.tileSize + slot->cfg.borderSize * 2;
	slot->cfg.height = slot->cfg.tileSize + slot->cfg.borderSize * 2;
	slot->cfg.maxEdgeLen = (int)(12.0f / hdr.cs);
	rcVcopy(slot->bmin, hdr.bmin);
	rcVcopy(slot->bmax, hdr.bmax);

	slot->nav_mesh = dtAllocNavMesh();
	slot->nav_query = dtAllocNavMeshQuery();
	if (!slot->nav_mesh || !slot->nav_query ||
		dtStatusFailed(slot->nav_mesh->init(&hdr.params)) ||
		dtStatusFailed(slot->nav_query->init(slot->nav_mesh, 2048)))
	{
		fclose(fp);
		release_slot(slot);
		return 0;
	}

	for (i = 0; i < hdr.num_tiles; i++)
	{
		NavCacheTileHeader thdr;
		unsigned char *data;
		if (fread(&thdr, sizeof(thdr), 1, fp) != 1 ||
			thdr.data_size <= 0 || thdr.data_size > (32 * 1024 * 1024))
		{
			fclose(fp);
			release_slot(slot);
			return 0;
		}
		data = (unsigned char *)dtAlloc((size_t)thdr.data_size, DT_ALLOC_PERM);
		if (!data)
		{
			fclose(fp);
			release_slot(slot);
			return 0;
		}
		if (fread(data, (size_t)thdr.data_size, 1, fp) != 1)
		{
			dtFree(data);
			fclose(fp);
			release_slot(slot);
			return 0;
		}
		if (dtStatusFailed(slot->nav_mesh->addTile(data, thdr.data_size, DT_TILE_FREE_DATA, thdr.tile_ref, NULL)))
		{
			dtFree(data);
			fclose(fp);
			release_slot(slot);
			return 0;
		}
	}

	fclose(fp);
	slot->tile_dirty = (unsigned char *)calloc((size_t)slot->total_tiles, 1);
	if (!slot->tile_dirty)
	{
		release_slot(slot);
		return 0;
	}
	slot->initialized = true;
	slot->ready = true;
	return 1;
}

} /* extern "C" */
