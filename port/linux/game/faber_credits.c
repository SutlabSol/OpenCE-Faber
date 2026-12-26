/*
 * FABER_CREDITS.C
 *
 * Halo CE-styled scrollable in-game Credits & Source Attribution viewer.
 * Mirrors CREDITS.MD & AUTHORS.md across FaberCE original systems,
 * direct upstream forks (OpenCE, GulchCE, OpenH1, Chimera, Invader),
 * transitive upstream ancestry (Bungie hcex, Gearbox Halo PC/CE,
 * TriggerEffectGenerator, SDL3, Feather Icons, Newtown, Overpass),
 * shaders, all 22 vendored third_party libraries, SDKs, and community art.
 */

#include <math.h>
#include <stdio.h>
#include <string.h>

#include "cseries/cseries.h"
#include "main/console.h"
#include "rasterizer/rasterizer.h"
#include "tag_files/tag_groups.h"
#include "text/draw_string.h"
#include "text/font_group.h"

#include "faber_credits.h"
#include "faber_guide.h"
#include "faber_social.h"
#include "halo_firefight.h"
#include "halo_ui_theme.h"
#include "halo_ui_pointer.h"
#include "ui_live_editor.h"
#include "../src/platform.h"

#define FABER_CREDITS_VERSION "3.24.2"

unsigned long system_milliseconds(void);
long hud_get_font_index(void);
long ui_theme_font(boolean large);
long halo_screen_width(void);
long halo_screen_ui_offset_current(void);
void halo_screen_ui_offset(unsigned char centered);
extern void draw_quad(rectangle2d *rectangle, pixel32 color);
extern boolean network_chat_typing(void);

#define CREDITS_CLOSE_GRACE_MS   220UL
#define CREDITS_AUTO_SPEED       26.0f
#define CREDITS_KEY_SPEED        210.0f
#define CREDITS_PAD_SPEED        230.0f
#define CREDITS_END_HOLD_MS      2600UL
#define CREDITS_MANUAL_PAUSE_MS  4500UL
#define CREDITS_INIT_PAUSE_MS    1100UL
#define CREDITS_PAD_MARGIN_TOP   12.0f
#define CREDITS_PAD_MARGIN_BOT   24.0f

enum faber_credit_kind
{
	_credit_banner = 0,
	_credit_subtitle,
	_credit_section,
	_credit_title,
	_credit_detail,
	_credit_chain,
	_credit_spacer
};

struct faber_credit_row
{
	enum faber_credit_kind kind;
	char const *text;
};

static struct faber_credit_row const k_credit_rows[] = {
	{ _credit_banner,   "OPENCE : FABER (FABERCE v" FABER_CREDITS_VERSION ")" },
	{ _credit_subtitle, "SOURCE CODE, LIBRARIES & TRANSITIVE ATTRIBUTION" },
	{ _credit_spacer,   "" },

	/* FaberCE Original Systems */
	{ _credit_section,  "1. FABERCE ORIGINAL SYSTEMS" },
	{ _credit_title,    "Mota-lev (SutlabSol) -- Creator & Lead Developer" },
	{ _credit_detail,   "3D Forge Mode, .ftag cross-map injection, SharedForge .ofpack packs, Firefight 2.0, AI Bots," },
	{ _credit_detail,   "OpenSauce .yelo runtime & SPV3 Co-op, Dual Lua 5.4.9 sandbox, FXBP pack, Boot Auto-Migrator," },
	{ _credit_detail,   "Service Record, Social & Guide via FaberOnlineLite SDK, Live [F7] UI Editor & PR #821." },
	{ _credit_chain,    "  License: AGPL-3.0-or-later  |  github.com/SutlabSol/OpenCE-Faber" },
	{ _credit_spacer,   "" },

	/* Direct Upstream & Engine Ancestry */
	{ _credit_section,  "2. DIRECT UPSTREAM & ENGINE ANCESTRY" },
	{ _credit_title,    "OpenCE Contributors -- Direct Upstream Fork Base (build-486)" },
	{ _credit_detail,   "Native C engine port, P2P/LAN netcode, SDL3/GL/Android/Web layers, Randomizer & HD UI." },
	{ _credit_chain,    "  Direct upstream fork base (AGPL-3.0-or-later)  |  github.com/OpenCommunityEdition/OpenCE" },
	{ _credit_spacer,   "" },

	{ _credit_title,    "Halo: Combat Evolved Engine (source/)" },
	{ _credit_detail,   "Core Xbox simulation, AI, physics, sound, tag system & rasterizer contracts (01.01.14.2342)." },
	{ _credit_chain,    "  Transitive: FaberCE <- OpenCE <- hcex decompilation <- Bungie Studios (2001)" },
	{ _credit_spacer,   "" },

	{ _credit_title,    "Halo PC & Custom Edition Menus / Cache Support" },
	{ _credit_detail,   "PC/CE XML menu layout (port/assets/menus/ce/*) and Custom Edition map loader." },
	{ _credit_chain,    "  Transitive: FaberCE <- OpenCE (ce_menus.py) <- HaloPC-Restored & Invader <- Gearbox Software (2003)" },
	{ _credit_spacer,   "" },

	{ _credit_title,    "libtiff & zlib 1.1.3 (source/bitmaps/libtiff/, source/memory/zlib/)" },
	{ _credit_detail,   "TIFF image tools (Sam Leffler / Silicon Graphics) & legacy zlib (Jean-loup Gailly, Mark Adler)." },
	{ _credit_chain,    "  Transitive: Embedded inside original Halo Xbox codebase (hcex) <- OpenCE" },
	{ _credit_spacer,   "" },

	/* Major Fork & Subsystem Contributions */
	{ _credit_section,  "3. MAJOR FORK & SUBSYSTEM CONTRIBUTIONS" },
	{ _credit_title,    "GulchCE -- Modern Dynamic Shadows v1.1 & Lighting (build-766)" },
	{ _credit_detail,   "Emitter/projectile lights, hard/soft silhouette shadows, sun & spot shadows, cutout masks," },
	{ _credit_detail,   "and shared OpenGL renderer optimizations (modern_shadows.c, plasma_*, shield_glow.c)." },
	{ _credit_chain,    "  Author: chestahh (GulchCE) via OpenCE  |  AGPL-3.0-or-later OR GPL-3.0-or-later" },
	{ _credit_spacer,   "" },

	{ _credit_title,    "GulchCE -- Halo 1 MCC Custom Map Compatibility (GET-YOUR-MCC-HERE)" },
	{ _credit_detail,   "MCC v13 map loader, texture/audio converters, script linker & map sharing (mcc_*.c)." },
	{ _credit_chain,    "  Author: chestahh (GulchCE)  |  Uses iOrange/bcdec, stb_vorbis, Xiph libvorbis & Invader refs" },
	{ _credit_spacer,   "" },

	{ _credit_title,    "GulchCE -- Presentation, Input & UI Enhancements" },
	{ _credit_detail,   "Arm shields (viewmodel_shield.c), overshield effect, keyboard prompts, bumper/glyph styles," },
	{ _credit_detail,   "CE ammo spacing, audio variation fixes & custom-map UI/team selection (PRs #679-#850)." },
	{ _credit_chain,    "  Author: chestahh (GulchCE) via OpenCE  |  AGPL-3.0-or-later" },
	{ _credit_spacer,   "" },

	{ _credit_title,    "OpenH1 -- Xbox Audio Mixer, Measured HRTF, I3DL2 Reverb & LFE DSP" },
	{ _credit_detail,   "Software mixer, hardware-calibrated HRTF bands/delays, 24 kHz reverb & 86 Hz LFE filter" },
	{ _credit_detail,   "(dsound_sdl.c, dsound_xbox_hrtf.inl, dsound_xbox_reverb.inl, dsound_xbox_lfe.inl)." },
	{ _credit_chain,    "  Authors: OpenH1 Contributors incl. g0atbutt via OpenCE  |  Informed by XboxDevWiki & NVIDIA GDC 2002" },
	{ _credit_spacer,   "" },

	{ _credit_title,    "MendicantCE -- Neural Squad AI & Per-Soldier Character Brain" },
	{ _credit_detail,   "Pure-C tactical inference (models.aibw), squad drills, threat targeting, grenade reactions," },
	{ _credit_detail,   "convoy autopilot & soldier character traits (port/linux/game/mendicant/)." },
	{ _credit_chain,    "  Authors: Adam-AtlasSoftware (MendicantCE)  |  AGPL-3.0-or-later" },
	{ _credit_spacer,   "" },

	{ _credit_title,    "Chimera & Invader -- CE Map Hacks & Tag Definitions" },
	{ _credit_detail,   "custom_edition_behaviours.inc generated from Chimera map_hacks_config.json (GPL-3.0-only)," },
	{ _credit_detail,   "CE compatibility rules (cache_file_formats.c), and Chimera Lua virtual memory layout." },
	{ _credit_chain,    "  Authors: SnowyMouse & Chimera Contributors; Invader HEK definitions  |  via OpenCE" },
	{ _credit_spacer,   "" },

	{ _credit_title,    "DualSense Adaptive Triggers & Lightbar (4-Hop Upstream Chain)" },
	{ _credit_detail,   "PS5 trigger packing, physical remapping routing, weapon profiles & lightbar palette" },
	{ _credit_detail,   "(port/linux/src/dualsense.c, dualsense_rules.c, port/linux/game/dualsense_game.c)." },
	{ _credit_chain,    "  Chain: PeterRichardsonGolf (PR #549) <- chestahh/GulchCE <- John \"Nielk1\" Klein (MIT) & Sam Lantinga/SDL3" },
	{ _credit_spacer,   "" },

	{ _credit_title,    "OpenSauce (.yelo), Reclaimers & Xiph Format References" },
	{ _credit_detail,   ".yelo header/HaloScript specs (Kornman00 / OpenSauce Contributors), H1 script docs" },
	{ _credit_detail,   "(c20.reclaimers.net), XDVDFS disc spec (XboxDevWiki), and libvorbis codebook ref (Xiph.Org)." },
	{ _credit_chain,    "  Public specifications & schema documentation (no copied upstream C/C++ source)" },
	{ _credit_spacer,   "" },

	{ _credit_title,    "Named Upstream OpenCE PR Contributors" },
	{ _credit_detail,   "trevorm7 (PNG/ADPCM/SHA256/Morton/build dedup), NebelNidas (coop lobby/checkpoints/AI)," },
	{ _credit_detail,   "PeterRichardsonGolf (DualSense/clock), HiIAmMoot (vehicle riding), lflo5727 (reticles)," },
	{ _credit_detail,   "mcilloni (MCC Linux discovery), biu788 (coop notices), GDAndres98 & FullHavocJosh." },
	{ _credit_chain,    "  Verified via upstream OpenCE merge history  |  github.com/OpenCommunityEdition/OpenCE" },
	{ _credit_spacer,   "" },

	/* Shaders & Post-Processing */
	{ _credit_section,  "4. SHADERS & POST-PROCESSING (xgpu_post.c)" },
	{ _credit_title,    "SMAA -- Enhanced Subpixel Morphological Antialiasing" },
	{ _credit_detail,   "SMAA.hlsl HIGH preset + AreaTex/SearchTex lookup textures compiled into GLSL." },
	{ _credit_chain,    "  Authors: Jorge Jimenez, Jose I. Echevarria, Belen Masia, Fernando Navarro, Diego Gutierrez (MIT)" },
	{ _credit_spacer,   "" },

	{ _credit_title,    "Gran Turismo 7 Tone Mapping Operator (gt7)" },
	{ _credit_detail,   "Rec.2020 / ICtCp curve translated to GLSL from gt7_tone_mapping.cpp (SIGGRAPH 2025)." },
	{ _credit_chain,    "  Authors: Polyphony Digital -- Kenichiro Yasutomi, Kentaro Suzuki, Hajime Uchimura (MIT)" },
	{ _credit_spacer,   "" },

	{ _credit_title,    "FXAA, ACES Filmic & Extended Reinhard Operators" },
	{ _credit_detail,   "FXAA edge-luma algorithm (Timothy Lottes / NVIDIA), analytic ACES fit (Krzysztof Narkowicz)," },
	{ _credit_detail,   "and extended luminance Reinhard tone mapping (Erik Reinhard)." },
	{ _credit_chain,    "  Clean-room GLSL implementations in port/linux/src/xgpu_post.c" },
	{ _credit_spacer,   "" },

	/* Vendored Third-Party Libraries */
	{ _credit_section,  "5. VENDORED THIRD-PARTY LIBRARIES (port/third_party/)" },
	{ _credit_title,    "bcdec & stb / stb_vorbis" },
	{ _credit_detail,   "bcdec (iOrange, MIT/Unlicense): MCC BC7/multipurpose texture decoding." },
	{ _credit_detail,   "stb_truetype v1.26 & stb_vorbis v1.22 (Sean Barrett, MIT/PD): Hi-DPI fonts & Ogg Vorbis audio." },
	{ _credit_spacer,   "" },

	{ _credit_title,    "dualsense, english-words, expat & jsmn" },
	{ _credit_detail,   "dualsense (Nielk1 / SDL): PS5 trigger & HID notices. english-words (dwyl, Unlicense): word filter audit." },
	{ _credit_detail,   "expat v2.8.5 (James Clark, Sebastian Pipping, MIT): menu XML. jsmn (Serge Zaitsev, MIT): JSON parser." },
	{ _credit_spacer,   "" },

	{ _credit_title,    "gt7_tone_mapping, lua54, tomlc17 & smaa" },
	{ _credit_detail,   "lua54 (Lua 5.4.9 -- Lua.org, PUC-Rio, MIT): sandboxed map scripting in ce_lua.c." },
	{ _credit_detail,   "tomlc17 (CK Tan, MIT): config.toml, mod.toml & theme.toml parser." },
	{ _credit_detail,   "gt7_tone_mapping (Polyphony Digital, MIT) & smaa (Jorge Jimenez et al., MIT)." },
	{ _credit_spacer,   "" },

	{ _credit_title,    "kcp, mbedtls, miniupnpc & monocypher" },
	{ _credit_detail,   "kcp (Lin Wei / skywind3000, MIT): UDP ARQ tunnel. miniupnpc (Thomas Bernard, BSD-3): UPnP NAT." },
	{ _credit_detail,   "mbedtls 3.6.7 (Apache-2.0/GPL-2.0+): DTLS/HTTPS. monocypher 4.0.3 (Loup Vaillant et al., CC0/BSD-2): Ed25519." },
	{ _credit_spacer,   "" },

	{ _credit_title,    "musl-math, nanosvg, opus & qrcodegen" },
	{ _credit_detail,   "musl-math 1.2.5 (Rich Felker & musl libc Contributors, MIT): deterministic lockstep math." },
	{ _credit_detail,   "nanosvg (Mikko Mononen, zlib): Switch SVG UI. opus 1.5.2 (Xiph.Org, Jean-Marc Valin, BSD-3): voice/timer." },
	{ _credit_detail,   "qrcodegen (Project Nayuki, MIT): invite QR generation." },
	{ _credit_detail,   "recastnavigation v1.6.0 (Mikko Mononen & Contributors, zlib): Recast/Detour tiled NavMesh." },
	{ _credit_spacer,   "" },

	{ _credit_title,    "lzma, zlib 1.3.2 & zstd 1.5.7" },
	{ _credit_detail,   "lzma (Igor Pavlov, Public Domain) & zstd (Meta Platforms, BSD-3): .ofpack archives & Steam unpacking." },
	{ _credit_detail,   "zlib 1.3.2 (Jean-loup Gailly, Mark Adler, zlib License): PNG, maps, sharing & Forge compression." },
	{ _credit_spacer,   "" },

	/* External Runtime SDKs & Build Tooling */
	{ _credit_section,  "6. EXTERNAL SDKS & BUILD TOOLING" },
	{ _credit_title,    "SDL 3 (release-3.4.16) & FaberOnline Lite SDK (ABI v1)" },
	{ _credit_detail,   "SDL3 windowing, audio, HID & file pickers (Sam Lantinga & SDL Contributors, zlib)." },
	{ _credit_detail,   "FaberOnline Lite SDK (FaberOnlineLite.dll, SutlabSol): optional auth, Guide & cosmetics streaming." },
	{ _credit_spacer,   "" },

	{ _credit_title,    "LLVM compiler-rt, musl libc, Ninja & Emscripten" },
	{ _credit_detail,   "LLVM compiler-rt PGO runtime (LLVM Project, Apache-2.0), musl libc 1.2.5 (Rich Felker, MIT)," },
	{ _credit_detail,   "ninja_syntax.py (Google Inc., Apache-2.0), and halo_sdl3.py (Emscripten Authors, MIT/NCSA)." },
	{ _credit_spacer,   "" },

	/* Fonts, Icons, Voice Audio & Community Art */
	{ _credit_section,  "7. FONTS, ICONS, VOICE AUDIO & ART" },
	{ _credit_title,    "Overpass & OpenCE-Regular (derived from Newtown)" },
	{ _credit_detail,   "Overpass-900 / 750 (Red Hat & Delve Withrington via Google Fonts, SIL OFL 1.1)." },
	{ _credit_chain,    "  Transitive: OpenCE-Regular (OpenCE Authors, OFL 1.1) <- Newtown (Roger White, 1994, Public Domain)" },
	{ _credit_spacer,   "" },

	{ _credit_title,    "Lucide Icons v1.53.0 <- Feather Icons" },
	{ _credit_detail,   "Voice speaker icons & Mods warning icons (volume-2, volume-x, triangle-alert, circle-x)." },
	{ _credit_chain,    "  Transitive: Lucide Contributors (ISC License) <- Feather Icons by Cole Bemis (MIT License)" },
	{ _credit_spacer,   "" },

	{ _credit_title,    "Controller Artwork, Talking Timer Voice & Profanity Filter" },
	{ _credit_detail,   "Gamepad Asset Pack (Al. Lopez / AL2009man, MIT) & Kenney Input Prompts 1.5A (Kenney, CC0)." },
	{ _credit_detail,   "Talking Timer 42 voice lines: Rose on Toast (CC BY 4.0, relayed by Luke Smith)." },
	{ _credit_detail,   "Streamer-mode wordlist: Surge AI \"The Obscenity List\" (MIT, mmathys/profanity mirror)." },
	{ _credit_spacer,   "" },

	{ _credit_title,    "OpenCE Community Artists & Contributors (AUTHORS.md)" },
	{ _credit_detail,   "ORION (app icon), saulob (A/B/X/Y redraws), MrBruh & Aerocatia (high-res HUD redraws & refs)," },
	{ _credit_detail,   "pugzysixtyfour (blue menu cursor), NinjaMilez (Halo logo vector redraw), puginatux (keys.dkk)." },
	{ _credit_spacer,   "" },

	/* Legal */
	{ _credit_section,  "8. LICENSING & TRADEMARKS" },
	{ _credit_title,    "Open Source & Game Data Notice" },
	{ _credit_detail,   "OpenCE : Faber is Free Software (AGPL-3.0-or-later; GulchCE graphics dual AGPLv3/GPLv3)." },
	{ _credit_detail,   "Full source citations, hashes & upstream URLs are bundled beside the game in CREDITS.MD." },
	{ _credit_chain,    "  Halo (c) Microsoft Corp. | Bungie Studios (2001) | Gearbox Software (2003) | 343 / Halo Studios" },
	{ _credit_spacer,   "" }
};

static boolean s_open = FALSE;
static boolean s_paused = FALSE;
static boolean s_dragging_thumb = FALSE;
static real s_scroll_y = 0.0f;
static real s_drag_grab_offset = 0.0f;
static unsigned long s_last_ms = 0;
static unsigned long s_manual_pause_until_ms = 0;
static unsigned long s_end_hold_ms = 0;
static unsigned long s_close_grace_until_ms = 0;
static short s_hover_x = -32000;
static short s_hover_y = -32000;

static void credits_widen(wchar_t *dst, size_t cap, char const *src)
{
	size_t i = 0;

	if (!dst || cap == 0)
		return;
	if (src)
	{
		for (; src[i] && i + 1 < cap; i++)
			dst[i] = (wchar_t)(unsigned char)src[i];
	}
	dst[i] = 0;
}

static real credits_row_height(enum faber_credit_kind kind)
{
	switch (kind)
	{
	case _credit_banner:   return 26.0f;
	case _credit_subtitle: return 18.0f;
	case _credit_section:  return 28.0f;
	case _credit_title:    return 18.0f;
	case _credit_detail:   return 15.0f;
	case _credit_chain:    return 14.0f;
	case _credit_spacer:
	default:               return 10.0f;
	}
}

static real credits_total_height(void)
{
	long i;
	real total = CREDITS_PAD_MARGIN_TOP + CREDITS_PAD_MARGIN_BOT;

	for (i = 0; i < (long)NUMBEROF(k_credit_rows); i++)
		total += credits_row_height(k_credit_rows[i].kind);
	return total;
}

static void credits_get_layout(
	short *out_screen_w,
	short *out_px0, short *out_py0, short *out_px1, short *out_py1,
	short *out_vx0, short *out_vy0, short *out_vx1, short *out_vy1,
	short *out_sbx0, short *out_sbx1)
{
	short screen_w = (short)halo_screen_width();
	short pw, ph, px0, py0, px1, py1;

	if (screen_w < 640)
		screen_w = 640;
	pw = (short)((int)screen_w - 40);
	if (pw > 620)
		pw = 620;
	ph = 436;
	px0 = (short)((screen_w - pw) / 2);
	py0 = 22;
	px1 = (short)(px0 + pw);
	py1 = (short)(py0 + ph);

	if (out_screen_w) *out_screen_w = screen_w;
	if (out_px0) *out_px0 = px0;
	if (out_py0) *out_py0 = py0;
	if (out_px1) *out_px1 = px1;
	if (out_py1) *out_py1 = py1;
	if (out_vx0) *out_vx0 = (short)(px0 + 18);
	if (out_vy0) *out_vy0 = (short)(py0 + 48);
	if (out_vx1) *out_vx1 = (short)(px1 - 26);
	if (out_vy1) *out_vy1 = (short)(py1 - 30);
	if (out_sbx0) *out_sbx0 = (short)(px1 - 19);
	if (out_sbx1) *out_sbx1 = (short)(px1 - 10);
}

static real credits_max_scroll(void)
{
	short vy0, vy1;
	real view_h, total_h, m;

	credits_get_layout(NULL, NULL, NULL, NULL, NULL, NULL, &vy0, NULL, &vy1, NULL, NULL);
	view_h = (real)(vy1 - vy0);
	total_h = credits_total_height();
	m = total_h - view_h;
	return m > 0.0f ? m : 0.0f;
}

static void credits_compute_thumb(short vy0, short vy1, real max_scroll, short *out_ty0, short *out_th)
{
	short track_h = (short)(vy1 - vy0);
	real total_h = (real)track_h + max_scroll;
	short th, ty0;

	if (total_h <= 1.0f || max_scroll <= 0.5f)
	{
		*out_ty0 = vy0;
		*out_th = track_h;
		return;
	}
	th = (short)((real)track_h * ((real)track_h / total_h));
	if (th < 24)
		th = 24;
	if (th > track_h)
		th = track_h;
	ty0 = (short)(vy0 + (s_scroll_y / max_scroll) * (real)(track_h - th) + 0.5f);
	*out_ty0 = ty0;
	*out_th = th;
}

static void credits_draw_text_clipped(
	short x0, short x1, real top_y,
	short clip_x0, short clip_y0, short clip_x1, short clip_y1,
	long font_tag, real base_scale, short just,
	real_argb_color const *col, char const *ascii)
{
	wchar_t wide[256];
	rectangle2d measure_bounds, text_bounds, cursor_bounds, draw_bounds, clip_rect;
	real scale = base_scale;
	real avail_w = (real)(x1 - x0);
	real raw_w;
	short draw_x, draw_y;
	short screen_w = (short)halo_screen_width();

	if (font_tag == NONE || !ascii || !ascii[0] || x1 <= x0)
		return;
	if (screen_w < 640)
		screen_w = 640;

	credits_widen(wide, NUMBEROF(wide), ascii);
	measure_bounds.x0 = 0;
	measure_bounds.y0 = 0;
	measure_bounds.x1 = 2000;
	measure_bounds.y1 = 200;
	draw_string_set_draw_mode(font_tag, NONE, 0, 0, col);
	draw_unicode_string_compute_bounds(&measure_bounds, wide, &text_bounds, &cursor_bounds);
	raw_w = (real)(text_bounds.x1 - text_bounds.x0);
	if (raw_w * scale > avail_w && raw_w > 1.0f)
	{
		scale = avail_w / raw_w;
		if (scale < 0.38f)
			scale = 0.38f;
	}
	if (just == 2)
		draw_x = (short)(x0 + (avail_w - raw_w * scale) * 0.5f);
	else if (just == 1)
		draw_x = (short)(x1 - raw_w * scale);
	else
		draw_x = x0;
	draw_y = (short)(top_y + 0.5f);

	draw_bounds.x0 = (short)MAX(0, (int)draw_x - (text_bounds.x0 > 0 ? text_bounds.x0 : 0));
	draw_bounds.y0 = draw_y;
	draw_bounds.x1 = (short)(draw_bounds.x0 + MAX((short)(raw_w + 32.0f), (short)(avail_w / scale) + 32));
	draw_bounds.y1 = (short)(draw_y + 48);

	clip_rect.x0 = (short)MAX(0, (int)clip_x0);
	clip_rect.y0 = (short)MAX(0, (int)clip_y0);
	clip_rect.x1 = (short)MIN((int)screen_w, (int)clip_x1);
	clip_rect.y1 = (short)MIN(480, (int)clip_y1);
	if (clip_rect.x1 <= clip_rect.x0 || clip_rect.y1 <= clip_rect.y0)
		return;

	rasterizer_text_set_scale(scale, (real)draw_x, (real)draw_y);
	draw_string_set_draw_mode(font_tag, NONE, 0, 0, col);
	rasterizer_draw_unicode_string(&draw_bounds, &clip_rect, NULL, 0, wide);
	rasterizer_text_set_scale(1.0f, 0.0f, 0.0f);
}

void faber_credits_open(void)
{
	unsigned long now = system_milliseconds();

	if (faber_guide_is_open())
		faber_guide_close();
	if (faber_social_is_drawer_open())
		faber_social_toggle_drawer();

	s_open = TRUE;
	s_paused = FALSE;
	s_dragging_thumb = FALSE;
	s_scroll_y = 0.0f;
	s_last_ms = now;
	s_manual_pause_until_ms = now + CREDITS_INIT_PAUSE_MS;
	s_end_hold_ms = 0;
	platform_credits_poll_keys(NULL);
	platform_credits_poll_gamepad(NULL, NULL, NULL);
}

void faber_credits_close(void)
{
	if (!s_open)
		return;
	s_open = FALSE;
	s_dragging_thumb = FALSE;
	s_close_grace_until_ms = system_milliseconds() + CREDITS_CLOSE_GRACE_MS;
	platform_credits_poll_keys(NULL);
	platform_credits_poll_gamepad(NULL, NULL, NULL);
}

void faber_credits_toggle(void)
{
	if (s_open)
		faber_credits_close();
	else
		faber_credits_open();
}

int faber_credits_is_open(void)
{
	return s_open ? 1 : 0;
}

int faber_credits_is_blocking_input(void)
{
	unsigned long now;

	if (s_open)
		return 1;
	now = system_milliseconds();
	return (s_close_grace_until_ms != 0 && now < s_close_grace_until_ms) ? 1 : 0;
}

void faber_credits_update(void)
{
	unsigned long now = system_milliseconds();
	unsigned int pressed = 0;
	unsigned int held;
	real dt;
	real max_scroll;
	float pad_axis = 0.0f;
	int pad_close = 0;
	int pad_pause = 0;
	boolean manual_moved = FALSE;

	if (!s_open)
		return;

	if (s_last_ms == 0 || now < s_last_ms)
		s_last_ms = now;
	dt = (real)(now - s_last_ms) * 0.001f;
	if (dt > 0.1f)
		dt = 0.1f;
	s_last_ms = now;

	held = platform_credits_poll_keys(&pressed);
	platform_credits_poll_gamepad(&pad_axis, &pad_close, &pad_pause);

	if ((pressed & PLATFORM_CREDITS_KEY_ESC) || pad_close)
	{
		faber_credits_close();
		return;
	}
	if ((pressed & PLATFORM_CREDITS_KEY_SPACE) || pad_pause)
	{
		s_paused = !s_paused;
		s_end_hold_ms = 0;
	}

	max_scroll = credits_max_scroll();

	if (pressed & PLATFORM_CREDITS_KEY_HOME)
	{
		s_scroll_y = 0.0f;
		manual_moved = TRUE;
	}
	else if (pressed & PLATFORM_CREDITS_KEY_END)
	{
		s_scroll_y = max_scroll;
		manual_moved = TRUE;
	}
	if (pressed & PLATFORM_CREDITS_KEY_PGUP)
	{
		s_scroll_y -= 260.0f;
		manual_moved = TRUE;
	}
	if (pressed & PLATFORM_CREDITS_KEY_PGDN)
	{
		s_scroll_y += 260.0f;
		manual_moved = TRUE;
	}
	if (held & PLATFORM_CREDITS_KEY_UP)
	{
		s_scroll_y -= CREDITS_KEY_SPEED * dt;
		manual_moved = TRUE;
	}
	if (held & PLATFORM_CREDITS_KEY_DOWN)
	{
		s_scroll_y += CREDITS_KEY_SPEED * dt;
		manual_moved = TRUE;
	}
	if (pad_axis != 0.0f)
	{
		s_scroll_y += (real)pad_axis * CREDITS_PAD_SPEED * dt;
		manual_moved = TRUE;
	}

	if (manual_moved)
	{
		s_manual_pause_until_ms = now + CREDITS_MANUAL_PAUSE_MS;
		s_end_hold_ms = 0;
	}
	else if (!s_paused && !s_dragging_thumb && max_scroll > 0.5f && now >= s_manual_pause_until_ms)
	{
		if (s_scroll_y >= max_scroll - 0.25f)
		{
			s_scroll_y = max_scroll;
			if (s_end_hold_ms == 0)
				s_end_hold_ms = now;
			else if (now - s_end_hold_ms >= CREDITS_END_HOLD_MS)
			{
				s_scroll_y = 0.0f;
				s_end_hold_ms = 0;
				s_manual_pause_until_ms = now + CREDITS_INIT_PAUSE_MS;
			}
		}
		else
		{
			s_scroll_y += CREDITS_AUTO_SPEED * dt;
			if (s_scroll_y > max_scroll)
				s_scroll_y = max_scroll;
		}
	}

	if (s_scroll_y < 0.0f) s_scroll_y = 0.0f;
	if (s_scroll_y > max_scroll) s_scroll_y = max_scroll;
}

void faber_credits_draw(void)
{
	long prev_ui_off;
	short screen_w, px0, py0, px1, py1, vx0, vy0, vy1, vx1, sbx0, sbx1;
	long large_font, small_font;
	rectangle2d scrim, well, track, thumb;
	real_argb_color white = { 1.0f, 0.97f, 0.99f, 1.0f };
	real_argb_color gold = { 1.0f, 1.00f, 0.84f, 0.38f };
	real_argb_color cyan = { 1.0f, 0.58f, 0.86f, 1.00f };
	real_argb_color chain = { 1.0f, 0.72f, 0.82f, 0.94f };
	real_argb_color muted = { 1.0f, 0.65f, 0.77f, 0.90f };
	short pause_x0, top_x0, cls_x0, btn_y0;
	boolean hov_pause, hov_top, hov_cls;
	real max_scroll, cur_y;
	short thumb_y0, thumb_h;
	long i;
	char status_buf[64];

	if (!s_open)
		return;

	large_font = ui_theme_font(TRUE);
	if (large_font == NONE) large_font = tag_loaded('font', "ui\\large_ui");
	if (large_font == NONE) large_font = hud_get_font_index();
	small_font = ui_theme_font(FALSE);
	if (small_font == NONE) small_font = tag_loaded('font', "ui\\small_ui");
	if (small_font == NONE) small_font = large_font;
	if (small_font == NONE)
		return;
	if (large_font == NONE)
		large_font = small_font;

	prev_ui_off = halo_screen_ui_offset_current();
	halo_screen_ui_offset(FALSE);

	credits_get_layout(&screen_w, &px0, &py0, &px1, &py1, &vx0, &vy0, &vx1, &vy1, &sbx0, &sbx1);

	/* Dimmed backdrop & outer container */
	scrim.x0 = 0; scrim.y0 = 0; scrim.x1 = screen_w; scrim.y1 = 480;
	draw_quad(&scrim, 0xCC030A16UL);
	firefight_draw_social_box(px0, py0, (short)(px1 - px0), (short)(py1 - py0), TRUE, 0.98f);

	/* Header title, version pill, and interactive controls */
	btn_y0 = (short)(py0 + 11);
	pause_x0 = (short)(px1 - 154);
	top_x0   = (short)(px1 - 76);
	cls_x0   = (short)(px1 - 31);
	hov_pause = (s_hover_x >= pause_x0 && s_hover_x <= (short)(pause_x0 + 72) && s_hover_y >= btn_y0 && s_hover_y <= (short)(btn_y0 + 20));
	hov_top   = (s_hover_x >= top_x0   && s_hover_x <= (short)(top_x0 + 40)   && s_hover_y >= btn_y0 && s_hover_y <= (short)(btn_y0 + 20));
	hov_cls   = (s_hover_x >= cls_x0   && s_hover_x <= (short)(cls_x0 + 20)   && s_hover_y >= btn_y0 && s_hover_y <= (short)(btn_y0 + 20));

	credits_draw_text_clipped((short)(px0 + 16), (short)(px0 + 340), (real)(py0 + 11),
		px0, py0, px1, py1, large_font, 0.74f, 0, &white, "CREDITS & ATTRIBUTION");
	firefight_draw_social_pill((short)(px0 + 342), (short)(py0 + 12), 68, 18, FALSE, 0.95f);
	credits_draw_text_clipped((short)(px0 + 344), (short)(px0 + 408), (real)(py0 + 14),
		px0, py0, px1, py1, small_font, 0.50f, 2, &gold, "v" FABER_CREDITS_VERSION);

	firefight_draw_social_button(pause_x0, btn_y0, 72, 20, (hov_pause || s_paused), 1.0f);
	credits_draw_text_clipped(pause_x0, (short)(pause_x0 + 72), (real)(btn_y0 + 4),
		px0, py0, px1, py1, small_font, 0.52f, 2, s_paused ? &gold : (hov_pause ? &white : &cyan),
		s_paused ? "RESUME" : "PAUSE");

	firefight_draw_social_button(top_x0, btn_y0, 40, 20, hov_top, 1.0f);
	credits_draw_text_clipped(top_x0, (short)(top_x0 + 40), (real)(btn_y0 + 4),
		px0, py0, px1, py1, small_font, 0.52f, 2, hov_top ? &white : &cyan, "TOP");

	firefight_draw_social_button(cls_x0, btn_y0, 20, 20, hov_cls, 1.0f);
	credits_draw_text_clipped(cls_x0, (short)(cls_x0 + 20), (real)(btn_y0 + 4),
		px0, py0, px1, py1, small_font, 0.54f, 2, hov_cls ? &white : &cyan, "X");

	firefight_draw_social_divider((short)(px0 + 12), (short)(py0 + 39), (short)(px1 - 12), 2, 0.85f);

	/* Scroll viewport recessed well */
	well.x0 = (short)(vx0 - 4);
	well.y0 = vy0;
	well.x1 = (short)(vx1 + 4);
	well.y1 = vy1;
	draw_quad(&well, 0xB0040D1BUL);

	/* Visible credit rows with edge fade inside viewport clip */
	cur_y = (real)vy0 + CREDITS_PAD_MARGIN_TOP - s_scroll_y;
	for (i = 0; i < (long)NUMBEROF(k_credit_rows); i++)
	{
		real rh = credits_row_height(k_credit_rows[i].kind);
		real next_y = cur_y + rh;

		if (next_y >= (real)(vy0 - 8) && cur_y <= (real)(vy1 + 8) && k_credit_rows[i].kind != _credit_spacer)
		{
			real edge_a = 1.0f;
			real fade_dist = 18.0f;
			real_argb_color c;
			long font_id = small_font;
			real scale = 0.52f;
			short just = 0;
			short x_left = (short)(vx0 + 6);

			if (cur_y < (real)vy0 + fade_dist)
			{
				edge_a = (cur_y - (real)(vy0 - 8)) / (fade_dist + 8.0f);
				if (edge_a < 0.0f) edge_a = 0.0f;
				if (edge_a > 1.0f) edge_a = 1.0f;
			}
			else if (next_y > (real)vy1 - fade_dist)
			{
				edge_a = ((real)(vy1 + 8) - next_y) / (fade_dist + 8.0f);
				if (edge_a < 0.0f) edge_a = 0.0f;
				if (edge_a > 1.0f) edge_a = 1.0f;
			}

			switch (k_credit_rows[i].kind)
			{
			case _credit_banner:
				c = gold; font_id = large_font; scale = 0.76f; just = 2;
				break;
			case _credit_subtitle:
				c = cyan; font_id = small_font; scale = 0.54f; just = 2;
				break;
			case _credit_section:
				c = gold; font_id = large_font; scale = 0.58f; just = 0;
				firefight_draw_social_divider(x_left, (short)(cur_y + 21), (short)(vx1 - 6), 1, 0.65f * edge_a);
				break;
			case _credit_title:
				c = white; font_id = small_font; scale = 0.55f; just = 0;
				break;
			case _credit_detail:
				c = cyan; font_id = small_font; scale = 0.49f; just = 0; x_left = (short)(vx0 + 12);
				break;
			case _credit_chain:
			default:
				c = chain; font_id = small_font; scale = 0.46f; just = 0; x_left = (short)(vx0 + 12);
				break;
			}
			c.alpha *= edge_a;
			if (c.alpha > 0.02f)
			{
				credits_draw_text_clipped(
					just == 2 ? vx0 : x_left, (short)(vx1 - 6), cur_y + 2.0f,
					(short)(vx0 - 2), vy0, (short)(vx1 + 2), vy1,
					font_id, scale, just, &c, k_credit_rows[i].text);
			}
		}
		cur_y = next_y;
	}

	/* Scrollbar track and draggable thumb */
	max_scroll = credits_max_scroll();
	track.x0 = sbx0; track.y0 = vy0; track.x1 = sbx1; track.y1 = vy1;
	draw_quad(&track, 0xAA09172CUL);
	credits_compute_thumb(vy0, vy1, max_scroll, &thumb_y0, &thumb_h);
	thumb.x0 = (short)(sbx0 + 1);
	thumb.y0 = thumb_y0;
	thumb.x1 = (short)(sbx1 - 1);
	thumb.y1 = (short)(thumb_y0 + thumb_h);
	draw_quad(&thumb, s_dragging_thumb ? 0xFFFFD868UL : 0xFF34A8FFUL);

	/* Footer hints & progress */
	firefight_draw_social_divider((short)(px0 + 12), (short)(py1 - 26), (short)(px1 - 12), 1, 0.70f);
	credits_draw_text_clipped((short)(px0 + 16), (short)(px1 - 150), (real)(py1 - 21),
		px0, py0, px1, py1, small_font, 0.48f, 0, &muted,
		"SCROLL: WHEEL / W-S / ARROWS / STICK   |   SPACE/A: PAUSE   |   ESC/B: CLOSE");
	if (max_scroll > 0.5f)
	{
		int pct = (int)((s_scroll_y / max_scroll) * 100.0f + 0.5f);
		if (pct < 0) pct = 0;
		if (pct > 100) pct = 100;
		snprintf(status_buf, sizeof(status_buf), "%s  %d%%", s_paused ? "PAUSED" : "AUTO", pct);
	}
	else
	{
		snprintf(status_buf, sizeof(status_buf), "%s", s_paused ? "PAUSED" : "AUTO");
	}
	credits_draw_text_clipped((short)(px1 - 146), (short)(px1 - 16), (real)(py1 - 21),
		px0, py0, px1, py1, small_font, 0.48f, 1, s_paused ? &gold : &cyan, status_buf);

	halo_screen_ui_offset(prev_ui_off ? TRUE : FALSE);
}

boolean faber_credits_handle_pointer(struct halo_ui_pointer const *pointer)
{
	short screen_w, px0, py0, px1, py1, vx0, vy0, vx1, vy1, sbx0, sbx1;
	short half_extra, px, py;
	short pause_x0, top_x0, cls_x0, btn_y0;
	real max_scroll;
	unsigned long now;

	if (!s_open)
		return FALSE;
	if (!pointer)
		return TRUE;

	credits_get_layout(&screen_w, &px0, &py0, &px1, &py1, &vx0, &vy0, &vx1, &vy1, &sbx0, &sbx1);
	half_extra = (short)((screen_w - 640) / 2);
	px = (short)(pointer->x + half_extra);
	py = pointer->y;
	s_hover_x = px;
	s_hover_y = py;

	now = system_milliseconds();
	max_scroll = credits_max_scroll();

	if (pointer->right_clicks > 0)
	{
		faber_credits_close();
		return TRUE;
	}

	if (pointer->wheel_steps != 0 && max_scroll > 0.5f)
	{
		s_scroll_y -= (real)pointer->wheel_steps * 34.0f;
		if (s_scroll_y < 0.0f) s_scroll_y = 0.0f;
		if (s_scroll_y > max_scroll) s_scroll_y = max_scroll;
		s_manual_pause_until_ms = now + CREDITS_MANUAL_PAUSE_MS;
		s_end_hold_ms = 0;
	}

	if (s_dragging_thumb)
	{
		if (!platform_ui_pointer_left_down())
		{
			s_dragging_thumb = FALSE;
		}
		else if (max_scroll > 0.5f)
		{
			short thumb_y0, thumb_h;
			short track_h = (short)(vy1 - vy0);

			credits_compute_thumb(vy0, vy1, max_scroll, &thumb_y0, &thumb_h);
			if (track_h > thumb_h)
			{
				real ratio = ((real)py - s_drag_grab_offset - (real)vy0) / (real)(track_h - thumb_h);
				if (ratio < 0.0f) ratio = 0.0f;
				if (ratio > 1.0f) ratio = 1.0f;
				s_scroll_y = ratio * max_scroll;
				s_manual_pause_until_ms = now + CREDITS_MANUAL_PAUSE_MS;
				s_end_hold_ms = 0;
			}
		}
		return TRUE;
	}

	/* Begin scrollbar drag on press inside scrollbar track */
	if (platform_ui_pointer_left_down() && max_scroll > 0.5f &&
		px >= (short)(sbx0 - 4) && px <= (short)(sbx1 + 4) && py >= vy0 && py <= vy1)
	{
		short thumb_y0, thumb_h;
		short track_h = (short)(vy1 - vy0);

		credits_compute_thumb(vy0, vy1, max_scroll, &thumb_y0, &thumb_h);
		s_dragging_thumb = TRUE;
		if (py >= thumb_y0 && py <= (short)(thumb_y0 + thumb_h))
			s_drag_grab_offset = (real)(py - thumb_y0);
		else
			s_drag_grab_offset = (real)thumb_h * 0.5f;
		if (track_h > thumb_h)
		{
			real ratio = ((real)py - s_drag_grab_offset - (real)vy0) / (real)(track_h - thumb_h);
			if (ratio < 0.0f) ratio = 0.0f;
			if (ratio > 1.0f) ratio = 1.0f;
			s_scroll_y = ratio * max_scroll;
			s_manual_pause_until_ms = now + CREDITS_MANUAL_PAUSE_MS;
			s_end_hold_ms = 0;
		}
		return TRUE;
	}

	if (pointer->left_clicks == 0)
		return TRUE;

	if (px < px0 || px > px1 || py < py0 || py > py1)
	{
		faber_credits_close();
		return TRUE;
	}

	btn_y0 = (short)(py0 + 11);
	pause_x0 = (short)(px1 - 154);
	top_x0   = (short)(px1 - 76);
	cls_x0   = (short)(px1 - 31);

	if (py >= btn_y0 && py <= (short)(btn_y0 + 20))
	{
		if (px >= pause_x0 && px <= (short)(pause_x0 + 72))
		{
			s_paused = !s_paused;
			s_end_hold_ms = 0;
			return TRUE;
		}
		if (px >= top_x0 && px <= (short)(top_x0 + 40))
		{
			s_scroll_y = 0.0f;
			s_manual_pause_until_ms = now + CREDITS_INIT_PAUSE_MS;
			s_end_hold_ms = 0;
			return TRUE;
		}
		if (px >= cls_x0 && px <= (short)(cls_x0 + 20))
		{
			faber_credits_close();
			return TRUE;
		}
	}

	/* Clicking inside the text area toggles pause/resume */
	if (px >= vx0 && px <= vx1 && py >= vy0 && py <= vy1)
	{
		s_paused = !s_paused;
		s_end_hold_ms = 0;
	}

	return TRUE;
}
