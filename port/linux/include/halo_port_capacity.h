/*
HALO_PORT_CAPACITY.H

Memory capacity of the native builds (Windows, Linux, Android), sized for the
session limits in halo_port_limits.h, which includes this file. The Xbox
sizes are given in parentheses below.

Every machine in a session must be built with the same values: the
distributed netcode names objects and players by their datum index, the
same on every machine (port/linux/game/network_objects.c tracks
MAXIMUM_TRACKED_OBJECTS = HALO_PORT_MAXIMUM_OBJECTS_PER_MAP objects, and a
client's own objects take the upper half of the object array).
*/

#ifndef __HALO_PORT_CAPACITY_H
#define __HALO_PORT_CAPACITY_H

#include "ocem_profile.h"

/* ---------- game state

The Xbox game state is 0x345000 bytes at 0x80061000 and ends where the tag
cache begins (0x803A6000). Cache files are linked to those addresses, so
the game state cannot grow in place, and the port moves them with the
window where it cannot be at 0x80000000 (port/linux/include/halo_port_window.h).
The native builds put a 22 MB game state above the tag cache (which ends at
0x819A6000), inside the Xbox memory window (0x80000000-0xA0000000, 64-bit ARM
Linux's and the web build's to 0x88000000, Android's and the Switch's as
large as the host found room for: port/linux/src/platform.h) and below
everything the window hands out top-down (texture and sound caches,
Direct3D resources).

The CPU part holds about 20.9 MB of pools at the sizes below (the Xbox pools
fill 3,165,260 of its 0x305000 bytes); the GPU part holds only the decal
vertices, as on the Xbox. A change to a pool's size changes the game state's
layout: saved games of builds before it no longer load. What the pools leave
is not all spare: an MCC map keeps its script threads and checkpoint data in
the last 1.25 MB of the CPU part (mcc_checkpoint.c). */

#define HALO_PORT_TAG_CACHE_SIZE 0x1600000 /* (0x1600000) */
#define HALO_PORT_GAME_STATE_BASE_ADDRESS 0x81A00000 /* (0x80061000) */
#define HALO_PORT_GAME_STATE_CPU_SIZE 0x15C0000 /* (0x305000) */
#define HALO_PORT_GAME_STATE_GPU_SIZE 0x40000 /* (0x40000) */
#define HALO_PORT_GAME_STATE_SIZE (HALO_PORT_GAME_STATE_CPU_SIZE+HALO_PORT_GAME_STATE_GPU_SIZE)

/* ---------- textures */

#ifdef HALO_ANDROID
extern unsigned long platform_contiguous_size;
#define HALO_PORT_TEXTURE_CACHE_PAGE_COUNT \
	(platform_contiguous_size > 0x08000000UL ? platform_contiguous_size / 2 / 0x4000 : 0x580) /* (0x580) */
#define HALO_PORT_TEXTURE_CACHE_MAXIMUM_PAGE_COUNT OCEM_TEXTURE_CACHE_PAGES_DESKTOP
#elif defined(HALO_WEB) || (defined(HALO_GUEST) && defined(__aarch64__)) || defined(HALO_ARM64_GUEST)
#define HALO_PORT_TEXTURE_CACHE_PAGE_COUNT 0x580 /* (0x580) */
#define HALO_PORT_TEXTURE_CACHE_MAXIMUM_PAGE_COUNT HALO_PORT_TEXTURE_CACHE_PAGE_COUNT
#else
#define HALO_PORT_TEXTURE_CACHE_PAGE_COUNT OCEM_TEXTURE_CACHE_PAGES_DESKTOP /* (0x580) */
#define HALO_PORT_TEXTURE_CACHE_MAXIMUM_PAGE_COUNT HALO_PORT_TEXTURE_CACHE_PAGE_COUNT
#endif
#define HALO_PORT_TEXTURE_CACHE_SIZE (HALO_PORT_TEXTURE_CACHE_PAGE_COUNT*0x4000) /* (0x1600000) */

/* ---------- sounds */

#if defined(HALO_WEB) || (defined(HALO_GUEST) && defined(__aarch64__)) || defined(HALO_ARM64_GUEST)
#define HALO_PORT_SOUND_CACHE_SIZE 0x400000 /* (0x400000) */
#else
#define HALO_PORT_SOUND_CACHE_SIZE OCEM_SOUND_CACHE_BYTES_DESKTOP /* (0x400000) */
#endif

/* sound mods can put weapons, music and speech in the same stereo pool.
The software mixer can use more channels than the Xbox. Android and the web
keep smaller pools to go with their smaller sound cache. Actual channels
share the 256 streams in sound_dsound_xbox.c. A stopped sound releases its
channel immediately because the mixer captures its fade separately. */
#if defined(HALO_ARM64_GUEST) || defined(HALO_WEB)
#define HALO_PORT_SOUND_VIRTUAL_CHANNELS { 16, 72, 24, 40 } /* ({ 9, 46, 9, 9 }) */
#define HALO_PORT_SOUND_ACTUAL_CHANNELS { 18, 78, 27, 44 } /* ({ 10, 51, 10, 10 }) */
#else
#define HALO_PORT_SOUND_VIRTUAL_CHANNELS { 24, 96, 32, 80 } /* ({ 9, 46, 9, 9 }) */
#define HALO_PORT_SOUND_ACTUAL_CHANNELS { 26, 104, 36, 86 } /* ({ 10, 51, 10, 10 }) */
#endif

/* ---------- particles and lights a frame draws

What one view draws in a frame, past which the rest is not drawn: the runs
of particles that share a definition, and the dynamic lights (an assault
rifle's flashlight, each plasma bolt's light) found in the clusters it sees.
A busy multiplayer fight spends the Xbox's 512 and 128, and plasma bolts,
charge glows and flashlights stop drawing. The desktop builds draw four
times as many. Only what is drawn changes: these are rebuilt every frame,
outside the game state, and nothing of them reaches the network, so
machines with other limits still play the same game. Android's and the web
build's keep the Xbox's. (The transparent geometry groups: below.) */

#if defined(HALO_ARM64_GUEST) || defined(HALO_WEB)
#define HALO_PORT_MAXIMUM_RENDERED_PARTICLE_GROUPS 512 /* (512) */
#define HALO_PORT_MAXIMUM_RENDERED_LIGHTS 128 /* (128) */
#else
#define HALO_PORT_MAXIMUM_RENDERED_PARTICLE_GROUPS OCEM_MAX_RENDERED_PARTICLE_GROUPS_DESKTOP /* (512) */
#define HALO_PORT_MAXIMUM_RENDERED_LIGHTS OCEM_MAX_RENDERED_LIGHTS_DESKTOP /* (128) */
#endif

/* ---------- AI */

#define HALO_PORT_MAXIMUM_ACTORS OCEM_MAX_ACTORS /* (256) */
#define HALO_PORT_MAXIMUM_PROPS OCEM_MAX_PROPS /* (768) */
#define HALO_PORT_MAXIMUM_SWARMS OCEM_MAX_SWARMS /* (32) */
#define HALO_PORT_MAXIMUM_SWARM_COMPONENTS OCEM_MAX_SWARM_COMPONENTS /* (256) */

/* ---------- objects */

#define HALO_PORT_MAXIMUM_OBJECTS_PER_MAP OCEM_MAX_OBJECTS_PER_MAP /* (2048) */
#define HALO_PORT_OBJECT_MEMORY_POOL_SIZE OCEM_OBJECT_MEMORY_POOL_SIZE /* (0x100000) */
#define HALO_PORT_MAXIMUM_CLUSTER_REFERENCES OCEM_MAX_CLUSTER_REFERENCES /* (2048) */
#define HALO_PORT_MAXIMUM_RENDERED_OBJECTS OCEM_MAX_RENDERED_OBJECTS /* (256) */
#define HALO_PORT_MAXIMUM_CACHED_OBJECT_RENDER_STATES OCEM_MAX_CACHED_OBJECT_RENDER_STATES /* (256) */
#define HALO_PORT_MAXIMUM_AREA_OF_EFFECT_OBJECTS OCEM_MAX_AREA_OF_EFFECT_OBJECTS /* (64) */
#define HALO_PORT_MAXIMUM_OBJECT_LISTS_PER_MAP OCEM_MAX_OBJECT_LISTS /* (48) */
#define HALO_PORT_MAXIMUM_LISTED_OBJECTS_PER_MAP OCEM_MAX_LISTED_OBJECTS /* (128) */
#define HALO_PORT_MAXIMUM_WIDGETS OCEM_MAX_WIDGETS /* (64) */
#define HALO_PORT_MAXIMUM_LIGHT_VOLUMES OCEM_MAX_LIGHT_VOLUMES /* (256) */
/* glows: on the stock maps only the energy sword's blade, two a sword, each
with 64 particles made when it is first drawn and kept with it. The Xbox's 8
glows and 512 particles held four blades. Allow one blade per player in a
128-player game. Other objects with glows share both pools. */
#define HALO_PORT_MAXIMUM_GLOWS 256 /* (8) */
#define HALO_PORT_MAXIMUM_GLOW_PARTICLES 16384 /* (512) */

/* ---------- nav points

The markers a map's scripts put on each local player's HUD, on a cutscene
flag or an object, and what a co-op host keeps of them for a machine that
joins (port/linux/game/network_coop.c). A multiplayer game's goals are not
of them: they have no such limit (game_engine_render_nav_points). */

#define HALO_PORT_MAXIMUM_NAV_POINTS 64 /* (4) */

/* ---------- effects, particles, lights and sounds */

#define HALO_PORT_MAXIMUM_EFFECTS OCEM_MAX_EFFECTS /* (256) */
#define HALO_PORT_MAXIMUM_EFFECT_LOCATIONS OCEM_MAX_EFFECT_LOCATIONS /* (512) */
#define HALO_PORT_MAXIMUM_PARTICLES OCEM_MAX_PARTICLES /* (1024) */
#define HALO_PORT_MAXIMUM_PARTICLE_SYSTEMS OCEM_MAX_PARTICLE_SYSTEMS /* (64) */
#define HALO_PORT_MAXIMUM_SYSTEM_PARTICLES OCEM_MAX_SYSTEM_PARTICLES /* (512) */
#define HALO_PORT_MAXIMUM_CONTRAILS OCEM_MAX_CONTRAILS /* (256) */
#define HALO_PORT_MAXIMUM_CONTRAIL_POINTS OCEM_MAX_CONTRAIL_POINTS /* (1024) */
#define HALO_PORT_MAXIMUM_LIGHTS_PER_MAP OCEM_MAX_LIGHTS_PER_MAP /* (896) */
#define HALO_PORT_MAXIMUM_GAME_LOOPING_SOUNDS OCEM_MAX_GAME_LOOPING_SOUNDS /* (1024) */

/* ---------- rasterizer */

#define HALO_PORT_MAXIMUM_TRANSPARENT_GEOMETRY_GROUPS OCEM_MAX_TRANSPARENT_GROUPS

#endif /* __HALO_PORT_CAPACITY_H */
