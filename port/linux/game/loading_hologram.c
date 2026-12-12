/*
 * LOADING_HOLOGRAM.C
 *
 * Unified 3D holographic BSP / POA Halo Ring dot-matrix controller for:
 *   1. Map Loading (Xbox, CE, MCC, SP, MP, Forge) — 4s combined floor + .holo cache
 *   2. Map Downloading (CE P2P & MCC post-consent) — close-up POA Halo Ring fly-around
 *   3. Forge Tag Cache Building ('BUILDING CACHE') — live BSP-to-BSP morph parade
 *   4. In-game Console Preview ('hologram_preview')
 */
#include "cseries.h"
#include "errors.h"
#include "loading_hologram.h"
#include "cache/cache_files.h"
#include "game/game.h"
#include "input/input.h"
#include "main/main.h"
#include "mcc_load_network.h"
#include "physics/collision_bsp_definitions.h"
#include "scenario/scenario.h"
#include "scenario/scenario_definitions.h"
#include "sound/sound_manager.h"
#include "structures/structure_bsp_definitions.h"
#include "tag_files/tag_files.h"
#include "tag_files/tag_groups.h"
#include "../../third_party/zlib/zlib_prefixed.h"
#include <xtl.h>
#include <ctype.h>
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#undef malloc
#undef calloc
#undef realloc
#undef free

#define holo_isfinite(v) ((v) == (v) && ((v) - (v)) == 0.0f)

#define PLATFORM_UI_ED_KEY_ESC   (1u << 2)
#define PLATFORM_UI_ED_KEY_SPACE (1u << 11)
#define PLATFORM_UI_ED_KEY_ENTER (1u << 12)

#define HOLO_MAP_PARTICLE_BUDGET   32000L
#define HOLO_DUST_PARTICLE_COUNT   4000L
#define HOLO_TOTAL_PARTICLE_CAP    (HOLO_MAP_PARTICLE_BUDGET + HOLO_DUST_PARTICLE_COUNT)
#define HOLO_CLOUD_RADIUS          2.35f
#define HOLO_RING_RADIUS           10.50f
#define HOLO_MAX_TRIANGLES_PER_BSP 180000L
#define HOLO_FILE_MAGIC            0x4F4C4F48u /* 'HOLO' */
#define HOLO_FILE_VERSION          4u

/* Host platform & renderer declarations (resolved at link time). */
int config_boolean(char const *name);
long config_integer(char const *name);
char const *config_string(char const *name);
int config_server_mode_enabled(void);
int xgpu_gl_ready(void);
void platform_pump_events(void);
void platform_video_swap(void);
unsigned int platform_ui_editor_poll_keys(unsigned int *pressed_out);
void platform_log(const char *format, ...);
FILE *platform_fopen_host(const char *path, const char *mode);
const char *platform_data_root(void);
int posix_make_directory(const char *path);

enum
{
	HOLO_MODE_NONE = 0,
	HOLO_MODE_LOAD = 1,
	HOLO_MODE_DOWNLOAD = 2,
	HOLO_MODE_CACHE = 3
};

struct holo_triangle
{
	float ax, ay, az;
	float bx, by, bz;
	float cx, cy, cz;
	float area;
};

struct holo_bsp_slice
{
	long start_tri;
	long tri_count;
	double total_area;
};

struct holo_disk_point
{
	float x, y, z, meta, wait;
};

struct holo_disk_header
{
	unsigned int magic;
	unsigned int version;
	unsigned int count;
	unsigned int bsp_count;
	float radius;
};

static struct
{
	int mode;
	int skip_active;
	int dl_cancelled_by_esc;
	DWORD render_start_ms;
	DWORD phase_start_ms;
	DWORD last_swap_ms;
	DWORD dl_grace_until_ms;
	float real_progress;
	float shown_progress;
	float dl_progress;
	int started_on_ring;
	int did_morph_from_ring;
	int bsp_count;
	char map_name[256];
	char bottom_label[160];
	char top_status[256];
} s_holo_ctl;

/* ---------- Small utilities & formatting */

static unsigned int holo_rng_next(unsigned int *state)
{
	unsigned int x;
	x = *state;
	x ^= x << 13;
	x ^= x >> 17;
	x ^= x << 5;
	*state = x ? x : 0x6D2B79F5u;
	return *state;
}

static float holo_rng_01(unsigned int *state)
{
	return (float)(holo_rng_next(state) & 0x00FFFFFFu) * (1.0f / 16777216.0f);
}

static int holo_str_contains_ci(char const *haystack, char const *needle)
{
	size_t nlen;
	char const *p;

	if (!haystack || !needle || !*needle)
		return 0;
	nlen = strlen(needle);
	for (p = haystack; *p; ++p)
	{
		size_t i;
		int match = 1;
		for (i = 0; i < nlen; ++i)
		{
			if (!p[i] || tolower((unsigned char)p[i]) != tolower((unsigned char)needle[i]))
			{
				match = 0;
				break;
			}
		}
		if (match)
			return 1;
	}
	return 0;
}

static int holo_ends_with_ci(char const *str, char const *suffix)
{
	size_t slen, tlen, i;
	if (!str || !suffix)
		return 0;
	slen = strlen(str);
	tlen = strlen(suffix);
	if (tlen > slen)
		return 0;
	for (i = 0; i < tlen; ++i)
	{
		if (tolower((unsigned char)str[slen - tlen + i]) != tolower((unsigned char)suffix[i]))
			return 0;
	}
	return 1;
}

static int holo_shader_is_non_solid(long shader_tag_index)
{
	char const *name;
	if (shader_tag_index == NONE)
		return 0;
	name = tag_get_name(shader_tag_index);
	if (!name)
		return 0;
	if (holo_str_contains_ci(name, "sky") ||
		holo_str_contains_ci(name, "portal") ||
		holo_str_contains_ci(name, "weatherpoly") ||
		holo_str_contains_ci(name, "+unused") ||
		holo_str_contains_ci(name, "invisible"))
	{
		return 1;
	}
	return 0;
}

static int holo_float_cmp(void const *a, void const *b)
{
	float fa = *(float const *)a;
	float fb = *(float const *)b;
	if (fa < fb) return -1;
	if (fa > fb) return 1;
	return 0;
}

static int holo_is_ui_map(char const *map_name)
{
	if (!map_name || !*map_name)
		return 1;
	if (_stricmp(map_name, "ui") == 0 ||
		holo_ends_with_ci(map_name, "\\ui") ||
		holo_ends_with_ci(map_name, "/ui") ||
		holo_ends_with_ci(map_name, "\\ui.map") ||
		holo_ends_with_ci(map_name, "/ui.map"))
		return 1;
	return 0;
}

static void holo_extract_clean_map_key(char const *raw_map_name, char *out_buf, size_t out_size)
{
	char const *base;
	char const *p;
	size_t n = 0;
	size_t i;

	if (!out_buf || out_size == 0)
		return;
	out_buf[0] = '\0';
	if (!raw_map_name || !*raw_map_name)
		return;

	base = raw_map_name;
	for (p = raw_map_name; *p; ++p)
	{
		if (*p == '\\' || *p == '/')
			base = p + 1;
	}
	while (base[n] && n + 1 < out_size)
	{
		char c = base[n];
		if (isalnum((unsigned char)c) || c == '_' || c == '-')
			out_buf[n] = (char)tolower((unsigned char)c);
		else if (c == '.' && holo_ends_with_ci(base, ".map"))
			break;
		else
			out_buf[n] = '_';
		++n;
	}
	out_buf[n] = '\0';
	if (n > 4 &&
		out_buf[n - 4] == '_' && out_buf[n - 3] == 'm' &&
		out_buf[n - 2] == 'a' && out_buf[n - 1] == 'p')
	{
		out_buf[n - 4] = '\0';
		n -= 4;
	}
	for (i = 0; i < n; ++i)
	{
		if (out_buf[i] == '\0')
			break;
	}
}

static void holo_format_map_display_name(char const *raw_map_name, char *out_buf, size_t out_size)
{
	static struct { char const *code; char const *title; } const k_stock_names[] = {
		{ "a10", "THE PILLAR OF AUTUMN" },
		{ "a30", "HALO" },
		{ "a50", "THE TRUTH AND RECONCILIATION" },
		{ "b30", "THE SILENT CARTOGRAPHER" },
		{ "b40", "ASSAULT ON THE CONTROL ROOM" },
		{ "c10", "343 GUILTY SPARK" },
		{ "c20", "THE LIBRARY" },
		{ "c40", "TWO BETRAYALS" },
		{ "d20", "KEYES" },
		{ "d40", "THE MAW" },
		{ "bloodgulch", "BLOOD GULCH" },
		{ "sidewinder", "SIDEWINDER" },
		{ "chillout", "CHILL OUT" },
		{ "hangemhigh", "HANG 'EM HIGH" },
		{ "ratrace", "RAT RACE" },
		{ "prisoner", "PRISONER" },
		{ "boardingaction", "BOARDING ACTION" },
		{ "wizard", "WIZARD" },
		{ "longest", "LONGEST" },
		{ "carousel", "DERELICT" },
		{ "beavercreek", "BATTLE CREEK" },
		{ "damnation", "DAMNATION" },
		{ "putput", "CHIRON TL-34" },
		{ "deathisland", "DEATH ISLAND" },
		{ "icefields", "ICE FIELDS" },
		{ "infinity", "INFINITY" },
		{ "timberland", "TIMBERLAND" },
		{ "dangercanyon", "DANGER CANYON" },
		{ "gephyrophobia", "GEPHYROPHOBIA" },
		{ "firing_range", "FIRING RANGE" }
	};
	char const *base;
	char const *p;
	char clean[128];
	size_t n = 0;
	size_t i;

	if (!out_buf || out_size == 0)
		return;
	out_buf[0] = '\0';

	if (!raw_map_name || !*raw_map_name)
	{
		strncpy(out_buf, "LOADING MAP", out_size - 1);
		out_buf[out_size - 1] = '\0';
		return;
	}

	base = raw_map_name;
	for (p = raw_map_name; *p; ++p)
	{
		if (*p == '\\' || *p == '/')
			base = p + 1;
	}

	while (base[n] && n + 1 < sizeof(clean))
	{
		clean[n] = base[n];
		++n;
	}
	clean[n] = '\0';

	if (n > 4 &&
		tolower((unsigned char)clean[n - 4]) == '.' &&
		tolower((unsigned char)clean[n - 3]) == 'm' &&
		tolower((unsigned char)clean[n - 2]) == 'a' &&
		tolower((unsigned char)clean[n - 1]) == 'p')
	{
		clean[n - 4] = '\0';
		n -= 4;
	}

	for (i = 0; i < sizeof(k_stock_names) / sizeof(k_stock_names[0]); ++i)
	{
		size_t j = 0;
		int match = 1;
		while (clean[j] || k_stock_names[i].code[j])
		{
			if (tolower((unsigned char)clean[j]) != tolower((unsigned char)k_stock_names[i].code[j]))
			{
				match = 0;
				break;
			}
			++j;
		}
		if (match)
		{
			strncpy(out_buf, k_stock_names[i].title, out_size - 1);
			out_buf[out_size - 1] = '\0';
			return;
		}
	}

	for (i = 0; i < n && i + 1 < out_size; ++i)
	{
		char ch = clean[i];
		if (ch == '_' || ch == '-')
			out_buf[i] = ' ';
		else
			out_buf[i] = (char)toupper((unsigned char)ch);
	}
	out_buf[i] = '\0';
}

static int holo_enabled_in_config(void)
{
	char const *net_test;
	char const *bench_map;

	if (!config_boolean("display.hologram_loading"))
		return 0;
	if (config_integer("display.hologram_loading_seconds") <= 0)
		return 0;
	if (config_server_mode_enabled() || config_boolean("debug.null_renderer"))
		return 0;
	if (!xgpu_gl_ready())
		return 0;

	net_test = config_string("debug.network_test");
	if (net_test && *net_test)
		return 0;
	bench_map = config_string("debug.benchmark");
	if (bench_map && *bench_map)
		return 0;

	return 1;
}

/* ---------- Triangle accumulation & particle synthesis (70% area + 30% edge/ridge) */

static int holo_push_triangle_raw(
	struct holo_triangle **arr,
	long *count,
	long *cap,
	float gx0, float gy0, float gz0,
	float gx1, float gy1, float gz1,
	float gx2, float gy2, float gz2)
{
	float abx, aby, abz, acx, acy, acz, cx, cy, cz, area;
	struct holo_triangle *tri;

	if (!holo_isfinite(gx0) || !holo_isfinite(gy0) || !holo_isfinite(gz0) ||
		!holo_isfinite(gx1) || !holo_isfinite(gy1) || !holo_isfinite(gz1) ||
		!holo_isfinite(gx2) || !holo_isfinite(gy2) || !holo_isfinite(gz2))
		return 1;

	abx = gx1 - gx0; aby = gy1 - gy0; abz = gz1 - gz0;
	acx = gx2 - gx0; acy = gy2 - gy0; acz = gz2 - gz0;
	cx = aby * acz - abz * acy;
	cy = abz * acx - abx * acz;
	cz = abx * acy - aby * acx;
	area = 0.5f * sqrtf(cx * cx + cy * cy + cz * cz);
	if (area <= 1e-6f || !holo_isfinite(area))
		return 1;

	if (*count >= *cap)
	{
		long new_cap = (*cap > 0) ? (*cap * 2) : 4096;
		struct holo_triangle *grown = (struct holo_triangle *)realloc(
			*arr, (size_t)new_cap * sizeof(struct holo_triangle));
		if (!grown)
			return 0;
		*arr = grown;
		*cap = new_cap;
	}

	tri = &(*arr)[(*count)++];
	tri->ax = gx0; tri->ay = gy0; tri->az = gz0;
	tri->bx = gx1; tri->by = gy1; tri->bz = gz1;
	tri->cx = gx2; tri->cy = gy2; tri->cz = gz2;
	tri->area = area;
	return 1;
}

static int holo_push_triangle_zup(
	struct holo_triangle **arr,
	long *count,
	long *cap,
	float const *a,
	float const *b,
	float const *c)
{
	/* Halo world (X, Y, Z_up) -> GL (X, Z_up, -Y) */
	return holo_push_triangle_raw(arr, count, cap,
		a[0], a[2], -a[1],
		b[0], b[2], -b[1],
		c[0], c[2], -c[1]);
}

static long holo_sample_triangle_cdf(double const *cdf, long tri_count, double target)
{
	long lo = 0;
	long hi = tri_count - 1;
	while (lo < hi)
	{
		long mid = lo + (hi - lo) / 2;
		if (cdf[mid] < target)
			lo = mid + 1;
		else
			hi = mid;
	}
	return lo;
}

static void holo_populate_scatter_and_dust(
	struct loading_hologram_particle *particles,
	long map_dots_written,
	float radius,
	int is_ring,
	long active_slices,
	int has_saved_wait,
	long *out_total)
{
	unsigned int rng = 0x517CC1B7u;
	long i;
	long total = map_dots_written;

	for (i = 0; i < map_dots_written; ++i)
	{
		struct loading_hologram_particle *pt = &particles[i];
		float theta = holo_rng_01(&rng) * 6.2831853f;
		float phi = acosf(2.0f * holo_rng_01(&rng) - 1.0f);
		float s_rad = radius * (is_ring ? (1.25f + holo_rng_01(&rng) * 0.95f) : (2.4f + holo_rng_01(&rng) * 2.8f));
		float sw_ang = theta + (holo_rng_01(&rng) - 0.5f) * 2.2f;
		float sw_rad = radius * (is_ring ? (0.30f + holo_rng_01(&rng) * 0.55f) : (0.45f + holo_rng_01(&rng) * 0.9f));
		float wave;
		long bsp_ord = has_saved_wait ? 0L : (long)(pt->wait + 0.5f);

		pt->start_x = sinf(phi) * cosf(theta) * s_rad;
		pt->start_y = cosf(phi) * s_rad * 0.72f;
		pt->start_z = sinf(phi) * sinf(theta) * s_rad;

		pt->swerve_x = cosf(sw_ang) * sw_rad;
		pt->swerve_y = (holo_rng_01(&rng) - 0.5f) * radius * 0.85f;
		pt->swerve_z = sinf(sw_ang) * sw_rad;

		if (has_saved_wait)
		{
			wave = pt->wait;
		}
		else if (is_ring)
		{
			float az = (atan2f(pt->target_z, pt->target_x) + 3.1415926f) / 6.2831853f;
			if (az < 0.0f) az = 0.0f;
			if (az > 1.0f) az = 1.0f;
			wave = 0.72f * az + 0.28f * holo_rng_01(&rng);
		}
		else
		{
			float inv_r = (radius > 0.1f) ? (1.0f / radius) : 1.0f;
			float norm_r = sqrtf(pt->target_x * pt->target_x + pt->target_z * pt->target_z) * inv_r;
			float local_wave;
			if (norm_r > 1.0f) norm_r = 1.0f;
			local_wave = 0.45f * pt->meta + 0.32f * norm_r + 0.23f * holo_rng_01(&rng);
			if (local_wave < 0.0f) local_wave = 0.0f;
			if (local_wave > 1.0f) local_wave = 1.0f;
			if (active_slices > 1)
			{
				float band_step = 1.0f / (float)active_slices;
				if (bsp_ord < 0) bsp_ord = 0;
				if (bsp_ord >= active_slices) bsp_ord = active_slices - 1;
				wave = (float)bsp_ord * band_step + local_wave * (band_step * 1.15f);
			}
			else
			{
				wave = local_wave;
			}
		}
		if (wave < 0.0f) wave = 0.0f;
		if (wave > 1.0f) wave = 1.0f;
		pt->wait = wave;
	}

	for (i = 0; i < HOLO_DUST_PARTICLE_COUNT && total < HOLO_TOTAL_PARTICLE_CAP; ++i)
	{
		struct loading_hologram_particle *pt = &particles[total++];
		float theta = holo_rng_01(&rng) * 6.2831853f;
		float phi = acosf(2.0f * holo_rng_01(&rng) - 1.0f);
		float r = radius * (0.75f + holo_rng_01(&rng) * 1.35f);
		float tx = sinf(phi) * cosf(theta) * r;
		float ty = cosf(phi) * r * (is_ring ? 0.38f : 0.72f);
		float tz = sinf(phi) * sinf(theta) * r;

		pt->target_x = tx;
		pt->target_y = ty;
		pt->target_z = tz;
		pt->start_x = tx;
		pt->start_y = ty;
		pt->start_z = tz;
		pt->swerve_x = -tz * 0.45f;
		pt->swerve_y = (holo_rng_01(&rng) - 0.5f) * 0.5f;
		pt->swerve_z = tx * 0.45f;
		pt->wait = holo_rng_01(&rng);
		pt->meta = -1.0f;
	}

	*out_total = total;
}

static struct loading_hologram_particle *holo_finalize_slices_to_cloud(
	struct holo_triangle *tris,
	long tri_count,
	struct holo_bsp_slice const *slices,
	long slice_count,
	float target_radius,
	int is_ring,
	long *out_count,
	int *out_bsp_count)
{
	struct loading_hologram_particle *particles = NULL;
	long active_slices = 0;
	long bsp_ord = 0;
	double total_area_all = 0.0;
	long budget_remaining = HOLO_MAP_PARTICLE_BUDGET;
	long map_dots_written = 0;
	long i;
	unsigned int rng = 0x9E3779B9u;
	float *xs = NULL, *ys = NULL, *zs = NULL;
	long p2_idx, p98_idx;
	float min_x, max_x, min_y, max_y, min_z, max_z;
	float cx, cy, cz, span_x, span_y, span_z, max_half_span, scale, norm_height, max_clip;

	*out_count = 0;
	if (out_bsp_count) *out_bsp_count = 1;
	for (i = 0; i < slice_count; ++i)
	{
		if (slices[i].tri_count > 0 && slices[i].total_area > 0.0)
		{
			active_slices++;
			total_area_all += slices[i].total_area;
		}
	}
	if (active_slices <= 0 || tri_count <= 0)
		return NULL;

	particles = (struct loading_hologram_particle *)calloc(
		(size_t)HOLO_TOTAL_PARTICLE_CAP, sizeof(struct loading_hologram_particle));
	if (!particles)
		return NULL;

	for (i = 0; i < slice_count; ++i)
	{
		long quota;
		double *cdf;
		long t;
		double acc = 0.0;
		long k;

		if (slices[i].tri_count <= 0 || slices[i].total_area <= 0.0)
			continue;

		{
			double frac = 0.5 / (double)active_slices +
				0.5 * (slices[i].total_area / total_area_all);
			quota = (long)((double)HOLO_MAP_PARTICLE_BUDGET * frac + 0.5);
			if (quota < 1200L && budget_remaining >= 1200L)
				quota = 1200L;
			if (quota > budget_remaining)
				quota = budget_remaining;
			if (quota <= 0)
				continue;
		}

		cdf = (double *)malloc((size_t)slices[i].tri_count * sizeof(double));
		if (!cdf)
			continue;

		for (t = 0; t < slices[i].tri_count; ++t)
		{
			acc += (double)tris[slices[i].start_tri + t].area;
			cdf[t] = acc;
		}

		for (k = 0; k < quota && map_dots_written < HOLO_MAP_PARTICLE_BUDGET; ++k)
		{
			double u = (double)holo_rng_01(&rng) * acc;
			long tri_local = holo_sample_triangle_cdf(cdf, slices[i].tri_count, u);
			struct holo_triangle const *tri = &tris[slices[i].start_tri + tri_local];
			struct loading_hologram_particle *pt = &particles[map_dots_written++];

			pt->wait = (float)bsp_ord;

			/* 70% surface-area fill + 30% structural edge/ridge emphasis so bases & cliffs read clearly. */
			if (!is_ring && (k % 10) >= 7)
			{
				float edge_pick = holo_rng_01(&rng);
				float edge_t = holo_rng_01(&rng);
				if (edge_pick < 0.3333f)
				{
					pt->target_x = tri->ax + (tri->bx - tri->ax) * edge_t;
					pt->target_y = tri->ay + (tri->by - tri->ay) * edge_t;
					pt->target_z = tri->az + (tri->bz - tri->az) * edge_t;
				}
				else if (edge_pick < 0.6667f)
				{
					pt->target_x = tri->bx + (tri->cx - tri->bx) * edge_t;
					pt->target_y = tri->by + (tri->cy - tri->by) * edge_t;
					pt->target_z = tri->bz + (tri->cz - tri->bz) * edge_t;
				}
				else
				{
					pt->target_x = tri->cx + (tri->ax - tri->cx) * edge_t;
					pt->target_y = tri->cy + (tri->ay - tri->cy) * edge_t;
					pt->target_z = tri->cz + (tri->az - tri->cz) * edge_t;
				}
			}
			else
			{
				float r1 = sqrtf(holo_rng_01(&rng));
				float r2 = holo_rng_01(&rng);
				float w0 = 1.0f - r1;
				float w1 = r1 * (1.0f - r2);
				float w2 = r1 * r2;
				pt->target_x = w0 * tri->ax + w1 * tri->bx + w2 * tri->cx;
				pt->target_y = w0 * tri->ay + w1 * tri->by + w2 * tri->cy;
				pt->target_z = w0 * tri->az + w1 * tri->bz + w2 * tri->cz;
			}
		}

		budget_remaining -= quota;
		bsp_ord++;
		free(cdf);
	}

	if (map_dots_written < 64)
	{
		free(particles);
		return NULL;
	}

	xs = (float *)malloc((size_t)map_dots_written * sizeof(float));
	ys = (float *)malloc((size_t)map_dots_written * sizeof(float));
	zs = (float *)malloc((size_t)map_dots_written * sizeof(float));
	if (!xs || !ys || !zs)
	{
		free(xs); free(ys); free(zs);
		free(particles);
		return NULL;
	}

	for (i = 0; i < map_dots_written; ++i)
	{
		xs[i] = particles[i].target_x;
		ys[i] = particles[i].target_y;
		zs[i] = particles[i].target_z;
	}
	qsort(xs, (size_t)map_dots_written, sizeof(float), holo_float_cmp);
	qsort(ys, (size_t)map_dots_written, sizeof(float), holo_float_cmp);
	qsort(zs, (size_t)map_dots_written, sizeof(float), holo_float_cmp);

	p2_idx = is_ring ? 0 : (long)((double)(map_dots_written - 1) * 0.02);
	p98_idx = is_ring ? (map_dots_written - 1) : (long)((double)(map_dots_written - 1) * 0.98);
	if (p98_idx <= p2_idx)
	{
		p2_idx = 0;
		p98_idx = map_dots_written - 1;
	}

	min_x = xs[p2_idx]; max_x = xs[p98_idx];
	min_y = ys[p2_idx]; max_y = ys[p98_idx];
	min_z = zs[p2_idx]; max_z = zs[p98_idx];
	free(xs); free(ys); free(zs);

	cx = 0.5f * (min_x + max_x);
	cy = 0.5f * (min_y + max_y);
	cz = 0.5f * (min_z + max_z);

	span_x = 0.5f * (max_x - min_x);
	span_y = 0.5f * (max_y - min_y);
	span_z = 0.5f * (max_z - min_z);
	max_half_span = span_x;
	if (span_y > max_half_span) max_half_span = span_y;
	if (span_z > max_half_span) max_half_span = span_z;
	if (max_half_span < 1e-4f) max_half_span = 1.0f;

	scale = target_radius / max_half_span;
	norm_height = (max_y - min_y) * scale;
	if (norm_height < 0.08f) norm_height = 0.08f;
	max_clip = target_radius * 2.15f;

	for (i = 0; i < map_dots_written; ++i)
	{
		struct loading_hologram_particle *pt = &particles[i];
		float tx = (pt->target_x - cx) * scale;
		float ty = (pt->target_y - cy) * scale;
		float tz = (pt->target_z - cz) * scale;
		float r2;
		float elev;

		if (is_ring)
		{
			/* Slight ~22 degree banking tilt so the giant ring cuts diagonally across view while orbiting. */
			float c_tilt = 0.92718f;
			float s_tilt = 0.37461f;
			float ny = ty * c_tilt - tz * s_tilt;
			float nz = ty * s_tilt + tz * c_tilt;
			ty = ny;
			tz = nz;
		}
		else
		{
			r2 = tx * tx + ty * ty + tz * tz;
			if (r2 > max_clip * max_clip)
			{
				float inv = max_clip / sqrtf(r2);
				tx *= inv; ty *= inv; tz *= inv;
			}
		}

		pt->target_x = tx;
		pt->target_y = ty;
		pt->target_z = tz;

		elev = is_ring
			? (0.5f + 0.5f * (ty / (target_radius * 0.45f)))
			: ((ty - (min_y - cy) * scale) / norm_height);
		if (elev < 0.0f) elev = 0.0f;
		if (elev > 1.0f) elev = 1.0f;
		pt->meta = elev;
	}

	if (out_bsp_count)
		*out_bsp_count = (bsp_ord > 1) ? (int)bsp_ord : 1;
	holo_populate_scatter_and_dust(particles, map_dots_written, target_radius, is_ring,
		bsp_ord > 0 ? bsp_ord : 1, 0, out_count);
	return particles;
}

/* ---------- Live Scenario BSP Extractor (using compressed_vertex_data / uncompressed / collision) */

static long holo_extract_render_bsp(
	struct structure_bsp const *bsp,
	int filter_non_solid,
	struct holo_triangle **tris,
	long *tri_count,
	long *tri_cap)
{
	long start_count = *tri_count;
	long lm_i;
	struct structure_surface const *surfaces;
	long surface_total;

	if (!bsp || bsp->surfaces.count <= 0 || bsp->lightmaps.count <= 0)
		return 0;

	surfaces = (struct structure_surface const *)TAG_BLOCK_ADDRESS(bsp->surfaces);
	surface_total = bsp->surfaces.count;
	if (!surfaces)
		return 0;

	for (lm_i = 0; lm_i < bsp->lightmaps.count; ++lm_i)
	{
		struct structure_lightmap const *lm;
		long m_i;

		lm = TAG_BLOCK_GET_ELEMENT(&bsp->lightmaps, lm_i, struct structure_lightmap);
		if (!lm || lm->materials.count <= 0)
			continue;

		for (m_i = 0; m_i < lm->materials.count; ++m_i)
		{
			struct structure_material const *mat;
			byte const *vbase = NULL;
			long vcount = 0;
			long vstride = 0;
			long s_end;
			long s_i;

			mat = TAG_BLOCK_GET_ELEMENT(&lm->materials, m_i, struct structure_material);
			if (!mat || mat->surface_count <= 0 || mat->first_surface_index < 0)
				continue;
			if (filter_non_solid && holo_shader_is_non_solid(mat->shader.index))
				continue;

			/* Engine standard: CPU BSP vertices live in compressed_vertex_data (32B) or uncompressed_vertex_data (56B). */
			if (mat->compressed_vertex_data.size >= 32)
			{
				vbase = (byte const *)TAG_DATA_ADDRESS(mat->compressed_vertex_data);
				if (vbase)
				{
					vstride = 32;
					vcount = mat->compressed_vertex_data.size / vstride;
					if (mat->vertices.count > 0 && mat->vertices.count < vcount)
						vcount = mat->vertices.count;
				}
			}
			if ((!vbase || vcount <= 0) && mat->uncompressed_vertex_data.size >= 56)
			{
				vbase = (byte const *)TAG_DATA_ADDRESS(mat->uncompressed_vertex_data);
				if (vbase)
				{
					vstride = 56;
					vcount = mat->uncompressed_vertex_data.size / vstride;
					if (mat->vertices.count > 0 && mat->vertices.count < vcount)
						vcount = mat->vertices.count;
				}
			}

			if (!vbase || vcount < 3 || vstride < 12)
				continue;

			s_end = mat->first_surface_index + mat->surface_count;
			if (s_end > surface_total)
				s_end = surface_total;

			for (s_i = mat->first_surface_index; s_i < s_end; ++s_i)
			{
				struct structure_surface const *surf = &surfaces[s_i];
				word i0 = surf->vertex_indices[0];
				word i1 = surf->vertex_indices[1];
				word i2 = surf->vertex_indices[2];
				float const *p0, *p1, *p2;

				if ((long)i0 >= vcount || (long)i1 >= vcount || (long)i2 >= vcount)
					continue;
				p0 = (float const *)(vbase + (size_t)i0 * (size_t)vstride);
				p1 = (float const *)(vbase + (size_t)i1 * (size_t)vstride);
				p2 = (float const *)(vbase + (size_t)i2 * (size_t)vstride);

				if (!holo_push_triangle_zup(tris, tri_count, tri_cap, p0, p1, p2))
					return *tri_count - start_count;
				if (*tri_count - start_count >= HOLO_MAX_TRIANGLES_PER_BSP)
					return *tri_count - start_count;
			}
		}
	}

	return *tri_count - start_count;
}

static long holo_extract_collision_bsp(
	struct structure_bsp const *bsp,
	struct holo_triangle **tris,
	long *tri_count,
	long *tri_cap)
{
	long start_count = *tri_count;
	struct collision_bsp const *cbsp;
	struct collision_surface const *surfaces;
	struct collision_edge const *edges;
	struct collision_vertex const *verts;
	long s_i;

	if (!bsp || bsp->collision_bsp.count <= 0)
		return 0;

	cbsp = TAG_BLOCK_GET_ELEMENT(&bsp->collision_bsp, 0, struct collision_bsp);
	if (!cbsp || cbsp->surfaces.count <= 0 || cbsp->edges.count <= 0 || cbsp->vertices.count < 3)
		return 0;

	surfaces = (struct collision_surface const *)TAG_BLOCK_ADDRESS(cbsp->surfaces);
	edges = (struct collision_edge const *)TAG_BLOCK_ADDRESS(cbsp->edges);
	verts = (struct collision_vertex const *)TAG_BLOCK_ADDRESS(cbsp->vertices);
	if (!surfaces || !edges || !verts)
		return 0;

	for (s_i = 0; s_i < cbsp->surfaces.count; ++s_i)
	{
		long poly_verts[MAXIMUM_VERTICES_PER_COLLISION_SURFACE];
		long poly_n = 0;
		long e_idx = surfaces[s_i].first_edge_index;
		long start_edge = e_idx;
		long k;

		if (e_idx < 0 || e_idx >= cbsp->edges.count)
			continue;

		do
		{
			struct collision_edge const *ed = &edges[e_idx];
			long v_idx;
			long next_e;

			if (ed->surface_indices[0] == s_i)
			{
				v_idx = ed->vertex_indices[0];
				next_e = ed->edge_indices[0];
			}
			else if (ed->surface_indices[1] == s_i)
			{
				v_idx = ed->vertex_indices[1];
				next_e = ed->edge_indices[1];
			}
			else
				break;

			if (v_idx < 0 || v_idx >= cbsp->vertices.count)
				break;
			poly_verts[poly_n++] = v_idx;
			e_idx = next_e;
			if (e_idx < 0 || e_idx >= cbsp->edges.count)
				break;
		}
		while (e_idx != start_edge && poly_n < MAXIMUM_VERTICES_PER_COLLISION_SURFACE);

		for (k = 1; k + 1 < poly_n; ++k)
		{
			float const *p0 = &verts[poly_verts[0]].point.x;
			float const *p1 = &verts[poly_verts[k]].point.x;
			float const *p2 = &verts[poly_verts[k + 1]].point.x;
			if (!holo_push_triangle_zup(tris, tri_count, tri_cap, p0, p1, p2))
				return *tri_count - start_count;
		}

		if (*tri_count - start_count >= HOLO_MAX_TRIANGLES_PER_BSP)
			return *tri_count - start_count;
	}

	return *tri_count - start_count;
}

static void holo_extract_single_bsp(
	struct structure_bsp const *bsp,
	struct holo_triangle **tris,
	long *tri_count,
	long *tri_cap,
	struct holo_bsp_slice *slice_out)
{
	long before = *tri_count;
	long added;
	long i;
	double area_sum = 0.0;

	added = holo_extract_render_bsp(bsp, 1, tris, tri_count, tri_cap);
	if (added < 64)
	{
		*tri_count = before;
		added = holo_extract_render_bsp(bsp, 0, tris, tri_count, tri_cap);
	}
	if (added < 16)
	{
		*tri_count = before;
		added = holo_extract_collision_bsp(bsp, tris, tri_count, tri_cap);
	}

	for (i = before; i < *tri_count; ++i)
		area_sum += (double)(*tris)[i].area;

	slice_out->start_tri = before;
	slice_out->tri_count = *tri_count - before;
	slice_out->total_area = area_sum;
}

static struct loading_hologram_particle *holo_build_cloud_from_scenario(
	int allow_multi_bsp,
	long *out_count,
	int *out_bsp_count)
{
	struct holo_triangle *tris = NULL;
	long tri_count = 0;
	long tri_cap = 0;
	struct holo_bsp_slice slices[MAXIMUM_STRUCTURE_BSPS_PER_SCENARIO];
	long slice_count = 0;
	short bsp_total = 1;
	short loaded_bsp;
	short b;
	struct scenario *scenario;
	struct loading_hologram_particle *cloud;

	*out_count = 0;
	memset(slices, 0, sizeof(slices));

	scenario = global_scenario_try_and_get();
	loaded_bsp = (global_structure_bsp_get() != NULL) ? 0 : NONE;

	if (allow_multi_bsp && scenario &&
		scenario->structure_bsp_references.count > 1)
	{
		bsp_total = scenario->structure_bsp_references.count;
		if (bsp_total > MAXIMUM_STRUCTURE_BSPS_PER_SCENARIO)
			bsp_total = MAXIMUM_STRUCTURE_BSPS_PER_SCENARIO;
	}

	if (global_structure_bsp_get())
		holo_extract_single_bsp(global_structure_bsp_get(), &tris, &tri_count, &tri_cap, &slices[0]);
	slice_count = 1;

	if (bsp_total > 1)
	{
		for (b = 1; b < bsp_total; ++b)
		{
			struct scenario_structure_bsp_reference *cur_ref;
			struct structure_bsp const *cur_bsp;

			if (loaded_bsp != NONE)
			{
				struct scenario_structure_bsp_reference *prev_ref = TAG_BLOCK_GET_ELEMENT(
					&scenario->structure_bsp_references,
					loaded_bsp,
					struct scenario_structure_bsp_reference);
				scenario_structure_bsp_unload(prev_ref);
				loaded_bsp = NONE;
			}

			cur_ref = TAG_BLOCK_GET_ELEMENT(
				&scenario->structure_bsp_references,
				b,
				struct scenario_structure_bsp_reference);
			if (scenario_structure_bsp_load(cur_ref))
			{
				loaded_bsp = b;
				cur_bsp = structure_bsp_definition_get(cur_ref->structure_bsp.index);
				if (cur_bsp && structure_bsp_port_verify(cur_bsp))
					holo_extract_single_bsp(cur_bsp, &tris, &tri_count, &tri_cap, &slices[b]);
			}
		}
		slice_count = bsp_total;

		if (loaded_bsp != NONE)
		{
			struct scenario_structure_bsp_reference *last_ref = TAG_BLOCK_GET_ELEMENT(
				&scenario->structure_bsp_references,
				loaded_bsp,
				struct scenario_structure_bsp_reference);
			scenario_structure_bsp_unload(last_ref);
			loaded_bsp = NONE;
		}
		if (!scenario_rebind_structure_bsp_zero())
			error(_error_silent, "hologram: failed to rebind structure bsp #0");
	}

	cloud = holo_finalize_slices_to_cloud(tris, tri_count, slices, slice_count, HOLO_CLOUD_RADIUS, 0, out_count, out_bsp_count);
	free(tris);
	return cloud;
}

/* ---------- Local .holo Point-Cloud Disk Cache (Faber_data/hologram_cache/) */

static void holo_get_cache_dir(char *out_dir, size_t out_sz)
{
	char const *root = platform_data_root();
	if (root && root[0])
		snprintf(out_dir, out_sz, "%s/Faber_data/hologram_cache", root);
	else
		snprintf(out_dir, out_sz, "Faber_data/hologram_cache");
}

static void holo_ensure_cache_dir_exists(void)
{
	char const *root = platform_data_root();
	char buf[512];

	if (root && root[0])
	{
		snprintf(buf, sizeof(buf), "%s/Faber_data", root);
		posix_make_directory(buf);
		snprintf(buf, sizeof(buf), "%s/Faber_data/hologram_cache", root);
		posix_make_directory(buf);
	}
	else
	{
		posix_make_directory("Faber_data");
		posix_make_directory("Faber_data/hologram_cache");
	}
}

static void holo_build_cache_path(char const *key, char *out_path, size_t out_sz)
{
	char dir[512];
	holo_get_cache_dir(dir, sizeof(dir));
	snprintf(out_path, out_sz, "%s/%s.holo", dir, key);
}

static struct loading_hologram_particle *holo_cache_load(
	char const *key,
	int is_ring,
	float *out_radius,
	long *out_count,
	int *out_bsp_count)
{
	char path[512];
	FILE *fp;
	struct holo_disk_header hdr;
	struct holo_disk_point *disk_pts;
	struct loading_hologram_particle *particles;
	long i;
	int bsp_cnt;

	*out_count = 0;
	if (out_bsp_count) *out_bsp_count = 1;
	if (!key || !key[0])
		return NULL;
	holo_build_cache_path(key, path, sizeof(path));
	fp = platform_fopen_host(path, "rb");
	if (!fp)
		return NULL;
	if (fread(&hdr, sizeof(hdr), 1, fp) != 1 ||
		hdr.magic != HOLO_FILE_MAGIC ||
		hdr.version != HOLO_FILE_VERSION ||
		hdr.count < 64u || hdr.count > (unsigned int)HOLO_MAP_PARTICLE_BUDGET ||
		hdr.radius < 0.2f || hdr.radius > 50.0f)
	{
		fclose(fp);
		return NULL;
	}

	disk_pts = (struct holo_disk_point *)malloc((size_t)hdr.count * sizeof(*disk_pts));
	particles = (struct loading_hologram_particle *)calloc(
		(size_t)HOLO_TOTAL_PARTICLE_CAP, sizeof(*particles));
	if (!disk_pts || !particles)
	{
		free(disk_pts);
		free(particles);
		fclose(fp);
		return NULL;
	}

	if (fread(disk_pts, sizeof(*disk_pts), hdr.count, fp) != hdr.count)
	{
		free(disk_pts);
		free(particles);
		fclose(fp);
		return NULL;
	}
	fclose(fp);

	for (i = 0; i < (long)hdr.count; ++i)
	{
		particles[i].target_x = disk_pts[i].x;
		particles[i].target_y = disk_pts[i].y;
		particles[i].target_z = disk_pts[i].z;
		particles[i].meta = disk_pts[i].meta;
		particles[i].wait = disk_pts[i].wait;
	}
	free(disk_pts);

	bsp_cnt = (hdr.bsp_count > 1u && hdr.bsp_count <= 32u) ? (int)hdr.bsp_count : 1;
	if (out_radius)
		*out_radius = hdr.radius;
	if (out_bsp_count)
		*out_bsp_count = bsp_cnt;
	holo_populate_scatter_and_dust(particles, (long)hdr.count, hdr.radius, is_ring, (long)bsp_cnt, 1, out_count);
	return particles;
}

static void holo_cache_save(
	char const *key,
	struct loading_hologram_particle const *particles,
	long total_count,
	float radius,
	int bsp_count)
{
	char path[512];
	FILE *fp;
	struct holo_disk_header hdr;
	struct holo_disk_point *disk_pts;
	long map_dots = 0;
	long i;

	if (!key || !key[0] || !particles || total_count <= 0)
		return;

	while (map_dots < total_count && particles[map_dots].meta >= 0.0f)
		map_dots++;
	if (map_dots < 64 || map_dots > HOLO_MAP_PARTICLE_BUDGET)
		return;

	holo_ensure_cache_dir_exists();
	holo_build_cache_path(key, path, sizeof(path));
	fp = platform_fopen_host(path, "wb");
	if (!fp)
		return;

	disk_pts = (struct holo_disk_point *)malloc((size_t)map_dots * sizeof(*disk_pts));
	if (!disk_pts)
	{
		fclose(fp);
		return;
	}
	for (i = 0; i < map_dots; ++i)
	{
		disk_pts[i].x = particles[i].target_x;
		disk_pts[i].y = particles[i].target_y;
		disk_pts[i].z = particles[i].target_z;
		disk_pts[i].meta = particles[i].meta;
		disk_pts[i].wait = particles[i].wait;
	}

	hdr.magic = HOLO_FILE_MAGIC;
	hdr.version = HOLO_FILE_VERSION;
	hdr.count = (unsigned int)map_dots;
	hdr.bsp_count = (bsp_count > 1) ? (unsigned int)bsp_count : 1u;
	hdr.radius = radius;
	fwrite(&hdr, sizeof(hdr), 1, fp);
	fwrite(disk_pts, sizeof(*disk_pts), (size_t)map_dots, fp);
	free(disk_pts);
	fclose(fp);
}

/* ---------- Offline Xbox v5 Uncompressed BSP + POA Halo Ring Extractors */

static uint32_t holo_u32(void const *p)
{
	return *(uint32_t const *)p;
}

static int32_t holo_i32(void const *p)
{
	return *(int32_t const *)p;
}

static uint16_t holo_u16(void const *p)
{
	return *(uint16_t const *)p;
}

static struct loading_hologram_particle *holo_extract_xbox_map_file_bsp(
	char const *uncompressed_map_path,
	char const *map_key,
	long *out_count,
	int *out_bsp_count)
{
	FILE *fp;
	uint8_t hdr[2048];
	uint32_t head_magic, map_ver, tag_off, tag_sz, tag_idx_ptr, scnr_id, tag_count, magic, tags_off;
	uint32_t scnr_off = 0;
	uint32_t i;
	uint8_t *tag_buf = NULL;
	struct holo_triangle *tris = NULL;
	long tri_count = 0, tri_cap = 0;
	struct holo_bsp_slice slices[MAXIMUM_STRUCTURE_BSPS_PER_SCENARIO];
	long slice_count = 0;
	uint32_t bsp_cnt, bsp_ptr, ref_base;
	uint32_t b;
	struct loading_hologram_particle *cloud = NULL;

	*out_count = 0;
	memset(slices, 0, sizeof(slices));
	if (!uncompressed_map_path || !uncompressed_map_path[0])
		return NULL;

	fp = platform_fopen_host(uncompressed_map_path, "rb");
	if (!fp)
		return NULL;
	if (fread(hdr, 1, sizeof(hdr), fp) != sizeof(hdr))
	{
		fclose(fp);
		return NULL;
	}

	head_magic = holo_u32(hdr + 0x00);
	map_ver = holo_u32(hdr + 0x04);
	tag_off = holo_u32(hdr + 0x10);
	tag_sz = holo_u32(hdr + 0x14);
	if (head_magic != 0x68656164u || map_ver != 5u ||
		tag_off < 2048u || tag_sz < 64u || tag_sz > 64u * 1024u * 1024u)
	{
		fclose(fp);
		return NULL;
	}

	tag_buf = (uint8_t *)malloc(tag_sz);
	if (!tag_buf || fseek(fp, (long)tag_off, SEEK_SET) != 0 || fread(tag_buf, 1, tag_sz, fp) != tag_sz)
	{
		free(tag_buf);
		fclose(fp);
		return NULL;
	}

	tag_idx_ptr = holo_u32(tag_buf + 0x00);
	scnr_id = holo_u32(tag_buf + 0x04);
	tag_count = holo_u32(tag_buf + 0x0C);
	magic = tag_idx_ptr - (tag_off + 0x24u);
	tags_off = 0x24u;
	if (tag_idx_ptr < (tag_off + 0x24u) || tag_count == 0 || tag_count > 16384u || tags_off + tag_count * 32u > tag_sz)
	{
		free(tag_buf);
		fclose(fp);
		return NULL;
	}

	{
		uint32_t tag_va_base = tag_idx_ptr - 0x24u;
		for (i = 0; i < tag_count; ++i)
		{
			uint32_t o = tags_off + i * 32u;
			uint32_t tid = holo_u32(tag_buf + o + 0x0C);
			if (tid == scnr_id)
			{
				uint32_t dp = holo_u32(tag_buf + o + 0x14);
				if (dp >= tag_va_base)
				{
					uint32_t rel = dp - tag_va_base;
					if (rel + 0x5B0u <= tag_sz)
						scnr_off = rel;
				}
				break;
			}
		}
		if (!scnr_off)
		{
			free(tag_buf);
			fclose(fp);
			return NULL;
		}

		bsp_cnt = holo_u32(tag_buf + scnr_off + 0x5A4u);
		bsp_ptr = holo_u32(tag_buf + scnr_off + 0x5A8u);
		if (bsp_ptr < tag_va_base)
		{
			free(tag_buf);
			fclose(fp);
			return NULL;
		}
		ref_base = bsp_ptr - tag_va_base;
	}
	if (bsp_cnt == 0 || bsp_cnt > MAXIMUM_STRUCTURE_BSPS_PER_SCENARIO || ref_base + bsp_cnt * 32u > tag_sz)
	{
		free(tag_buf);
		fclose(fp);
		return NULL;
	}

	for (b = 0; b < bsp_cnt; ++b)
	{
		uint32_t r = ref_base + b * 32u;
		uint32_t bsp_file_off = holo_u32(tag_buf + r + 0x00);
		uint32_t bsp_sz = holo_u32(tag_buf + r + 0x04);
		uint32_t bsp_base = holo_u32(tag_buf + r + 0x08);
		uint8_t *bsp_buf;
		uint32_t sbsp_hdr_base, sbsp_rel;
		uint32_t surf_cnt, surf_ptr, lm_cnt, lm_ptr, surf_rel, lm_rel, li;
		long before = tri_count;
		long j;
		double area_sum = 0.0;

		if (bsp_file_off < 2048u || bsp_sz < 512u || bsp_sz > 32u * 1024u * 1024u)
			continue;

		bsp_buf = (uint8_t *)malloc(bsp_sz);
		if (!bsp_buf)
			continue;
		if (fseek(fp, (long)bsp_file_off, SEEK_SET) != 0 || fread(bsp_buf, 1, bsp_sz, fp) != bsp_sz)
		{
			free(bsp_buf);
			continue;
		}

		sbsp_hdr_base = holo_u32(bsp_buf + 0x00);
		if (sbsp_hdr_base < bsp_base || (sbsp_hdr_base - bsp_base) + 0x110u > bsp_sz)
		{
			free(bsp_buf);
			continue;
		}
		sbsp_rel = sbsp_hdr_base - bsp_base;

		surf_cnt = holo_u32(bsp_buf + sbsp_rel + 0xF8u);
		surf_ptr = holo_u32(bsp_buf + sbsp_rel + 0xFCu);
		lm_cnt = holo_u32(bsp_buf + sbsp_rel + 0x104u);
		lm_ptr = holo_u32(bsp_buf + sbsp_rel + 0x108u);
		if (surf_cnt == 0 || lm_cnt == 0 || surf_ptr < bsp_base || lm_ptr < bsp_base)
		{
			free(bsp_buf);
			continue;
		}
		surf_rel = surf_ptr - bsp_base;
		lm_rel = lm_ptr - bsp_base;

		if (surf_rel + surf_cnt * 6u <= bsp_sz &&
			lm_rel + lm_cnt * 32u <= bsp_sz)
		{
			for (li = 0; li < lm_cnt; ++li)
			{
				uint32_t lmo = lm_rel + li * 32u;
				uint32_t m_cnt = holo_u32(bsp_buf + lmo + 20u);
				uint32_t m_ptr = holo_u32(bsp_buf + lmo + 24u);
				uint32_t m_rel;
				uint32_t mi;

				if (m_cnt == 0 || m_ptr < bsp_base)
					continue;
				m_rel = m_ptr - bsp_base;
				if (m_rel + m_cnt * 256u > bsp_sz)
					continue;
				for (mi = 0; mi < m_cnt; ++mi)
				{
					uint32_t mo = m_rel + mi * 256u;
					uint32_t sh_id = holo_u32(bsp_buf + mo + 12u);
					int32_t first_s = holo_i32(bsp_buf + mo + 20u);
					int32_t s_cnt = holo_i32(bsp_buf + mo + 24u);
					uint32_t comp_sz = holo_u32(bsp_buf + mo + 0xECu);
					uint32_t comp_ptr = holo_u32(bsp_buf + mo + 0xF8u);
					uint32_t comp_rel;
					long vlim;
					long s_end, si;

					(void)sh_id;
					if (s_cnt <= 0 || first_s < 0 || comp_sz < 32u || comp_ptr < bsp_base)
						continue;
					comp_rel = comp_ptr - bsp_base;
					if (comp_rel + comp_sz > bsp_sz)
						continue;

					vlim = (long)(comp_sz / 32u);
					s_end = (long)first_s + (long)s_cnt;
					if (s_end > (long)surf_cnt)
						s_end = (long)surf_cnt;

					for (si = (long)first_s; si < s_end; ++si)
					{
						uint32_t so = surf_rel + (uint32_t)si * 6u;
						uint16_t i0 = holo_u16(bsp_buf + so + 0u);
						uint16_t i1 = holo_u16(bsp_buf + so + 2u);
						uint16_t i2 = holo_u16(bsp_buf + so + 4u);
						float const *p0, *p1, *p2;

						if ((long)i0 >= vlim || (long)i1 >= vlim || (long)i2 >= vlim)
							continue;
						p0 = (float const *)(bsp_buf + comp_rel + (uint32_t)i0 * 32u);
						p1 = (float const *)(bsp_buf + comp_rel + (uint32_t)i1 * 32u);
						p2 = (float const *)(bsp_buf + comp_rel + (uint32_t)i2 * 32u);
						if (!holo_push_triangle_zup(&tris, &tri_count, &tri_cap, p0, p1, p2))
							break;
					}
				}
			}
		}

		for (j = before; j < tri_count; ++j)
			area_sum += (double)tris[j].area;
		slices[slice_count].start_tri = before;
		slices[slice_count].tri_count = tri_count - before;
		slices[slice_count].total_area = area_sum;
		slice_count++;
		free(bsp_buf);
	}

	free(tag_buf);
	fclose(fp);

	int final_bsp_cnt = 1;
	cloud = holo_finalize_slices_to_cloud(tris, tri_count, slices, slice_count, HOLO_CLOUD_RADIUS, 0, out_count, &final_bsp_cnt);
	free(tris);
	if (out_bsp_count)
		*out_bsp_count = final_bsp_cnt;
	if (cloud && map_key && map_key[0])
		holo_cache_save(map_key, cloud, *out_count, HOLO_CLOUD_RADIUS, final_bsp_cnt);
	return cloud;
}

static int holo_read_tag_section_from_xbox_map(
	char const *map_path,
	uint8_t **out_tag_buf,
	uint32_t *out_tag_off,
	uint32_t *out_tag_sz)
{
	FILE *fp;
	uint8_t hdr[2048];
	uint32_t head_magic, map_ver, decomp_len, tag_off, tag_sz;
	long fsize = 0;
	uint8_t *tag_buf;

	*out_tag_buf = NULL;
	*out_tag_off = 0;
	*out_tag_sz = 0;

	fp = platform_fopen_host(map_path, "rb");
	if (!fp)
		return 0;
	fseek(fp, 0, SEEK_END);
	fsize = ftell(fp);
	fseek(fp, 0, SEEK_SET);
	if (fread(hdr, 1, sizeof(hdr), fp) != sizeof(hdr))
	{
		fclose(fp);
		return 0;
	}

	head_magic = holo_u32(hdr + 0x00);
	map_ver = holo_u32(hdr + 0x04);
	decomp_len = holo_u32(hdr + 0x08);
	tag_off = holo_u32(hdr + 0x10);
	tag_sz = holo_u32(hdr + 0x14);
	if (head_magic != 0x68656164u || map_ver != 5u ||
		tag_off < 2048u || tag_sz < 64u || tag_sz > 64u * 1024u * 1024u)
	{
		fclose(fp);
		return 0;
	}

	tag_buf = (uint8_t *)malloc(tag_sz);
	if (!tag_buf)
	{
		fclose(fp);
		return 0;
	}

	if ((unsigned long)fsize >= (unsigned long)(tag_off + tag_sz))
	{
		/* Already uncompressed (e.g. cached_tags/xbox_cache/a10.map) */
		if (fseek(fp, (long)tag_off, SEEK_SET) != 0 || fread(tag_buf, 1, tag_sz, fp) != tag_sz)
		{
			free(tag_buf);
			fclose(fp);
			return 0;
		}
	}
	else
	{
		/* Compressed Xbox .map: stream-inflate and retain only [tag_off .. tag_off + tag_sz). */
		z_stream strm;
		uint8_t in_buf[32768];
		uint8_t out_buf[32768];
		unsigned long decomp_cursor = 2048u;
		int ok = 1, zret = Z_OK;

		(void)decomp_len;
		memset(&strm, 0, sizeof(strm));
		if (inflateInit(&strm) != Z_OK)
		{
			free(tag_buf);
			fclose(fp);
			return 0;
		}

		while (ok && zret != Z_STREAM_END && decomp_cursor < (unsigned long)(tag_off + tag_sz))
		{
			size_t rd = fread(in_buf, 1, sizeof(in_buf), fp);
			if (rd == 0)
			{
				ok = 0;
				break;
			}
			strm.avail_in = (uInt)rd;
			strm.next_in = in_buf;
			do
			{
				size_t have;
				unsigned long seg_start, seg_end;
				strm.avail_out = (uInt)sizeof(out_buf);
				strm.next_out = out_buf;
				zret = inflate(&strm, Z_NO_FLUSH);
				if (zret == Z_NEED_DICT || zret == Z_DATA_ERROR || zret == Z_MEM_ERROR)
				{
					ok = 0;
					break;
				}
				have = sizeof(out_buf) - (size_t)strm.avail_out;
				if (have > 0)
				{
					seg_start = decomp_cursor;
					seg_end = decomp_cursor + (unsigned long)have;
					if (seg_end > tag_off && seg_start < tag_off + tag_sz)
					{
						unsigned long copy_from = seg_start < tag_off ? tag_off : seg_start;
						unsigned long copy_to = seg_end > (tag_off + tag_sz) ? (tag_off + tag_sz) : seg_end;
						memcpy(tag_buf + (copy_from - tag_off),
							out_buf + (copy_from - seg_start),
							(size_t)(copy_to - copy_from));
					}
					decomp_cursor = seg_end;
				}
			} while (ok && zret != Z_STREAM_END && strm.avail_out == 0 && decomp_cursor < (unsigned long)(tag_off + tag_sz));
		}
		inflateEnd(&strm);
		if (!ok || decomp_cursor < (unsigned long)(tag_off + tag_sz))
		{
			free(tag_buf);
			fclose(fp);
			return 0;
		}
	}

	fclose(fp);
	*out_tag_buf = tag_buf;
	*out_tag_off = tag_off;
	*out_tag_sz = tag_sz;
	return 1;
}

struct holo_file_range
{
	uint32_t offset;
	uint32_t size;
	uint8_t *buf;
	int ok;
};

struct holo_ring_tri
{
	float ax, ay, az;
	float bx, by, bz;
	float cx, cy, cz;
	float ua, va;
	float ub, vb;
	float uc, vc;
	float area;
	int part_kind; /* 0 = inner biosphere, 1 = outer hull */
};

static int holo_read_ranges_from_xbox_map(
	char const *map_path,
	struct holo_file_range *ranges,
	int range_count)
{
	FILE *fp;
	uint8_t hdr[2048];
	uint32_t head_magic, map_ver;
	long fsize = 0;
	uint32_t max_end = 0;
	int i;
	int valid_ranges = 0;

	for (i = 0; i < range_count; ++i)
	{
		ranges[i].buf = NULL;
		ranges[i].ok = 0;
		if (ranges[i].offset >= 2048u && ranges[i].size > 0u && ranges[i].size <= 16u * 1024u * 1024u)
		{
			uint32_t end_off = ranges[i].offset + ranges[i].size;
			if (end_off > max_end)
				max_end = end_off;
			valid_ranges++;
		}
	}
	if (valid_ranges == 0)
		return 0;

	fp = platform_fopen_host(map_path, "rb");
	if (!fp)
		return 0;
	fseek(fp, 0, SEEK_END);
	fsize = ftell(fp);
	fseek(fp, 0, SEEK_SET);
	if (fread(hdr, 1, sizeof(hdr), fp) != sizeof(hdr))
	{
		fclose(fp);
		return 0;
	}
	head_magic = holo_u32(hdr + 0x00);
	map_ver = holo_u32(hdr + 0x04);
	if (head_magic != 0x68656164u || map_ver != 5u)
	{
		fclose(fp);
		return 0;
	}

	for (i = 0; i < range_count; ++i)
	{
		if (ranges[i].offset >= 2048u && ranges[i].size > 0u && ranges[i].size <= 16u * 1024u * 1024u)
			ranges[i].buf = (uint8_t *)malloc(ranges[i].size);
	}

	if ((unsigned long)fsize >= (unsigned long)max_end)
	{
		for (i = 0; i < range_count; ++i)
		{
			if (!ranges[i].buf)
				continue;
			if (fseek(fp, (long)ranges[i].offset, SEEK_SET) == 0 &&
				fread(ranges[i].buf, 1, ranges[i].size, fp) == ranges[i].size)
			{
				ranges[i].ok = 1;
			}
			else
			{
				free(ranges[i].buf);
				ranges[i].buf = NULL;
			}
		}
	}
	else
	{
		z_stream strm;
		uint8_t in_buf[32768];
		uint8_t out_buf[32768];
		unsigned long decomp_cursor = 2048u;
		int zok = 1, zret = Z_OK;

		memset(&strm, 0, sizeof(strm));
		if (inflateInit(&strm) != Z_OK)
		{
			for (i = 0; i < range_count; ++i)
			{
				free(ranges[i].buf);
				ranges[i].buf = NULL;
			}
			fclose(fp);
			return 0;
		}

		while (zok && zret != Z_STREAM_END && decomp_cursor < (unsigned long)max_end)
		{
			size_t rd = fread(in_buf, 1, sizeof(in_buf), fp);
			if (rd == 0)
			{
				zok = 0;
				break;
			}
			strm.avail_in = (uInt)rd;
			strm.next_in = in_buf;
			do
			{
				size_t have;
				unsigned long seg_start, seg_end;
				strm.avail_out = (uInt)sizeof(out_buf);
				strm.next_out = out_buf;
				zret = inflate(&strm, Z_NO_FLUSH);
				if (zret == Z_NEED_DICT || zret == Z_DATA_ERROR || zret == Z_MEM_ERROR)
				{
					zok = 0;
					break;
				}
				have = sizeof(out_buf) - (size_t)strm.avail_out;
				if (have > 0)
				{
					seg_start = decomp_cursor;
					seg_end = decomp_cursor + (unsigned long)have;
					for (i = 0; i < range_count; ++i)
					{
						unsigned long r_start, r_end;
						if (!ranges[i].buf)
							continue;
						r_start = (unsigned long)ranges[i].offset;
						r_end = r_start + (unsigned long)ranges[i].size;
						if (seg_end > r_start && seg_start < r_end)
						{
							unsigned long copy_from = seg_start < r_start ? r_start : seg_start;
							unsigned long copy_to = seg_end > r_end ? r_end : seg_end;
							memcpy(ranges[i].buf + (copy_from - r_start),
								out_buf + (copy_from - seg_start),
								(size_t)(copy_to - copy_from));
						}
					}
					decomp_cursor = seg_end;
				}
			} while (zok && zret != Z_STREAM_END && strm.avail_out == 0 && decomp_cursor < (unsigned long)max_end);
		}
		inflateEnd(&strm);

		for (i = 0; i < range_count; ++i)
		{
			if (!ranges[i].buf)
				continue;
			if (zok && decomp_cursor >= (unsigned long)(ranges[i].offset + ranges[i].size))
			{
				ranges[i].ok = 1;
			}
			else
			{
				free(ranges[i].buf);
				ranges[i].buf = NULL;
			}
		}
	}

	fclose(fp);
	return 1;
}

static void holo_dxt1_sample_rgb(
	uint8_t const *dxt,
	int w,
	int h,
	float u,
	float v,
	unsigned char *out_r,
	unsigned char *out_g,
	unsigned char *out_b)
{
	float wf = u - floorf(u);
	float vf = v - floorf(v);
	int px, py, bx, by, bw;
	uint32_t blk_off;
	uint16_t c0, c1;
	uint32_t bits;
	int idx;
	unsigned int r0, g0, b0, r1, g1, b1;
	unsigned int rr = 0, gg = 0, bb = 0;

	if (wf < 0.0f) wf += 1.0f;
	if (vf < 0.0f) vf += 1.0f;
	px = (int)(wf * (float)w);
	py = (int)(vf * (float)h);
	if (px < 0) px = 0;
	if (px >= w) px = w - 1;
	if (py < 0) py = 0;
	if (py >= h) py = h - 1;

	bw = w >> 2;
	bx = px >> 2;
	by = py >> 2;
	blk_off = (uint32_t)(by * bw + bx) * 8u;

	c0 = holo_u16(dxt + blk_off + 0u);
	c1 = holo_u16(dxt + blk_off + 2u);
	bits = holo_u32(dxt + blk_off + 4u);

	r0 = ((c0 >> 11) & 31u) * 255u / 31u;
	g0 = ((c0 >> 5) & 63u) * 255u / 63u;
	b0 = (c0 & 31u) * 255u / 31u;
	r1 = ((c1 >> 11) & 31u) * 255u / 31u;
	g1 = ((c1 >> 5) & 63u) * 255u / 63u;
	b1 = (c1 & 31u) * 255u / 31u;

	idx = (int)((bits >> (((py & 3) * 4 + (px & 3)) * 2)) & 3u);
	if (idx == 0)
	{
		rr = r0; gg = g0; bb = b0;
	}
	else if (idx == 1)
	{
		rr = r1; gg = g1; bb = b1;
	}
	else if (c0 > c1)
	{
		if (idx == 2)
		{
			rr = (2u * r0 + r1) / 3u;
			gg = (2u * g0 + g1) / 3u;
			bb = (2u * b0 + b1) / 3u;
		}
		else
		{
			rr = (r0 + 2u * r1) / 3u;
			gg = (g0 + 2u * g1) / 3u;
			bb = (b0 + 2u * b1) / 3u;
		}
	}
	else
	{
		if (idx == 2)
		{
			rr = (r0 + r1) / 2u;
			gg = (g0 + g1) / 2u;
			bb = (b0 + b1) / 2u;
		}
		else
		{
			rr = 0u; gg = 0u; bb = 0u;
		}
	}

	*out_r = (unsigned char)rr;
	*out_g = (unsigned char)gg;
	*out_b = (unsigned char)bb;
}

static int holo_push_ring_tri(
	struct holo_ring_tri **arr,
	long *count,
	long *cap,
	float const *va, float const *vb, float const *vc,
	float ua, float va_uv, float ub, float vb_uv, float uc, float vc_uv,
	int part_kind)
{
	float abx, aby, abz, acx, acy, acz, cx, cy, cz, area;
	struct holo_ring_tri *tri;

	if (!holo_isfinite(va[0]) || !holo_isfinite(va[1]) || !holo_isfinite(va[2]) ||
		!holo_isfinite(vb[0]) || !holo_isfinite(vb[1]) || !holo_isfinite(vb[2]) ||
		!holo_isfinite(vc[0]) || !holo_isfinite(vc[1]) || !holo_isfinite(vc[2]))
		return 1;

	abx = vb[0] - va[0]; aby = vb[1] - va[1]; abz = vb[2] - va[2];
	acx = vc[0] - va[0]; acy = vc[1] - va[1]; acz = vc[2] - va[2];
	cx = aby * acz - abz * acy;
	cy = abz * acx - abx * acz;
	cz = abx * acy - aby * acx;
	area = 0.5f * sqrtf(cx * cx + cy * cy + cz * cz);
	if (area <= 1e-6f || !holo_isfinite(area))
		return 1;

	if (*count >= *cap)
	{
		long new_cap = (*cap > 0) ? (*cap * 2) : 2048;
		struct holo_ring_tri *grown = (struct holo_ring_tri *)realloc(
			*arr, (size_t)new_cap * sizeof(struct holo_ring_tri));
		if (!grown)
			return 0;
		*arr = grown;
		*cap = new_cap;
	}

	tri = &(*arr)[(*count)++];
	tri->ax = va[0]; tri->ay = va[1]; tri->az = va[2];
	tri->bx = vb[0]; tri->by = vb[1]; tri->bz = vb[2];
	tri->cx = vc[0]; tri->cy = vc[1]; tri->cz = vc[2];
	tri->ua = ua; tri->va = va_uv;
	tri->ub = ub; tri->vb = vb_uv;
	tri->uc = uc; tri->vc = vc_uv;
	tri->area = area;
	tri->part_kind = part_kind;
	return 1;
}

static int holo_read_bitm_dxt1_desc(
	uint8_t const *tag_buf,
	uint32_t tag_sz,
	uint32_t tag_va_base,
	uint32_t data_rel,
	int *out_w,
	int *out_h,
	uint32_t *out_off,
	uint32_t *out_sz)
{
	uint32_t bmp_cnt, bmp_ptr, bmp_rel;
	uint16_t w, h, fmt;
	uint32_t pix_off, mip_sz;

	if (data_rel + 0x6Cu > tag_sz)
		return 0;
	bmp_cnt = holo_u32(tag_buf + data_rel + 0x60u);
	bmp_ptr = holo_u32(tag_buf + data_rel + 0x64u);
	if (bmp_cnt == 0u || bmp_ptr < tag_va_base)
		return 0;
	bmp_rel = bmp_ptr - tag_va_base;
	if (bmp_rel + 48u > tag_sz)
		return 0;

	w = holo_u16(tag_buf + bmp_rel + 0x04u);
	h = holo_u16(tag_buf + bmp_rel + 0x06u);
	fmt = holo_u16(tag_buf + bmp_rel + 0x0Cu);
	pix_off = holo_u32(tag_buf + bmp_rel + 0x18u);
	if (fmt != 14u /* DXT1 */ || w < 16u || w > 4096u || h < 16u || h > 4096u || pix_off < 2048u)
		return 0;

	mip_sz = ((uint32_t)w * (uint32_t)h) / 2u;
	if (mip_sz == 0u || mip_sz > 16u * 1024u * 1024u)
		return 0;

	*out_w = (int)w;
	*out_h = (int)h;
	*out_off = pix_off;
	*out_sz = mip_sz;
	return 1;
}

static struct loading_hologram_particle *holo_extract_halo_ring_from_a10(
	char const *a10_path,
	long *out_count)
{
	uint8_t *tag_buf = NULL;
	uint32_t tag_off = 0, tag_sz = 0;
	uint32_t tag_idx_ptr, tag_count, tags_off, i;
	uint32_t mode_rel = 0;
	uint32_t bitm_inner_rel = 0, bitm_outer_rel = 0, bitm_outer_multi_rel = 0;
	struct holo_file_range bmp_ranges[3];
	int inner_w = 0, inner_h = 0, outer_w = 0, outer_h = 0, multi_w = 0, multi_h = 0;
	uint32_t geo_cnt, geo_ptr, go_rel, p_cnt, p_ptr, po_base, pi;
	float uv_scale_u = 1.0f, uv_scale_v = 1.0f;
	struct holo_ring_tri *rtris = NULL;
	long rtri_count = 0, rtri_cap = 0;
	long inner_tris = 0, outer_tris = 0;
	struct loading_hologram_particle *particles = NULL;
	long dots_written = 0;
	float min_x = 1e9f, max_x = -1e9f, min_y = 1e9f, max_y = -1e9f, min_z = 1e9f, max_z = -1e9f;

	*out_count = 0;
	memset(bmp_ranges, 0, sizeof(bmp_ranges));
	if (!holo_read_tag_section_from_xbox_map(a10_path, &tag_buf, &tag_off, &tag_sz))
		return NULL;

	tag_idx_ptr = holo_u32(tag_buf + 0x00);
	tag_count = holo_u32(tag_buf + 0x0C);
	tags_off = 0x24u;

	if (tag_idx_ptr < (tag_off + 0x24u) || tag_count == 0 || tag_count > 16384u || tags_off + tag_count * 32u > tag_sz)
	{
		free(tag_buf);
		return NULL;
	}

	{
		uint32_t tag_va_base = tag_idx_ptr - 0x24u;
		for (i = 0; i < tag_count; ++i)
		{
			uint32_t o = tags_off + i * 32u;
			uint32_t grp = holo_u32(tag_buf + o + 0x00);
			uint32_t name_ptr = holo_u32(tag_buf + o + 0x10);
			uint32_t data_ptr = holo_u32(tag_buf + o + 0x14);
			if (name_ptr >= tag_va_base && data_ptr >= tag_va_base)
			{
				uint32_t nrel = name_ptr - tag_va_base;
				uint32_t drel = data_ptr - tag_va_base;

				if (grp == 0x6D6F6465u /* 'mode' */ && nrel < tag_sz && drel + 0xE0u <= tag_sz)
				{
					char const *tname = (char const *)(tag_buf + nrel);
					if (strcmp(tname, "scenery\\halo\\halo") == 0)
						mode_rel = drel;
				}
				else if (grp == 0x6269746Du /* 'bitm' */ && nrel < tag_sz && drel + 0x6Cu <= tag_sz)
				{
					char const *tname = (char const *)(tag_buf + nrel);
					if (strcmp(tname, "scenery\\halo\\bitmaps\\halo inner ring") == 0)
						bitm_inner_rel = drel;
					else if (strcmp(tname, "scenery\\halo\\bitmaps\\halo outer ring") == 0)
						bitm_outer_rel = drel;
					else if (strcmp(tname, "scenery\\halo\\bitmaps\\halo outer ring multi") == 0)
						bitm_outer_multi_rel = drel;
				}
			}
		}

		if (!mode_rel)
		{
			free(tag_buf);
			return NULL;
		}

		if (bitm_inner_rel)
			holo_read_bitm_dxt1_desc(tag_buf, tag_sz, tag_va_base, bitm_inner_rel,
				&inner_w, &inner_h, &bmp_ranges[0].offset, &bmp_ranges[0].size);
		if (bitm_outer_rel)
			holo_read_bitm_dxt1_desc(tag_buf, tag_sz, tag_va_base, bitm_outer_rel,
				&outer_w, &outer_h, &bmp_ranges[1].offset, &bmp_ranges[1].size);
		if (bitm_outer_multi_rel)
			holo_read_bitm_dxt1_desc(tag_buf, tag_sz, tag_va_base, bitm_outer_multi_rel,
				&multi_w, &multi_h, &bmp_ranges[2].offset, &bmp_ranges[2].size);

		uv_scale_u = *(float const *)(tag_buf + mode_rel + 0x30u);
		uv_scale_v = *(float const *)(tag_buf + mode_rel + 0x34u);
		if (!holo_isfinite(uv_scale_u) || uv_scale_u < 0.001f) uv_scale_u = 1.0f;
		if (!holo_isfinite(uv_scale_v) || uv_scale_v < 0.001f) uv_scale_v = 1.0f;

		geo_cnt = holo_u32(tag_buf + mode_rel + 0xD0u);
		geo_ptr = holo_u32(tag_buf + mode_rel + 0xD4u);
		if (geo_cnt == 0 || geo_ptr < tag_va_base)
		{
			free(tag_buf);
			return NULL;
		}
		go_rel = geo_ptr - tag_va_base;
		if (go_rel + 48u > tag_sz)
		{
			free(tag_buf);
			return NULL;
		}

		p_cnt = holo_u32(tag_buf + go_rel + 0x24u);
		p_ptr = holo_u32(tag_buf + go_rel + 0x28u);
		if (p_cnt == 0 || p_cnt > 32u || p_ptr < tag_va_base)
		{
			free(tag_buf);
			return NULL;
		}
		po_base = p_ptr - tag_va_base;
		if (po_base + p_cnt * 104u > tag_sz)
		{
			free(tag_buf);
			return NULL;
		}

		for (pi = 0; pi < p_cnt; ++pi)
		{
			uint32_t po = po_base + pi * 104u;
			int16_t sh_idx = *(int16_t const *)(tag_buf + po + 0x04u);
			uint32_t tri_cnt = holo_u32(tag_buf + po + 0x48u);
			uint32_t tri_base = holo_u32(tag_buf + po + 0x4Cu);
			uint32_t v_cnt = holo_u32(tag_buf + po + 0x58u);
			uint32_t v_hw = holo_u32(tag_buf + po + 0x64u);
			uint32_t v_hw_rel, t_rel, d3d_data, v_rel, k;
			int part_kind;

			/* shader[0] = inner ring biosphere, shader[1] = outer armor hull, shader[2] = shadow overlay (skip). */
			if (sh_idx == 2)
				continue;
			part_kind = (sh_idx == 1) ? 1 : 0;

			if (v_cnt < 3u || tri_cnt == 0u || v_hw < tag_va_base || tri_base < tag_va_base)
				continue;
			v_hw_rel = v_hw - tag_va_base;
			t_rel = tri_base - tag_va_base;
			if (v_hw_rel + 12u > tag_sz)
				continue;
			d3d_data = holo_u32(tag_buf + v_hw_rel + 4u);
			if (d3d_data < tag_va_base)
				continue;
			v_rel = d3d_data - tag_va_base;
			if (v_rel + v_cnt * 32u > tag_sz)
				continue;
			if (t_rel + (tri_cnt + 2u) * 2u > tag_sz)
				continue;

			for (k = 0; k < tri_cnt; ++k)
			{
				uint16_t a = holo_u16(tag_buf + t_rel + k * 2u);
				uint16_t b = holo_u16(tag_buf + t_rel + (k + 1u) * 2u);
				uint16_t c = holo_u16(tag_buf + t_rel + (k + 2u) * 2u);
				uint8_t const *bytes_a, *bytes_b, *bytes_c;
				float const *va, *vb, *vc;
				int16_t const *ta, *tb, *tc;
				float ua, va_uv, ub, vb_uv, uc, vc_uv;
				int pushed;

				if (a >= v_cnt || b >= v_cnt || c >= v_cnt)
					continue;
				if (a == b || b == c || a == c)
					continue;

				bytes_a = tag_buf + v_rel + (uint32_t)a * 32u;
				bytes_b = tag_buf + v_rel + (uint32_t)b * 32u;
				bytes_c = tag_buf + v_rel + (uint32_t)c * 32u;
				va = (float const *)bytes_a;
				vb = (float const *)bytes_b;
				vc = (float const *)bytes_c;
				ta = (int16_t const *)(bytes_a + 24u);
				tb = (int16_t const *)(bytes_b + 24u);
				tc = (int16_t const *)(bytes_c + 24u);
				ua = ((float)ta[0] / 32767.0f) * uv_scale_u;
				va_uv = ((float)ta[1] / 32767.0f) * uv_scale_v;
				ub = ((float)tb[0] / 32767.0f) * uv_scale_u;
				vb_uv = ((float)tb[1] / 32767.0f) * uv_scale_v;
				uc = ((float)tc[0] / 32767.0f) * uv_scale_u;
				vc_uv = ((float)tc[1] / 32767.0f) * uv_scale_v;

				if ((k & 1u) != 0u)
					pushed = holo_push_ring_tri(&rtris, &rtri_count, &rtri_cap, va, vc, vb, ua, va_uv, uc, vc_uv, ub, vb_uv, part_kind);
				else
					pushed = holo_push_ring_tri(&rtris, &rtri_count, &rtri_cap, va, vb, vc, ua, va_uv, ub, vb_uv, uc, vc_uv, part_kind);
				if (pushed)
				{
					if (part_kind == 0) inner_tris++;
					else outer_tris++;
				}
			}
		}
	}

	free(tag_buf);
	if (rtri_count <= 0)
	{
		free(rtris);
		return NULL;
	}

	holo_read_ranges_from_xbox_map(a10_path, bmp_ranges, 3);

	particles = (struct loading_hologram_particle *)calloc(
		(size_t)HOLO_TOTAL_PARTICLE_CAP, sizeof(*particles));
	if (!particles)
	{
		for (i = 0; i < 3u; ++i) free(bmp_ranges[i].buf);
		free(rtris);
		return NULL;
	}

	{
		unsigned int rng = 0x52494E47u;
		int pass;

		for (pass = 0; pass < 2; ++pass)
		{
			long pass_tris = (pass == 0) ? inner_tris : outer_tris;
			long pass_quota;
			struct holo_ring_tri const **ptris;
			double *cdf;
			long n_pass = 0, t_i, d_i;
			double acc = 0.0;

			if (pass_tris <= 0)
				continue;
			if (inner_tris > 0 && outer_tris > 0)
				pass_quota = (pass == 0) ? (long)(HOLO_MAP_PARTICLE_BUDGET * 55L / 100L) : (HOLO_MAP_PARTICLE_BUDGET - dots_written);
			else
				pass_quota = HOLO_MAP_PARTICLE_BUDGET - dots_written;

			ptris = (struct holo_ring_tri const **)malloc((size_t)pass_tris * sizeof(*ptris));
			cdf = (double *)malloc((size_t)pass_tris * sizeof(double));
			if (!ptris || !cdf)
			{
				free(ptris);
				free(cdf);
				continue;
			}

			for (t_i = 0; t_i < rtri_count && n_pass < pass_tris; ++t_i)
			{
				if (rtris[t_i].part_kind == pass)
				{
					acc += (double)rtris[t_i].area;
					ptris[n_pass] = &rtris[t_i];
					cdf[n_pass] = acc;
					n_pass++;
				}
			}

			for (d_i = 0; d_i < pass_quota && dots_written < HOLO_MAP_PARTICLE_BUDGET && n_pass > 0; ++d_i)
			{
				float best_px = 0.0f, best_py = 0.0f, best_pz = 0.0f, best_meta = 0.5f;
				int attempt;
				int max_tries = (pass == 0) ? 3 : 4;

				for (attempt = 0; attempt < max_tries; ++attempt)
				{
					double pick = (double)holo_rng_01(&rng) * acc;
					long tri_i = holo_sample_triangle_cdf(cdf, n_pass, pick);
					struct holo_ring_tri const *tr = ptris[tri_i];
					float r1 = sqrtf(holo_rng_01(&rng));
					float r2 = holo_rng_01(&rng);
					float w0 = 1.0f - r1;
					float w1 = r1 * (1.0f - r2);
					float w2 = r1 * r2;
					float px = w0 * tr->ax + w1 * tr->bx + w2 * tr->cx;
					float py = w0 * tr->ay + w1 * tr->by + w2 * tr->cy;
					float pz = w0 * tr->az + w1 * tr->bz + w2 * tr->cz;
					float uu = w0 * tr->ua + w1 * tr->ub + w2 * tr->uc;
					float vv = w0 * tr->va + w1 * tr->vb + w2 * tr->vc;
					float r_xz = sqrtf(px * px + pz * pz);
					float rx = (r_xz > 1e-4f) ? (px / r_xz) : 1.0f;
					float rz = (r_xz > 1e-4f) ? (pz / r_xz) : 0.0f;
					int accepted = 1;

					if (pass == 0)
					{
						float lum = 0.42f, land_diff = 0.0f;
						float elev = 0.0f;
						int is_land = 0;
						if (bmp_ranges[0].ok && inner_w > 0 && inner_h > 0)
						{
							unsigned char cr = 0, cg = 0, cb = 0;
							holo_dxt1_sample_rgb(bmp_ranges[0].buf, inner_w, inner_h, uu, vv, &cr, &cg, &cb);
							lum = (0.299f * (float)cr + 0.587f * (float)cg + 0.114f * (float)cb) / 255.0f;
							land_diff = ((float)cr + (float)cg - 2.0f * (float)cb) / 255.0f;
							is_land = (land_diff > 0.04f || lum > 0.56f) ? 1 : 0;
						}
						else
						{
							float wave = sinf(uu * 6.283f * 3.0f) * cosf(vv * 3.14159f * 2.0f) + 0.5f * sinf(uu * 19.0f + vv * 9.0f);
							is_land = (wave > 0.12f) ? 1 : 0;
							lum = 0.35f + 0.35f * wave;
							land_diff = wave * 0.25f;
						}

						if (fabsf(py) > 0.54f)
						{
							/* Ring containment wall edges */
							px -= rx * 0.08f;
							pz -= rz * 0.08f;
							best_meta = 0.78f;
						}
						else if (is_land)
						{
							float ridge = 0.5f + 0.5f * fabsf(sinf(uu * 37.0f + vv * 19.0f) * cosf(uu * 23.0f - vv * 31.0f));
							elev = land_diff * 1.45f + (lum - 0.35f) * 0.55f + ridge * 0.32f;
							if (elev < 0.08f) elev = 0.08f;
							if (elev > 1.0f) elev = 1.0f;
							/* Inner ring mountains rise radially INWARD toward the ring center */
							px -= rx * (0.06f + elev * 0.46f);
							pz -= rz * (0.06f + elev * 0.46f);
							best_meta = 0.48f + elev * 0.52f;
						}
						else
						{
							/* Smooth ocean waters with slight coastline density preference */
							best_meta = 0.05f + lum * 0.22f;
							if (best_meta > 0.27f) best_meta = 0.27f;
							if (holo_rng_01(&rng) > 0.42f && attempt + 1 < max_tries)
								accepted = 0;
						}
					}
					else
					{
						float pat = 0.45f;
						if (bmp_ranges[1].ok && outer_w > 0 && outer_h > 0)
						{
							unsigned char r0 = 0, g0 = 0, b0 = 0, rx1 = 0, gx1 = 0, bx1 = 0, ry1 = 0, gy1 = 0, by1 = 0;
							float l0, lx, ly, grad, mul_boost = 0.0f;
							holo_dxt1_sample_rgb(bmp_ranges[1].buf, outer_w, outer_h, uu, vv, &r0, &g0, &b0);
							holo_dxt1_sample_rgb(bmp_ranges[1].buf, outer_w, outer_h, uu + 2.0f / (float)outer_w, vv, &rx1, &gx1, &bx1);
							holo_dxt1_sample_rgb(bmp_ranges[1].buf, outer_w, outer_h, uu, vv + 2.0f / (float)outer_h, &ry1, &gy1, &by1);
							l0 = (0.299f * (float)r0 + 0.587f * (float)g0 + 0.114f * (float)b0) / 255.0f;
							lx = (0.299f * (float)rx1 + 0.587f * (float)gx1 + 0.114f * (float)bx1) / 255.0f;
							ly = (0.299f * (float)ry1 + 0.587f * (float)gy1 + 0.114f * (float)by1) / 255.0f;
							grad = fabsf(lx - l0) + fabsf(ly - l0);
							if (bmp_ranges[2].ok && multi_w > 0 && multi_h > 0)
							{
								unsigned char mr = 0, mg = 0, mb = 0;
								holo_dxt1_sample_rgb(bmp_ranges[2].buf, multi_w, multi_h, uu, vv, &mr, &mg, &mb);
								mul_boost = ((float)mr / 255.0f) * 0.40f;
							}
							pat = l0 * 1.45f + grad * 2.20f + mul_boost;
							if (pat > 1.0f) pat = 1.0f;
						}
						if (holo_rng_01(&rng) > (0.20f + 0.80f * pat) && attempt + 1 < max_tries)
							accepted = 0;
						px += rx * (0.02f + pat * 0.14f);
						pz += rz * (0.02f + pat * 0.14f);
						best_meta = 0.24f + pat * 0.68f;
					}

					best_px = px;
					best_py = py;
					best_pz = pz;
					if (accepted)
						break;
				}

				particles[dots_written].target_x = best_px;
				particles[dots_written].target_y = best_py;
				particles[dots_written].target_z = best_pz;
				particles[dots_written].meta = best_meta;
				if (best_px < min_x) min_x = best_px;
				if (best_px > max_x) max_x = best_px;
				if (best_py < min_y) min_y = best_py;
				if (best_py > max_y) max_y = best_py;
				if (best_pz < min_z) min_z = best_pz;
				if (best_pz > max_z) max_z = best_pz;
				dots_written++;
			}

			free(ptris);
			free(cdf);
		}
	}

	for (i = 0; i < 3u; ++i)
		free(bmp_ranges[i].buf);
	free(rtris);

	if (dots_written < 64)
	{
		free(particles);
		return NULL;
	}

	{
		float cx = 0.5f * (min_x + max_x);
		float cy = 0.5f * (min_y + max_y);
		float cz = 0.5f * (min_z + max_z);
		float span_x = 0.5f * (max_x - min_x);
		float span_y = 0.5f * (max_y - min_y);
		float span_z = 0.5f * (max_z - min_z);
		float max_span = span_x;
		float scale;
		float c_tilt = 0.92718f;
		float s_tilt = 0.37461f;
		long j;

		if (span_y > max_span) max_span = span_y;
		if (span_z > max_span) max_span = span_z;
		if (max_span < 1e-4f) max_span = 1.0f;
		scale = HOLO_RING_RADIUS / max_span;

		for (j = 0; j < dots_written; ++j)
		{
			float tx = (particles[j].target_x - cx) * scale;
			float ty = (particles[j].target_y - cy) * scale;
			float tz = (particles[j].target_z - cz) * scale;
			float ny = ty * c_tilt - tz * s_tilt;
			float nz = ty * s_tilt + tz * c_tilt;
			particles[j].target_x = tx;
			particles[j].target_y = ny;
			particles[j].target_z = nz;
		}
	}

	holo_populate_scatter_and_dust(particles, dots_written, HOLO_RING_RADIUS, 1, 1, 0, out_count);
	holo_cache_save("halo_ring", particles, *out_count, HOLO_RING_RADIUS, 1);
	platform_log("hologram: built v3 Halo Ring from a10.map (inner_bmp=%dx%d outer_bmp=%dx%d dots=%ld)",
		inner_w, inner_h, outer_w, outer_h, dots_written);
	return particles;
}

static struct loading_hologram_particle *holo_build_procedural_halo_ring(long *out_count)
{
	struct loading_hologram_particle *particles;
	unsigned int rng = 0x48414C4Fu;
	long i;
	float c_tilt = 0.92718f;
	float s_tilt = 0.37461f;

	particles = (struct loading_hologram_particle *)calloc(
		(size_t)HOLO_TOTAL_PARTICLE_CAP, sizeof(*particles));
	if (!particles)
	{
		*out_count = 0;
		return NULL;
	}

	for (i = 0; i < HOLO_MAP_PARTICLE_BUDGET; ++i)
	{
		float theta = ((float)i / (float)HOLO_MAP_PARTICLE_BUDGET) * 6.2831853f + (holo_rng_01(&rng) - 0.5f) * 0.008f;
		float across = holo_rng_01(&rng) - 0.5f;
		int is_outer = (i % 9) < 4;
		float R = HOLO_RING_RADIUS;
		float meta;

		if (!is_outer)
		{
			/* Inner biosphere: Earth-like continents & inward 3D mountain ridges + flat ocean waters */
			float continent = sinf(theta * 5.0f + across * 3.8f) * 0.55f +
				cosf(theta * 11.0f - across * 5.2f) * 0.30f +
				sinf(theta * 23.0f + across * 9.0f) * 0.15f;
			if (fabsf(across) > 0.44f)
			{
				R -= HOLO_RING_RADIUS * 0.008f;
				meta = 0.78f;
			}
			else if (continent > 0.05f)
			{
				float elev = (continent - 0.05f) * 1.15f + 0.25f * fabsf(sinf(theta * 37.0f + across * 21.0f));
				if (elev > 1.0f) elev = 1.0f;
				R -= HOLO_RING_RADIUS * (0.006f + elev * 0.026f);
				meta = 0.48f + elev * 0.52f;
			}
			else
			{
				meta = 0.08f + (continent + 1.0f) * 0.09f;
			}
		}
		else
		{
			/* Outer hull: procedural Forerunner armor panel ribs and raised buttresses */
			float cell_u = fabsf(sinf(theta * 48.0f));
			float cell_v = fabsf(cosf(across * 16.0f));
			float pat = (cell_u > 0.82f || cell_v > 0.78f) ? 0.90f : (0.28f + 0.45f * cell_u * cell_v);
			R += HOLO_RING_RADIUS * (0.008f + pat * 0.012f);
			meta = 0.25f + pat * 0.65f;
		}

		{
			float tx = cosf(theta) * R;
			float ty = across * (HOLO_RING_RADIUS * 0.068f);
			float tz = sinf(theta) * R;
			float ny = ty * c_tilt - tz * s_tilt;
			float nz = ty * s_tilt + tz * c_tilt;

			particles[i].target_x = tx;
			particles[i].target_y = ny;
			particles[i].target_z = nz;
			particles[i].meta = meta;
		}
	}

	holo_populate_scatter_and_dust(particles, HOLO_MAP_PARTICLE_BUDGET, HOLO_RING_RADIUS, 1, 1, 0, out_count);
	return particles;
}

static struct loading_hologram_particle *holo_get_or_build_ring_cloud(long *out_count)
{
	struct loading_hologram_particle *cloud;
	float cached_r = HOLO_RING_RADIUS;
	char const *root = platform_data_root();
	char const *maps_cfg = config_string("game.maps.path");
	char cand[512];
	int i;

	cloud = holo_cache_load("halo_ring", 1, &cached_r, out_count, NULL);
	if (cloud && *out_count > 0)
		return cloud;

	for (i = 0; i < 4; ++i)
	{
		cand[0] = '\0';
		if (i == 0 && root && root[0])
			snprintf(cand, sizeof(cand), "%s/Faber_data/cached_tags/xbox_cache/a10.map", root);
		else if (i == 1 && maps_cfg && maps_cfg[0])
			snprintf(cand, sizeof(cand), "%s/a10.map", maps_cfg);
		else if (i == 2 && root && root[0])
			snprintf(cand, sizeof(cand), "%s/maps/a10.map", root);
		else if (i == 3)
			snprintf(cand, sizeof(cand), "maps/a10.map");

		if (cand[0])
		{
			cloud = holo_extract_halo_ring_from_a10(cand, out_count);
			if (cloud && *out_count > 0)
				return cloud;
		}
	}

	return holo_build_procedural_halo_ring(out_count);
}

/* ---------- Mode 1: Unified 4-Second Combined Map Load */

void loading_hologram_load_begin(char const *map_name)
{
	char key[128];
	char title[160];
	struct loading_hologram_particle *cloud = NULL;
	long count = 0;
	int bsp_count = 1;
	float radius = HOLO_CLOUD_RADIUS;
	int cam_mode = LOADING_HOLO_CAM_BSP;
	int started_ring = 0;

	if (!holo_enabled_in_config() || !map_name || !*map_name)
		return;
	if (holo_is_ui_map(map_name))
		return;

	/* Idempotent if already running for the current load. */
	if (s_holo_ctl.mode == HOLO_MODE_LOAD && loading_hologram_gl_is_ready())
		return;

	holo_format_map_display_name(map_name, title, sizeof(title));
	holo_extract_clean_map_key(map_name, key, sizeof(key));

	/* Seamless handoff if Download Mode was just active (preserve continuous GL clock & spin). */
	if (s_holo_ctl.mode == HOLO_MODE_DOWNLOAD && loading_hologram_gl_is_ready())
	{
		s_holo_ctl.mode = HOLO_MODE_LOAD;
		s_holo_ctl.phase_start_ms = GetTickCount();
		s_holo_ctl.last_swap_ms = s_holo_ctl.phase_start_ms;
		s_holo_ctl.dl_grace_until_ms = 0;
		s_holo_ctl.real_progress = 0.05f;
		s_holo_ctl.shown_progress = 0.05f;
		s_holo_ctl.started_on_ring = 1;
		s_holo_ctl.did_morph_from_ring = 0;
		s_holo_ctl.bsp_count = 1;
		strncpy(s_holo_ctl.map_name, map_name, sizeof(s_holo_ctl.map_name) - 1);
		s_holo_ctl.map_name[sizeof(s_holo_ctl.map_name) - 1] = '\0';
		strncpy(s_holo_ctl.bottom_label, title, sizeof(s_holo_ctl.bottom_label) - 1);
		s_holo_ctl.bottom_label[sizeof(s_holo_ctl.bottom_label) - 1] = '\0';
		s_holo_ctl.top_status[0] = '\0';
		loading_hologram_gl_set_labels(s_holo_ctl.bottom_label, NULL);
		return;
	}

	cloud = holo_cache_load(key, 0, &radius, &count, &bsp_count);
	if (!cloud || count <= 0)
	{
		free(cloud);
		cloud = holo_get_or_build_ring_cloud(&count);
		radius = HOLO_RING_RADIUS;
		cam_mode = LOADING_HOLO_CAM_RING_CLOSEUP;
		started_ring = 1;
		bsp_count = 1;
	}
	if (!cloud || count <= 0)
	{
		free(cloud);
		return;
	}

	memset(&s_holo_ctl, 0, sizeof(s_holo_ctl));
	if (!loading_hologram_gl_begin(cloud, count, radius, cam_mode, title, NULL))
	{
		free(cloud);
		return;
	}
	free(cloud);
	loading_hologram_gl_set_bsp_count(bsp_count);

	s_holo_ctl.mode = HOLO_MODE_LOAD;
	s_holo_ctl.render_start_ms = GetTickCount();
	s_holo_ctl.phase_start_ms = s_holo_ctl.render_start_ms;
	s_holo_ctl.last_swap_ms = s_holo_ctl.render_start_ms;
	s_holo_ctl.real_progress = 0.02f;
	s_holo_ctl.shown_progress = 0.02f;
	s_holo_ctl.started_on_ring = started_ring;
	s_holo_ctl.did_morph_from_ring = 0;
	s_holo_ctl.bsp_count = bsp_count;
	strncpy(s_holo_ctl.map_name, map_name, sizeof(s_holo_ctl.map_name) - 1);
	strncpy(s_holo_ctl.bottom_label, title, sizeof(s_holo_ctl.bottom_label) - 1);

	/* Present frame 0 immediately so the legacy load screen never flashes in. */
	loading_hologram_gl_render(0.0f, 4.0f, 0.02f, started_ring ? 1 : 0, 1.0f);
	platform_video_swap();
}

void loading_hologram_load_pulse(float real_progress, char const *status_text)
{
	DWORD now_ms;
	float render_elapsed_sec, phase_elapsed_sec;
	long target_sec;
	float floor_prog, shown;

	if (s_holo_ctl.mode != HOLO_MODE_LOAD || !loading_hologram_gl_is_ready())
		return;

	if (real_progress > s_holo_ctl.real_progress)
		s_holo_ctl.real_progress = real_progress;
	if (s_holo_ctl.real_progress > 0.92f)
		s_holo_ctl.real_progress = 0.92f;

	if (status_text && status_text[0])
	{
		char upper[256];
		size_t i;
		for (i = 0; status_text[i] && i + 1 < sizeof(upper); ++i)
			upper[i] = (char)toupper((unsigned char)status_text[i]);
		upper[i] = '\0';
		strncpy(s_holo_ctl.top_status, upper, sizeof(s_holo_ctl.top_status) - 1);
		s_holo_ctl.top_status[sizeof(s_holo_ctl.top_status) - 1] = '\0';
		loading_hologram_gl_set_labels(s_holo_ctl.bottom_label, s_holo_ctl.top_status);
	}

	now_ms = GetTickCount();
	if ((now_ms - s_holo_ctl.last_swap_ms) < 16u)
		return;
	s_holo_ctl.last_swap_ms = now_ms;

	platform_pump_events();
	sound_idle();

	target_sec = config_integer("display.hologram_loading_seconds");
	if (target_sec < 1) target_sec = 4;
	if (target_sec > 30) target_sec = 30;

	render_elapsed_sec = (float)(now_ms - s_holo_ctl.render_start_ms) * 0.001f;
	phase_elapsed_sec = (float)(now_ms - s_holo_ctl.phase_start_ms) * 0.001f;
	floor_prog = phase_elapsed_sec / (float)target_sec;
	if (floor_prog > 0.92f) floor_prog = 0.92f;
	shown = s_holo_ctl.real_progress < floor_prog ? s_holo_ctl.real_progress : floor_prog;
	if (shown < s_holo_ctl.shown_progress) shown = s_holo_ctl.shown_progress;
	s_holo_ctl.shown_progress = shown;

	loading_hologram_gl_render(render_elapsed_sec, (float)target_sec, shown, s_holo_ctl.started_on_ring ? 1 : 0, 1.0f);
	platform_video_swap();
}

void loading_hologram_load_finish(char const *map_name)
{
	char key[128];
	char title[160];
	struct loading_hologram_particle *cloud = NULL;
	long count = 0;
	int bsp_count = 1;
	long target_sec;
	DWORD total_ms, now_ms, elapsed_so_far, finish_start_ms, last_network_ms;
	int is_mp_coop;
	int use_continuous = 0;
	float base_elapsed_sec;

	if (!holo_enabled_in_config())
	{
		loading_hologram_load_abort();
		return;
	}
	if (game_time_menu_scene() || holo_is_ui_map(map_name))
	{
		loading_hologram_load_abort();
		return;
	}

	holo_format_map_display_name(map_name, title, sizeof(title));
	holo_extract_clean_map_key(map_name, key, sizeof(key));

	/* Extract accurate multi-BSP cloud from live loaded scenario & save v4 .holo locally. */
	cloud = holo_build_cloud_from_scenario(1, &count, &bsp_count);
	if (cloud && count > 0)
		holo_cache_save(key, cloud, count, HOLO_CLOUD_RADIUS, bsp_count);

	target_sec = config_integer("display.hologram_loading_seconds");
	if (target_sec < 1) target_sec = 4;
	if (target_sec > 30) target_sec = 30;
	total_ms = (DWORD)target_sec * 1000u;

	if (s_holo_ctl.mode != HOLO_MODE_LOAD || !loading_hologram_gl_is_ready())
	{
		/* Fallback if load_begin wasn't hit (e.g., direct path). */
		if (!cloud || count <= 0)
		{
			free(cloud);
			return;
		}
		memset(&s_holo_ctl, 0, sizeof(s_holo_ctl));
		if (!loading_hologram_gl_begin(cloud, count, HOLO_CLOUD_RADIUS, LOADING_HOLO_CAM_BSP, title, NULL))
		{
			free(cloud);
			return;
		}
		s_holo_ctl.bsp_count = bsp_count;
		loading_hologram_gl_set_bsp_count(bsp_count);
		s_holo_ctl.mode = HOLO_MODE_LOAD;
		s_holo_ctl.render_start_ms = GetTickCount();
		s_holo_ctl.phase_start_ms = s_holo_ctl.render_start_ms;
		s_holo_ctl.shown_progress = 0.0f;
	}
	else if (cloud && count > 0)
	{
		float render_now_el = (float)(GetTickCount() - s_holo_ctl.render_start_ms) * 0.001f;
		s_holo_ctl.bsp_count = bsp_count;
		loading_hologram_gl_set_bsp_count(bsp_count);
		if (s_holo_ctl.started_on_ring)
		{
			loading_hologram_gl_morph_to(cloud, count, HOLO_CLOUD_RADIUS, LOADING_HOLO_CAM_BSP, render_now_el, 1.90f);
			s_holo_ctl.started_on_ring = 0;
			s_holo_ctl.did_morph_from_ring = 1;
		}
	}
	free(cloud);

	is_mp_coop = (game_connection() != _game_connection_local) ? 1 : 0;
	loading_hologram_gl_set_labels(title, is_mp_coop ? "[SPACE / ESC] SKIP" : NULL);

	now_ms = GetTickCount();
	elapsed_so_far = now_ms - s_holo_ctl.phase_start_ms;
	if (s_holo_ctl.did_morph_from_ring)
	{
		use_continuous = 1;
		if (total_ms < elapsed_so_far + 2650u)
			total_ms = elapsed_so_far + 2650u;
	}
	else if (elapsed_so_far >= total_ms)
	{
		/* Real loading took longer than 4s floor: glide smoothly to 100% and fade out cleanly. */
		total_ms = elapsed_so_far + 550u;
		use_continuous = 1;
	}
	base_elapsed_sec = (float)total_ms * 0.001f;

	finish_start_ms = now_ms;
	last_network_ms = now_ms;
	platform_log("hologram: showing '%s' (bsps=%d, total floor %.1fs, mp_skip=%d, morphed=%d)",
		title, s_holo_ctl.bsp_count > 1 ? s_holo_ctl.bsp_count : 1, base_elapsed_sec, is_mp_coop, s_holo_ctl.did_morph_from_ring);

	{
		unsigned long frames = 0;
		for (;;)
		{
			DWORD cur_ms = GetTickCount();
			DWORD el_ms = cur_ms - s_holo_ctl.phase_start_ms;
			float render_el_sec = (float)(cur_ms - s_holo_ctl.render_start_ms) * 0.001f;
			float raw_prog = (float)el_ms / (float)total_ms;
			float shown;
			float fade = -1.0f;
			int skip_now = 0;

			if (raw_prog > 1.0f) raw_prog = 1.0f;
			shown = s_holo_ctl.shown_progress + (1.0f - s_holo_ctl.shown_progress) *
				((float)(cur_ms - finish_start_ms) / (float)((total_ms > elapsed_so_far) ? (total_ms - elapsed_so_far) : 1u));
			if (shown < raw_prog) shown = raw_prog;
			if (shown > 1.0f) shown = 1.0f;

			if (use_continuous)
			{
				DWORD rem = (cur_ms < s_holo_ctl.phase_start_ms + total_ms) ? ((s_holo_ctl.phase_start_ms + total_ms) - cur_ms) : 0u;
				fade = (float)rem / 400.0f;
				if (fade > 1.0f) fade = 1.0f;
			}

			platform_pump_events();
			sound_idle();

			if ((cur_ms - last_network_ms) >= 50u)
			{
				mcc_load_network_pulse();
				last_network_ms = cur_ms;
			}

			if (is_mp_coop)
			{
				unsigned int pressed = 0;
				platform_ui_editor_poll_keys(&pressed);
				if (pressed & (PLATFORM_UI_ED_KEY_ESC | PLATFORM_UI_ED_KEY_SPACE | PLATFORM_UI_ED_KEY_ENTER))
					skip_now = 1;
			}

			loading_hologram_gl_render(use_continuous ? render_el_sec : ((float)el_ms * 0.001f),
				base_elapsed_sec, shown, use_continuous, fade);
			platform_video_swap();
			frames++;

			if (skip_now || el_ms >= total_ms)
				break;

			Sleep(1);
		}
		platform_log("hologram: finished '%s' (%lu frames)", title, frames);
	}

	loading_hologram_gl_end();
	memset(&s_holo_ctl, 0, sizeof(s_holo_ctl));
	input_flush();
}

void loading_hologram_load_abort(void)
{
	if (s_holo_ctl.mode == HOLO_MODE_LOAD)
	{
		loading_hologram_gl_end();
		memset(&s_holo_ctl, 0, sizeof(s_holo_ctl));
	}
}

void loading_hologram_play_for_loaded_map(char const *map_name)
{
	loading_hologram_load_finish(map_name);
}

/* ---------- Mode 2: Map Downloading (Close-Up POA Halo Ring + Seamless Handoff) */

void loading_hologram_download_tick(
	int active,
	char const *map_name,
	char const *top_status,
	float progress_0_to_1)
{
	char bottom[160];
	char top[256];
	char title[128];

	if (s_holo_ctl.mode == HOLO_MODE_CACHE)
		return;

	if (!active)
	{
		if (s_holo_ctl.mode == HOLO_MODE_DOWNLOAD)
		{
			if (!s_holo_ctl.dl_cancelled_by_esc)
			{
				if (s_holo_ctl.dl_grace_until_ms == 0)
					s_holo_ctl.dl_grace_until_ms = GetTickCount() + 2800u;
				if ((long)(s_holo_ctl.dl_grace_until_ms - GetTickCount()) > 0)
					return;
			}
			loading_hologram_gl_end();
			memset(&s_holo_ctl, 0, sizeof(s_holo_ctl));
		}
		return;
	}

	if (!holo_enabled_in_config())
		return;

	if (progress_0_to_1 < 0.0f) progress_0_to_1 = 0.0f;
	if (progress_0_to_1 > 1.0f) progress_0_to_1 = 1.0f;

	holo_format_map_display_name(map_name, title, sizeof(title));
	if (!title[0] || strcmp(title, "LOADING MAP") == 0)
		snprintf(bottom, sizeof(bottom), "DOWNLOADING MAP...");
	else
		snprintf(bottom, sizeof(bottom), "DOWNLOADING %s...", title);
	if (top_status && top_status[0])
	{
		size_t i;
		char clean_top[192];
		for (i = 0; top_status[i] && i + 1 < sizeof(clean_top); ++i)
			clean_top[i] = (char)toupper((unsigned char)top_status[i]);
		clean_top[i] = '\0';
		snprintf(top, sizeof(top), "%s  |  [ESC] BACK TO MENU", clean_top);
	}
	else
	{
		snprintf(top, sizeof(top), "DOWNLOADING MAP  |  [ESC] BACK TO MENU");
	}

	if (s_holo_ctl.mode != HOLO_MODE_DOWNLOAD || !loading_hologram_gl_is_ready())
	{
		struct loading_hologram_particle *ring;
		long ring_count = 0;

		ring = holo_get_or_build_ring_cloud(&ring_count);
		if (!ring || ring_count <= 0)
		{
			free(ring);
			return;
		}
		memset(&s_holo_ctl, 0, sizeof(s_holo_ctl));
		if (!loading_hologram_gl_begin(ring, ring_count, HOLO_RING_RADIUS,
				LOADING_HOLO_CAM_RING_CLOSEUP, bottom, top))
		{
			free(ring);
			return;
		}
		free(ring);
		s_holo_ctl.mode = HOLO_MODE_DOWNLOAD;
		s_holo_ctl.render_start_ms = GetTickCount();
		s_holo_ctl.phase_start_ms = s_holo_ctl.render_start_ms;
		platform_log("hologram: download overlay active '%s'", bottom);
	}
	else
	{
		loading_hologram_gl_set_labels(bottom, top);
	}

	if (platform_ui_editor_poll_keys(NULL) & PLATFORM_UI_ED_KEY_ESC)
		s_holo_ctl.dl_cancelled_by_esc = 1;

	s_holo_ctl.dl_grace_until_ms = 0;
	s_holo_ctl.dl_progress = progress_0_to_1;
	strncpy(s_holo_ctl.bottom_label, bottom, sizeof(s_holo_ctl.bottom_label) - 1);
	strncpy(s_holo_ctl.top_status, top, sizeof(s_holo_ctl.top_status) - 1);
}

void loading_hologram_present_overlay_if_active(void)
{
	float elapsed_sec;

	if (s_holo_ctl.mode != HOLO_MODE_DOWNLOAD || !loading_hologram_gl_is_ready())
		return;

	if (s_holo_ctl.dl_grace_until_ms != 0 &&
		(long)(GetTickCount() - s_holo_ctl.dl_grace_until_ms) >= 0)
	{
		loading_hologram_gl_end();
		memset(&s_holo_ctl, 0, sizeof(s_holo_ctl));
		return;
	}

	elapsed_sec = (float)(GetTickCount() - s_holo_ctl.render_start_ms) * 0.001f;
	loading_hologram_gl_render(elapsed_sec, 10.0f, s_holo_ctl.dl_progress, 1, -1.0f);
}

/* ---------- Mode 3: Forge 'BUILDING CACHE' Live BSP-to-BSP Morph Parade */

int loading_hologram_cache_begin(int total_maps)
{
	struct loading_hologram_particle *ring = NULL;
	long ring_count = 0;
	char top[256];

	if (!holo_enabled_in_config())
		return 0;

	ring = holo_get_or_build_ring_cloud(&ring_count);
	if (!ring || ring_count <= 0)
	{
		free(ring);
		return 0;
	}

	memset(&s_holo_ctl, 0, sizeof(s_holo_ctl));
	if (total_maps > 0)
		snprintf(top, sizeof(top), "PREPARING XBOX TAG CACHE (%d MAPS)", total_maps);
	else
		snprintf(top, sizeof(top), "PREPARING XBOX TAG CACHE");

	if (!loading_hologram_gl_begin(ring, ring_count, HOLO_RING_RADIUS,
			LOADING_HOLO_CAM_RING_CLOSEUP, "BUILDING CACHE", top))
	{
		free(ring);
		return 0;
	}
	free(ring);

	s_holo_ctl.mode = HOLO_MODE_CACHE;
	s_holo_ctl.render_start_ms = GetTickCount();
	s_holo_ctl.phase_start_ms = s_holo_ctl.render_start_ms;
	s_holo_ctl.last_swap_ms = s_holo_ctl.render_start_ms;
	s_holo_ctl.real_progress = 0.01f;
	strncpy(s_holo_ctl.bottom_label, "BUILDING CACHE", sizeof(s_holo_ctl.bottom_label) - 1);
	strncpy(s_holo_ctl.top_status, top, sizeof(s_holo_ctl.top_status) - 1);

	loading_hologram_gl_render(0.0f, 10.0f, 0.01f, 1, 1.0f);
	platform_video_swap();
	return 1;
}

void loading_hologram_cache_pulse(float progress_0_to_1, char const *top_status)
{
	DWORD now_ms;
	float elapsed_sec;

	if (s_holo_ctl.mode != HOLO_MODE_CACHE || !loading_hologram_gl_is_ready())
		return;

	if (progress_0_to_1 > s_holo_ctl.real_progress)
		s_holo_ctl.real_progress = progress_0_to_1;
	if (s_holo_ctl.real_progress > 1.0f) s_holo_ctl.real_progress = 1.0f;

	if (top_status && top_status[0])
	{
		strncpy(s_holo_ctl.top_status, top_status, sizeof(s_holo_ctl.top_status) - 1);
		s_holo_ctl.top_status[sizeof(s_holo_ctl.top_status) - 1] = '\0';
		loading_hologram_gl_set_labels("BUILDING CACHE", s_holo_ctl.top_status);
	}

	now_ms = GetTickCount();
	if ((now_ms - s_holo_ctl.last_swap_ms) < 15u)
		return;
	s_holo_ctl.last_swap_ms = now_ms;

	platform_pump_events();
	sound_idle();

	elapsed_sec = (float)(now_ms - s_holo_ctl.render_start_ms) * 0.001f;
	loading_hologram_gl_render(elapsed_sec, 10.0f, s_holo_ctl.real_progress, 1, 1.0f);
	platform_video_swap();
}

void loading_hologram_cache_on_xbox_map(
	char const *uncompressed_map_path,
	char const *map_internal_name,
	int map_index,
	int total_maps)
{
	char key[128];
	char title[128];
	char top[256];
	struct loading_hologram_particle *cloud = NULL;
	long count = 0;
	int bsp_count = 1;
	float elapsed_sec;

	if (s_holo_ctl.mode != HOLO_MODE_CACHE || !loading_hologram_gl_is_ready())
		return;

	holo_extract_clean_map_key(map_internal_name, key, sizeof(key));
	holo_format_map_display_name(map_internal_name, title, sizeof(title));
	snprintf(top, sizeof(top), "INDEXING: %s (%d / %d)", title, map_index + 1, total_maps > 0 ? total_maps : 1);
	strncpy(s_holo_ctl.top_status, top, sizeof(s_holo_ctl.top_status) - 1);
	loading_hologram_gl_set_labels("BUILDING CACHE", top);

	if (strcmp(key, "a10") == 0)
	{
		long rcnt = 0;
		struct loading_hologram_particle *ring = holo_extract_halo_ring_from_a10(uncompressed_map_path, &rcnt);
		free(ring);
	}

	cloud = holo_extract_xbox_map_file_bsp(uncompressed_map_path, key, &count, &bsp_count);
	if (cloud && count > 0)
	{
		elapsed_sec = (float)(GetTickCount() - s_holo_ctl.render_start_ms) * 0.001f;
		loading_hologram_gl_set_bsp_count(bsp_count);
		loading_hologram_gl_morph_to(cloud, count, HOLO_CLOUD_RADIUS, LOADING_HOLO_CAM_BSP, elapsed_sec, 1.15f);
		free(cloud);
	}
	loading_hologram_cache_pulse(s_holo_ctl.real_progress, top);
}

void loading_hologram_cache_end(void)
{
	int step;
	DWORD now_ms;
	float el;

	if (s_holo_ctl.mode != HOLO_MODE_CACHE || !loading_hologram_gl_is_ready())
		return;

	loading_hologram_gl_set_labels("BUILDING CACHE", "CACHE BUILD COMPLETE");
	for (step = 0; step < 28; ++step)
	{
		float fade = (step < 14) ? 1.0f : (float)(28 - step) / 14.0f;
		now_ms = GetTickCount();
		el = (float)(now_ms - s_holo_ctl.render_start_ms) * 0.001f;
		platform_pump_events();
		sound_idle();
		loading_hologram_gl_render(el, 10.0f, 1.0f, 1, fade);
		platform_video_swap();
		Sleep(14);
	}

	loading_hologram_gl_end();
	memset(&s_holo_ctl, 0, sizeof(s_holo_ctl));
	input_flush();
}

/* ---------- Console Command (`hologram_preview`) & State Query */

int loading_hologram_is_active(void)
{
	return (s_holo_ctl.mode != HOLO_MODE_NONE && loading_hologram_gl_is_ready()) ? 1 : 0;
}

void loading_hologram_preview_current_map(void)
{
	char const *map_name;
	char title[160];
	struct loading_hologram_particle *cloud;
	long count = 0;
	long duration_sec;
	DWORD duration_ms, start_ms, last_net_ms;

	if (!xgpu_gl_ready() || config_server_mode_enabled() || config_boolean("debug.null_renderer"))
		return;

	if (!game_map_loaded() || !global_structure_bsp_get())
	{
		error(_error_silent, "hologram_preview: no map is currently loaded");
		return;
	}
	map_name = main_get_map_name();
	if (!map_name || !*map_name)
		map_name = "MAP PREVIEW";

	cloud = holo_build_cloud_from_scenario(0, &count, NULL);
	if (!cloud || count <= 0)
	{
		free(cloud);
		return;
	}

	holo_format_map_display_name(map_name, title, sizeof(title));
	if (!loading_hologram_gl_begin(cloud, count, HOLO_CLOUD_RADIUS, LOADING_HOLO_CAM_BSP,
			title, "[ESC] EXIT PREVIEW"))
	{
		free(cloud);
		return;
	}
	free(cloud);

	duration_sec = config_integer("display.hologram_loading_seconds");
	if (duration_sec < 1) duration_sec = 4;
	if (duration_sec > 30) duration_sec = 30;
	duration_ms = (DWORD)duration_sec * 1000u;

	start_ms = GetTickCount();
	last_net_ms = start_ms;

	for (;;)
	{
		DWORD now_ms = GetTickCount();
		DWORD elapsed_ms = now_ms - start_ms;
		float elapsed_sec = (float)elapsed_ms * 0.001f;
		float progress = (float)elapsed_ms / (float)duration_ms;
		unsigned int pressed = 0;

		if (progress > 1.0f) progress = 1.0f;

		platform_pump_events();
		sound_idle();
		if ((now_ms - last_net_ms) >= 50u)
		{
			mcc_load_network_pulse();
			last_net_ms = now_ms;
		}

		platform_ui_editor_poll_keys(&pressed);
		loading_hologram_gl_render(elapsed_sec, (float)duration_sec, progress, 0, -1.0f);
		platform_video_swap();

		if ((pressed & PLATFORM_UI_ED_KEY_ESC) || elapsed_ms >= duration_ms)
			break;
		Sleep(1);
	}

	loading_hologram_gl_end();
	input_flush();
}
