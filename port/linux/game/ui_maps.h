/*
UI_MAPS.H

Discovery, selection, and theming state for custom Xbox (v5) and Halo Custom
Edition (v609) main-menu UI maps (port/linux/game/ui_maps.c).
*/

#ifndef __UI_MAPS_H
#define __UI_MAPS_H

/* ---------- headers */

#include <stddef.h>

/* ---------- constants */

#define UI_MAPS_MAXIMUM 256

/* ---------- prototypes/UI_MAPS.C */

/* Returns the level name to pass to game_precache_new_map() / main_new_map()
for the active display.ui_map setting, falling back to "levels\\ui\\ui" if
the configured map is missing, disabled, oversized, or previously failed to
load in this session. */
char const *ui_maps_selected_level_name(
	void);

/* If ui_maps_selected_level_name() fell back to stock ui.map, returns a
short diagnostic message explaining why; otherwise NULL. Calling this clears
the pending reason. */
char const *ui_maps_last_fallback_reason(
	void);

/* Preflight check before precaching/loading a resolved UI level name. Returns
TRUE if playable; otherwise writes a user-facing reason and returns FALSE. */
boolean ui_maps_selected_playable(
	char const *level_name,
	char *reason,
	long reason_size);

/* Records which UI level name actually loaded (or fell back to stock). */
void ui_maps_note_active_load(
	char const *level_name,
	boolean fell_back);

/* Marks `level_name` as failed for this session so fallback loads stock
"levels\\ui\\ui" without looping. */
void ui_maps_note_load_failed(
	char const *level_name);

/* TRUE when the currently active main-menu map is a custom Xbox or Custom
Edition UI map (not stock Xbox maps/ui.map). */
boolean ui_maps_active_is_custom(
	void);

/* TRUE when 2D menu chrome, accent text colors, and menu fonts should be
sampled from the loaded ui.map (display.ui_style == "map", or "auto" on any
non-stock UI map). */
boolean ui_maps_use_map_style(
	void);

/* Rescans UI maps and populates spinner labels (`values == FALSE`) or canonical
IDs (`values == TRUE`) into `out` (at most `max_count` entries). */
long ui_maps_spinner_populate(
	boolean values,
	char const **out,
	long max_count,
	char *(*alloc_fn)(long));

/* Formats the live bottom help text for the Settings -> UI screen for the
currently highlighted canonical UI map ID. */
void ui_maps_help_text(
	char const *id,
	wchar_t *out,
	long out_chars);

/* Normalizes a user-configured display.ui_map string into canonical form
("", "maps/<stem>", or "custom_maps/<stem>"). Safe when raw == out. */
void ui_maps_normalize_id(
	char const *raw,
	char *out,
	long out_size);

/* Resolves the real on-disk file path for a canonical UI map ID. Sets
*out_is_default to TRUE when the ID selects stock maps/ui.map. */
boolean ui_maps_resolve_disk_path(
	char const *id,
	char *out_path,
	long out_size,
	boolean *out_is_default);

/* Requests a live main-menu reload (consumed by main_loop_iteration() when at
the main menu, or applied on next return to the main menu). */
void ui_maps_request_reload(
	void);
boolean ui_maps_consume_reload_requested(
	void);

/* Shared UI theme bridge: returns the sampled custom ui.map accent color /
derived translucent panel fills / preferred font for the current map, with
OpenCE blue (#FF2896FF) & stock font fallbacks. */
unsigned long ui_theme_accent_color(
	void);
unsigned long ui_theme_panel_fill(
	void);
unsigned long ui_theme_panel_bottom(
	void);
long ui_theme_font(
	boolean large);

#ifdef UI_MAPS_TEST
void ui_maps_test_set_roots(
	char const *maps_dir,
	char const *custom_maps_dir,
	char const *ce_install_maps_dir);
void ui_maps_test_set_theme_link(
	char const *ui_map,
	char const *ui_style);
#endif

#endif
