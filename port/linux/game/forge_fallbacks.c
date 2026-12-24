/*
FORGE_FALLBACKS.C

What the game and the port's game units ask of Forge (port/forge) on the
builds that do not compile it. Forge is built into the Windows build only
(tools/windows_build.py); the Linux, Android and web builds still compile
the units that ask after it (bots.c, menu_functions.c, randomizer.c,
ui_widget.c), so this file gives them what Forge's own would: no Forge
session, and no Forge preview picture, so the Tag Injector's own is drawn.
The Windows build compiles this file too, to nothing.
*/

#ifndef HALO_WINDOWS

/* ---------- definitions */

struct bitmap_data;

/* ---------- globals */

/* port/forge/src/forge_runtime_tags.c's: nonzero while a Forge session is
being played, which these builds never play */
int g_forge_session_enabled = 0;

/* ---------- public code */

/* port/forge/src/forge_runtime_tags.c's: the picture of the tag chosen in
Forge's menus; with none, ui_widget.c draws tag_preview_picture() */
struct bitmap_data *forge_tag_preview_get_bitmap(void)
{
	return (struct bitmap_data *)0;
}

/* port/forge/src/forge_3d_mode.c's: the Faber release string, or NULL elsewhere */
char const *forge_version_string(void)
{
	return (char const *)0;
}

/* port/forge/src/forge_runtime_tags.c's: base cache tag count before injected/loose tags */
unsigned int forge_get_base_map_tag_count(void)
{
	return 0x7FFFFFFFU;
}

int forge_ff_get_map_config_raw(unsigned char *out10, int max_bytes)
{
	(void)out10; (void)max_bytes;
	return 0;
}

int forge_ff_get_trigger_raw(int index, unsigned char *out_active, unsigned char *out_cond, unsigned char *out_act, unsigned char *out_chan, short *out_param)
{
	(void)index; (void)out_active; (void)out_cond; (void)out_act; (void)out_chan; (void)out_param;
	return 0;
}

int forge_ff_get_marker_ext(float x, float y, float z, float *out_radius, unsigned char *out_cond, unsigned char *out_act, unsigned char *out_chan)
{
	(void)x; (void)y; (void)z; (void)out_radius; (void)out_cond; (void)out_act; (void)out_chan;
	return 0;
}

int forge_ff_get_zone_markers(unsigned char ff_type, float *out_xyz3, float *out_radius, unsigned char *out_channel, int max_count)
{
	(void)ff_type; (void)out_xyz3; (void)out_radius; (void)out_channel; (void)max_count;
	return 0;
}

void forge_ui_theme_reload(void)
{
}

int forge_network_version_is_isolated(void)
{
	return 0;
}

int forge_ocem_lobby_is_active(void)
{
	return 0;
}

void forge_set_ocem_lobby_client(int active)
{
	(void)active;
}

int forge_network_version_plays(unsigned int theirs, int mcc)
{
#ifdef HALO_PORT_NETWORK_VERSION
	unsigned int oldest = mcc ? (unsigned int)HALO_PORT_NETWORK_VERSION_OLDEST_MCC : (unsigned int)HALO_PORT_NETWORK_VERSION_OLDEST;
	return theirs >= oldest && theirs <= (unsigned int)HALO_PORT_NETWORK_VERSION;
#else
	unsigned int oldest = mcc ? 44U : 43U;
	return theirs >= oldest && theirs <= 46U;
#endif
}

void forge_prespawn_prepare_map(char const *map_name)
{
	(void)map_name;
}

void forge_prespawn_dispose_map(void)
{
}

int forge_should_skip_scenario_object(void const *scenario_object, void const *palette)
{
	(void)scenario_object;
	(void)palette;
	return 0;
}

int forge_should_skip_netgame_equipment_spawn(short equipment_index, long definition_index, void const *position)
{
	(void)equipment_index;
	(void)definition_index;
	(void)position;
	return 0;
}

float forge_flyable_camera_scale(long unit_index)
{
	(void)unit_index;
	return 1.0f;
}

float forge_flyable_lift(long vehicle_index, float stock_factor)
{
	(void)vehicle_index;
	return stock_factor;
}

void forge_flyable_sweep(long vehicle_index)
{
	(void)vehicle_index;
}

int forge_server_get_edit_permission(void)
{
	return 0;
}

void forge_server_set_edit_permission(int perm)
{
	(void)perm;
}

int openforge_monitor_mode_active(void)
{
	return 0;
}

void openforge_monitor_hud_render(short width, short height)
{
	(void)width;
	(void)height;
}

#endif /* HALO_WINDOWS */
