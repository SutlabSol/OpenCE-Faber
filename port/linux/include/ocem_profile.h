/*
OCEM_PROFILE.H

build-profile constants for FaberCE (Universal vs PC UNLIMITED / FaberCE OCEM-U).
pure preprocessor macros shared across C89 game units, C11 platform units,
and standalone test tools while scaling capacities per build target.
*/

#ifndef __OCEM_PROFILE_H
#define __OCEM_PROFILE_H

#define OCEM_PROFILE_UNIVERSAL     0
#define OCEM_PROFILE_PC_UNLIMITED  1

#ifndef OCEM_BUILD_PROFILE
#define OCEM_BUILD_PROFILE OCEM_PROFILE_PC_UNLIMITED
#endif

#if OCEM_BUILD_PROFILE == OCEM_PROFILE_PC_UNLIMITED

#define OCEM_BUILD_TAG                            "FaberCE OCEMU (Unleashed PC UNLIMITED)"
#define OCEM_WINDOW_TITLE                         "FaberCE"

/* geometry and 1:1 BVH2 collision ceilings (per structure BSP) */
#define OCEM_MAX_BSP_TRIANGLES                    4194304UL
#define OCEM_MAX_MESH_CHUNKS                      16384UL
#define OCEM_MAX_BVH_TRIANGLES                    4194304UL
#define OCEM_MAX_BVH_NODES                        8388608UL
#define OCEM_MAX_BVH_VERTICES                     4194304UL

/* 32-bit /LARGEADDRESSAWARE virtual address layout:
   - 0x40440000..0x60440000: 512 MiB lazy CE/OCEM/OS reservation (0 B idle;
     shares 0x50000000..0x54000000 mutually exclusively with MCC maps;
     falls back to 248 MiB at 0x40440000..0x4FC40000 if 512 MiB is busy)
   - 0x80000000..0xC0000000: 1024 MiB Xbox contiguous window */
#define OCEM_TAG_CACHE_BYTES                      0x20000000UL
#define OCEM_TAG_CACHE_FALLBACK_BYTES             0x0F800000UL
#define OCEM_MCC_SHARED_WINDOW                    1
#define OCEM_MCC_WINDOW_MIN_ADDRESS               0x50000000UL
#define OCEM_CACHE_FILE_MAX_BYTES                 0x7FFFFFFFUL
#define OCEM_CONTIGUOUS_SIZE_DESKTOP              0x40000000UL
/* struct data_array uses signed 16-bit short counts (max 32767): 0x7800 = 30720 pages = 480 MiB */
#define OCEM_TEXTURE_CACHE_PAGES_DESKTOP          0x7800
#define OCEM_SOUND_CACHE_BYTES_DESKTOP            0x4000000
#define OCEM_ALLOW_TAG_EXT_SIM                    1
#define OCEM_MAX_MODEL_GEOMETRY_BYTES             0x04000000UL
#define OCEM_MAX_MODEL_NODES_EXT                  256

/* structure, render, and dynamic triangle limits */
#define OCEM_MAX_SURFACES_PER_STRUCTURE           0x400000
#define OCEM_MAX_RENDERED_ENV_SURFACES            524288
#define OCEM_MAX_DYNAMIC_TRIANGLES                557056
#define OCEM_MAX_SURFACE_REFS_PER_STRUCTURE       0x800000
#define OCEM_MAX_SURFACES_PER_MATERIAL            131072
#define OCEM_MAX_VERTICES_PER_MATERIAL            65535
#define OCEM_MAX_MATERIALS_PER_LIGHTMAP           8192
#define OCEM_MAX_LIGHTMAPS_PER_STRUCTURE          512
#define OCEM_MAX_SURFACES_PER_CLUSTER             0x100000
#define OCEM_MAX_DECALS_PER_STRUCTURE             32768

/* legacy CollisionBSP raised ceilings (native OCEM uses 4M 1:1 BVH2) */
#define OCEM_MAX_COLL_BSP_SURFACES                524288
#define OCEM_MAX_COLL_BSP_EDGES                   1048576
#define OCEM_MAX_COLL_BSP_VERTICES                524288
#define OCEM_MAX_COLL_BSP_BSP2D_REFS              524288

/* high-capacity per-frame scene budgets and HS script limits */
#define OCEM_MAX_RENDERED_PARTICLE_GROUPS_DESKTOP 8192
#define OCEM_MAX_RENDERED_LIGHTS_DESKTOP          2048
#define OCEM_MAX_TRANSPARENT_GROUPS               8192
#define OCEM_MAX_RENDERED_OBJECTS                 4096
#define OCEM_MAX_CACHED_OBJECT_RENDER_STATES      4096
#define OCEM_MAX_HS_SYNTAX_NODES                  32767
#define OCEM_MAX_HS_SCRIPTS                       1024

#define OCEM_DEFAULT_LOD_BIAS                     0
#define OCEM_DEFAULT_MAX_TEXTURE_SIZE             4096

#ifdef OCEM_EXTENDED_POOLS_UNLEASHED
/* opt-in Unleashed extended live-simulation pools and isolated network version */
#define OCEM_NETWORK_VERSION                      145
#define OCEM_NETWORK_VERSION_OLDEST               145
#define OCEM_NETWORK_VERSION_OLDEST_MCC           145

#define OCEM_GAME_STATE_CPU_SIZE                  0x3000000
#define OCEM_MAX_ACTORS                           2048
#define OCEM_MAX_PROPS                            16384
#define OCEM_MAX_SWARMS                           256
#define OCEM_MAX_SWARM_COMPONENTS                 2048
#define OCEM_MAX_OBJECTS_PER_MAP                  16384
#define OCEM_OBJECT_MEMORY_POOL_SIZE              0x1000000
#define OCEM_MAX_CLUSTER_REFERENCES               16384
#define OCEM_MAX_AREA_OF_EFFECT_OBJECTS           256
#define OCEM_MAX_OBJECT_LISTS                     4096
#define OCEM_MAX_LISTED_OBJECTS                   16384
#define OCEM_MAX_WIDGETS                          4096
#define OCEM_MAX_LIGHT_VOLUMES                    4096
#define OCEM_MAX_EFFECTS                          4096
#define OCEM_MAX_EFFECT_LOCATIONS                 8192
#define OCEM_MAX_PARTICLES                        16384
#define OCEM_MAX_PARTICLE_SYSTEMS                 512
#define OCEM_MAX_SYSTEM_PARTICLES                 8192
#define OCEM_MAX_CONTRAILS                        2048
#define OCEM_MAX_CONTRAIL_POINTS                  16384
#define OCEM_MAX_LIGHTS_PER_MAP                   8192
#define OCEM_MAX_GAME_LOOPING_SOUNDS              8192
#else
/* Stock OpenCE compatible network protocol & live-simulation pools (with OCEM lobby version 144) */
#define OCEM_NETWORK_VERSION                      45
#define OCEM_NETWORK_VERSION_OLDEST               43
#define OCEM_NETWORK_VERSION_OLDEST_MCC           44
#define OCEM_FABER_LOBBY_NETWORK_VERSION          144

#define OCEM_GAME_STATE_CPU_SIZE                  0x15C0000
#define OCEM_MAX_ACTORS                           1024
#define OCEM_MAX_PROPS                            8192
#define OCEM_MAX_SWARMS                           128
#define OCEM_MAX_SWARM_COMPONENTS                 1024
#define OCEM_MAX_OBJECTS_PER_MAP                  8192
#define OCEM_OBJECT_MEMORY_POOL_SIZE              0x800000
#define OCEM_MAX_CLUSTER_REFERENCES               8192
#define OCEM_MAX_AREA_OF_EFFECT_OBJECTS           256
#define OCEM_MAX_OBJECT_LISTS                     1024
#define OCEM_MAX_LISTED_OBJECTS                   8192
#define OCEM_MAX_WIDGETS                          2048
#define OCEM_MAX_LIGHT_VOLUMES                    2048
#define OCEM_MAX_EFFECTS                          2048
#define OCEM_MAX_EFFECT_LOCATIONS                 4096
#define OCEM_MAX_PARTICLES                        8192
#define OCEM_MAX_PARTICLE_SYSTEMS                 256
#define OCEM_MAX_SYSTEM_PARTICLES                 4096
#define OCEM_MAX_CONTRAILS                        1024
#define OCEM_MAX_CONTRAIL_POINTS                  8192
#define OCEM_MAX_LIGHTS_PER_MAP                   4096
#define OCEM_MAX_GAME_LOOPING_SOUNDS              4096
#endif /* OCEM_EXTENDED_POOLS_UNLEASHED */

#else /* OCEM_PROFILE_UNIVERSAL */

#define OCEM_BUILD_TAG                            "FaberCE OCEM (Unleashed Universal)"
#define OCEM_WINDOW_TITLE                         "FaberCE"

/* cross-platform 1:1 ceiling across PC, Android arm64_32, Web wasm32, consoles */
#define OCEM_MAX_BSP_TRIANGLES                    524288UL
#define OCEM_MAX_MESH_CHUNKS                      4096UL
#define OCEM_MAX_BVH_TRIANGLES                    524288UL
#define OCEM_MAX_BVH_NODES                        1048576UL
#define OCEM_MAX_BVH_VERTICES                     524288UL

/* 64 MiB CE/OCEM tag cache (compatible with Android/Web 2 GiB VA);
   512 MiB Xbox window on desktop / 128 MiB on Android+Web */
#define OCEM_TAG_CACHE_BYTES                      0x04000000UL
#define OCEM_TAG_CACHE_FALLBACK_BYTES             0x01700000UL
#define OCEM_MCC_SHARED_WINDOW                    0
#define OCEM_MCC_WINDOW_MIN_ADDRESS               0x45000000UL
#define OCEM_CACHE_FILE_MAX_BYTES                 0x7FFFFFFFUL
#define OCEM_CONTIGUOUS_SIZE_DESKTOP              0x20000000UL
#define OCEM_TEXTURE_CACHE_PAGES_DESKTOP          0x4000
#define OCEM_SOUND_CACHE_BYTES_DESKTOP            0x1000000
#define OCEM_ALLOW_TAG_EXT_SIM                    0
#define OCEM_MAX_MODEL_GEOMETRY_BYTES             0x01000000UL
#define OCEM_MAX_MODEL_NODES_EXT                  64

/* upstream OpenCE compatible network protocol */
#define OCEM_NETWORK_VERSION                      45
#define OCEM_NETWORK_VERSION_OLDEST               43
#define OCEM_NETWORK_VERSION_OLDEST_MCC           44
#define OCEM_FABER_LOBBY_NETWORK_VERSION          144

/* structure, render, and dynamic triangle limits */
#define OCEM_MAX_SURFACES_PER_STRUCTURE           0x80000
#define OCEM_MAX_RENDERED_ENV_SURFACES            131072
#define OCEM_MAX_DYNAMIC_TRIANGLES                147456
#define OCEM_MAX_SURFACE_REFS_PER_STRUCTURE       0x100000
#define OCEM_MAX_SURFACES_PER_MATERIAL            65536
#define OCEM_MAX_VERTICES_PER_MATERIAL            65535
#define OCEM_MAX_MATERIALS_PER_LIGHTMAP           4096
#define OCEM_MAX_LIGHTMAPS_PER_STRUCTURE          256
#define OCEM_MAX_SURFACES_PER_CLUSTER             0x40000
#define OCEM_MAX_DECALS_PER_STRUCTURE             8192

/* legacy CollisionBSP raised ceilings */
#define OCEM_MAX_COLL_BSP_SURFACES                262144
#define OCEM_MAX_COLL_BSP_EDGES                   524288
#define OCEM_MAX_COLL_BSP_VERTICES                262144
#define OCEM_MAX_COLL_BSP_BSP2D_REFS              262144

/* standard OpenCE scene, AI, object, and effect pools for MP/save parity */
#define OCEM_MAX_RENDERED_PARTICLE_GROUPS_DESKTOP 2048
#define OCEM_MAX_RENDERED_LIGHTS_DESKTOP          512
#define OCEM_MAX_TRANSPARENT_GROUPS               2048
#define OCEM_GAME_STATE_CPU_SIZE                  0x15C0000
#define OCEM_MAX_ACTORS                           1024
#define OCEM_MAX_PROPS                            8192
#define OCEM_MAX_SWARMS                           128
#define OCEM_MAX_SWARM_COMPONENTS                 1024
#define OCEM_MAX_OBJECTS_PER_MAP                  8192
#define OCEM_OBJECT_MEMORY_POOL_SIZE              0x800000
#define OCEM_MAX_CLUSTER_REFERENCES               8192
#define OCEM_MAX_RENDERED_OBJECTS                 1024
#define OCEM_MAX_CACHED_OBJECT_RENDER_STATES      1024
#define OCEM_MAX_AREA_OF_EFFECT_OBJECTS           256
#define OCEM_MAX_OBJECT_LISTS                     1024
#define OCEM_MAX_LISTED_OBJECTS                   8192
#define OCEM_MAX_WIDGETS                          2048
#define OCEM_MAX_LIGHT_VOLUMES                    2048
#define OCEM_MAX_EFFECTS                          2048
#define OCEM_MAX_EFFECT_LOCATIONS                 4096
#define OCEM_MAX_PARTICLES                        8192
#define OCEM_MAX_PARTICLE_SYSTEMS                 256
#define OCEM_MAX_SYSTEM_PARTICLES                 4096
#define OCEM_MAX_CONTRAILS                        1024
#define OCEM_MAX_CONTRAIL_POINTS                  8192
#define OCEM_MAX_LIGHTS_PER_MAP                   4096
#define OCEM_MAX_GAME_LOOPING_SOUNDS              4096
#define OCEM_MAX_HS_SYNTAX_NODES                  19001
#define OCEM_MAX_HS_SCRIPTS                       512

#if defined(HALO_ARM64_GUEST) || defined(HALO_WEB)
#define OCEM_DEFAULT_LOD_BIAS                     1
#define OCEM_DEFAULT_MAX_TEXTURE_SIZE             1024
#else
#define OCEM_DEFAULT_LOD_BIAS                     0
#define OCEM_DEFAULT_MAX_TEXTURE_SIZE             2048
#endif

#endif /* OCEM_BUILD_PROFILE */

#endif /* __OCEM_PROFILE_H */
