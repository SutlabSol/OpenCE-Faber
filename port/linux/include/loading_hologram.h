/*
 * LOADING_HOLOGRAM.H
 *
 * 3D holographic BSP dot-matrix loading, downloading, and Forge cache build
 * visualization (OpenGL 3.3 Core / ES 3.0).
 * Clean-room implementation inspired by HolographicParticleAccelerator.
 */
#ifndef __LOADING_HOLOGRAM_H
#define __LOADING_HOLOGRAM_H

#define LOADING_HOLO_CAM_BSP          0
#define LOADING_HOLO_CAM_RING_CLOSEUP 1

struct loading_hologram_particle
{
	float start_x, start_y, start_z;
	float target_x, target_y, target_z, wait;
	float swerve_x, swerve_y, swerve_z;
	float meta; /* >= 0.0: normalized elevation 0..1; < 0.0: ambient dust */
};

/* ---------- GL renderer (port/linux/src/loading_hologram_gl.c) */

int loading_hologram_gl_begin(
	struct loading_hologram_particle const *particles,
	long particle_count,
	float cloud_radius,
	int camera_mode,
	char const *bottom_label,
	char const *top_status);

void loading_hologram_gl_set_labels(
	char const *bottom_label,
	char const *top_status);

void loading_hologram_gl_morph_to(
	struct loading_hologram_particle const *next_particles,
	long next_count,
	float next_radius,
	int next_camera_mode,
	float elapsed_sec,
	float morph_duration_sec);

void loading_hologram_gl_set_bsp_count(int bsp_count);

void loading_hologram_gl_render(
	float elapsed_sec,
	float total_sec,
	float progress_0_to_1,
	int continuous_mode,
	float fade_override);

void loading_hologram_gl_end(void);

int loading_hologram_gl_is_ready(void);

/* ---------- Game-side lifecycle & hooks (port/linux/game/loading_hologram.c) */

int loading_hologram_is_active(void);

/* Unified map loading (wraps precache, scenario_load, MCC conversion, & 4s floor). */
void loading_hologram_load_begin(char const *map_name);
void loading_hologram_load_pulse(float real_progress, char const *status_text);
void loading_hologram_load_finish(char const *map_name);
void loading_hologram_load_abort(void);

/* Map download mode (map_share P2P & post-consent mcc_share Workshop/host). */
void loading_hologram_download_tick(
	int active,
	char const *map_name,
	char const *top_status,
	float progress_0_to_1);
void loading_hologram_present_overlay_if_active(void);

/* Forge tag cache building mode (`BUILDING CACHE`, live BSP-to-BSP morphing). */
int loading_hologram_cache_begin(int total_maps);
void loading_hologram_cache_pulse(float progress_0_to_1, char const *top_status);
void loading_hologram_cache_on_xbox_map(
	char const *uncompressed_map_path,
	char const *map_internal_name,
	int map_index,
	int total_maps);
void loading_hologram_cache_end(void);

/* Legacy / console preview entry points. */
void loading_hologram_play_for_loaded_map(char const *map_name);
void loading_hologram_preview_current_map(void);

#endif /* __LOADING_HOLOGRAM_H */
