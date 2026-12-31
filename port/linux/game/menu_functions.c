/*
MENU_FUNCTIONS.C

The event handler functions the menus written in XML can run besides the
game's (menu_tags.c names them; ui_widget_event_handler_function_invoke
calls them from PC_MENU_FUNCTION_BASE on):

- "port quit game" (and the PC version's "main menu quit game") quits, as
  closing the window does;
- the PC version's "profile set edit begin" begins editing a profile, as
  its settings screens need, and fails with none: the main menu's is the
  first player's, and then asks for a new one's name, as the menu's other
  items do, and its handlers open the screens that make the profile ("new
  campaign decision", after which Settings' is the one being edited); a
  game's pause menu edits the profile of the player who opened it;
- "gamespy screen init" hides the server browser's error and filter panels,
  and the title of the mode "mp type set mode" did not choose (Internet or
  LAN);
- its buttons' events: "mouse emit back event" and "mouse emit x event" push
  B and X (as the mouse does), "emit custom activation event" (an OK
  button) runs the screen's custom activation handler, "single prev cl item
  activated" (an item chosen) its list's, and its back handlers go back;
- "port setting load", on a spinner's created event, shows the value its
  setting has (or the nearest of its values): config.toml's, or for
  "profile.<field>" the controller's in the profile being edited;
- "port setting save", on its deleted event, writes the value shown back,
  if the player changed it;
- the settings screens' (tools/port_settings.py): "port settings save"
  (OK) writes those changed and applies the window's (the rest follow
  config.toml themselves), "port settings defaults" shows the defaults,
  "port settings keep" (before one of the screen's pages opens in its
  place) keeps the values changed for the screen made again on the way
  back, "port settings help" the help of the row chosen (and Video Setup's
  Resolution or Window Size, for the display mode shown; Extra Effects' HDR
  Calibration only with an HDR display);
- HDR Calibration's: "port hdr calibration" has the renderer draw the
  pattern of the row chosen, at the peak and paper white its rows show,
  which the display takes while the screen is drawn;
- Controls Setup's: the keyboard and mouse's controls, two bindings each,
  shown a group at a time ("controls update menu"); "controls begin
  binding" takes the next key or button pressed for the binding left and
  right choose ("controls binding slot"); OK ("controls screen change set")
  writes them, "controls screen defaults" shows the defaults.

A spinner's values are its strings' (setting= and values= in its <widget>,
menu_tags.c's pc_menu_setting).

The PC version's campaign menus, on player 1's profile (the active one, else
the one last used, else the first) and the game's saved game in it:
- "campaign menu continue" goes on with the saved game;
- New Game's list of levels ("initialize sp level list solo", "solo map
  list update", "solo level set map") has those the profile has reached, and
  marks those it has finished on Normal, Heroic and Legendary, as the
  Xbox's list does; a level chosen there starts anew, whatever saved game
  is in it (the PC version's New Game: Continue and Load Game go on with
  one). Its first row's chooser shows MULTIPLAYER's maps
  instead, one chosen played alone at once;
- the difficulty menu: "difficulty item select" (a difficulty chosen) and
  "set difficulty" (its OK button: the difficulty shown) start the game;
- Load Game's list ("load game menu init", "load game list update", "load
  game menu activated") has each profile's saved game, and "load game menu
  delete request" and "delete finish" delete one.
The Xbox's functions of those names take the Xbox's widgets (a spinner of
levels, the difficulty list itself), so ours run instead (menu_tags.c).

Co-op (the Xbox's Cooperative Play, Multiplayer's CO-OP CAMPAIGN): "port coop
begin" makes two players, player 1 on its profile; "port coop player 2"
gives player 2 the profile chosen and the controller that chose it; then the
campaign's New Game and difficulty start the game for both.

The rest are the PC version's, which its menus (port/assets/menus/ce)
name and the Xbox's has not: they do nothing yet, and succeed, so that what
their handlers open opens.
*/

#include "cseries.h"
#include "memory/byte_swapping.h"
#include "lighting_menu.h"
#include "modern_shadows.h"
#include "cseries/errors.h"

#include "input/input.h"
#include "input/input_abstraction.h"
#include "interface/event_manager.h"
#include "interface/player_ui.h"
#include "interface/ui_widget.h"
#include "bitmaps/bitmap_group.h"
#include "bitmaps/bitmaps.h"
#include "rasterizer/xbox/rasterizer_xbox_hardware_bitmaps.h"
#include "interface/ui_widget_event_handler_functions.h"
#include "math/integer_math.h"
#include "main/main.h"
#include "networking/network_game_manager.h"
#include "rasterizer/rasterizer.h"
#include "saved games/player_profile.h"
#include "bitmaps/bitmap_group.h"
#include "bitmaps/bitmaps.h"
#include "rasterizer/xbox/rasterizer_xbox_hardware_bitmaps.h"
#include "tag_files/tag_groups.h"
#include "text/text_group.h"
#include "text/unicode.h"

#include "halo_menus.h"
#include "halo_ui_theme.h"
#include "hud_theme_bridge.h"
#include "ui_live_editor.h"
#include "halo_ui_pointer.h"
#include "controller_remap.h"
#include "ui_maps.h"
#include "custom_edition_cache.h"
#include "custom_edition_menu.h"
#include "cache/cache_files.h"
#include "saved games/game_state.h"
#include "saved games/saved_game_files.h"
#include "bitmaps/bitmap_group_lookup.h"
#include "mcc_ui.h"
#include "mcc_pause.h"
#include "custom_edition_maps.h"
#include "mcc_maps.h"
#include "yelo_maps.h"
#include "mcc_progress.h"
#include "mcc_menu_text.h"
#include "mcc_share.h"
#include "mcc_share_menu.h"
#include "mcc_cache.h"
#include "mcc_workshop.h"
#include "game_modes.h"
#include "network_voice.h"
#include "network_replay.h"
#include "network_preview.h"
#include "network_lobby.h"
#include "network_chat.h"
#include "network_map_vote.h"
#include "mcc_server.h"
#include "menu_lobby.h"
#include "menu_map_vote.h"
#include "menu_map_selection.h"
#include "text/draw_string.h"
/* (internet play's server browser: the platform layer's) */
#include "../src/p2p.h"
/* (the server browser's master servers, and Server Setup's publisher key) */
#include "../src/master_list.h"
#include "../src/player_link.h" /* port: port/linux/src/player_link.c */
#include "../src/server_master.h"
#include "../src/server_json.h"
#include "../src/steam_screen.h" /* port: the Steam Workshop screen, port/linux/src/steam_screen.c */
#include "../src/workshop_authors.h"
#include "text_filter.h"
#include "halo_firefight.h"
#include "halo_skulls.h"
extern int g_forge_session_enabled;
#include "campaign_score.h"
#include "bots.h"
#include "mendicant/mendicant.h" /* port: Campaign AI's settings: mendicant_settings_changed */
#include "recast_halo.h" /* port: Recast NavMesh settings: recast_halo_settings_changed */
#include "tag_injector.h"
#include "../src/port_tag_profiles.h"
#include "network_replay.h"
#include "community.h"
#include "faber_events.h"
#include "faber_armor.h"
#include "faber_social.h"
#include "faber_guide.h"
#include "faber_credits.h"
#include "menu_chief.h"
#include "launchpad_mode.h"
#include "opensauce_hs.h"
#include "spv3_coop.h"
#include "spv3_maps.h"

#include <ctype.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <xtl.h>

/* the platform layer's (port/linux/src) */
void platform_log(char const *format, ...);
void platform_request_quit(void);
char const *pc_menu_function_name(long function_index);
char const *pc_menu_game_data_input_name(long function_index);
void event_manager_post_button(short controller_index, short button_index);
long config_integer(char const *name);
int config_text(char const *name, char *text, unsigned int size);
int config_write(char const *name, char const *value);
int config_boolean(char const *name);
long config_integer(char const *name);
int config_write_boolean(const char *name, int value);
int config_default(char const *name, char *text, unsigned int size);
char const *config_string(char const *name);
int config_profile_text(char const *folder, char const *name, char *text, unsigned int size);
int config_profile_write(char const *folder, char const *name, char const *value);
void platform_display_apply(void);
int halo_hdr_calibration_available(void);
void halo_hdr_calibration_show(int pattern, int paper_white, int peak_brightness);
void platform_binding_capture_begin(void);
int platform_binding_capture_poll(int *input);
void platform_binding_capture_cancel(void);
void halo_input_name(int input, char *name, unsigned int size);
void halo_input_shown_name(char const *binding, char *shown, unsigned int size);
short pc_menu_string_index(long definition_index);
/* cseries_windows.c's */
unsigned long system_milliseconds(void);
/* the link page (port/linux/src/link_page.c), the Switch's and the PS5's:
Direct Link's way in for an invite link, with its QR code */
#if defined(HALO_SWITCH) || defined(HALO_PS5)
#define LINK_PAGE 1
#endif
void link_page_wanted(void);
char const *link_page_address(void);
int link_page_qr_size(void);
int link_page_qr_dark(int x, int y);
int link_page_text_qr(char const *text);
int link_page_text_qr_dark(int x, int y);

/* the game's (port) */
boolean ui_widget_port_dispatch_event(struct widget_instance *widget, short event_type, short controller_index,
	boolean *deleted);
void ui_widget_port_go_back(struct widget_instance *widget);
boolean ui_widget_port_going_back(void);
short ui_widget_port_list_index(struct widget_instance *list_widget);
boolean ui_widget_port_saved_game(char const **map_name, short *level, short *difficulty);
char const *ui_widget_event_handler_function_name(long function_index);
short main_get_solo_level_from_name(char const *name);
char player_name_character_ascii(wchar_t character);
boolean player_name_clean(wchar_t *name, long count);
short players_port_local_player_count(void);
void pc_menu_widget_set_size(long tag, short width, short height);
static struct widget_instance *screen_of(struct widget_instance *widget);
static boolean screen_is_modern(struct widget_instance const *screen);

extern char *tag_get_name(long tag_index);
boolean pc_menu_tag(long tag_index);
boolean pc_menu_event_function_invoke(struct widget_instance *widget, struct event_record *event,
	long function_index, boolean *widget_deleted);
void pc_menu_game_data_function_invoke(struct widget_instance *widget, long function);

boolean pc_menu_team_set(struct widget_instance *widget, struct event_record *event, char team);

/* ---------- constants */

#define MAXIMUM_STRINGS 64
/* the PC version's custom activation event (this engine never sends it) */
#define EVENT_CUSTOM_ACTIVATION 32
#define BUTTON_A 0
#define BUTTON_B 1
#define BUTTON_X 2
#define BUTTON_Y 3
#define BUTTON_START 12

enum
{
	_pc_menu_function_quit_game,
	_pc_menu_function_setting_load,
	_pc_menu_function_setting_save,
	NUMBER_OF_PC_MENU_FUNCTIONS
};

/* ---------- structures */

/* a widget, as ui_widget.c has it */
struct widget_instance
{
	long definition_tag_index;
	char const *name;
	short local_player_index;
	short horizontal_offset;
	short vertical_offset;
	short type;
	boolean visible;
	boolean render_regardless_of_controller_index;
	boolean disabled;
	boolean pause_game_time;
	boolean delete_recursion_lock;
	boolean widget_is_error_dialog;
	boolean close_if_local_player_controller_present;
	byte pad17;
	long creation_time;
	unsigned long milliseconds_to_auto_close;
	unsigned long auto_close_fade_time;
	real alpha_modifier;
	struct widget_instance *previous;
	struct widget_instance *next;
	struct widget_instance *parent;
	struct widget_instance *child;
	struct widget_instance *focused_child;
	union
	{
		struct
		{
			wchar_t *text;
			short string_list_index;
		} text_box;
		struct
		{
			short selected_index;
			short last_list_tab_direction;
			void *list_items;
			word number_of_items;
			struct widget_instance *extended_description;
			wchar_t *item_text;
		} list;
	} parameters;
	struct
	{
		short current_frame_index;
		short first_frame_index;
		short last_frame_index;
		short number_of_sprite_frames;
	} animation;
};

typedef char verify_widget_instance_size[
	sizeof(struct widget_instance) == 0x58 ? 1 : -1];
typedef char verify_widget_instance_child_offset[
	offsetof(struct widget_instance, child) == 0x34 ? 1 : -1];
typedef char verify_widget_instance_parent_offset[
	offsetof(struct widget_instance, parent) == 0x30 ? 1 : -1];
typedef char verify_widget_instance_selected_index_offset[
	offsetof(struct widget_instance, parameters.list.selected_index) == 0x3C ? 1 : -1];
typedef char verify_widget_instance_number_of_items_offset[
	offsetof(struct widget_instance, parameters.list.number_of_items) == 0x44 ? 1 : -1];
typedef char verify_widget_instance_animation_offset[
	offsetof(struct widget_instance, animation) == 0x50 ? 1 : -1];

/* menu_tags.c's */
struct pc_menu_setting
{
	long definition_index;
	char const *setting;
	long value_count;
	char const *values[MAXIMUM_STRINGS];
	short loaded_index;
	short kept_index;
};

struct pc_menu_setting *pc_menu_setting_get(long definition_index);

/* ---------- private code */

static boolean campaign_profile(short controller, struct player_profile *profile);

static boolean text_is_number(char const *text, double *number)
{
	char *end;

	*number = strtod(text, &end);
	return *text && !*end;
}

/* Both reticle spinners offer 50% to 200% in steps of ten. Keep a size from
config.toml selectable even when it falls between or outside those presets. */
boolean pc_menu_custom_reticle_size(char *value, char *label, unsigned int capacity)
{
	double multiple;
	long tenths;

	if (!config_text("display.reticle_scale", value, capacity) ||
		!text_is_number(value, &multiple) || !(multiple >= 0.25 && multiple <= 4.0))
		return FALSE;
	tenths = (long)(multiple * 10.0 + 0.5);
	if (tenths >= 5 && tenths <= 20 && multiple == tenths / 10.0)
		return FALSE;
	snprintf(label, capacity, "%.15g%%", multiple * 100.0);
	return TRUE;
}

/* whether the widget is one of a spinner's items, which the game makes of
its strings from its own definition, handlers and all (ui_widget.c,
ui_widget_load_children_recursive) */
static boolean spinner_item(struct widget_instance const *widget)
{
	return widget->parent && widget->parent->definition_tag_index == widget->definition_tag_index;
}

/* the value shown for the setting's: the same one, else the nearest number;
a word with "-" before it (network.browser_sort's order reversed: "-players")
the word's */
static short setting_value_index(struct pc_menu_setting const *setting, char const *current)
{
	double current_number, value_number, distance = 0.0;
	short index, nearest = 0;

	for (index = 0; index < setting->value_count; index++)
	{
		if (!_stricmp(setting->values[index], current))
			return index;
	}
	if (current[0] == '-' && !text_is_number(current, &current_number))
	{
		for (index = 0; index < setting->value_count; index++)
		{
			if (!_stricmp(setting->values[index], current + 1))
				return index;
		}
	}
	if (!text_is_number(current, &current_number))
		return 0;
	for (index = 0; index < setting->value_count; index++)
	{
		if (text_is_number(setting->values[index], &value_number))
		{
			double gap = value_number > current_number ? value_number - current_number : current_number - value_number;

			if (index == 0 || gap < distance)
			{
				distance = gap;
				nearest = index;
			}
		}
	}
	return nearest;
}

/* the profile's settings ("profile.<field>"): those of the controller in
the profile being edited */
static struct
{
	char const *name;
	short field;
	/* its default (player_profile.c's new profile's) */
	byte default_value;
} const profile_settings[] =
{
	{ "profile.look_sensitivity", 0, 3 },
	{ "profile.invert_look", 1, FALSE },
	{ "profile.flight_inversion", 2, FALSE },
	{ "profile.autocenter", 3, FALSE },
	{ "profile.button_preset", 4, 0 },
	{ "profile.joystick_preset", 5, 0 },
	{ "profile.vibration", 6, TRUE },
	{ "profile.ingame_help", 7, TRUE },
};

static byte *profile_setting_field(struct player_profile *profile, short field)
{
	struct player_profile_controller_settings *controls = &profile->controller_settings;

	switch (field)
	{
	case 0: return &controls->look_sensitivity;
	case 1: return (byte *)&controls->invert_look;
	case 2: return (byte *)&controls->flight_stick_aircraft_controls;
	case 3: return (byte *)&controls->autocenter;
	case 4: return &controls->button_preset;
	case 5: return &controls->joystick_preset;
	case 6: return (byte *)&controls->vibration_disabled;
	case 7: return (byte *)&controls->ingame_help_disabled;
	}
	return NULL;
}

static boolean profile_setting_boolean(short field)
{
	return field != 0 && field != 4 && field != 5;
}

/* the folder of the profile whose own settings (its keys, its mouse's and
its gyroscope's: port/linux/src/port_config.h) the menus show and write: the
one being edited, else player 1's; NULL for none, and config.toml's */
static char const *settings_profile_folder(void)
{
	static char folder[1024];
	long index = player_ui_get_edit_player_profile() ?
		player_ui_get_edit_profile_index() : player_ui_get_active_player_profile_index(0);

	return player_ui_get_profile_settings_folder(index, folder, sizeof(folder)) ? folder : NULL;
}

/* a setting's value as text, or (default_value) its default: config.toml's
(or the profile's own settings.toml's), or the profile's */
static boolean setting_text(char const *name, char *text, unsigned int size, boolean default_value)
{
	short index;
	int grouped = lighting_menu_text(name, text, size, default_value);
	if (grouped >= 0) return grouped;

	/* (DISCORD ACCOUNT's LINK: no change, until one is chosen; the master a
	server that refused this machine for its VPN is listed by, chosen
	already, player_link.c) */
	if (!strcmp(name, "link.action"))
	{
		int needed = default_value ? -1 : player_link_needed_master();

		if (needed >= 0)
			snprintf(text, size, "link_%d", needed + 1);
		else
			snprintf(text, size, "none");
		return TRUE;
	}
	if (strncmp(name, "profile.", 8))
	{
		if (!(default_value ? config_default(name, text, size) :
			config_profile_text(settings_profile_folder(), name, text, size)))
		{
			return FALSE;
		}
		if (!default_value && !strcmp(name, "display.ui_map"))
			ui_maps_normalize_id(text, text, (long)size);
		if (!strcmp(name, "display.modern_shadows") && !strcmp(text, "soft") && !modern_shadows_soft_available())
			snprintf(text, size, "hard");
		if (!strcmp(name, "display.shadow_resolution") && !default_value && config_integer(name) > 4096)
			snprintf(text, size, "4096");
		/* (display.mode empty: display.fullscreen's, as the window has it:
		sdl_platform.c) */
		if (!strcmp(name, "display.mode") && !text[0])
			snprintf(text, size, "%s", default_value || config_boolean("display.fullscreen") ? "borderless" : "windowed");
		/* (display.window_size empty: 640x480 times display.window_scale, as
		older versions set it) */
		if (!strcmp(name, "display.window_size") && !text[0])
		{
			char scale_text[32] = "";
			long scale;

			if (default_value)
				config_default("display.window_scale", scale_text, sizeof(scale_text));
			else
				config_text("display.window_scale", scale_text, sizeof(scale_text));
			scale = atol(scale_text);
			if (scale < 1)
				scale = 1;
			snprintf(text, size, "%ldx%ld", 640 * scale, 480 * scale);
		}
		return TRUE;
	}
	for (index = 0; index < NUMBEROF(profile_settings); index++)
	{
		struct player_profile *profile = player_ui_get_edit_player_profile();
		short field = profile_settings[index].field;
		long value;

		if (strcmp(name, profile_settings[index].name))
			continue;
		if (default_value)
			value = profile_settings[index].default_value;
		else if (profile && profile_setting_field(profile, field))
			value = *profile_setting_field(profile, field);
		else
			return FALSE;
		/* (vibration and help are kept as their opposites) */
		if (!default_value && (field == 6 || field == 7))
			value = !value;
		if (profile_setting_boolean(field))
			snprintf(text, size, "%s", value ? "true" : "false");
		else
			snprintf(text, size, "%ld", value);
		return TRUE;
	}
	return FALSE;
}

static boolean setting_write(char const *name, char const *value)
{
	short index;
	int grouped = lighting_menu_write(name, value);
	if (grouped >= 0) return grouped;

	/* (DISCORD ACCOUNT's LINK: done, not written: the master's page opened
	in the browser, or the account forgotten, player_link.c) */
	if (!strcmp(name, "link.action"))
	{
		if (!strncmp(value, "link_", 5))
			player_link_begin(atoi(value + 5) - 1);
		else if (!strcmp(value, "unlink"))
			player_link_unlink();
		return TRUE;
	}
	if (strncmp(name, "profile.", 8))
		return config_profile_write(settings_profile_folder(), name, value);
	for (index = 0; index < NUMBEROF(profile_settings); index++)
	{
		struct player_profile *profile = player_ui_get_edit_player_profile();
		short field = profile_settings[index].field;
		byte *place;
		long number;

		if (strcmp(name, profile_settings[index].name))
			continue;
		if (!profile || !(place = profile_setting_field(profile, field)))
			return FALSE;
		number = profile_setting_boolean(field) ? !strcmp(value, "true") : atol(value);
		if (field == 6 || field == 7)
			number = !number;
		*place = (byte)number;
		return TRUE;
	}
	return FALSE;
}

static boolean setting_load(struct widget_instance *widget)
{
	struct pc_menu_setting *setting = pc_menu_setting_get(widget->definition_tag_index);
	char current[300];
	short kept_loaded_index;

	if (spinner_item(widget))
		return TRUE;
	if (!setting || !setting_text(setting->setting, current, sizeof(current), FALSE))
		return FALSE;
	kept_loaded_index = setting->loaded_index;
	setting->loaded_index = setting_value_index(setting, current);
	if (setting->loaded_index < (short)widget->parameters.list.number_of_items)
		widget->parameters.list.selected_index = setting->loaded_index;
	/* (DISCORD ACCOUNT's LINK: an action, loaded as no change, so OK does
	the master chosen already, setting_text's) */
	if (!strcmp(setting->setting, "link.action"))
		setting->loaded_index = setting_value_index(setting, "none");
	/* (the value "port settings keep" kept: shown once, when the screen is
	gone back to, not opened afresh after the menus closed on its page, and
	not if the page saved the setting, as HDR Calibration saves Extra
	Effects') */
	if (setting->kept_index != NONE && setting->kept_index < (short)widget->parameters.list.number_of_items &&
		setting->loaded_index == kept_loaded_index && ui_widget_port_going_back())
		widget->parameters.list.selected_index = setting->kept_index;
	setting->kept_index = NONE;
	return TRUE;
}

static boolean setting_save(struct widget_instance *widget)
{
	struct pc_menu_setting *setting = pc_menu_setting_get(widget->definition_tag_index);
	int written;

	if (spinner_item(widget))
		return TRUE;
	if (!setting || setting->loaded_index == NONE || widget->parameters.list.selected_index < 0 ||
		widget->parameters.list.selected_index >= setting->value_count)
		return FALSE;
	if (widget->parameters.list.selected_index == setting->loaded_index)
		return TRUE;
	written = lighting_menu_write(setting->setting, setting->values[widget->parameters.list.selected_index]);
	if (written < 0)
		written = config_profile_write(settings_profile_folder(), setting->setting,
			setting->values[widget->parameters.list.selected_index]);
	if (!written)
	{
		platform_log("menus: could not write %s", setting->setting);
		return FALSE;
	}
	platform_log("menus: %s = %s (from the next start)", setting->setting, setting->values[widget->parameters.list.selected_index]);
	setting->loaded_index = widget->parameters.list.selected_index;
	return TRUE;
}

static short controller_of(struct widget_instance const *widget)
{
	return widget->local_player_index >= 0 && widget->local_player_index < 4 ? widget->local_player_index : 0;
}

/* the controller the event came from, else the widget's */
static short event_controller(struct widget_instance const *widget, struct event_record const *event)
{
	return event && event->controller_index >= 0 && event->controller_index < 4 ?
		event->controller_index : controller_of(widget);
}

/* runs the custom activation handler of the widget's list, or the nearest
of its parents' that has one (widget_deleted: the widget went with its
screen) */
static boolean item_activated(struct widget_instance *widget, short controller, boolean *widget_deleted)
{
	struct widget_instance *parent;

	for (parent = widget->parent; parent; parent = parent->parent)
	{
		boolean deleted;

		if (ui_widget_port_dispatch_event(parent, EVENT_CUSTOM_ACTIVATION, controller, &deleted))
		{
			if (deleted)
				*widget_deleted = TRUE;
			return TRUE;
		}
	}
	return FALSE;
}

/* whether the multiplayer menu's choice was LAN, not Internet (mp type set
mode) */
static boolean lan_mode;

/* hides the descendants of the widget with the name */
static void hide_named(struct widget_instance *widget, char const *name)
{
	struct widget_instance *child;

	for (child = widget->child; child; child = child->next)
	{
		if (!strcmp(child->name, name))
			child->visible = FALSE;
		hide_named(child, name);
	}
}

/* the server browser's panels for errors and filters are hidden until they
are wanted, and its title is Internet's or LAN's (gamespy screen init) */
static void server_browser_initialize(struct widget_instance *screen)
{
	struct widget_instance *child;

	hide_named(screen, lan_mode ? "header_internet" : "header_lan");
	/* (a widget's name is its definition's: the last part of ours) */
	for (child = screen->child; child; child = child->next)
	{
		if (!strcmp(child->name, "gamespy_error_fullscreen") || !strcmp(child->name, "filters_screen"))
		{
			child->visible = FALSE;
			if (screen->focused_child == child)
				screen->focused_child = NULL;
		}
	}
	for (child = screen->child; child && !screen->focused_child; child = child->next)
	{
		if (child->visible && child->type == 3)
			screen->focused_child = child;
	}
}

/* begins editing player 1's profile (as the campaign has it); FALSE if
there is none */
boolean pc_menu_profile_edit_begin(void)
{
	struct player_profile profile;

	if (!campaign_profile(0, &profile))
		return FALSE;
	player_ui_begin_editing_profile(player_ui_get_active_player_profile_index(0));
	return TRUE;
}

/* the game's own function of the name (as its tags name it), run for the
widget: for ours of a name of the game's, which do more than it */
static boolean game_function(char const *name, struct widget_instance *widget, struct event_record *event,
	boolean *widget_deleted)
{
	char const *function;
	long index;

	for (index = 0; (function = ui_widget_event_handler_function_name(index)) != NULL; index++)
	{
		if (!strcmp(function, name))
			return ui_widget_event_handler_function_invoke(widget, event, (word)index, widget_deleted);
	}
	return FALSE;
}

/* "profile set edit begin": Settings, the main menu's and a game's pause
menu's. With no profile, the main menu's asks for a new one's name, as the
menu's other items do ("new game if no plyr profiles"), and fails: the
screens its handler then opens make the profile and edit it
(new_profile_decision). Without the name asked, they made none, and showed
"new campaign decision" as failed. The pause menu's has no such screens,
and only fails. The main menu's is player 1's profile. The pause menu's is
the profile of the player who opened it (split screen's second player has
their own). */
static boolean profile_edit_begin(struct widget_instance *widget, struct event_record *event,
	boolean *widget_deleted)
{
	if (!main_menu_is_active())
	{
		short controller = controller_of(widget);
		long index = player_ui_get_active_player_profile_index(controller);
		struct player_profile profile;

		if (index != NONE && player_profile_get(index, &profile))
		{
			player_ui_begin_editing_profile(index);
			return TRUE;
		}
		return FALSE;
	}
	if (pc_menu_profile_edit_begin())
		return TRUE;
	/* (a press: the profile is made on its controller) */
	if (main_menu_is_active() && event && event->controller_index >= 0 && event->controller_index < 4)
		game_function("new campaign chosen", widget, event, widget_deleted);
	return FALSE;
}

/* "new campaign decision" (the screen after a new profile's name, each of
the main menu's items having its own): the game's makes the profile, if the
name was entered. Settings' then begins editing it: the PC version's screens
open Settings with nothing more run, and its screen closes at once with no
profile being edited ("close if not editing profile"). */
static boolean new_profile_decision(struct widget_instance *widget, struct event_record *event,
	boolean *widget_deleted)
{
	if (!game_function("new campaign decision", widget, event, widget_deleted))
		return FALSE;
	return strcmp(widget->name, "settings_creating_profile") || pc_menu_profile_edit_begin();
}

/* ---------- the campaign */

/* the rows of its lists (main_menu/new_select/list_item_0 to 10) */
#define MAXIMUM_ROWS 11
/* its strings' and sp_levels' entries past the levels': a level not
reached, and (map_data) a saved game on the level */
#define LEVEL_UNAVAILABLE 10
#define LEVEL_IN_PROGRESS 11
#define ROW_TEXT_LENGTH 64
#define MAXIMUM_PROFILES 32
#define SOUND_ERROR 4
#define SOUND_CURSOR 1
#define SOUND_FORWARD 2
#define SOUND_BACK 3

/* (an index whose profile reads: saved_game_files.c's) */
#define PROFILE_VALID_BIT 0x80000000UL

struct campaign_level
{
	boolean available;
	/* finished on Normal, Heroic, Legendary (difficulty_options_small's
	frames 1 to 3) */
	boolean finished[3];
};

struct campaign_saved_game
{
	long profile_index;
	wchar_t profile_name[MAXIMUM_PLAYER_PROFILE_NAME_LENGTH + 1];
	short level;
	short difficulty;
};

static struct
{
	struct campaign_level levels[NUMBER_OF_SINGLE_PLAYER_LEVELS];
	/* player 1's saved game's level, else NONE */
	short saved_level;
	/* the level and saved game the lists' descriptions last showed */
	short shown_level;
	short shown_saved_game;
	/* Load Game's */
	struct campaign_saved_game saved_games[MAXIMUM_ROWS];
	short saved_game_count;
	short saved_game_to_delete;
} campaign;

/* MCC checkpoint identities are independent of the stock campaign's level
 * numbers. Only MCC rows use this additional storage. */
static char mcc_saved_game_names[MAXIMUM_ROWS][256];

/* the descendant of the widget with the name (a widget's name is its
definition's: the last part of ours), the nth of them */
static struct widget_instance *descendant(struct widget_instance *widget, char const *name, long *nth)
{
	struct widget_instance *child;

	for (child = widget->child; child; child = child->next)
	{
		struct widget_instance *found;

		if (!strcmp(child->name, name) && (*nth)-- == 0)
			return child;
		found = descendant(child, name, nth);
		if (found)
			return found;
	}
	return NULL;
}

static struct widget_instance *named(struct widget_instance *widget, char const *name, long nth)
{
	return widget ? descendant(widget, name, &nth) : NULL;
}

/* the text box's own text (as the server list sets its items'), in a
buffer of length characters (made the first time: a text box is always
given the same length) */
static void text_set_length(struct widget_instance *text_box, wchar_t const *text, short length)
{
	if (!text_box)
		return;
	if (!text_box->parameters.text_box.text)
	{
		text_box->parameters.text_box.text = ui_widget_realloc(NULL, length * sizeof(wchar_t),
			__FILE__, __LINE__);
	}
	else
	{
		short i;

		for (i = 0; i < length - 1 && text[i] && text_box->parameters.text_box.text[i] == text[i]; i++)
			;
		if (text_box->parameters.text_box.text[i] == (i < length - 1 ? text[i] : 0))
			return;
	}
	if (text_box->parameters.text_box.text)
	{
		ustrncpy(text_box->parameters.text_box.text, text, length - 1);
		text_box->parameters.text_box.text[length - 1] = 0;
	}
}

static void text_set(struct widget_instance *text_box, wchar_t const *text)
{
	text_set_length(text_box, text, ROW_TEXT_LENGTH);
}

/* ---------- Map Card theme overrides (map_cards.toml, bound to canonical map IDs) */

static char s_active_mc_id[64];
static char s_active_mc_def_name[96];
static char s_active_mc_def_desc[384];
static struct widget_instance *s_active_mc_pic_widget;
static boolean s_active_mc_data_suppressed;
static long s_mc_applied_pic_def = NONE;
static char s_mc_applied_pic_id[64];
static unsigned long s_mc_applied_theme_gen;
static unsigned long s_mc_applied_preview_gen;
static wchar_t s_mc_render_name_w[128];
static wchar_t s_mc_render_desc_w[400];

static void mc_utf8_to_wide(char const *utf8, wchar_t *out, unsigned long out_len, boolean convert_newlines)
{
	unsigned long j = 0;
	unsigned char const *s = (unsigned char const *)utf8;

	if (!out || out_len == 0)
		return;
	if (!s)
	{
		out[0] = 0;
		return;
	}
	while (*s && j + 1 < out_len)
	{
		unsigned int cp;
		if (*s < 0x80)
		{
			cp = *s++;
			if (cp == '\n' && convert_newlines && (j == 0 || out[j - 1] != L'\r'))
			{
				if (j + 2 < out_len)
					out[j++] = L'\r';
				cp = L'\n';
			}
		}
		else if ((*s & 0xE0) == 0xC0 && (s[1] & 0xC0) == 0x80)
		{
			cp = ((unsigned int)(s[0] & 0x1F) << 6) | (unsigned int)(s[1] & 0x3F);
			s += 2;
		}
		else if ((*s & 0xF0) == 0xE0 && (s[1] & 0xC0) == 0x80 && (s[2] & 0xC0) == 0x80)
		{
			cp = ((unsigned int)(s[0] & 0x0F) << 12) | ((unsigned int)(s[1] & 0x3F) << 6) | (unsigned int)(s[2] & 0x3F);
			s += 3;
		}
		else
		{
			cp = '?';
			s++;
		}
		out[j++] = (wchar_t)(cp <= 0xFFFF ? cp : '?');
	}
	out[j] = 0;
}

static void mc_wide_to_utf8(wchar_t const *w, char *out, unsigned long out_len)
{
	unsigned long j = 0;

	if (!out || out_len == 0)
		return;
	if (!w)
	{
		out[0] = 0;
		return;
	}
	while (*w && j + 4 < out_len)
	{
		unsigned int cp = (unsigned int)(unsigned short)*w++;
		if (cp == '\r')
			continue;
		if (cp < 0x80)
			out[j++] = (char)cp;
		else if (cp < 0x800)
		{
			out[j++] = (char)(0xC0 | (cp >> 6));
			out[j++] = (char)(0x80 | (cp & 0x3F));
		}
		else
		{
			out[j++] = (char)(0xE0 | (cp >> 12));
			out[j++] = (char)(0x80 | ((cp >> 6) & 0x3F));
			out[j++] = (char)(0x80 | (cp & 0x3F));
		}
	}
	out[j] = 0;
}

static int mc_read_png_dims(unsigned char const *data, unsigned long size, unsigned long *out_w, unsigned long *out_h)
{
	if (!data || size < 24 || data[0] != 0x89 || data[1] != 'P' || data[2] != 'N' || data[3] != 'G')
		return 0;
	*out_w = ((unsigned long)data[16] << 24) | ((unsigned long)data[17] << 16) |
		((unsigned long)data[18] << 8) | (unsigned long)data[19];
	*out_h = ((unsigned long)data[20] << 24) | ((unsigned long)data[21] << 16) |
		((unsigned long)data[22] << 8) | (unsigned long)data[23];
	return *out_w > 0 && *out_h > 0;
}

static int mc_resolve_canonical_id(short level, short map_display, char *out_id, unsigned long out_size)
{
	if (!out_id || out_size == 0)
		return 0;
	out_id[0] = 0;
	if (level != NONE)
	{
		if (level >= 0 && level < NUMBER_OF_SINGLE_PLAYER_LEVELS)
		{
			char const *cid = ui_theme_campaign_map_id(level);
			if (cid && cid[0])
			{
				snprintf(out_id, out_size, "%s", cid);
				return 1;
			}
		}
		else if (level > LEVEL_IN_PROGRESS)
		{
			char const *lname = custom_edition_maps_level_name(level);
			if (lname && lname[0])
			{
				ui_theme_canonical_map_id(lname, out_id, out_size);
				return out_id[0] != 0;
			}
		}
	}
	if (map_display != NONE)
	{
		if (map_display >= 0 && map_display < 19)
		{
			char const *mid = ui_theme_stock_mp_map_id(map_display);
			if (mid && mid[0])
			{
				snprintf(out_id, out_size, "%s", mid);
				return 1;
			}
		}
		else
		{
			short camp_lvl = custom_edition_maps_campaign_level(map_display);
			if (camp_lvl >= 0 && camp_lvl < NUMBER_OF_SINGLE_PLAYER_LEVELS)
			{
				char const *cid = ui_theme_campaign_map_id(camp_lvl);
				if (cid && cid[0])
				{
					snprintf(out_id, out_size, "%s", cid);
					return 1;
				}
			}
			else
			{
				char const *lname = custom_edition_maps_level_name(map_display);
				if (lname && lname[0])
				{
					ui_theme_canonical_map_id(lname, out_id, out_size);
					return out_id[0] != 0;
				}
			}
		}
	}
	return 0;
}

static void mc_fetch_default_text(char const *pc_tag, char const *xbox_tag, short idx, char *out, unsigned long out_len)
{
	long tag_index;
	wchar_t const *s;

	if (!out || out_len == 0)
		return;
	out[0] = 0;
	if (idx == NONE)
		return;
	tag_index = pc_tag ? tag_loaded('ustr', pc_tag) : NONE;
	if (tag_index == NONE && xbox_tag)
		tag_index = tag_loaded('ustr', xbox_tag);
	if (tag_index == NONE)
		return;
	s = unicode_string_list_get_string(tag_index, idx);
	if (s && s != (wchar_t const *)-1 && wcsncmp(s, L"<missing string>", 16) != 0)
		mc_wide_to_utf8(s, out, out_len);
}

extern boolean ui_widget_live_set_preview_png(
	struct widget_instance *w,
	unsigned char const *png_data,
	unsigned long png_size,
	unsigned long width,
	unsigned long height);
extern void ui_widget_live_clear_preview_png(struct widget_instance *w);

static void mc_apply_picture(struct widget_instance *pic_w, char const *map_id)
{
	unsigned char const *preview_bytes = NULL;
	unsigned long preview_size = 0;
	unsigned long preview_gen = 0;
	unsigned long theme_gen = ui_theme_generation();
	struct ui_theme_map_card_override const *mc;
	unsigned char *disk_bytes = NULL;
	unsigned long disk_size = 0;
	unsigned char const *use_bytes = NULL;
	unsigned long use_size = 0;
	unsigned long pw = 0, ph = 0;

	if (!pic_w || pic_w->definition_tag_index == NONE)
		return;
	if (!map_id || !map_id[0])
	{
		if (s_mc_applied_pic_def == pic_w->definition_tag_index)
		{
			ui_widget_live_clear_preview_png(pic_w);
			s_mc_applied_pic_def = NONE;
			s_mc_applied_pic_id[0] = 0;
		}
		return;
	}

	preview_bytes = ui_live_editor_map_card_preview_png(map_id, &preview_size, &preview_gen);
	if (s_mc_applied_pic_def == pic_w->definition_tag_index &&
		strcmp(s_mc_applied_pic_id, map_id) == 0 &&
		s_mc_applied_theme_gen == theme_gen &&
		s_mc_applied_preview_gen == preview_gen)
		return;

	if (preview_bytes && preview_size >= 24)
	{
		use_bytes = preview_bytes;
		use_size = preview_size;
	}
	else
	{
		mc = ui_theme_map_card_get(map_id);
		if (mc && mc->has_image && mc->image_rel[0])
		{
			disk_bytes = ui_theme_read_file(mc->image_rel, &disk_size);
			if (!disk_bytes)
			{
				char alt[224];
				snprintf(alt, sizeof(alt), "03_menu_screens_and_maps/map_cards/%s.png", map_id);
				disk_bytes = ui_theme_read_file(alt, &disk_size);
			}
			if (disk_bytes && disk_size >= 24)
			{
				use_bytes = disk_bytes;
				use_size = disk_size;
			}
		}
	}

	if (use_bytes && mc_read_png_dims(use_bytes, use_size, &pw, &ph))
	{
		ui_widget_live_set_preview_png(pic_w, use_bytes, use_size, pw, ph);
		s_mc_applied_pic_def = pic_w->definition_tag_index;
		snprintf(s_mc_applied_pic_id, sizeof(s_mc_applied_pic_id), "%s", map_id);
		s_mc_applied_theme_gen = theme_gen;
		s_mc_applied_preview_gen = preview_gen;
	}
	else
	{
		if (s_mc_applied_pic_def == pic_w->definition_tag_index)
			ui_widget_live_clear_preview_png(pic_w);
		s_mc_applied_pic_def = NONE;
		snprintf(s_mc_applied_pic_id, sizeof(s_mc_applied_pic_id), "%s", map_id);
		s_mc_applied_theme_gen = theme_gen;
		s_mc_applied_preview_gen = preview_gen;
	}
	if (disk_bytes)
		free(disk_bytes);
}

void menu_functions_invalidate_map_card_cache(void)
{
	s_mc_applied_pic_def = NONE;
	s_mc_applied_pic_id[0] = 0;
	s_mc_applied_theme_gen = 0;
	s_mc_applied_preview_gen = 0;
}

static void mc_set_active(char const *map_id, char const *def_name, char const *def_desc,
	struct widget_instance *pic_w, boolean suppress_desc)
{
	snprintf(s_active_mc_id, sizeof(s_active_mc_id), "%s", map_id ? map_id : "");
	snprintf(s_active_mc_def_name, sizeof(s_active_mc_def_name), "%s", def_name ? def_name : "");
	snprintf(s_active_mc_def_desc, sizeof(s_active_mc_def_desc), "%s", def_desc ? def_desc : "");
	s_active_mc_pic_widget = pic_w;
	s_active_mc_data_suppressed = suppress_desc;
	mc_apply_picture(pic_w, s_active_mc_id);
}

wchar_t const *menu_functions_map_card_widget_text(struct widget_instance *widget)
{
	struct ui_theme_map_card_override const *mc;

	if (!widget || !widget->name || !s_active_mc_id[0])
		return NULL;
	mc = ui_theme_map_card_get(s_active_mc_id);
	if (!mc)
		return NULL;
	if (!strcmp(widget->name, "replay_level_right_name") ||
		!strcmp(widget->name, "load_level_right_name") ||
		!strcmp(widget->name, "mp_map_right_name"))
	{
		if (mc->has_name && mc->display_name[0])
		{
			mc_utf8_to_wide(mc->display_name, s_mc_render_name_w, NUMBEROF(s_mc_render_name_w), FALSE);
			return s_mc_render_name_w;
		}
		return NULL;
	}
	if (!s_active_mc_data_suppressed &&
		(!strcmp(widget->name, "replay_level_right_data") ||
		 !strcmp(widget->name, "load_level_right_data") ||
		 !strcmp(widget->name, "mp_map_right_data")))
	{
		if (mc->has_description && mc->description[0])
		{
			mc_utf8_to_wide(mc->description, s_mc_render_desc_w, NUMBEROF(s_mc_render_desc_w), TRUE);
			return s_mc_render_desc_w;
		}
		return NULL;
	}
	return NULL;
}

int menu_functions_get_selected_map_card_context(
	char *out_map_id, unsigned long id_size,
	char *out_def_name, unsigned long name_size,
	char *out_def_desc, unsigned long desc_size,
	struct widget_instance **out_pic_widget)
{
	extern struct widget_instance *ui_widget_port_active_screen(void);
	struct widget_instance *screen = ui_widget_port_active_screen();
	struct widget_instance *pic = NULL;

	if (out_map_id && id_size)
		out_map_id[0] = 0;
	if (out_def_name && name_size)
		out_def_name[0] = 0;
	if (out_def_desc && desc_size)
		out_def_desc[0] = 0;
	if (out_pic_widget)
		*out_pic_widget = NULL;

	if (!screen || !s_active_mc_id[0])
		return 0;
	pic = named(screen, "replay_level_right_pic", 0);
	if (!pic || (!pic->visible && !pc_menu_map_selection_active(screen)))
		pic = named(screen, "load_level_right_pic", 0);
	if (!pic || (!pic->visible && !pc_menu_map_selection_active(screen)))
		pic = named(screen, "mp_map_right_pic", 0);
	if (!pic || (!pic->visible && !pc_menu_map_selection_active(screen)))
		return 0;

	/* Refresh live picture binding in case [F7] imported or reverted an image. */
	mc_apply_picture(pic, s_active_mc_id);

	if (out_map_id && id_size)
		snprintf(out_map_id, id_size, "%s", s_active_mc_id);
	if (out_def_name && name_size)
		snprintf(out_def_name, name_size, "%s", s_active_mc_def_name);
	if (out_def_desc && desc_size)
		snprintf(out_def_desc, desc_size, "%s", s_active_mc_def_desc);
	if (out_pic_widget)
		*out_pic_widget = pic;
	return 1;
}

/* one of our string lists' strings, on one line (its line breaks spaces),
of up to size characters */
static void words_get(char const *list, short index, wchar_t *text, short size)
{
	long tag_index = tag_loaded('ustr', list);
	wchar_t const *string = tag_index != NONE ? unicode_string_list_get_string(tag_index, index) : NULL;
	long length = 0;

	for (; string && *string && length < size - 1; string++)
	{
		wchar_t character = *string == '\r' || *string == '\n' ? ' ' : *string;

		if (character != ' ' || (length && text[length - 1] != ' '))
			text[length++] = character;
	}
	while (length && text[length - 1] == ' ')
		length--;
	text[length] = 0;
}

static void string_get(char const *list, short index, wchar_t *text)
{
	words_get(list, index, text, ROW_TEXT_LENGTH);
}

/* the list's row that has the focus, else NONE (its buttons) */
static short focused_row(struct widget_instance *list)
{
	struct widget_instance *child;
	short index = 0;

	for (child = list->child; child && index < MAXIMUM_ROWS; child = child->next, index++)
	{
		if (child == list->focused_child)
			return strncmp(child->name, "list_item_", 10) ? NONE : index;
	}
	return NONE;
}

static void focus_row(struct widget_instance *list, short row)
{
	struct widget_instance *child = list->child;
	short index;

	for (index = 0; child && child->next && index < row; index++)
		child = child->next;
	if (row == NONE)
	{
		/* (its buttons: the last child) */
		while (child && child->next)
			child = child->next;
	}
	if (child)
	{
		list->focused_child = child;
		list->parameters.list.selected_index = row == NONE ? 0 : row;
	}
}

/* shows the first count rows, with their texts, the arrows on the one that
has the focus, and no scroll buttons (the rows are enough) */
static void rows_update(struct widget_instance *list, short count, void (*row_text)(short row, wchar_t *text))
{
	struct widget_instance *row;
	short index = 0;

	for (row = list->child; row && index < MAXIMUM_ROWS; row = row->next, index++)
	{
		wchar_t text[ROW_TEXT_LENGTH];
		struct widget_instance *arrows = named(row, "list_item_arrows", 0);

		if (strncmp(row->name, "list_item_", 10))
			break;
		row->visible = index < count;
		if (index < count)
		{
			row_text(index, text);
			text_set(named(row, "list_item_text", 0), text);
		}
		if (arrows)
			arrows->visible = row == list->focused_child;
		if (named(row, "scroll_up_button", 0))
			named(row, "scroll_up_button", 0)->visible = FALSE;
		if (named(row, "scroll_down_button", 0))
			named(row, "scroll_down_button", 0)->visible = FALSE;
	}
}

/* player 1's profile, read again (the active one, else the one last used,
else the first), on the controller (in co-op, on the one that chose co-op:
coop_begin); FALSE if there is none */
static boolean campaign_profile(short controller, struct player_profile *profile)
{
	long profile_index = player_ui_get_active_player_profile_index(0);

	if (profile_index == NONE || !player_profile_get(profile_index, profile))
	{
		profile_index = player_ui_get_player1_last_used_profile_index();
		if (profile_index == NONE || !player_profile_get(profile_index, profile))
		{
			word count = 1;

			profile_index = NONE;
			player_profiles_enumerate_available_to_local_player_index(NONE, &count, &profile_index, FALSE);
			if ((short)count <= 0 || profile_index == NONE || !player_profile_get(profile_index, profile))
				return FALSE;
		}
	}
	player_ui_set_active_player_profile(0, profile_index, profile);
	if (player_spawn_count < 2)
		player_ui_set_single_player_local_player_controller(0, controller);
	return TRUE;
}

/* the levels the profile has reached (as the Xbox's list has them: those
it has played, the one after the last it finished, the first) and finished,
and its saved game's; in co-op, those either player's has reached and
finished, and no saved game (a game of one player's does not go on with
two: game_state.c's game_state_header_valid) */
static void campaign_levels_read(struct player_profile const *profile)
{
	char const *map_name;
	struct player_profile player2;
	short highest_level, highest_difficulty, difficulty, level, player;

	for (level = 0; level < NUMBER_OF_SINGLE_PLAYER_LEVELS; level++)
		memset(&campaign.levels[level], 0, sizeof(campaign.levels[level]));
	if (player_spawn_count >= 2)
		player_ui_get_active_player_profile(1, &player2);
	for (player = 0; player < (player_spawn_count >= 2 ? 2 : 1); player++)
	{
		struct player_profile const *reader = player == 0 ? profile : &player2;

		player_profile_get_highest_completed_solo_level((struct player_profile *)reader, &highest_level,
			&highest_difficulty);
		for (level = 0; level < NUMBER_OF_SINGLE_PLAYER_LEVELS; level++)
		{
			byte flags = reader->single_player_map_flags[level];
			short marker;

			campaign.levels[level].available |= flags || level == highest_level + 1 || level == 0;
			for (marker = 0; marker < 3; marker++)
				campaign.levels[level].finished[marker] |= (flags >> (marker + 1)) & 1;
		}
	}
	if (player_spawn_count >= 2 || !ui_widget_port_saved_game(&map_name, &campaign.saved_level, &difficulty))
		campaign.saved_level = NONE;
}

/* plays the map, at the difficulty: with saved_game, the saved game in it
goes on (main.c's main_new_map, if its difficulty is this one); without,
the map starts anew, as the game does going on to the next level
(ui_set_next_level), whatever saved game the profile has in it */
static void campaign_start(char const *map_name, short difficulty, short controller, boolean saved_game)
{
	if (player_spawn_count < 2)
		player_ui_set_single_player_local_player_controller(0, controller);
	main_set_map_name(map_name);
	if (!saved_game)
		main_disallow_persistent_storage();
	main_set_difficulty(difficulty);
	game_connection_set(0);
	main_menu_switch_to_single_player();
	player_ui_remember_player1_profile(TRUE);
	ui_play_audio_feedback_sound(SOUND_FORWARD);
}

static boolean campaign_fail(void)
{
	ui_play_audio_feedback_sound(SOUND_ERROR);
	return FALSE;
}

/* the description's level: its name, picture and words, and the
difficulties it has been finished on (finished: New Game's, NULL for a level
not reached), or (saved_difficulty, not NONE: Load Game's) the saved game's
difficulty */
static void level_description(struct widget_instance *description, char const *prefix, short level, boolean in_progress,
	boolean const *finished, short saved_difficulty)
{
	char name[64];
	struct widget_instance *widget;
	short marker;

	snprintf(name, sizeof(name), "%s_right_name", prefix);
	if ((widget = named(description, name, 0)) != NULL)
		widget->parameters.text_box.string_list_index = level;
	snprintf(name, sizeof(name), "%s_right_pic", prefix);
	if ((widget = named(description, name, 0)) != NULL)
		widget->animation.current_frame_index = level;
	snprintf(name, sizeof(name), "%s_right_data", prefix);
	if ((widget = named(description, name, 0)) != NULL && saved_difficulty != NONE)
	{
		wchar_t text[ROW_TEXT_LENGTH];

		string_get("pc\\main_menu\\player_profiles_select\\difficulty_names", saved_difficulty, text);
		text_set(widget, text);
	}
	else if (widget)
		widget->parameters.text_box.string_list_index = in_progress ? LEVEL_IN_PROGRESS : level;
	for (marker = 0; marker < 3; marker++)
	{
		if ((widget = named(description, "difficulty_indicator", marker)) != NULL)
		{
			widget->visible = saved_difficulty != NONE ? marker == 0 : finished && finished[marker];
			widget->animation.current_frame_index = saved_difficulty != NONE ? saved_difficulty : marker + 1;
		}
	}
	{
		char cid[64];
		char dname[96];
		char ddesc[384];
		char pic_name[64];
		struct widget_instance *pic_w;

		snprintf(pic_name, sizeof(pic_name), "%s_right_pic", prefix);
		pic_w = named(description, pic_name, 0);
		if (mc_resolve_canonical_id(level, NONE, cid, sizeof(cid)))
		{
			mc_fetch_default_text("pc\\main_menu\\map_list", "ui\\shell\\main_menu\\map_list", level, dname, sizeof(dname));
			mc_fetch_default_text("pc\\main_menu\\solo_level_select\\map_data", "ui\\shell\\main_menu\\solo_level_select\\map_data", level, ddesc, sizeof(ddesc));
			mc_set_active(cid, dname, ddesc, pic_w, saved_difficulty != NONE);
		}
		else
		{
			mc_set_active("", "", "", pic_w, TRUE);
		}
	}
}

/* Bottom-left legacy profile name widget removed across menus; keep hidden defensively if a custom ui.map loads one */
static void profile_name_show(struct widget_instance *description)
{
	struct widget_instance *w;

	if (!description)
		return;
	w = named(description, "current_profile_name", 0);
	if (w)
	{
		w->visible = FALSE;
		text_set(w, L"");
	}
}

/* (Campaign's menu) "campaign menu init": player 1's profile and saved
game, for its items */
static boolean campaign_menu_initialize(short controller)
{
	struct player_profile profile;

	if (campaign_profile(controller, &profile))
		campaign_levels_read(&profile);
	return TRUE;
}

/* "campaign menu continue": the saved game goes on */
static boolean mcc_saved_game_read(char name[256], short *difficulty)
{
	boolean corrupted = FALSE;

	name[0] = 0;
	if (player_ui_get_active_player_profile_index(0) == NONE ||
		!game_state_test_persistent_storage(name, difficulty, &corrupted) ||
		!mcc_level_name(name))
	{
		name[0] = 0;
		return FALSE;
	}
	*difficulty = (short)PIN(*difficulty, 0, NUMBER_OF_GAME_DIFFICULTY_LEVELS - 1);
	return TRUE;
}

static boolean campaign_continue(short controller)
{
	struct player_profile profile;
	char const *map_name;
	short level, difficulty;

	{
		char mcc_name[256];
		if (mcc_saved_game_read(mcc_name, &difficulty))
		{
			if (!campaign_profile(controller, &profile) || !mcc_cache_require(mcc_name, 0))
				return campaign_fail();
			campaign_start(mcc_name, difficulty, controller, TRUE);
			return TRUE;
		}
	}
	if (!campaign_profile(controller, &profile) || !ui_widget_port_saved_game(&map_name, &level, &difficulty))
		return campaign_fail();
	campaign_start(map_name, difficulty, controller, TRUE);
	return TRUE;
}

/* ---- the map lists (New Game's and the Map screen's): their first row's
chooser of SINGLEPLAYER (the campaign's levels), MULTIPLAYER maps (the
Xbox's), CUSTOM SINGLEPLAYER or CUSTOM MULTIPLAYER maps (the Custom Edition
maps of the custom_maps folder, by the scenario type their files give:
custom_edition_maps.c) (port_settings.MAP_KIND_CHOOSER), then the kind's
rows, scrolling as list_scroll scrolls. A singleplayer kind's map is played
as the campaign is (alone, or hosted as network co-op), a multiplayer kind's
as multiplayer maps are. */

enum
{
	MAP_KIND_SINGLEPLAYER,
	MAP_KIND_MULTIPLAYER,
	MAP_KIND_CUSTOM_SINGLEPLAYER,
	MAP_KIND_CUSTOM_MULTIPLAYER,
	MAP_KIND_MCC_SINGLEPLAYER,
	MAP_KIND_MCC_MULTIPLAYER,
	MAP_KIND_YELO_SINGLEPLAYER,
	MAP_KIND_YELO_MULTIPLAYER,
	NUMBER_OF_MAP_KINDS
};

/* the rows after the chooser */
#define MAP_KIND_ROWS 10

static void visible_set(struct widget_instance *widget, boolean visible);
short ui_widget_port_multiplayer_maps(char const *const **names, short *last_used);
short ui_widget_port_xbox_multiplayer_maps(char const *const **names);

static boolean map_kind_singleplayer(short kind)
{
	if (kind == MAP_KIND_MCC_SINGLEPLAYER || kind == MAP_KIND_YELO_SINGLEPLAYER)
		return TRUE;
	return kind == MAP_KIND_SINGLEPLAYER || kind == MAP_KIND_CUSTOM_SINGLEPLAYER;
}

static boolean map_kind_mcc(short kind)
{
	return kind == MAP_KIND_MCC_SINGLEPLAYER || kind == MAP_KIND_MCC_MULTIPLAYER;
}

static boolean map_kind_yelo(short kind)
{
	return kind == MAP_KIND_YELO_SINGLEPLAYER || kind == MAP_KIND_YELO_MULTIPLAYER;
}

/* a Custom Edition map's own list keeps its two scroll buttons */
#define CUSTOM_MAP_LIST_ROWS 9

static boolean map_own_list(struct widget_instance *list)
{
	return custom_edition_menu_widget(list) && !strcmp(list->name, "select_screen_list_template");
}

static short map_kind_tab(short kind, boolean category, short tab)
{
	short formats = yelo_maps_count() > 0 ? 4 : 3;
	short format = kind / 2, mode = kind % 2;

	if (category)
		mode = tab < 0 || tab >= 2 ? 1 - mode : tab;
	else
		format = tab < 0 ? (format + formats - 1) % formats : tab >= formats ? (format + 1) % formats : tab;
	return 2 * format + mode;
}

static short map_kind_scroll(short first, short chosen, short count)
{
	short rows = menu_map_selection_rows();

	return (short)PIN(first, MAX(chosen - rows + 1, 0), MIN(chosen, MAX(count - rows, 0)));
}

/* The kind the chooser shows, kept to the multiplayer kinds unless
`singleplayer`: a singleplayer kind it was turned to becomes the next
multiplayer one the way it turned from `previous`. */
static short map_kind_shown(struct widget_instance *list, boolean singleplayer, short previous)
{
	struct widget_instance *spinner = named(list, "list_item_0_map_kind_spinner", 0);
	short kind;

	if (!spinner)
	{
		/* port: a map's own screen has no chooser row: the multiplayer maps */
		if (custom_edition_menu_widget(list) && !strcmp(list->name, "select_screen_list_template"))
			return MAP_KIND_MULTIPLAYER;
		return singleplayer ? MAP_KIND_SINGLEPLAYER : MAP_KIND_MULTIPLAYER;
	}
	kind = (short)PIN(spinner->parameters.list.selected_index, 0, NUMBER_OF_MAP_KINDS - 1);
	if (!singleplayer && map_kind_singleplayer(kind))
	{
		short step = kind == (previous + NUMBER_OF_MAP_KINDS - 1) % NUMBER_OF_MAP_KINDS ? -1 : 1;

		do
			kind = (short)((kind + step + NUMBER_OF_MAP_KINDS) % NUMBER_OF_MAP_KINDS);
		while (map_kind_singleplayer(kind));
		spinner->parameters.list.selected_index = kind;
	}
	return kind;
}

static void map_kind_set(struct widget_instance *list, short kind)
{
	struct widget_instance *spinner = named(list, "list_item_0_map_kind_spinner", 0);

	if (spinner)
		spinner->parameters.list.selected_index = kind;
}

/* the first of count entries shown, for the entry chosen to be in the middle */
static short map_kind_first(short chosen, short count)
{
	short rows = ui_theme_menu_uses_modern(UI_THEME_LAYOUT_MAP_SELECTION) ? menu_map_selection_rows() : MAP_KIND_ROWS;

	return (short)PIN(chosen - rows / 2, 0, MAX(count - rows, 0));
}

static boolean list_scrolls_at_end(void);

static void scroll_button_set(struct widget_instance *row, char const *name, boolean shown, boolean enabled);

static void map_kind_focus(struct widget_instance *list, short first, short chosen)
{
	focus_row(list, (short)(1 + chosen - first));
}

/* port: the entry of a map list that is chosen, kept while the focus is on its chooser or buttons: the rows are
reused across pages, so the selected frame follows the entry, not the row */
static struct widget_instance *map_kind_chosen_list = NULL;
static void (*map_kind_chosen_text)(short entry, wchar_t *text) = NULL;
static short map_kind_chosen_entry = NONE;

static short map_kind_rows_update(struct widget_instance *list, short *first, short count,
	void (*entry_text)(short entry, wchar_t *text))
{
	boolean own_screen = map_own_list(list);
	boolean modern_sel = !own_screen && pc_menu_map_selection_active(list->parent);
	short rows = own_screen ? CUSTOM_MAP_LIST_ROWS : (modern_sel ? menu_map_selection_rows() : MAP_KIND_ROWS);
	short shown = (short)MIN(count, rows);
	short row = focused_row(list), index = 0;
	short focused_entry;
	struct widget_instance *child;

	if (modern_sel)
	{
		visible_set(list->child, FALSE);
		if (!count)
			focus_row(list, NONE);
	}
	else if (row != NONE && row >= 1 && row == shown && *first + shown < count && list_scrolls_at_end())
	{
		(*first)++;
		focus_row(list, --row);
	}
	else if (row == 1 && *first > 0 && list_scrolls_at_end())
	{
		(*first)--;
		focus_row(list, ++row);
	}
	focused_entry = row == NONE || row < 1 || row > shown ? NONE : (short)(*first + row - 1);
	if (!modern_sel)
	{
		if (map_kind_chosen_list != list || map_kind_chosen_text != entry_text)
		{
			map_kind_chosen_list = list;
			map_kind_chosen_text = entry_text;
			map_kind_chosen_entry = NONE;
		}
		if (focused_entry != NONE)
			map_kind_chosen_entry = focused_entry;
	}
	for (child = list->child; child; child = child->next, index++)
	{
		wchar_t text[ROW_TEXT_LENGTH];

		if (index < 1)
			continue;
		if (strncmp(child->name, "list_item_", 10))
			break;
		child->visible = index - 1 < shown;
		if (child->visible)
		{
			entry_text((short)(*first + index - 1), text);
			text_set(named(child, "list_item_text", 0), text);
			if (!modern_sel && (child->animation.number_of_sprite_frames == 2 || child->animation.number_of_sprite_frames == 3))
			{
				child->animation.current_frame_index =
					(short)(*first + index - 1) == map_kind_chosen_entry ? 1 : 0;
			}
		}
		if (!modern_sel)
		{
			visible_set(named(child, "list_item_arrows", 0), child == list->focused_child && !own_screen);
			visible_set(named(child, "scroll_up_button", 0), FALSE);
			visible_set(named(child, "scroll_down_button", 0), FALSE);
		}
	}
	if (modern_sel && child && child->child && !strcmp(list->name, "playlist_select_list"))
	{
		visible_set(child->child->next, count > 0);
		visible_set(named(child, "playlist_button_ok", 0), count > 0);
		if (!count && (!child->focused_child || !child->focused_child->visible))
			focus_row(child, 0);
	}
	else if (modern_sel && child && child->child)
	{
		struct widget_instance *ok = child->child;

		if (!count)
			focus_row(child, 1);
		else if (!ok->visible)
			focus_row(child, 0);
		ok->visible = count > 0;
	}
	return focused_entry;
}

/* the Xbox's multiplayer maps: the first of the multiplayer maps
(ui_widget_port_multiplayer_maps), which go on with the Custom Edition ones */
static short xbox_multiplayer_map_count(short multiplayer_map_count)
{
	return (short)MAX(multiplayer_map_count - custom_edition_maps_count(FALSE), 0);
}

static void multiplayer_map_text(short map, wchar_t *text)
{
	char const *mid = ui_theme_stock_mp_map_id(map);
	struct ui_theme_map_card_override const *mc = mid ? ui_theme_map_card_get(mid) : NULL;

	if (mc && mc->has_name && mc->display_name[0])
	{
		mc_utf8_to_wide(mc->display_name, text, ROW_TEXT_LENGTH, FALSE);
		return;
	}
	string_get("pc\\main_menu\\mp_map_list", map, text);
}

/* a Custom Edition map's name (the menus find its name, picture and
description by its display index: custom_edition_maps.c) */
static void custom_map_text(boolean campaign, short map, wchar_t *text)
{
	short di = custom_edition_maps_display_index_of(campaign, map);
	char const *lname = custom_edition_maps_level_name(di);
	char cid[64];
	struct ui_theme_map_card_override const *mc;
	wchar_t const *name;

	if (lname && lname[0])
	{
		ui_theme_canonical_map_id(lname, cid, sizeof(cid));
		mc = ui_theme_map_card_get(cid);
		if (mc && mc->has_name && mc->display_name[0])
		{
			mc_utf8_to_wide(mc->display_name, text, ROW_TEXT_LENGTH, FALSE);
			return;
		}
	}
	name = custom_edition_maps_name(di);
	ustrncpy(text, name ? name : L"", ROW_TEXT_LENGTH - 1);
	text[ROW_TEXT_LENGTH - 1] = 0;
}

/* one level of custom_maps: the top is loose maps and folder names, and a
folder's rows are the maps in it. Rebuilt when the kind or folder changes. */
struct map_browse_entry
{
	boolean folder;
	/* the map's index in custom_edition_maps_count's list; a folder's is
	one map in that folder, so its name can be read */
	short flat;
};

static struct map_browse_entry map_browse_entries[CUSTOM_EDITION_MAPS_MAXIMUM];
static short map_browse_count_cache;
static short map_browse_total_cache;
static boolean map_browse_campaign_cache;
static char map_browse_category_cache[CUSTOM_EDITION_MAP_CATEGORY_LENGTH];
static boolean map_browse_valid;
static boolean map_browse_sorting_campaign;

static void map_browse_forget(void)
{
	map_browse_valid = FALSE;
}

static void map_browse_entry_text(boolean campaign, struct map_browse_entry const *entry, wchar_t *text)
{
	short index;

	if (entry->folder)
	{
		char const *name = custom_edition_maps_category(campaign, entry->flat);

		if (!name)
			name = "";
		for (index = 0; name[index] && index < ROW_TEXT_LENGTH - 1; index++)
			text[index] = (wchar_t)(unsigned char)name[index];
		text[index] = 0;
		return;
	}
	custom_map_text(campaign, entry->flat, text);
}

static int map_browse_compare(void const *left, void const *right)
{
	wchar_t left_name[ROW_TEXT_LENGTH];
	wchar_t right_name[ROW_TEXT_LENGTH];

	map_browse_entry_text(map_browse_sorting_campaign, left, left_name);
	map_browse_entry_text(map_browse_sorting_campaign, right, right_name);

	return wcsicmp(left_name, right_name);
}

/* the rows of `category` (empty: the maps folder's loose maps and its
folders). Inside a folder the maps are already sorted by name. */
static void map_browse_build(boolean campaign, char const *category)
{
	short total;
	short index;
	short count;
	char const *open = category ? category : "";

	total = custom_edition_maps_count(campaign);
	if (map_browse_valid && map_browse_campaign_cache == campaign &&
		map_browse_total_cache == total &&
		!csstrcasecmp(map_browse_category_cache, open))
	{
		return;
	}
	csstrncpy(map_browse_category_cache, open, sizeof(map_browse_category_cache) - 1);
	map_browse_category_cache[sizeof(map_browse_category_cache) - 1] = 0;
	map_browse_campaign_cache = campaign;
	map_browse_total_cache = total;
	map_browse_valid = TRUE;
	count = 0;
	if (open[0])
	{
		for (index = 0; index < total && count < CUSTOM_EDITION_MAPS_MAXIMUM; index++)
		{
			char const *map_category = custom_edition_maps_category(campaign, index);

			if (map_category && !csstrcasecmp(map_category, open))
			{
				map_browse_entries[count].folder = FALSE;
				map_browse_entries[count].flat = index;
				count++;
			}
		}
	}
	else
	{
		for (index = 0; index < total && count < CUSTOM_EDITION_MAPS_MAXIMUM; index++)
		{
			char const *map_category = custom_edition_maps_category(campaign, index);
			short have;

			if (!map_category || !map_category[0])
			{
				map_browse_entries[count].folder = FALSE;
				map_browse_entries[count].flat = index;
				count++;
				continue;
			}
			for (have = 0; have < count; have++)
			{
				char const *have_category;

				if (!map_browse_entries[have].folder)
					continue;
				have_category = custom_edition_maps_category(campaign, map_browse_entries[have].flat);
				if (have_category && !csstrcasecmp(have_category, map_category))
					break;
			}
			if (have == count)
			{
				map_browse_entries[count].folder = TRUE;
				map_browse_entries[count].flat = index;
				count++;
			}
		}
		map_browse_sorting_campaign = campaign;
		if (count > 1)
			qsort(map_browse_entries, (size_t)count, sizeof(map_browse_entries[0]), map_browse_compare);
	}
	map_browse_count_cache = count;
}

static short map_browse_count(boolean campaign, char const *category)
{
	map_browse_build(campaign, category);

	return map_browse_count_cache;
}

static boolean map_browse_folder(boolean campaign, char const *category, short entry)
{
	map_browse_build(campaign, category);
	if (entry < 0 || entry >= map_browse_count_cache)
		return FALSE;

	return map_browse_entries[entry].folder;
}

/* the map's index, or NONE when the row is a folder or past the list */
static short map_browse_flat(boolean campaign, char const *category, short entry)
{
	map_browse_build(campaign, category);
	if (entry < 0 || entry >= map_browse_count_cache || map_browse_entries[entry].folder)
		return NONE;

	return map_browse_entries[entry].flat;
}

static char const *map_browse_folder_name(boolean campaign, char const *category, short entry)
{
	char const *name;

	map_browse_build(campaign, category);
	if (entry < 0 || entry >= map_browse_count_cache || !map_browse_entries[entry].folder)
		return "";
	name = custom_edition_maps_category(campaign, map_browse_entries[entry].flat);

	return name ? name : "";
}

/* the top list's row for the folder `name`, or NONE */
static short map_browse_find_folder(boolean campaign, char const *name)
{
	short entry;

	map_browse_build(campaign, "");
	for (entry = 0; entry < map_browse_count_cache; entry++)
	{
		char const *folder;

		if (!map_browse_entries[entry].folder)
			continue;
		folder = custom_edition_maps_category(campaign, map_browse_entries[entry].flat);
		if (folder && name && !csstrcasecmp(folder, name))
			return entry;
	}

	return NONE;
}

/* the row of the map `flat` in `category`, or NONE */
static short map_browse_find(boolean campaign, char const *category, short flat)
{
	short entry;

	map_browse_build(campaign, category);
	for (entry = 0; entry < map_browse_count_cache; entry++)
	{
		if (!map_browse_entries[entry].folder && map_browse_entries[entry].flat == flat)
			return entry;
	}

	return NONE;
}

static void map_browse_text(boolean campaign, char const *category, short entry, wchar_t *text)
{
	map_browse_build(campaign, category);
	if (entry < 0 || entry >= map_browse_count_cache)
	{
		text[0] = 0;
		return;
	}
	map_browse_entry_text(campaign, &map_browse_entries[entry], text);
}

/* the description's map (each list's has both kinds' widgets): a campaign
level's picture, name and words (level_description sets them), or a map's
by its display index (a multiplayer map's, or a Custom Edition map's), or
(both NONE) neither */
static void map_description_show(struct widget_instance *description, short level, short map)
{
	struct widget_instance *widget;
	short marker;

	/* MCC folder descriptions have no map display index. */
	visible_set(named(description, "mcc_folder_name", 0), FALSE);
	visible_set(named(description, "mcc_folder_help", 0), FALSE);
	visible_set(named(description, "replay_level_right_name", 0), level != NONE);
	visible_set(named(description, "replay_level_right_pic", 0), level != NONE);
	visible_set(named(description, "replay_level_right_data", 0), level != NONE);
	visible_set(named(description, "mp_map_right_name", 0), map != NONE);
	visible_set(named(description, "mp_map_right_pic", 0), map != NONE);
	visible_set(named(description, "mp_map_right_data", 0), map != NONE);
	if (level == NONE)
	{
		for (marker = 0; marker < 3; marker++)
			visible_set(named(description, "difficulty_indicator", marker), FALSE);
	}
	if (map == NONE)
	{
		mc_set_active("", "", "", named(description, "mp_map_right_pic", 0), TRUE);
		return;
	}
	if ((widget = named(description, "mp_map_right_name", 0)) != NULL)
		widget->parameters.text_box.string_list_index = map;
	if ((widget = named(description, "mp_map_right_pic", 0)) != NULL)
		widget->animation.current_frame_index = map;
	if ((widget = named(description, "mp_map_right_data", 0)) != NULL)
		widget->parameters.text_box.string_list_index = map;
	{
		char cid[64];
		char dname[96];
		char ddesc[384];
		struct widget_instance *pic_w = named(description, "mp_map_right_pic", 0);

		if (mc_resolve_canonical_id(level, map, cid, sizeof(cid)))
		{
			mc_fetch_default_text("pc\\main_menu\\mp_map_list", "ui\\shell\\main_menu\\mp_map_list", map, dname, sizeof(dname));
			mc_fetch_default_text("pc\\main_menu\\multiplayer_type_select\\mp_map_select\\map_data",
				"ui\\shell\\main_menu\\multiplayer_type_select\\mp_map_select\\map_data", map, ddesc, sizeof(ddesc));
			mc_set_active(cid, dname, ddesc, pic_w, FALSE);
		}
		else
		{
			mc_set_active("", "", "", pic_w, TRUE);
		}
	}
}

/* MCC has its own catalog, selection state and namespace. Its name and
description use its reserved display indices; an absent screenshot uses
the stock unknown-map image without entering the CE picture provider. */
static struct
{
	short first, chosen;
	boolean campaign;
} mcc_solo_list;

static struct mcc_map_browser mcc_solo_browsers[2];

static void mcc_browser_focus(struct widget_instance *list, struct mcc_map_browser *browser,
	short *first, short *chosen)
{
	*chosen = browser->chosen;
	*first = map_kind_first(*chosen, browser->count);
	if (browser->count)
		map_kind_focus(list, *first, *chosen);
	else
		focus_row(list, 0);
}

static void mcc_map_description_show(struct widget_instance *description, short index)
{
	struct widget_instance *picture, *badge;
	short marker;
	long profile = player_ui_get_active_player_profile_index(0);
	unsigned flags = 0;

	map_description_show(description, NONE, index == NONE ? NONE : (short)(MCC_MAPS_FIRST_DISPLAY_INDEX + index));
	picture = named(description, "mp_map_right_pic", 0);
	if (picture)
		picture->animation.current_frame_index = index == NONE ? 13 : MCC_MAPS_FIRST_DISPLAY_INDEX + index;
	if (profile == NONE)
		profile = player_ui_get_player1_last_used_profile_index();
	if (index != NONE && mcc_maps_campaign(index))
		flags = mcc_progress_menu_flags(profile, mcc_maps_level_name(index), system_milliseconds());
	for (marker = 0; marker < 3; marker++)
	{
		badge = named(description, "difficulty_indicator", marker);
		if (badge)
		{
			badge->visible = (flags & (1u << (marker + 1))) != 0;
			badge->animation.current_frame_index = marker + 1;
		}
	}
}

static void mcc_solo_map_text(short row, wchar_t *text)
{
	mcc_map_browser_text(&mcc_solo_browsers[mcc_solo_list.campaign], row, text);
	mcc_menu_text_row(text);
}

static void mods_wide_text(char const *text, wchar_t *wide, short length);
static void text_append(wchar_t *text, short size, wchar_t const *word);

/* the help under a folder in the MCC map lists' panel, in a text box of this length */
#define MCC_FOLDER_HELP_LENGTH (ROW_TEXT_LENGTH * 3)

/* the help under the chosen folder; a Workshop item's folder's ends with its author, once Steam has said
(workshop_authors.c). A collection's has none: it holds the items of many */
static void mcc_folder_help_text(struct mcc_map_browser const *browser, wchar_t *help, short size)
{
	short row = browser->chosen;
	char author[WORKSHOP_AUTHORS_NAME_SIZE];
	/* (one more than the name: mods_wide_text keeps 2 for a line break) */
	wchar_t wide[WORKSHOP_AUTHORS_NAME_SIZE + 1];

	help[0] = 0;
	text_append(help, size, browser->count ? L"Open folder to\r\nchoose a map." : L"No MCC maps found\r\nin this category.");
	if (row < 0 || row >= browser->count || !browser->folders[row] || browser->groups[row] != NONE ||
		!workshop_authors_get(mcc_maps_item_id(browser->entries[row]), author, sizeof(author)))
	{
		return;
	}
	mods_wide_text(author, wide, NUMBEROF(wide));
	text_append(help, size, L"\r\nPublisher\r\n");
	text_append(help, size, wide);
}

static void mcc_browser_description(struct widget_instance *description, struct mcc_map_browser *browser)
{
	short index = mcc_map_browser_index(browser, browser->chosen);
	wchar_t text[ROW_TEXT_LENGTH];

	visible_set(named(description, "mp_map_right_item", 0), TRUE);
	mcc_map_description_show(description, index);
	if (index == NONE)
	{
		wchar_t help[MCC_FOLDER_HELP_LENGTH];

		mcc_map_browser_text(browser, browser->chosen, text);
		text_set(named(description, "mcc_folder_name", 0), text);
		mcc_folder_help_text(browser, help, NUMBEROF(help));
		text_set_length(named(description, "mcc_folder_help", 0), help, NUMBEROF(help));
		visible_set(named(description, "mcc_folder_name", 0), TRUE);
		visible_set(named(description, "mcc_folder_help", 0), TRUE);
	}
}

static boolean mcc_solo_folder_choose(struct widget_instance *list)
{
	struct mcc_map_browser *browser = &mcc_solo_browsers[mcc_solo_list.campaign];

	if (!mcc_map_browser_enter(browser, mcc_solo_list.chosen))
		return FALSE;
	mcc_browser_focus(list, browser, &mcc_solo_list.first, &mcc_solo_list.chosen);
	ui_play_audio_feedback_sound(SOUND_FORWARD);
	return TRUE;
}

static void mcc_solo_list_update(struct widget_instance *list)
{
	struct widget_instance *description = list->parameters.list.extended_description;
	struct mcc_map_browser *browser = &mcc_solo_browsers[mcc_solo_list.campaign];
	short row = map_kind_rows_update(list, &mcc_solo_list.first, browser->count, mcc_solo_map_text);

	if (row != NONE)
	{
		mcc_solo_list.chosen = row;
		mcc_map_browser_select(browser, row);
	}
	mcc_browser_description(description, browser);
	profile_name_show(description);
}

static boolean mcc_solo_choose(short controller)
{
	short index = mcc_map_browser_index(&mcc_solo_browsers[mcc_solo_list.campaign], mcc_solo_list.chosen);
	char const *level_name = mcc_maps_level_name(index);
	struct player_profile profile;

	if (!level_name || !campaign_profile(controller, &profile))
		return campaign_fail();
	if (mcc_maps_campaign(index))
	{
		main_set_map_name(level_name);
		main_defer_map_map_change();
		return TRUE;
	}
	campaign_start(level_name, main_get_difficulty(), controller, FALSE);
	return FALSE;
}

static struct
{
	short first, chosen;
	boolean campaign;
} yelo_solo_list;

static struct yelo_map_browser yelo_solo_browsers[2];

static void yelo_browser_focus(struct widget_instance *list, struct yelo_map_browser *browser,
	short *first, short *chosen)
{
	*chosen = browser->chosen;
	*first = map_kind_first(*chosen, browser->count);
	if (browser->count)
		map_kind_focus(list, *first, *chosen);
	else
		focus_row(list, 0);
}

static void yelo_solo_map_text(short row, wchar_t *text)
{
	yelo_map_browser_text(&yelo_solo_browsers[yelo_solo_list.campaign], row, text);
}

static void yelo_browser_description(struct widget_instance *description, struct yelo_map_browser *browser)
{
	short index = yelo_map_browser_index(browser, browser->chosen);
	wchar_t text[ROW_TEXT_LENGTH];

	visible_set(named(description, "mp_map_right_item", 0), TRUE);
	map_description_show(description, NONE, index == NONE ? NONE : (short)(YELO_MAPS_FIRST_DISPLAY_INDEX + index));
	if (index == NONE)
	{
		wchar_t const *help = browser->count ? L"Open folder to\r\nchoose a .yelo map." :
			L"No .yelo maps found\r\nin this category.";

		yelo_map_browser_text(browser, browser->chosen, text);
		text_set(named(description, "mcc_folder_name", 0), text);
		text_set_length(named(description, "mcc_folder_help", 0), help, MCC_FOLDER_HELP_LENGTH);
		visible_set(named(description, "mcc_folder_name", 0), TRUE);
		visible_set(named(description, "mcc_folder_help", 0), TRUE);
	}
}

static boolean yelo_solo_folder_choose(struct widget_instance *list)
{
	struct yelo_map_browser *browser = &yelo_solo_browsers[yelo_solo_list.campaign];

	if (!yelo_map_browser_enter(browser, yelo_solo_list.chosen))
		return FALSE;
	yelo_browser_focus(list, browser, &yelo_solo_list.first, &yelo_solo_list.chosen);
	ui_play_audio_feedback_sound(SOUND_FORWARD);
	return TRUE;
}

static void yelo_solo_list_update(struct widget_instance *list)
{
	struct widget_instance *description = list->parameters.list.extended_description;
	struct yelo_map_browser *browser = &yelo_solo_browsers[yelo_solo_list.campaign];
	short row = map_kind_rows_update(list, &yelo_solo_list.first, browser->count, yelo_solo_map_text);

	if (row != NONE)
	{
		yelo_solo_list.chosen = row;
		yelo_map_browser_select(browser, row);
	}
	yelo_browser_description(description, browser);
	profile_name_show(description);
}

static boolean yelo_solo_choose(short controller)
{
	short index = yelo_map_browser_index(&yelo_solo_browsers[yelo_solo_list.campaign], yelo_solo_list.chosen);
	char const *level_name = yelo_maps_level_name(index);
	struct player_profile profile;

	if (!level_name || !campaign_profile(controller, &profile))
		return campaign_fail();
	if (yelo_maps_campaign(index))
	{
		main_set_map_name(level_name);
		main_defer_map_map_change();
		return TRUE;
	}
	campaign_start(level_name, main_get_difficulty(), controller, FALSE);
	return FALSE;
}

/* New Game's list: SINGLEPLAYER's levels, the profile's reached, or
MULTIPLAYER's maps, played alone to walk around (no game engine: a campaign
game on the map); CUSTOM SINGLEPLAYER's maps played as the campaign's levels
are, at the difficulty chosen next, and CUSTOM MULTIPLAYER's walked around
as MULTIPLAYER's are. A custom folder's name is a row; choosing it lists
the maps in that folder (B returns here). */
static struct
{
	short kind;
	short first, chosen;
	/* the multiplayer maps (ui_widget_port_multiplayer_maps) */
	char const *const *map_names;
	short map_count;
	/* the custom folder open, or empty at the top; category_entry is that
	folder's row, focused on the way out */
	char category[CUSTOM_EDITION_MAP_CATEGORY_LENGTH];
	short category_entry;
} level_list;

static boolean level_folder_back(struct widget_instance *list);

/* Handle Back explicitly: a failed handler would propagate B to the
screen's default back action even after returning to the package list. */
static boolean mcc_solo_back(struct widget_instance *list, boolean *widget_deleted)
{
	struct widget_instance *child = named(list, "solo_level_select_list", 0);

	if (child)
		list = child;
	if (map_kind_mcc(level_list.kind) && mcc_map_browser_back(&mcc_solo_browsers[mcc_solo_list.campaign]))
	{
		mcc_browser_focus(list, &mcc_solo_browsers[mcc_solo_list.campaign],
			&mcc_solo_list.first, &mcc_solo_list.chosen);
		ui_play_audio_feedback_sound(SOUND_BACK);
		return TRUE;
	}
	if (level_folder_back(list))
	{
		ui_play_audio_feedback_sound(SOUND_BACK);
		return TRUE;
	}
	if (map_kind_yelo(level_list.kind) && yelo_map_browser_back(&yelo_solo_browsers[yelo_solo_list.campaign]))
	{
		yelo_browser_focus(list, &yelo_solo_browsers[yelo_solo_list.campaign],
			&yelo_solo_list.first, &yelo_solo_list.chosen);
		ui_play_audio_feedback_sound(SOUND_BACK);
		return TRUE;
	}
	ui_play_audio_feedback_sound(SOUND_BACK);
	ui_widget_port_go_back(list);
	*widget_deleted = TRUE;
	return TRUE;
}

static short spv3_list_kind_current = 0;

static boolean spv3_mode_active(void)
{
	return launchpad_active_title() == _launchpad_title_spv3;
}

static enum spv3_map_list_kind spv3_active_map_list_kind(short kind)
{
	return (kind & 1) ? _spv3_list_firefight : _spv3_list_campaign;
}

static void spv3_current_map_text(short map, wchar_t *text)
{
	wchar_t const *name = spv3_maps_name(
		spv3_maps_display_index(spv3_active_map_list_kind(spv3_list_kind_current), map));

	ustrncpy(text, name ? name : L"", ROW_TEXT_LENGTH - 1);
	text[ROW_TEXT_LENGTH - 1] = 0;
}

/* a map list's entries of a kind (the Map screen's difficulties aside).
`category` is the custom folder open, or empty at the top. */
static short map_kind_count(short kind, short multiplayer_map_count, char const *category)
{
	if (spv3_mode_active())
		return spv3_maps_count(spv3_active_map_list_kind(kind));
	switch (kind)
	{
	case MAP_KIND_SINGLEPLAYER:
		return NUMBER_OF_SINGLE_PLAYER_LEVELS;
	case MAP_KIND_MULTIPLAYER:
		return xbox_multiplayer_map_count(multiplayer_map_count);
	case MAP_KIND_CUSTOM_SINGLEPLAYER:
		return map_browse_count(TRUE, category);
	case MAP_KIND_MCC_SINGLEPLAYER:
		return mcc_maps_type_count(TRUE);
	case MAP_KIND_MCC_MULTIPLAYER:
		return mcc_maps_type_count(FALSE);
	case MAP_KIND_YELO_SINGLEPLAYER:
		return yelo_maps_type_count(TRUE);
	case MAP_KIND_YELO_MULTIPLAYER:
		return yelo_maps_type_count(FALSE);
	default:
		return map_browse_count(FALSE, category);
	}
}

/* the display index of a multiplayer or Custom Edition kind's entry, for its
description (map_description_show) */
static short map_kind_display_index(short kind, short entry)
{
	if (spv3_mode_active())
		return spv3_maps_display_index(spv3_active_map_list_kind(kind), entry);
	switch (kind)
	{
	case MAP_KIND_CUSTOM_SINGLEPLAYER:
		return custom_edition_maps_display_index_of(TRUE, entry);
	case MAP_KIND_CUSTOM_MULTIPLAYER:
		return custom_edition_maps_display_index_of(FALSE, entry);
	default:
		return entry;
	}
}

/* the level name of a Custom Edition kind's entry, or NULL */
static char const *custom_map_level_name(short kind, short entry)
{
	short di = map_kind_display_index(kind, entry);

	if (spv3_maps_is_display_index(di))
		return spv3_maps_level_name(di);
	return custom_edition_maps_level_name(di);
}

/* "initialize sp level list solo" starts on the level last played */
static boolean level_list_initialize(struct widget_instance *list, short controller)
{
	struct player_profile profile;
	short level, last_used;
	short mcc_kind = level_list.kind;

	mcc_maps_rescan();
	mcc_solo_list.first = mcc_solo_list.chosen = 0;
	yelo_maps_rescan();
	yelo_solo_list.first = yelo_solo_list.chosen = 0;

	if (!campaign_profile(controller, &profile))
		return FALSE;
	if (g_forge_session_enabled)
	{
		level_list.map_count = ui_widget_port_multiplayer_maps(&level_list.map_names, &last_used);
		map_browse_forget();
		level_list.category[0] = 0;
		level_list.category_entry = 0;
		level_list.chosen = 0;
		level_list.first = 0;
		if (mcc_kind == MAP_KIND_MCC_MULTIPLAYER)
		{
			level_list.kind = MAP_KIND_MCC_MULTIPLAYER;
			mcc_solo_list.campaign = FALSE;
			mcc_map_browser_open(&mcc_solo_browsers[0], FALSE);
			map_kind_set(list, level_list.kind);
			mcc_browser_focus(list, &mcc_solo_browsers[0],
				&mcc_solo_list.first, &mcc_solo_list.chosen);
		}
		else if (mcc_kind == MAP_KIND_YELO_MULTIPLAYER)
		{
			level_list.kind = MAP_KIND_YELO_MULTIPLAYER;
			yelo_solo_list.campaign = FALSE;
			yelo_map_browser_open(&yelo_solo_browsers[0], FALSE);
			map_kind_set(list, level_list.kind);
			yelo_browser_focus(list, &yelo_solo_browsers[0],
				&yelo_solo_list.first, &yelo_solo_list.chosen);
		}
		else
		{
			level_list.kind = MAP_KIND_MULTIPLAYER;
			map_kind_set(list, level_list.kind);
			map_kind_focus(list, 0, 0);
		}
		return TRUE;
	}
	campaign_levels_read(&profile);
	level = PIN(profile.last_single_player_map_played, 0, NUMBER_OF_SINGLE_PLAYER_LEVELS - 1);
	if (campaign.saved_level != NONE)
		level = campaign.saved_level;
	if (!campaign.levels[level].available)
		level = 0;
	campaign.shown_level = level;
	level_list.map_count = ui_widget_port_multiplayer_maps(&level_list.map_names, &last_used);
	map_browse_forget();
	level_list.kind = MAP_KIND_SINGLEPLAYER;
	level_list.category[0] = 0;
	level_list.category_entry = 0;
	level_list.chosen = level;
	level_list.first = map_kind_first(level, NUMBER_OF_SINGLE_PLAYER_LEVELS);
	map_kind_set(list, level_list.kind);
	map_kind_focus(list, level_list.first, level_list.chosen);
	/* MCC and YELO keep their folders when the difficulty screen recreates this list. */
	if (map_kind_mcc(mcc_kind))
	{
		level_list.kind = mcc_kind;
		mcc_solo_list.campaign = mcc_kind == MAP_KIND_MCC_SINGLEPLAYER;
		mcc_map_browser_open(&mcc_solo_browsers[mcc_solo_list.campaign], mcc_solo_list.campaign);
		map_kind_set(list, mcc_kind);
		mcc_browser_focus(list, &mcc_solo_browsers[mcc_solo_list.campaign],
			&mcc_solo_list.first, &mcc_solo_list.chosen);
	}
	else if (map_kind_yelo(mcc_kind))
	{
		level_list.kind = mcc_kind;
		yelo_solo_list.campaign = mcc_kind == MAP_KIND_YELO_SINGLEPLAYER;
		yelo_map_browser_open(&yelo_solo_browsers[yelo_solo_list.campaign], yelo_solo_list.campaign);
		map_kind_set(list, mcc_kind);
		yelo_browser_focus(list, &yelo_solo_browsers[yelo_solo_list.campaign],
			&yelo_solo_list.first, &yelo_solo_list.chosen);
	}
	return TRUE;
}

static void level_row_text(short level, wchar_t *text)
{
	if (campaign.levels[level].available)
	{
		char const *cid = ui_theme_campaign_map_id(level);
		struct ui_theme_map_card_override const *mc = cid ? ui_theme_map_card_get(cid) : NULL;
		if (mc && mc->has_name && mc->display_name[0])
		{
			mc_utf8_to_wide(mc->display_name, text, ROW_TEXT_LENGTH, FALSE);
			return;
		}
	}
	string_get("pc\\main_menu\\map_list", campaign.levels[level].available ? level : LEVEL_UNAVAILABLE, text);
}

static void level_list_custom_text(short entry, wchar_t *text)
{
	map_browse_text(level_list.kind == MAP_KIND_CUSTOM_SINGLEPLAYER, level_list.category, entry, text);
}

/* choosing a folder lists its maps; B (level_folder_back) returns */
static void level_folder_open(struct widget_instance *list, short entry)
{
	boolean campaign = level_list.kind == MAP_KIND_CUSTOM_SINGLEPLAYER;
	char const *name = map_browse_folder_name(campaign, level_list.category, entry);

	level_list.category_entry = entry;
	ui_play_audio_feedback_sound(SOUND_FORWARD);
	csstrncpy(level_list.category, name, sizeof(level_list.category) - 1);
	level_list.category[sizeof(level_list.category) - 1] = 0;
	map_browse_forget();
	level_list.chosen = 0;
	level_list.first = 0;
	map_kind_focus(list, 0, 0);
}

static boolean level_folder_back(struct widget_instance *list)
{
	short count;
	short entry;

	if (!level_list.category[0] ||
		(level_list.kind != MAP_KIND_CUSTOM_SINGLEPLAYER && level_list.kind != MAP_KIND_CUSTOM_MULTIPLAYER))
	{
		return FALSE;
	}
	entry = level_list.category_entry;
	level_list.category[0] = 0;
	map_browse_forget();
	count = map_kind_count(level_list.kind, level_list.map_count, "");
	level_list.chosen = (short)PIN(entry, 0, MAX(count - 1, 0));
	level_list.first = map_kind_first(level_list.chosen, count);
	map_kind_focus(list, level_list.first, level_list.chosen);

	return TRUE;
}

/* "solo map list update" */
static void level_list_update(struct widget_instance *list)
{
	struct widget_instance *description = list->parameters.list.extended_description;
	short kind = pc_menu_map_selection_active(screen_of(list)) ? level_list.kind :
		map_kind_shown(list, !g_forge_session_enabled, level_list.kind);
	short count, entry, level;

	if (g_forge_session_enabled && map_kind_singleplayer(kind))
	{
		kind = (short)(kind | 1);
		level_list.kind = kind;
		level_list.category[0] = 0;
		level_list.first = level_list.chosen = 0;
		map_kind_set(list, kind);
	}

	if (kind != level_list.kind)
	{
		if (map_kind_mcc(kind))
		{
			boolean chooser = focused_row(list) == 0;

			mcc_solo_list.campaign = kind == MAP_KIND_MCC_SINGLEPLAYER;
			mcc_map_browser_open(&mcc_solo_browsers[mcc_solo_list.campaign], mcc_solo_list.campaign);
			mcc_browser_focus(list, &mcc_solo_browsers[mcc_solo_list.campaign],
				&mcc_solo_list.first, &mcc_solo_list.chosen);
			if (chooser)
				focus_row(list, 0);
		}
		else if (map_kind_yelo(kind))
		{
			boolean chooser = focused_row(list) == 0;

			yelo_solo_list.campaign = kind == MAP_KIND_YELO_SINGLEPLAYER;
			yelo_map_browser_open(&yelo_solo_browsers[yelo_solo_list.campaign], yelo_solo_list.campaign);
			yelo_browser_focus(list, &yelo_solo_browsers[yelo_solo_list.campaign],
				&yelo_solo_list.first, &yelo_solo_list.chosen);
			if (chooser)
				focus_row(list, 0);
		}
		level_list.kind = kind;
		level_list.category[0] = 0;
		level_list.first = level_list.chosen = 0;
	}
	if (map_kind_mcc(kind))
	{
		mcc_solo_list_update(list);
		return;
	}
	if (map_kind_yelo(kind))
	{
		yelo_solo_list_update(list);
		return;
	}
	count = map_kind_count(kind, level_list.map_count, level_list.category);
	entry = map_kind_rows_update(list, &level_list.first, count,
		kind == MAP_KIND_SINGLEPLAYER ? level_row_text :
		kind == MAP_KIND_MULTIPLAYER ? multiplayer_map_text : level_list_custom_text);
	if (entry != NONE)
		level_list.chosen = entry;
	if (kind != MAP_KIND_SINGLEPLAYER)
	{
		short display = NONE;

		if (kind == MAP_KIND_CUSTOM_SINGLEPLAYER || kind == MAP_KIND_CUSTOM_MULTIPLAYER)
		{
			short flat = map_browse_flat(kind == MAP_KIND_CUSTOM_SINGLEPLAYER, level_list.category,
				level_list.chosen);

			if (flat != NONE)
				display = custom_edition_maps_display_index_of(kind == MAP_KIND_CUSTOM_SINGLEPLAYER, flat);
		}
		else if (level_list.chosen < count)
		{
			display = map_kind_display_index(kind, level_list.chosen);
		}
		visible_set(named(description, "replay_level_right_item", 0), display != NONE);
		map_description_show(description, NONE, display);
		profile_name_show(description);
		return;
	}
	visible_set(named(description, "replay_level_right_item", 0), TRUE);
	map_description_show(description, 0, NONE);
	campaign.shown_level = level_list.chosen;
	level = campaign.shown_level;
	if (!campaign.levels[level].available)
		level = LEVEL_UNAVAILABLE;
	level_description(description, "replay_level", level, level == campaign.saved_level,
		level == LEVEL_UNAVAILABLE ? NULL : campaign.levels[level].finished, NONE);
	profile_name_show(description);
}

/* "solo level set map": the level shown, if reached, or the Custom Edition
campaign map, for the difficulty menu; or the multiplayer map, played at
once (FALSE: no difficulty menu). A custom folder opens and stays here. The
list is read again first: a tap on the touchscreen focuses a row and
activates it at once, before the list's update has read which row it is (it
started the level shown before, Pillar of Autumn on a new profile). The map
and gametype lists do the same. */
static boolean level_choose(struct widget_instance *list, short controller)
{
	short level, count;
	boolean custom, custom_campaign;
	short flat = NONE;

	level_list_update(list);
	level = campaign.shown_level;
	count = map_kind_count(level_list.kind, level_list.map_count, level_list.category);
	custom = level_list.kind == MAP_KIND_CUSTOM_SINGLEPLAYER ||
		level_list.kind == MAP_KIND_CUSTOM_MULTIPLAYER;
	custom_campaign = level_list.kind == MAP_KIND_CUSTOM_SINGLEPLAYER;

	if (map_kind_mcc(level_list.kind))
		return mcc_solo_choose(controller);
	if (map_kind_yelo(level_list.kind))
		return yelo_solo_choose(controller);

	if (custom)
		flat = map_browse_flat(custom_campaign, level_list.category, level_list.chosen);
	if (level_list.kind != MAP_KIND_SINGLEPLAYER && (level_list.chosen < 0 || level_list.chosen >= count))
		return campaign_fail();
	if (custom && map_browse_folder(custom_campaign, level_list.category, level_list.chosen))
	{
		level_folder_open(list, level_list.chosen);
		return FALSE;
	}
	if (level_list.kind == MAP_KIND_MULTIPLAYER || level_list.kind == MAP_KIND_CUSTOM_MULTIPLAYER)
	{
		struct player_profile profile;
		char const *map_name = level_list.kind == MAP_KIND_MULTIPLAYER ? level_list.map_names[level_list.chosen] :
			custom_map_level_name(level_list.kind, flat);

		if (!map_name || !campaign_profile(controller, &profile))
			return campaign_fail();
		campaign_start(map_name, main_get_difficulty(), controller, FALSE);
		return FALSE;
	}
	if (level_list.kind == MAP_KIND_CUSTOM_SINGLEPLAYER)
	{
		char const *map_name = custom_map_level_name(level_list.kind, flat);

		if (!map_name)
			return campaign_fail();
		main_set_map_name(map_name);
		main_defer_map_map_change();
		return TRUE;
	}
	if (level < 0 || level >= NUMBER_OF_SINGLE_PLAYER_LEVELS || !campaign.levels[level].available)
		return campaign_fail();
	/* (not yet: setting it at the main menu changes map, as the Xbox's has it
	not) */
	main_set_map_name(main_get_solo_level_name(level));
	main_defer_map_map_change();
	return TRUE;
}

/* the difficulty menu: "difficulty item select" starts the game at the
item's; "set difficulty" (its OK button) at the one its description shows */
static boolean difficulty_start(short difficulty, short controller)
{
	struct player_profile profile;
	char const *map_name = main_get_map_name();

	if (!campaign_profile(controller, &profile))
		return campaign_fail();
	if (mcc_maps_level_campaign(map_name) || yelo_maps_level_campaign(map_name))
	{
		campaign_start(map_name, PIN(difficulty, 0, 3), controller, FALSE);
		return TRUE;
	}
	/* (a campaign level, or a Custom Edition campaign map) */
	if (!custom_edition_maps_level_campaign(map_name))
		map_name = main_get_solo_level_name(0);
	campaign_start(map_name, PIN(difficulty, 0, 3), controller, FALSE);
	return TRUE;
}
static short difficulty_shown(struct widget_instance *widget)
{
	for (; widget; widget = widget->parent)
	{
		if (!strcmp(widget->name, "difficulty_select_list") && widget->parameters.list.extended_description)
		{
			struct widget_instance *picture = named(widget->parameters.list.extended_description,
				"difficulty_options", 0);

			return picture ? picture->animation.current_frame_index : main_get_difficulty();
		}
	}
	return main_get_difficulty();
}

static short sibling_index(struct widget_instance *widget)
{
	struct widget_instance *child;
	short index = 0;

	for (child = widget->parent ? widget->parent->child : widget; child && child != widget; child = child->next)
		index++;
	return index;
}

/* Load Game's list: each profile's saved game (read with the profile as
player 1's, which then is again) */
static void saved_games_read(short controller)
{
	struct player_profile profile, active;
	long profiles[MAXIMUM_PROFILES];
	long active_index;
	word count = MAXIMUM_PROFILES;
	short index;

	campaign.saved_game_count = 0;
	memset(mcc_saved_game_names, 0, sizeof(mcc_saved_game_names));
	if (!campaign_profile(controller, &active))
		return;
	active_index = player_ui_get_active_player_profile_index(0);
	player_profiles_enumerate_available_to_local_player_index(NONE, &count, profiles, FALSE);
	for (index = 0; index < (short)count && campaign.saved_game_count < MAXIMUM_ROWS; index++)
	{
		struct campaign_saved_game *saved_game = &campaign.saved_games[campaign.saved_game_count];
		char const *map_name;

		if (!((unsigned long)profiles[index] & PROFILE_VALID_BIT) || !player_profile_get(profiles[index], &profile))
			continue;
		player_ui_set_active_player_profile(0, profiles[index], &profile);
		if (mcc_saved_game_read(mcc_saved_game_names[campaign.saved_game_count], &saved_game->difficulty))
		{
			saved_game->profile_index = profiles[index];
			saved_game->level = NONE;
			ustrncpy(saved_game->profile_name, profile.player_name, MAXIMUM_PLAYER_PROFILE_NAME_LENGTH);
			saved_game->profile_name[MAXIMUM_PLAYER_PROFILE_NAME_LENGTH] = 0;
			campaign.saved_game_count++;
			continue;
		}
		if (ui_widget_port_saved_game(&map_name, &saved_game->level, &saved_game->difficulty))
		{
			saved_game->profile_index = profiles[index];
			ustrncpy(saved_game->profile_name, profile.player_name, MAXIMUM_PLAYER_PROFILE_NAME_LENGTH);
			saved_game->profile_name[MAXIMUM_PLAYER_PROFILE_NAME_LENGTH] = 0;
			campaign.saved_game_count++;
		}
	}
	player_ui_set_active_player_profile(0, active_index, &active);
	campaign_levels_read(&active);
}

/* "load game menu init" */
static boolean saved_game_list_initialize(struct widget_instance *list, short controller)
{
	short index;

	saved_games_read(controller);
	campaign.shown_saved_game = 0;
	for (index = 0; index < campaign.saved_game_count; index++)
	{
		if (campaign.saved_games[index].profile_index == player_ui_get_active_player_profile_index(0))
			campaign.shown_saved_game = index;
	}
	focus_row(list, campaign.saved_game_count ? campaign.shown_saved_game : NONE);
	return TRUE;
}

static void saved_game_row_text(short row, wchar_t *text)
{
	ustrncpy(text, campaign.saved_games[row].profile_name, ROW_TEXT_LENGTH - 1);
	text[ROW_TEXT_LENGTH - 1] = 0;
}

/* "load game list update" */
static void saved_game_list_update(struct widget_instance *list)
{
	struct widget_instance *description = list->parameters.list.extended_description;
	struct widget_instance *item = named(description, "load_level_right_item", 0);
	short row = focused_row(list);

	rows_update(list, campaign.saved_game_count, saved_game_row_text);
	if (row != NONE && row < campaign.saved_game_count)
		campaign.shown_saved_game = row;
	if (campaign.shown_saved_game >= campaign.saved_game_count)
		campaign.shown_saved_game = campaign.saved_game_count - 1;
	if (item)
		item->visible = campaign.saved_game_count > 0;
	if (campaign.saved_game_count > 0)
	{
		struct campaign_saved_game const *saved_game = &campaign.saved_games[campaign.shown_saved_game];

		if (mcc_saved_game_names[campaign.shown_saved_game][0])
		{
			short index = mcc_maps_find(mcc_saved_game_names[campaign.shown_saved_game]);
			struct widget_instance *picture = named(description, "load_level_right_pic", 0);
			level_description(description, "load_level",
				index == NONE ? LEVEL_UNAVAILABLE : MCC_MAPS_FIRST_DISPLAY_INDEX + index,
				FALSE, NULL, saved_game->difficulty);
			if (picture) picture->animation.current_frame_index = LEVEL_UNAVAILABLE;
			profile_name_show(description);
			return;
		}
		level_description(description, "load_level", saved_game->level, FALSE, NULL, saved_game->difficulty);
	}
	else if (row != NONE)
	{
		focus_row(list, NONE);
	}
	profile_name_show(description);
}

/* "load game menu activated": the saved game goes on, with its profile as
player 1's */
static boolean saved_game_continue(short controller)
{
	struct campaign_saved_game const *saved_game;
	struct player_profile profile;

	if (campaign.shown_saved_game < 0 || campaign.shown_saved_game >= campaign.saved_game_count)
		return campaign_fail();
	saved_game = &campaign.saved_games[campaign.shown_saved_game];
	if (!player_profile_get(saved_game->profile_index, &profile))
		return campaign_fail();
	player_ui_set_active_player_profile(0, saved_game->profile_index, &profile);
	if (mcc_saved_game_names[campaign.shown_saved_game][0])
	{
		char const *name = mcc_saved_game_names[campaign.shown_saved_game];
		if (!mcc_cache_require(name, 0))
			return campaign_fail();
		campaign_start(name, saved_game->difficulty, controller, TRUE);
		return TRUE;
	}
	campaign_start(main_get_solo_level_name(saved_game->level), saved_game->difficulty, controller, TRUE);
	return TRUE;
}

/* "load game menu delete request" (before its question) and "delete
finish" (its OK): the saved game shown goes */
static boolean saved_game_delete_request(void)
{
	if (campaign.shown_saved_game < 0 || campaign.shown_saved_game >= campaign.saved_game_count)
		return campaign_fail();
	campaign.saved_game_to_delete = campaign.shown_saved_game;
	return TRUE;
}

static boolean saved_game_delete(short controller)
{
	char path[256];

	if (campaign.saved_game_to_delete < 0 || campaign.saved_game_to_delete >= campaign.saved_game_count ||
		!player_profile_get_enclosing_directory_path(campaign.saved_games[campaign.saved_game_to_delete].profile_index,
			path) || strlen(path) + strlen("savegame.bin") >= sizeof(path))
	{
		return campaign_fail();
	}
	strcat(path, "savegame.bin");
	if (!DeleteFileA(path))
		platform_log("menus: could not delete %s", path);
	campaign.saved_game_to_delete = NONE;
	saved_games_read(controller);
	return TRUE;
}

/* the settings' screens (tools/port_settings.py): every spinner of a
setting in the screen */
static void settings_each(struct widget_instance *widget, boolean (*visit)(struct widget_instance *spinner,
	struct pc_menu_setting *setting))
{
	struct widget_instance *child;

	for (child = widget->child; child; child = child->next)
	{
		struct pc_menu_setting *setting = child->type == 2 && !spinner_item(child) ?
			pc_menu_setting_get(child->definition_tag_index) : NULL;

		if (setting)
			visit(child, setting);
		else
			settings_each(child, visit);
	}
}

static struct widget_instance *screen_of(struct widget_instance *widget)
{
	while (widget->parent)
		widget = widget->parent;
	return widget;
}

static boolean screen_is_modern(struct widget_instance const *screen)
{
	char const *tag_name;

	if (!screen || !pc_menu_tag(screen->definition_tag_index))
		return FALSE;
	if (screen->name && !strcmp(screen->name, "server_browser_screen"))
		return TRUE;
	tag_name = tag_get_name(screen->definition_tag_index);
	return tag_name && strstr(tag_name, "\\modern\\") != NULL;
}

/* "port settings save" (OK): those changed written, and applied */
static boolean setting_changed_save(struct widget_instance *spinner, struct pc_menu_setting *setting)
{
	short index = spinner->parameters.list.selected_index;

	if (index < 0 || index >= setting->value_count || index == setting->loaded_index)
		return TRUE;
	if (!setting_write(setting->setting, setting->values[index]))
	{
		platform_log("menus: could not set %s", setting->setting);
		return FALSE;
	}
	platform_log("menus: %s = %s", setting->setting, setting->values[index]);
	setting->loaded_index = index;
	return TRUE;
}

/* "port settings keep" */
static boolean setting_keep(struct widget_instance *spinner, struct pc_menu_setting *setting)
{
	short index = spinner->parameters.list.selected_index;

	setting->kept_index = index >= 0 && index < setting->value_count && index != setting->loaded_index ? index : NONE;
	return TRUE;
}

/* "port settings defaults" */
static boolean setting_default_show(struct widget_instance *spinner, struct pc_menu_setting *setting)
{
	char text[300];

	if (setting_text(setting->setting, text, sizeof(text), TRUE))
		spinner->parameters.list.selected_index = setting_value_index(setting, text);
	return TRUE;
}

/* "port settings help": the line of the row chosen (by its label's string:
the buttons' is the first) */
static void settings_help(struct widget_instance *list)
{
	struct widget_instance *help = list->parameters.list.extended_description;
	struct widget_instance *row = list->focused_child;
	short index = 0;

	if (!help)
		return;
	if (named(list, "ui_map_spinner", 0))
	{
		wchar_t wide[256];
		char msg_buf[512];
		char const *msg = NULL;

		if (row && !strcmp(row->name, "op_ui_map"))
		{
			struct widget_instance *spinner = named(list, "ui_map_spinner", 0);
			struct pc_menu_setting *setting = spinner ? pc_menu_setting_get(spinner->definition_tag_index) : NULL;
			short sel = spinner ? spinner->parameters.list.selected_index : NONE;
			char const *id = (setting && sel >= 0 && sel < setting->value_count) ? setting->values[sel] : "";

			ui_maps_help_text(id, wide, (long)NUMBEROF(wide));
		}
		else if (row && !strcmp(row->name, "op_ui_style"))
		{
			struct widget_instance *spinner = named(list, "ui_style_spinner", 0);
			struct pc_menu_setting *setting = spinner ? pc_menu_setting_get(spinner->definition_tag_index) : NULL;
			short sel = spinner ? spinner->parameters.list.selected_index : NONE;
			char const *val = (setting && sel >= 0 && sel < setting->value_count) ? setting->values[sel] : "auto";

			if (!strcmp(val, "map"))
				msg = "MAP STYLE: Sample the loaded ui.map's 2D shell art, accent color, and menu fonts while keeping OpenCE/Faber screens.";
			else if (!strcmp(val, "opence"))
				msg = "OPENCE STYLE: Keep the ui.map's 3D background, camera, music, and SFX while drawing OpenCE's 4x blue PNG chrome.";
			else
				msg = "AUTO: OpenCE 4x PNG chrome on stock maps/ui.map, and MAP STYLE on any custom Xbox or Custom Edition ui.map.";
		}
		else if (row && !strcmp(row->name, "op_ui_theme"))
		{
			struct widget_instance *spinner = named(list, "ui_theme_spinner", 0);
			struct pc_menu_setting *setting = spinner ? pc_menu_setting_get(spinner->definition_tag_index) : NULL;
			short sel = spinner ? spinner->parameters.list.selected_index : NONE;
			char const *val = (setting && sel >= 0 && sel < setting->value_count) ? setting->values[sel] : "default";
			long ti, tcount = ui_theme_count();
			long found = 0;

			for (ti = 0; ti < tcount; ti++)
			{
				if (!_stricmp(ui_theme_id(ti), val))
				{
					found = ti;
					break;
				}
			}
			snprintf(msg_buf, sizeof(msg_buf), "%s (by %s v%s)\n%s",
				ui_theme_name(found),
				ui_theme_author(found)[0] ? ui_theme_author(found) : "User",
				ui_theme_version(found)[0] ? ui_theme_version(found) : "1.0",
				ui_theme_description(found));
			msg = msg_buf;
		}
		else if (row && !strcmp(row->name, "op_ui_theme_hud_force"))
		{
			msg = "ON: Apply custom HUD PNGs even on custom maps with modified HUD bitmaps.\nOFF: Only override stock HUD textures unless mapped in hud_layout.xml.";
		}
		else if (row && !strcmp(row->name, "op_ui_layout"))
		{
			msg = "Choose CLASSIC (FaberCE editable layout) or MODERN (OpenCE lobby/settings layout).\nSwitch to CLASSIC to use Live UI Edit Mode [F7].";
		}
		else if (row && !strcmp(row->name, "op_ui_layouts"))
		{
			msg = "Configure per-menu CLASSIC / MODERN layout overrides for individual screens.\nChanges are saved inside your active theme.";
		}
		else if (row && !strcmp(row->name, "op_ui_edit_mode"))
		{
			msg = "Toggle Live UI Edit Mode [F7] on Main Menu screens (Classic UI layout)\nto drag, resize, recolor, swap PNGs, or link a custom UI map.";
		}
		else if (row && !strcmp(row->name, "op_ui_theme_export"))
		{
			msg = "Export built-in menu XMLs, HUD templates, and fonts.json into\nFaber_data/themes/my_custom_theme/ as a starter pack.";
		}
		else if (row && !strcmp(row->name, "op_ui_theme_reload"))
		{
			msg = "Reload active theme XMLs, HUD layout, fonts, cursor, and overlays\nimmediately without restarting (shortcut: [F8]).";
		}
		else if (row && !strcmp(row->name, "op_ui_theme_new"))
		{
			msg = "Create a fresh clean theme folder (Faber_data/themes/custom_theme_N/)\nand switch to it so your other themes stay untouched.";
		}
		else if (row && !strcmp(row->name, "op_ui_theme_sync"))
		{
			msg = "Add new FaberCE assets (icons, skulls) into your active theme without\noverwriting edits, and repair broken/hidden menu overrides.";
		}
		else if (row && !strcmp(row->name, "op_ui_theme_reset"))
		{
			msg = "Revert UI THEME back to DEFAULT (FaberCE) immediately.\nYour custom theme folders remain saved in Faber_data/themes/.";
		}
		else
		{
			msg = "Press OK to save and immediately reload the main menu.\nDEFAULTS resets UI MAP, UI STYLE, and UI THEME.";
		}
		if (msg)
		{
			long i;

			for (i = 0; i + 1 < (long)NUMBEROF(wide) && msg[i]; i++)
				wide[i] = (wchar_t)(unsigned char)msg[i];
			wide[i] = 0;
		}
		text_set_length(help, wide, (short)NUMBEROF(wide));
		return;
	}
	if (row && row->child && row->child->type == 1 && strncmp(row->name, "button", 6))
	{
		short label = pc_menu_string_index(row->child->definition_tag_index);

		if (label != NONE)
			index = label + 1;
	}
	help->parameters.text_box.string_list_index = index;
}

/* Use the spinner's pending mode so choosing Hard or Soft reveals its
   options before OK saves the settings. */
static void shadow_rows_show(struct widget_instance *list)
{
	struct widget_instance *mode = named(list, "modern_shadows_spinner", 0);
	struct pc_menu_setting *setting = mode ? pc_menu_setting_get(mode->definition_tag_index) : NULL;
	struct widget_instance *row;
	short index;
	boolean modern;

	if (!setting)
		return;
	index = mode->parameters.list.selected_index;
	modern = index >= 0 && index < setting->value_count && strcmp(setting->values[index], "off") != 0;
	for (row = list->child; row; row = row->next)
	{
		if (!strncmp(row->name, "op_", 3) && row != mode->parent && strcmp(row->name, "op_shadow_resolution"))
			row->visible = modern;
	}
	if (list->focused_child && !list->focused_child->visible)
	{
		list->focused_child = mode->parent;
		list->parameters.list.selected_index = 0;
	}
}

/* Video Setup's Resolution and Window Size, in the one row's place
(tools/port_settings.py): the one the display mode shown uses (Window Size
the window's, Resolution fullscreen's and borderless's) is shown, and the
list passes over the other, which takes no focus while it is hidden */
static void video_rows_show(struct widget_instance *list)
{
	struct widget_instance *mode = named(list, "mode_spinner", 0);
	struct widget_instance *resolution = named(list, "op_resolution", 0);
	struct widget_instance *window_size = named(list, "op_window_size", 0);
	struct pc_menu_setting *setting = mode ? pc_menu_setting_get(mode->definition_tag_index) : NULL;
	struct widget_instance *shown, *child;
	short index;

	if (!setting || !resolution || !window_size)
		return;
	index = mode->parameters.list.selected_index;
	shown = index >= 0 && index < setting->value_count && !strcmp(setting->values[index], "windowed") ?
		window_size : resolution;
	resolution->visible = shown == resolution;
	window_size->visible = shown == window_size;
	/* (the focus on the one hidden goes to the one shown: Defaults can
	change the mode while it has it) */
	if (list->focused_child == (shown == resolution ? window_size : resolution))
	{
		for (index = 0, child = list->child; child && child != shown; child = child->next)
			index++;
		list->focused_child = shown;
		list->parameters.list.selected_index = index;
	}
}

/* Video Setup's Vulkan Driver (Android's: tools/port_settings.py), shown
while the backend shown is Vulkan; the list passes over it while it is
hidden, and the focus on it goes to the backend's row */
static void vk_driver_row_show(struct widget_instance *list)
{
	struct widget_instance *renderer = named(list, "renderer_spinner", 0);
	struct widget_instance *renderer_row = named(list, "op_renderer", 0);
	struct widget_instance *driver_row = named(list, "op_vk_driver", 0);
	struct pc_menu_setting *setting = renderer ? pc_menu_setting_get(renderer->definition_tag_index) : NULL;
	struct widget_instance *child;
	short index;

	if (!setting || !renderer_row || !driver_row)
		return;
	index = renderer->parameters.list.selected_index;
	driver_row->visible = index >= 0 && index < setting->value_count && !strcmp(setting->values[index], "vulkan");
	if (!driver_row->visible && list->focused_child == driver_row)
	{
		for (index = 0, child = list->child; child && child != renderer_row; child = child->next)
			index++;
		list->focused_child = renderer_row;
		list->parameters.list.selected_index = index;
	}
}

/* Network Setup's SERVER BROWSER's MASTER SERVERS (tools/port_settings.py:
its words): how many of masters.txt's answered when the browser last asked,
"<answered> OF <count>"; none listed, not asked yet, or off (network.listings
is "brokers"). masters.txt is read again every few seconds */
#define SERVER_BROWSER_WORDS \
	"pc\\main_menu\\settings_select\\player_setup\\player_profile_edit\\network_setup\\server_browser\\words"
enum
{
	_master_servers_word_of,
	_master_servers_word_none,
	_master_servers_word_not_asked,
	_master_servers_word_off,
};

static void master_servers_show(struct widget_instance *list)
{
	static int listed;
	static unsigned long read_time;
	static boolean read;
	struct widget_instance *value = named(list, "master_servers_value", 0);
	wchar_t text[ROW_TEXT_LENGTH], word[ROW_TEXT_LENGTH];
	int count, answered, asked;

	if (!value)
		return;
	if (!read || system_milliseconds() - read_time > 3000)
	{
		static char urls[MASTER_LIST_MAXIMUM_MASTERS][MASTER_LIST_URL_SIZE];
		static unsigned char keys[MASTER_LIST_MAXIMUM_MASTERS][MASTER_LIST_KEY_SIZE];

		listed = master_list_read(config_string("network.masters_file"), urls, keys, MASTER_LIST_MAXIMUM_MASTERS);
		read_time = system_milliseconds();
		read = TRUE;
	}
	master_list_counts(&count, &answered, &asked);
	if (master_list_policy() == _master_listings_brokers)
		words_get(SERVER_BROWSER_WORDS, _master_servers_word_off, text, NUMBEROF(text));
	else if (!listed)
		words_get(SERVER_BROWSER_WORDS, _master_servers_word_none, text, NUMBEROF(text));
	else if (!asked)
		words_get(SERVER_BROWSER_WORDS, _master_servers_word_not_asked, text, NUMBEROF(text));
	else
	{
		words_get(SERVER_BROWSER_WORDS, _master_servers_word_of, word, NUMBEROF(word));
		usnprintf(text, NUMBEROF(text) - 1, L"%d %s %d", answered, word, count);
		text[NUMBEROF(text) - 1] = 0;
	}
	text_set(value, text);
}

/* Network Setup's DISCORD ACCOUNT (tools/port_settings.py: its words): the
account, "LINKED AS <name> (<n> OF <masters>)", the link page's code while it
waits, revoked, expired (the passes ran out and no master answered), or not
linked; and a row a master, "<host>: <its state>", a server that refused
this machine for its VPN marking the one to link with (player_link.c) */
#define DISCORD_ACCOUNT_WORDS \
	"pc\\main_menu\\settings_select\\player_setup\\player_profile_edit\\network_setup\\discord_account\\words"
enum
{
	_discord_account_word_none,
	_discord_account_word_linked,
	_discord_account_word_waiting,
	_discord_account_word_revoked,
	_discord_account_word_expired,
	_discord_account_word_of,
	_discord_account_word_needed,
	_discord_account_word_no_master,
};

/* text widened into a wide one (ASCII) */
static void discord_account_widen(char const *text, wchar_t *wide, long size)
{
	long index;

	for (index = 0; text[index] && index < size - 1; index++)
		wide[index] = (wchar_t)(unsigned char)text[index];
	wide[index] = 0;
}

/* a state's word and its detail (a name, a code), into text */
static void discord_account_state_text(int state, char const *name, char const *code, wchar_t *text, long size)
{
	wchar_t word[ROW_TEXT_LENGTH], detail[48];
	short word_index = state == _player_link_state_linked ? _discord_account_word_linked :
		state == _player_link_state_waiting ? _discord_account_word_waiting :
		state == _player_link_state_revoked ? _discord_account_word_revoked :
		state == _player_link_state_expired ? _discord_account_word_expired :
		state == _player_link_state_needed ? _discord_account_word_needed : _discord_account_word_none;

	words_get(DISCORD_ACCOUNT_WORDS, word_index, word, NUMBEROF(word));
	discord_account_widen(state == _player_link_state_waiting ? code : state == _player_link_state_linked ||
		state == _player_link_state_expired ? name : "", detail, NUMBEROF(detail));
	if (detail[0])
		usnprintf(text, size - 1, L"%s %s", word, detail);
	else
		usnprintf(text, size - 1, L"%s", word);
	text[size - 1] = 0;
}

static void discord_account_show(struct widget_instance *list)
{
	struct widget_instance *value = named(list, "discord_account_value", 0);
	wchar_t text[ROW_TEXT_LENGTH], state_text[ROW_TEXT_LENGTH], word[ROW_TEXT_LENGTH], wide[96];
	char name[PLAYER_LINK_NAME_SIZE + 1], code[PLAYER_LINK_CODE_SIZE], host[80], row[32];
	long master;
	int state, linked, masters;

	if (!value)
		return;
	state = player_link_state(name, sizeof(name), code, sizeof(code), &linked, &masters);
	discord_account_state_text(state, name, code, text, NUMBEROF(text));
	/* ("(1 OF 2)": the masters it is linked with) */
	if (state == _player_link_state_linked && masters > 1)
	{
		words_get(DISCORD_ACCOUNT_WORDS, _discord_account_word_of, word, NUMBEROF(word));
		usnprintf(state_text, NUMBEROF(state_text) - 1, L"%s (%d %s %d)", text, linked, word, masters);
		state_text[NUMBEROF(state_text) - 1] = 0;
		text_set(value, state_text);
	}
	else
	{
		text_set(value, text);
	}
	for (master = 0; master < PLAYER_LINK_MAXIMUM_MASTERS; master++)
	{
		struct widget_instance *row_value;

		snprintf(row, sizeof(row), "link_master_%ld_value", master + 1);
		row_value = named(list, row, 0);
		if (!row_value)
			continue;
		state = player_link_master_state((int)master, host, sizeof(host), name, sizeof(name), code, sizeof(code));
		if (!host[0])
		{
			words_get(DISCORD_ACCOUNT_WORDS, _discord_account_word_no_master, text, NUMBEROF(text));
			text_set(row_value, text);
			continue;
		}
		discord_account_state_text(state, name, code, state_text, NUMBEROF(state_text));
		discord_account_widen(host, wide, NUMBEROF(wide));
		usnprintf(text, NUMBEROF(text) - 1, L"%s: %s", wide, state_text);
		text[NUMBEROF(text) - 1] = 0;
		text_set(row_value, text);
	}
}

/* Graphics' button style follows the pending HUD choice, including Defaults.
The remaining options close the gap; the help and bottom buttons stay put. */
/* Button Appearance filters its rows in the controller feature module. */
#include "controller_buttons.h"
#include "../src/dualsense.h"
#include "keyboard_prompts.h"
#include "menu_button_glyphs.h"
#include "controller_button_menu.inl"

/* the pending Main Menu choice controls visibility without resetting either preference */
static void menu_style_rows_show(struct widget_instance *list)
{
	struct widget_instance *menus = named(list, "menus_spinner", 0);
	struct widget_instance *layout, *thumbnail, *row;
	boolean pc;
	short shift;

	if (!menus)
		return;
	layout = named(list, "op_map_selection_layout", 0);
	thumbnail = named(list, "op_map_thumbnail_style", 0);
	if (!layout || !thumbnail)
		return;
	pc = menus->parameters.list.selected_index == 0;
	if (layout->visible != pc)
	{
		shift = 2 * (thumbnail->vertical_offset - layout->vertical_offset);
		for (row = thumbnail->next; row && !strncmp(row->name, "op_", 3); row = row->next)
			row->vertical_offset += pc ? shift : -shift;
		layout->visible = thumbnail->visible = pc;
	}
	if (!pc && (list->focused_child == layout || list->focused_child == thumbnail))
	{
		short idx = 0;
		struct widget_instance *c;
		for (c = list->child; c && c != menus->parent; c = c->next)
			idx++;
		focus_row(list, idx);
	}
}

static void hud_button_style_row_show(struct widget_instance *list)
{
	struct widget_instance *hud = named(list, "high_res_hud_spinner", 0);
	struct widget_instance *row = named(list, "op_hud_button_style", 0);
	struct pc_menu_setting *setting = hud ? pc_menu_setting_get(hud->definition_tag_index) : NULL;
	struct widget_instance *child;
	short index;
	boolean visible;

	if (!setting || !row) return;
	index = hud->parameters.list.selected_index;
	visible = index >= 0 && index < setting->value_count && !strcmp(setting->values[index], "true");
	if (row->visible != visible)
	{
		for (child = row->next; child; child = child->next)
			if (!strncmp(child->name, "op_", 3))
				child->vertical_offset += visible ? 30 : -30;
		row->visible = visible;
	}
	if (!visible && list->focused_child == row)
	{
		for (index = 0, child = list->child; child && child != hud->parent; child = child->next)
			index++;
		list->focused_child = hud->parent;
		list->parameters.list.selected_index = index;
	}
}

/* ---------- HDR Calibration (tools/port_settings.py): Extra Effects' row
for it is there only with an HDR display (display.hdr_output's window, the
system's HDR on); on its screen the renderer draws the pattern of the row
chosen, at the values the rows show, and the display takes them until the
screen closes (d3d8_gl.c). OK writes them, as any settings screen's does. */

/* d3d8_gl.c's patterns */
#define HDR_CALIBRATION_PEAK 0
#define HDR_CALIBRATION_PAPER_WHITE 1

/* the pattern shown: the last row chosen's (the buttons keep it) */
static int hdr_calibration_pattern = HDR_CALIBRATION_PEAK;

static void hdr_calibration_row_show(struct widget_instance *list)
{
	struct widget_instance *row = named(list, "op_hdr_calibration", 0);
	struct widget_instance *child;
	short index;

	if (!row)
		return;
	row->visible = halo_hdr_calibration_available() != 0;
	/* (the focus on it, if the display's HDR went off, to the row before) */
	if (!row->visible && list->focused_child == row && row->previous)
	{
		for (index = 0, child = list->child; child && child != row->previous; child = child->next)
			index++;
		list->focused_child = row->previous;
		list->parameters.list.selected_index = index;
	}
}

/* the number a spinner of a setting shows; 0 if none */
static int setting_number_shown(struct widget_instance *list, char const *spinner_name)
{
	struct widget_instance *spinner = named(list, spinner_name, 0);
	struct pc_menu_setting *setting = spinner ? pc_menu_setting_get(spinner->definition_tag_index) : NULL;
	short index;

	if (!setting)
		return 0;
	index = spinner->parameters.list.selected_index;
	return index >= 0 && index < setting->value_count ? atoi(setting->values[index]) : 0;
}

/* "port hdr calibration" (its list's, as it is drawn) */
static void hdr_calibration_update(struct widget_instance *list)
{
	struct widget_instance *row = list->focused_child;

	if (row && !strcmp(row->name, "op_hdr_peak_brightness"))
		hdr_calibration_pattern = HDR_CALIBRATION_PEAK;
	else if (row && !strcmp(row->name, "op_hdr_paper_white"))
		hdr_calibration_pattern = HDR_CALIBRATION_PAPER_WHITE;
	halo_hdr_calibration_show(hdr_calibration_pattern, setting_number_shown(list, "hdr_paper_white_spinner"),
		setting_number_shown(list, "hdr_peak_brightness_spinner"));
}

/* ---------- Change Color: the profile's colour, from a list of the
game's colours (more than its rows: it scrolls), by the Xbox's names for
its spinner's functions */

#define COLOR_COUNT 18
#define COLOR_ROWS 11

static struct
{
	/* the colour on the first row, and the colour chosen */
	short first;
	short color;
} color_list;

/* port: a Custom Edition map has not the port's string list: the game's 18 primary colours by name */
static wchar_t const *const color_names[COLOR_COUNT] =
{
	L"White", L"Black", L"Red", L"Blue", L"Gray", L"Yellow", L"Green", L"Pink", L"Purple",
	L"Cyan", L"Cobalt", L"Orange", L"Teal", L"Sage", L"Brown", L"Tan", L"Maroon", L"Salmon"
};

static void color_row_text(short row, wchar_t *text)
{
	string_get("pc\\main_menu\\settings_select\\player_setup\\player_profile_edit\\color_edit\\colors_list",
		(short)(color_list.first + row), text);
}

/* "color picker menu initialize": on the profile's colour */
static boolean color_list_initialize(struct widget_instance *list)
{
	struct player_profile *profile = player_ui_get_edit_player_profile();

	if (!profile)
		return FALSE;
	color_list.color = (short)PIN(profile->primary_color_index, 0, COLOR_COUNT - 1);
	color_list.first = (short)PIN(color_list.color - COLOR_ROWS / 2, 0, COLOR_COUNT - COLOR_ROWS);
	if (custom_edition_menu_widget(list) && list->name && !strcmp(list->name, "color_select_list"))
	{
		/* port: rows 1 to 9 hold the colours */
		color_list.first = (short)PIN(color_list.color - 4, 0, COLOR_COUNT - 9);
		focus_row(list, (short)(color_list.color - color_list.first + 1));
		return TRUE;
	}
	focus_row(list, (short)(color_list.color - color_list.first));
	return TRUE;
}

/* (ui_widget.c) whether the pointer moved the menus' focus last */
boolean ui_widget_port_pointer_focused(void);
boolean ui_widget_port_hover_focused(void);

/* Whether a list whose focus is on its first or last row moves on: when the
d-pad put it there. The pointer resting there would make it move every
frame; the wheel scrolls it instead. */
static boolean list_scrolls_at_end(void)
{
	return !ui_widget_port_pointer_focused();
}

/* a list of more items than its rows: the row chosen kept off its ends
while there are more past them, the list moving instead; the item chosen,
or NONE (its buttons) */
static short list_scroll(struct widget_instance *list, short *first, short count, short rows)
{
	short row = focused_row(list);

	if (row == rows - 1 && *first + rows < count && list_scrolls_at_end())
	{
		(*first)++;
		focus_row(list, --row);
	}
	else if (row == 0 && *first > 0 && list_scrolls_at_end())
	{
		(*first)--;
		focus_row(list, ++row);
	}
	return row == NONE || row >= rows ? NONE : (short)(*first + row);
}

static boolean color_list_initialize(struct widget_instance *list);
static boolean color_choose(void);
static void color_list_update(struct widget_instance *list);
static void hide_row_arrows(struct widget_instance *list);

void pc_menu_color_update(struct widget_instance *list)
{
	color_list_update(list);
	hide_row_arrows(list);
}

/* port: a Custom Edition map's colour screen is laid out as its map lists are: row 0 pages up, row 10 pages
down, rows 1 to 9 hold the colours (nine a page) */
#define COLOR_OWN_ROWS 9

/* the row clicked (ui_widget_event_handler_functions.c, Halo PC's 160): FALSE if it paged, TRUE if it is a colour */
static boolean color_row_click_paging(struct widget_instance *row);

boolean pc_menu_color_row_click(struct widget_instance *row)
{
	if (color_row_click_paging(row))
	{
		short color = (short)(color_list.first + sibling_index(row) - 1);

		if (color >= 0 && color < COLOR_COUNT)
		{
			color_list.color = color;
		}
		return TRUE;
	}
	return FALSE;
}

static boolean color_row_click_paging(struct widget_instance *row)
{
	if (!strcmp(row->name, "list_item_0"))
	{
		if (color_list.first > 0)
			ui_play_audio_feedback_sound(SOUND_CURSOR);
		color_list.first = (short)MAX(0, color_list.first - COLOR_OWN_ROWS);
	}
	else if (!strcmp(row->name, "list_item_10"))
	{
		if (color_list.first + COLOR_OWN_ROWS < COLOR_COUNT)
			ui_play_audio_feedback_sound(SOUND_CURSOR);
		color_list.first = (short)MIN(COLOR_COUNT - COLOR_OWN_ROWS, color_list.first + COLOR_OWN_ROWS);
	}
	else
		return TRUE;
	return FALSE;
}

/* port: a map's own list's scroll button (its first and last rows): shown always on its row, greyed when there
is nothing to scroll to, its picture's second frame (a guess) while the focus is on its row. Other rows hide it. */
static void scroll_button_set(struct widget_instance *row, char const *name, boolean shown, boolean enabled)
{
	struct widget_instance *button = named(row, name, 0);

	if (!button)
		return;
	button->visible = shown;
	button->alpha_modifier = enabled ? 1.0f : 0.5f;
	button->animation.current_frame_index = 0;
}

static void color_own_list_update(struct widget_instance *list)
{
	struct widget_instance *description = list->parameters.list.extended_description;
	struct widget_instance *widget;
	struct widget_instance *row;
	short focused = focused_row(list);
	short index = 0;

	if (focused == COLOR_OWN_ROWS && color_list.first + COLOR_OWN_ROWS < COLOR_COUNT && list_scrolls_at_end())
	{
		color_list.first++;
		focus_row(list, --focused);
	}
	else if (focused == 1 && color_list.first > 0 && list_scrolls_at_end())
	{
		color_list.first--;
		focus_row(list, ++focused);
	}
	if ((widget = named(description, "awards_right_pic", 0)) != NULL)
		widget->animation.current_frame_index = color_list.color;
	if (focused >= 1 && focused <= COLOR_OWN_ROWS && !ui_widget_port_hover_focused())
		color_list.color = (short)(color_list.first + focused - 1);
	for (row = list->child; row; row = row->next, index++)
	{
		short color = (short)(color_list.first + index - 1);
		boolean is_color = index >= 1 && index <= COLOR_OWN_ROWS;

		if (strncmp(row->name, "list_item_", 10))
			break;
		row->visible = !is_color || color < COLOR_COUNT;
		if (is_color && color < COLOR_COUNT)
			text_set(named(row, "list_item_text", 0), color_names[color]);
		visible_set(named(row, "list_item_text", 0), is_color);
		visible_set(named(row, "list_item_arrows", 0), FALSE);
		scroll_button_set(row, "scroll_up_button", index == 0, color_list.first > 0);
		scroll_button_set(row, "scroll_down_button", index == COLOR_OWN_ROWS + 1,
			color_list.first + COLOR_OWN_ROWS < COLOR_COUNT);
		/* the bitmap shows only the colour the profile has (the third frame); passing the focus over a row
		changes its text's colour alone */
		if (row->animation.number_of_sprite_frames == 2)
			row->animation.current_frame_index =
				(is_color && color < COLOR_COUNT && color == color_list.color) ? 1 : 0;
	}
	if ((widget = named(description, "color_right_name", 0)) != NULL)
		widget->parameters.text_box.string_list_index = color_list.color;
	if ((widget = named(description, "color_right_pic", 0)) != NULL)
	{
		widget->animation.current_frame_index = color_list.color;
		widget->visible = FALSE;
	}
	profile_name_show(description);
}

#include "custom_edition_menu_settings.inl"

/* "color picker update": the list scrolled on at its ends, the colour's
name and picture */
static void color_list_update(struct widget_instance *list)
{
	struct widget_instance *description = list->parameters.list.extended_description;
	struct widget_instance *widget;
	short color;

	if (custom_edition_menu_widget(list) && list->name && !strcmp(list->name, "color_select_list"))
	{
		color_own_list_update(list);
		return;
	}
	color = list_scroll(list, &color_list.first, COLOR_COUNT, COLOR_ROWS);
	if (color != NONE)
		color_list.color = color;
	rows_update(list, COLOR_ROWS, color_row_text);
	if ((widget = named(description, "color_right_name", 0)) != NULL)
		widget->parameters.text_box.string_list_index = color_list.color;
	if ((widget = named(description, "color_right_pic", 0)) != NULL)
	{
		widget->animation.current_frame_index = color_list.color;
		widget->visible = FALSE;
	}
	profile_name_show(description);
}

/* "color picker select color" */
static boolean color_choose(void)
{
	struct player_profile *profile = player_ui_get_edit_player_profile();
	long index = player_ui_get_edit_profile_index();
	struct faber_armor_loadout ar;

	if (!profile)
		return FALSE;
	profile->primary_color_index = color_list.color;
	faber_armor_get_loadout(index, &ar);
	ar.primary_color = (byte)PIN(color_list.color, 0, FIREFIGHT_EMBLEM_COLOR_COUNT - 1);
	ar.secondary_color = ar.primary_color;
	faber_armor_set_loadout(index, &ar);
	return TRUE;
}

/* ---------- the button-layout overlay (tools/port_settings.py's
CONTROLLERS): a picture of the platform's controller, and by each of its
buttons what the layout puts on it: on Gamepad Setup's BUTTON LAYOUT screen
("overlay"), the layouts its spinners show. The profile settings' row of
Gamepad Setup shows the controller alone ("overlay_small") */

#define LAYOUT_WORDS "pc\\main_menu\\settings_select\\player_setup\\player_profile_edit\\gamepad_setup\\layout\\words"
#define LAYOUT_LABEL_LENGTH 64
/* the picture's frames (Edit Profile Settings' list numbers its rows:
player_profile_edit_select_menu_update_extended_description): Gamepad
Setup's, over which the overlay is shown */
#define PROFILE_GAMEPAD_FRAME 2

/* the words: the game's twelve controls (input_abstraction.c's), then these */
enum
{
	_layout_word_move = 12,
	_layout_word_look,
	_layout_word_move_turn,
	_layout_word_strafe_look,
	_layout_word_press,
	_layout_word_dpad_up,
	_layout_word_dpad_down,
	_layout_word_dpad_left,
	_layout_word_dpad_right,
};

/* what the left stick and the right do in each stick layout (player_profile.h's,
as input_abstraction_update reads them); the D-pad does as the left stick */
static short const layout_stick_words[][2] =
{
	{ _layout_word_move, _layout_word_look },
	{ _layout_word_look, _layout_word_move },
	{ _layout_word_move_turn, _layout_word_strafe_look },
	{ _layout_word_strafe_look, _layout_word_move_turn },
};

/* the labels of one control each, by the Xbox's buttons (input.h's: the
others' by place, as xinput_sdl.c reads them) */
static struct
{
	char const *label;
	short button;
} const layout_labels[] =
{
	{ "label_a", _gamepad_analog_button_a },
	{ "label_b", _gamepad_analog_button_b },
	{ "label_x", _gamepad_analog_button_x },
	{ "label_y", _gamepad_analog_button_y },
	{ "label_black", _gamepad_analog_button_black },
	{ "label_white", _gamepad_analog_button_white },
	{ "label_trigger_left", _gamepad_analog_button_left_trigger },
	{ "label_trigger_right", _gamepad_analog_button_right_trigger },
	{ "label_start", _gamepad_binary_button_start },
	{ "label_back", _gamepad_binary_button_back },
};

/* the control the layout puts on the button, else NONE */
static short layout_control(struct game_input_preferences const *preferences, short button)
{
	short control;

	for (control = 0; control < NUMBEROF(preferences->game_control_to_xbox_buttons); control++)
	{
		if (preferences->game_control_to_xbox_buttons[control] == button)
			return control;
	}
	return NONE;
}

/* the word added to text (of LAYOUT_LABEL_LENGTH), after separator */
static void layout_word_append(wchar_t *text, wchar_t const *separator, char const *words, short word)
{
	wchar_t part[LAYOUT_LABEL_LENGTH];
	size_t length;

	words_get(words, word, part, NUMBEROF(part));
	length = ustrlen(text);
	ustrncpy(text + length, separator, LAYOUT_LABEL_LENGTH - 1 - length);
	text[LAYOUT_LABEL_LENGTH - 1] = 0;
	length = ustrlen(text);
	ustrncpy(text + length, part, LAYOUT_LABEL_LENGTH - 1 - length);
	text[LAYOUT_LABEL_LENGTH - 1] = 0;
}

/* a stick's label (the D-pad's: its directions): what it does, and on a
line each, what the layout puts on its buttons ("PRESS: CROUCH"); a line
ends with '\r', the strings' line break (a "\r\n" was two of them, and put
the second line below the label) */
static void layout_stick_label(struct widget_instance *label, struct game_input_preferences const *preferences,
	char const *words, short stick_word, short first_button, short button_count, short first_word)
{
	wchar_t text[LAYOUT_LABEL_LENGTH] = { 0 };
	short index;

	layout_word_append(text, L"", words, stick_word);
	for (index = 0; index < button_count; index++)
	{
		short control = layout_control(preferences, (short)(first_button + index));

		if (control != NONE)
		{
			layout_word_append(text, L"\r", words, (short)(first_word + index));
			layout_word_append(text, L" ", words, control);
		}
	}
	text_set_length(label, text, LAYOUT_LABEL_LENGTH);
}

static void layout_overlay_show(struct widget_instance *overlay, short button_preset, short joystick_preset)
{
	char const *words = LAYOUT_WORDS;
	struct game_input_preferences preferences = { 0 };
	short const *sticks = layout_stick_words[joystick_preset >= 0 && joystick_preset < NUMBEROF(layout_stick_words) ?
		joystick_preset : _joystick_preset_standard];
	short index;

	player_ui_button_preset_preferences(button_preset, &preferences);
	for (index = 0; index < NUMBEROF(layout_labels); index++)
	{
		wchar_t text[LAYOUT_LABEL_LENGTH] = { 0 };
		short control = layout_control(&preferences, layout_labels[index].button);

		if (control != NONE)
			layout_word_append(text, L"", words, control);
		text_set_length(named(overlay, layout_labels[index].label, 0), text, LAYOUT_LABEL_LENGTH);
	}
	layout_stick_label(named(overlay, "label_stick_left", 0), &preferences, words, sticks[0],
		_gamepad_binary_button_left_thumb, 1, _layout_word_press);
	layout_stick_label(named(overlay, "label_stick_right", 0), &preferences, words, sticks[1],
		_gamepad_binary_button_right_thumb, 1, _layout_word_press);
	layout_stick_label(named(overlay, "label_dpad", 0), &preferences, words, sticks[0],
		_gamepad_binary_button_dpad_up, 4, _layout_word_dpad_up);
}

/* the value of a spinner of profile.button_preset or joystick_preset */
static void layout_spinner_value(struct widget_instance *spinner, short *value)
{
	struct pc_menu_setting *setting = spinner ? pc_menu_setting_get(spinner->definition_tag_index) : NULL;
	short index = spinner ? spinner->parameters.list.selected_index : NONE;

	if (setting && index >= 0 && index < setting->value_count)
		*value = (short)atoi(setting->values[index]);
}

/* "port gamepad layout overlay" (the overlay's own) */
static void gamepad_layout_overlay(struct widget_instance *overlay)
{
	short button_preset = _button_preset_standard;
	short joystick_preset = _joystick_preset_standard;

	/* (the Switch's and the PS5's BUTTON LAYOUT is a row of its own:
	tools/port_settings.py) */
#if defined(HALO_SWITCH) || defined(HALO_PS5)
	layout_spinner_value(named(screen_of(overlay), "button_preset_console_spinner", 0), &button_preset);
#else
	layout_spinner_value(named(screen_of(overlay), "button_preset_spinner", 0), &button_preset);
#endif
	layout_spinner_value(named(screen_of(overlay), "joystick_preset_spinner", 0), &joystick_preset);
	layout_overlay_show(overlay, button_preset, joystick_preset);
}

/* "port gamepad layout preview" (the profile settings' picture): on
Gamepad Setup's row the overlay's controller, in its place */
static void profile_gamepad_layout(struct widget_instance *picture)
{
	struct widget_instance *overlay = picture->parent ? named(picture->parent, "overlay_small", 0) : NULL;
	boolean gamepad = picture->animation.current_frame_index == PROFILE_GAMEPAD_FRAME;

	picture->visible = !gamepad || !overlay;
	if (overlay)
		overlay->visible = gamepad;
}

/* ---------- Profiles: the player profiles, and a row to make one (as the
PC version's list has them, but by the Xbox's names for its spinner's
functions); choosing one makes it player 1's, the profile the campaign and
Settings use; deleting one asks first */

#define PROFILE_ROWS 11
#define PROFILE_DEFAULT_BIT 0x40000000UL

enum
{
	PROFILE_STEP_SELECT = 0,
	PROFILE_STEP_EDIT_MENU = 1,
	PROFILE_STEP_EMBLEM = 2,
	PROFILE_STEP_COLOR = 3,
	PROFILE_STEP_NAMEPLATE = 4,
	PROFILE_STEP_ARMOR = 5,
	PROFILE_STEP_EMBLEM_GRID = 6
};

enum
{
	_np_corner_top_right = 0,
	_np_corner_top_left = 1,
	_np_corner_bottom_left = 2,
	_np_corner_bottom_right = 3,
	NP_CORNER_COUNT = 4
};

static char const *const g_np_corner_keys[NP_CORNER_COUNT] =
{
	"top_right", "top_left", "bottom_left", "bottom_right"
};

static short menu_nameplate_corner_get(void)
{
	char const *c = config_string("display.nameplate_corner");
	short i;

	if (!c || !c[0])
		return _np_corner_top_right;
	for (i = 0; i < NP_CORNER_COUNT; i++)
	{
		if (!_stricmp(c, g_np_corner_keys[i]))
			return i;
	}
	return _np_corner_top_right;
}

static boolean text_field_editing(struct widget_instance *row);
static void text_field_begin(struct widget_instance *row, char const *text, short maximum,
	void (*done)(char const *text));
static void text_field_end(boolean keep);
static char const *profile_text_field_poll(void);
static void wide_to_text(wchar_t const *wide, char *text, short size);

static wchar_t const *const g_emblem_fg_names[FIREFIGHT_EMBLEM_FOREGROUND_COUNT] =
{
	/* Halo 3 Unique Classics (0..46) */
	L"Seventh Column",
	L"Marathon",
	L"Gas Mask",
	L"Bullseye",
	L"Surge",
	L"Da Bomb",
	L"Frown",
	L"Phoenix",
	L"Starburst",
	L"Sergeant",
	L"Smiley",
	L"Buzzsaw",
	L"Asterisk",
	L"Honeycomb",
	L"Tri-Junction",
	L"Demon Mask",
	L"Vortex",
	L"Double Chevron",
	L"Number 0",
	L"Number 1",
	L"Number 2",
	L"Number 3",
	L"Number 4",
	L"Number 5",
	L"Number 6",
	L"Number 7",
	L"Number 8",
	L"Number 9",
	L"Capsule",
	L"Inverted Triad",
	L"Club",
	L"Diamond",
	L"Crescent",
	L"Rebreather",
	L"Pinwheel",
	L"Hawk Swords",
	L"Heart",
	L"Kiss",
	L"Mark of Shame",
	L"Spade",
	L"Target Ring",
	L"Trident",
	L"Anvil",
	L"Plasma Grenade",
	L"Lightning",
	L"V-Wings",
	L"Military Star",
	/* Halo 4 Complete Multi-Layer Foregrounds (47..163) */
	L"Recruit",
	L"Tomcat",
	L"Triad",
	L"Bear Claw",
	L"Wasp",
	L"Campfire",
	L"Active Rooster",
	L"Cup of Death",
	L"Bulltrue",
	L"Leo",
	L"Drone",
	L"Atomic",
	L"Grunt",
	L"Dog Tags",
	L"Yin Yang",
	L"No Camping",
	L"Radioactive",
	L"Crosshairs",
	L"Anchor",
	L"Runes",
	L"Cone'd",
	L"Flaming Ninja",
	L"Stuck",
	L"Halt",
	L"Black Widow",
	L"Flaming Horns",
	L"Wolf",
	L"Valkyrie",
	L"Spartan Helmet",
	L"Pirate",
	L"Snake",
	L"Headshot",
	L"Skull King",
	L"Spartan Swords",
	L"Horse",
	L"Crossed Swords",
	L"Helmet",
	L"Jolly Roger",
	L"Spartan League",
	L"Rank Up",
	L"Wetworks",
	L"Stealth",
	L"Arrow on Target",
	L"Killer Bee",
	L"Operator",
	L"Winged",
	L"Anchored",
	L"Hog Tire",
	L"Pioneer",
	L"Arrowhead",
	L"Compass",
	L"Missile",
	L"Pathfinder",
	L"Lens",
	L"Grid",
	L"Recon Bot",
	L"Engineer",
	L"Screw",
	L"Wrench",
	L"Network",
	L"Rogue",
	L"Muzzled",
	L"Patch",
	L"Avian",
	L"Tracker",
	L"Planetary",
	L"The Trail",
	L"Celestial",
	L"Stalker",
	L"Foxed",
	L"Evil Stare",
	L"The Eye",
	L"Mastery",
	L"Projectile",
	L"Energy",
	L"Hardlight",
	L"Splatter",
	L"Covenant",
	L"Promethean",
	L"Vehicular",
	L"117",
	L"Ordnance",
	L"The Slayer",
	L"Kingslayer",
	L"Flag",
	L"Extracted",
	L"The Hill",
	L"Baller",
	L"Infected",
	L"Dominated",
	L"On Your Shield",
	L"Raider",
	L"Raider Distort",
	L"Wiseguy",
	L"1K Club",
	L"LASO",
	L"Overachiever",
	L"ONI",
	L"Guilty",
	L"Flying Colors",
	L"Corbulo",
	L"Prime",
	L"Unicorn",
	L"Falcon",
	L"Bonebreaker",
	L"Assassin",
	L"Bulletproof",
	L"Spartan",
	L"Mjolnir",
	L"Shark",
	L"Manta Ray",
	L"Hyena",
	L"Panther",
	L"Eagle",
	L"Rhino",
	L"Tyrannosaur",
	L"Viper",
	L"Spartan Visor",
	L"Energy Blade",
	L"Orbital Ring",
	L"Drop Pod",
	L"Warthog Wheel",
	L"Plasma Core",
	L"Biohazard",
	L"Radiation",
	L"Crosshairs",
	L"Flaming Skull",
	L"Valkyrie Helm",
	L"Twin Axes",
	L"Phoenix Rising",
	L"Cobra Strike",
	L"Bear Claw",
	L"Hornet",
	L"Spartan Spear",
	L"Killstreak Star",
	L"Flag Runner",
	L"Crown Skull",
	L"Forerunner Glyph",
	L"Sentinel Beam",
	L"Flood Spore",
	L"Aegis Gate",
	L"Slipspace Portal",
	L"Supernova",
	L"Tactical Compass",
	L"Winged Chevron",
	L"Iron Fist",
	L"Manta",
	L"Juggernaut",
	L"Reclaimer Crest"
};

static wchar_t const *const g_emblem_bg_names[FIREFIGHT_EMBLEM_BACKGROUND_COUNT] =
{
	L"None",
	L"Circle",
	L"Shield",
	L"Diamond",
	L"Hexagon",
	L"Octagon",
	L"Cross",
	L"Square",
	L"Star",
	L"Banner",
	L"Chevron",
	L"Oval",
	L"Cog Gear",
	L"Winged Crest",
	L"Forerunner Ring",
	L"Mythic Laurel"
};

static wchar_t const *const g_halo_color_names[FIREFIGHT_EMBLEM_COLOR_COUNT] =
{
	L"White",
	L"Black",
	L"Red",
	L"Blue",
	L"Gray",
	L"Yellow",
	L"Green",
	L"Pink",
	L"Purple",
	L"Cyan",
	L"Cobalt",
	L"Orange",
	L"Teal",
	L"Sage",
	L"Brown",
	L"Tan",
	L"Maroon",
	L"Salmon"
};

/* Matches s_halo_emblem_colors[18] in firefight_hud.c so swatches equal emblem pixels 1:1 */
static pixel32 const g_emblem_swatch_colors[FIREFIGHT_EMBLEM_COLOR_COUNT] =
{
	0xFFECECEC, 0xFF26262A, 0xFFD62B2B, 0xFF245EE0, 0xFF7E848C, 0xFFF0C829,
	0xFF33A63C, 0xFFF278B0, 0xFF853CC4, 0xFF29D4E6, 0xFF1F42A6, 0xFFF0801F,
	0xFF1F968C, 0xFF5E8049, 0xFF754E30, 0xFFC7B080, 0xFF821C26, 0xFFF0736B
};

static wchar_t const *const g_mcc_nameplate_names[FIREFIGHT_NAMEPLATE_COUNT] =
{
	L"UNSC Standard",
	L"Pillar of Autumn",
	L"ODST Drop Pod",
	L"Golden Warthog",
	L"Covenant Empire",
	L"Halo Ring",
	L"Forerunner Glyph",
	L"Firefight Veteran",
	L"Legendary Shield",
	L"Reclaimer",
	L"[ANIM] Legendary Champion",
	L"[ANIM] Firefight Immortal",
	L"[ANIM] Mythic Skullmaster",
	L"[ANIM] Slipspace Rupture",
	L"[ANIM] Master Reclaimer",
	L"[ANIM] Inheritor",
	L"M6D Magnum (Bronze)",
	L"M6D Magnum (Silver)",
	L"M6D Magnum (Gold)",
	L"[ANIM] M6D Magnum (Platinum)",
	L"MA5B Assault Rifle (Bronze)",
	L"MA5B Assault Rifle (Silver)",
	L"MA5B Assault Rifle (Gold)",
	L"[ANIM] MA5B Assault Rifle (Platinum)",
	L"M90 Shotgun (Bronze)",
	L"M90 Shotgun (Silver)",
	L"M90 Shotgun (Gold)",
	L"[ANIM] M90 Shotgun (Platinum)",
	L"S2 AM Sniper (Bronze)",
	L"S2 AM Sniper (Silver)",
	L"S2 AM Sniper (Gold)",
	L"[ANIM] S2 AM Sniper (Platinum)",
	L"M19 Rocket (Bronze)",
	L"M19 Rocket (Silver)",
	L"M19 Rocket (Gold)",
	L"[ANIM] M19 Rocket (Platinum)",
	L"Plasma Pistol (Bronze)",
	L"Plasma Pistol (Silver)",
	L"Plasma Pistol (Gold)",
	L"[ANIM] Plasma Pistol (Platinum)",
	L"Plasma Rifle (Bronze)",
	L"Plasma Rifle (Silver)",
	L"Plasma Rifle (Gold)",
	L"[ANIM] Plasma Rifle (Platinum)",
	L"Needler (Bronze)",
	L"Needler (Silver)",
	L"Needler (Gold)",
	L"[ANIM] Needler (Platinum)",
	L"Flamethrower (Bronze)",
	L"Flamethrower (Silver)",
	L"Flamethrower (Gold)",
	L"[ANIM] Flamethrower (Platinum)",
	L"Fuel Rod Gun (Bronze)",
	L"Fuel Rod Gun (Silver)",
	L"Fuel Rod Gun (Gold)",
	L"[ANIM] Fuel Rod Gun (Platinum)",
	L"[EVENT] Winter Contingency",
	L"[EVENT] The Yappening",
	L"[EVENT] Outbreak Night",
	L"[EVENT] Halo Anniversary Gold",
	L"Flag: Australia",
	L"Flag: New Zealand",
	L"Flag: United States",
	L"Flag: United Kingdom",
	L"Flag: Canada",
	L"Flag: Japan",
	L"Flag: Germany",
	L"Flag: France",
	L"Flag: Brazil",
	L"Flag: Mexico",
	L"Flag: Sweden",
	L"Flag: South Korea",
	L"Flag: Ireland",
	L"Flag: Scotland",
	L"Flag: Spain",
	L"Flag: Italy",
	L"Flag: Netherlands",
	L"Flag: Poland",
	L"Flag: Norway",
	L"Flag: Finland",
	L"Flag: Argentina",
	L"Flag: Chile",
	L"Flag: Philippines",
	L"Flag: South Africa"
};

static struct
{
	long indices[MAXIMUM_PROFILES];
	struct player_profile profiles[MAXIMUM_PROFILES];
	/* the profiles; the row after them makes a new one */
	short count;
	short first;
	short chosen;
	long to_delete;
	short step;
	short edit_row;
	short emblem_row;
	struct firefight_emblem_info emblem;
	struct firefight_emblem_info emblem_saved;
	struct faber_armor_loadout armor;
	struct faber_armor_loadout armor_saved;
	short armor_cursor;
	short armor_scroll;
	boolean prev_left;
	boolean prev_right;
	short np_tab;
	short np_cursor;
	short np_scroll;
	boolean np_prev_up;
	boolean np_prev_down;
	boolean np_prev_q;
	boolean np_prev_e;
	short em_tab;
	short em_cursor;
	short em_scroll;
	boolean em_prev_up;
	boolean em_prev_down;
	boolean em_prev_q;
	boolean em_prev_e;
} profile_list;

static void profile_name_edit_done(char const *text)
{
	wchar_t cleaned[MAXIMUM_PLAYER_PROFILE_NAME_LENGTH + 1];
	short i;

	if (profile_list.chosen < 0 || profile_list.chosen >= profile_list.count)
		return;
	memset(cleaned, 0, sizeof(cleaned));
	for (i = 0; text && text[i] && i < MAXIMUM_PLAYER_PROFILE_NAME_LENGTH - 1; i++)
		cleaned[i] = (wchar_t)(unsigned char)text[i];
	cleaned[i] = 0;
	if (!player_name_clean(cleaned, MAXIMUM_PLAYER_PROFILE_NAME_LENGTH) || !cleaned[0])
	{
		ui_play_audio_feedback_sound(SOUND_ERROR);
		return;
	}
	memset(profile_list.profiles[profile_list.chosen].player_name, 0,
		sizeof(profile_list.profiles[profile_list.chosen].player_name));
	ustrncpy(profile_list.profiles[profile_list.chosen].player_name, cleaned,
		MAXIMUM_PLAYER_PROFILE_NAME_LENGTH - 1);
	player_profile_save_synchronous(profile_list.indices[profile_list.chosen],
		&profile_list.profiles[profile_list.chosen]);
	player_ui_set_active_player_profile(0, profile_list.indices[profile_list.chosen],
		&profile_list.profiles[profile_list.chosen]);
	player_ui_remember_player1_profile(TRUE);
	firefight_stats_set_emblem(profile_list.indices[profile_list.chosen], &profile_list.emblem);
	ui_play_audio_feedback_sound(SOUND_FORWARD);
}

static short np_grid_collect(short tab, short out_ids[FIREFIGHT_NAMEPLATE_COUNT])
{
	short n = 0;
	short id;

	if (tab == 1)
	{
		for (id = 0; id <= 9; id++)
			out_ids[n++] = id;
	}
	else if (tab == 2)
	{
		for (id = 10; id <= 15; id++)
			out_ids[n++] = id;
	}
	else if (tab == 3)
	{
		for (id = FIREFIGHT_NAMEPLATE_EVENT_START;
			 id < FIREFIGHT_NAMEPLATE_EVENT_START + FIREFIGHT_NAMEPLATE_EVENT_COUNT && id < FIREFIGHT_NAMEPLATE_COUNT;
			 id++)
			out_ids[n++] = id;
	}
	else if (tab == 4)
	{
		for (id = FIREFIGHT_NAMEPLATE_FLAG_START;
			 id < FIREFIGHT_NAMEPLATE_FLAG_START + FIREFIGHT_NAMEPLATE_FLAG_COUNT && id < FIREFIGHT_NAMEPLATE_COUNT;
			 id++)
			out_ids[n++] = id;
	}
	else if (tab == 5)
	{
		for (id = 16; id < FIREFIGHT_NAMEPLATE_EVENT_START; id++)
			out_ids[n++] = id;
	}
	else
	{
		for (id = 0; id < FIREFIGHT_NAMEPLATE_COUNT; id++)
			out_ids[n++] = id;
	}
	return n;
}

static void np_grid_ensure_scroll(short count)
{
	short total_rows = (short)((count + 1) / 2);
	short max_scroll = (short)MAX(0, total_rows - 5);
	short cur_row;

	profile_list.np_cursor = (short)PIN(profile_list.np_cursor, 0, MAX(0, count - 1));
	cur_row = (short)(profile_list.np_cursor / 2);
	if (cur_row < profile_list.np_scroll)
		profile_list.np_scroll = cur_row;
	else if (cur_row >= profile_list.np_scroll + 5)
		profile_list.np_scroll = (short)(cur_row - 4);
	profile_list.np_scroll = (short)PIN(profile_list.np_scroll, 0, max_scroll);
}

static short em_grid_collect(short tab, short out_ids[FIREFIGHT_EMBLEM_FOREGROUND_COUNT])
{
	short n = 0;
	short id;

	if (tab == 1)
	{
		for (id = 0; id < FIREFIGHT_EMBLEM_HALO4_START; id++)
			out_ids[n++] = id;
	}
	else if (tab == 2)
	{
		for (id = FIREFIGHT_EMBLEM_HALO4_START; id < FIREFIGHT_EMBLEM_S2_START; id++)
			out_ids[n++] = id;
	}
	else if (tab == 3)
	{
		for (id = FIREFIGHT_EMBLEM_S2_START; id < FIREFIGHT_EMBLEM_FOREGROUND_COUNT; id++)
			out_ids[n++] = id;
	}
	else
	{
		for (id = 0; id < FIREFIGHT_EMBLEM_FOREGROUND_COUNT; id++)
			out_ids[n++] = id;
	}
	return n;
}

static void em_grid_ensure_scroll(short count)
{
	short total_rows = (short)((count + 3) / 4);
	short max_scroll = (short)MAX(0, total_rows - 5);
	short cur_row;

	profile_list.em_cursor = (short)PIN(profile_list.em_cursor, 0, MAX(0, count - 1));
	cur_row = (short)(profile_list.em_cursor / 4);
	if (cur_row < profile_list.em_scroll)
		profile_list.em_scroll = cur_row;
	else if (cur_row >= profile_list.em_scroll + 5)
		profile_list.em_scroll = (short)(cur_row - 4);
	profile_list.em_scroll = (short)PIN(profile_list.em_scroll, 0, max_scroll);
}

static void profile_emblem_cycle(short row, short delta)
{
	long pid = (profile_list.chosen >= 0 && profile_list.chosen < profile_list.count)
		? profile_list.indices[profile_list.chosen] : NONE;

	switch (row)
	{
	case 0:
		profile_list.emblem.foreground = (short)((profile_list.emblem.foreground + delta +
			FIREFIGHT_EMBLEM_FOREGROUND_COUNT) % FIREFIGHT_EMBLEM_FOREGROUND_COUNT);
		if (pid != NONE && firefight_stats_emblem_fg_unlocked(pid, profile_list.emblem.foreground, NULL, 0, NULL, NULL))
			profile_list.emblem_saved.foreground = profile_list.emblem.foreground;
		break;
	case 1:
		profile_list.emblem.secondary_layer = profile_list.emblem.secondary_layer ? 0 : 1;
		profile_list.emblem_saved.secondary_layer = profile_list.emblem.secondary_layer;
		break;
	case 2:
		profile_list.emblem.background = (short)((profile_list.emblem.background + delta +
			FIREFIGHT_EMBLEM_BACKGROUND_COUNT) % FIREFIGHT_EMBLEM_BACKGROUND_COUNT);
		if (pid != NONE && firefight_stats_emblem_bg_unlocked(pid, profile_list.emblem.background, NULL, 0, NULL, NULL))
			profile_list.emblem_saved.background = profile_list.emblem.background;
		break;
	case 3:
		profile_list.emblem.primary_color = (short)((profile_list.emblem.primary_color + delta +
			FIREFIGHT_EMBLEM_COLOR_COUNT) % FIREFIGHT_EMBLEM_COLOR_COUNT);
		profile_list.emblem_saved.primary_color = profile_list.emblem.primary_color;
		break;
	case 4:
		profile_list.emblem.secondary_color = (short)((profile_list.emblem.secondary_color + delta +
			FIREFIGHT_EMBLEM_COLOR_COUNT) % FIREFIGHT_EMBLEM_COLOR_COUNT);
		profile_list.emblem_saved.secondary_color = profile_list.emblem.secondary_color;
		break;
	case 5:
		profile_list.emblem.background_color = (short)((profile_list.emblem.background_color + delta +
			FIREFIGHT_EMBLEM_COLOR_COUNT) % FIREFIGHT_EMBLEM_COLOR_COUNT);
		profile_list.emblem_saved.background_color = profile_list.emblem.background_color;
		break;
	case 6:
		profile_list.emblem.nameplate = (short)((profile_list.emblem.nameplate + delta +
			FIREFIGHT_NAMEPLATE_COUNT) % FIREFIGHT_NAMEPLATE_COUNT);
		if (pid != NONE && firefight_stats_nameplate_unlocked(pid, profile_list.emblem.nameplate, NULL, 0, NULL, NULL))
			profile_list.emblem_saved.nameplate = profile_list.emblem.nameplate;
		break;
	default:
		return;
	}
	if (pid != NONE)
		firefight_stats_set_emblem(pid, &profile_list.emblem_saved);
	ui_play_audio_feedback_sound(SOUND_CURSOR);
}

/* the profiles, read again when they are not those read last */
static void profile_list_read(boolean always)
{
	long indices[MAXIMUM_PROFILES];
	word count = MAXIMUM_PROFILES;
	short index, valid = 0;

	player_profiles_enumerate_available_to_local_player_index(NONE, &count, indices, FALSE);
	for (index = 0; index < (short)count; index++)
	{
		if ((unsigned long)indices[index] & PROFILE_VALID_BIT)
			indices[valid++] = indices[index];
	}
	if (!always && valid == profile_list.count &&
		!memcmp(indices, profile_list.indices, valid * sizeof(indices[0])))
	{
		return;
	}
	profile_list.count = 0;
	for (index = 0; index < valid; index++)
	{
		if (player_profile_get(indices[index], &profile_list.profiles[profile_list.count]))
			profile_list.indices[profile_list.count++] = indices[index];
	}
	profile_list.chosen = (short)PIN(profile_list.chosen, 0, profile_list.count);
}

static short armor_hall_row_count(short species)
{
	return (species == _faber_species_elite) ? 10 : 14;
}

static short armor_hall_logical_row(short species, short visual_row)
{
	if (species == _faber_species_elite && visual_row >= 6)
		return (short)(visual_row + 4);
	return visual_row;
}

static void armor_hall_adjust(long pid, short row, short delta)
{
	short species = (short)PIN(profile_list.armor.species, 0, FABER_SPECIES_COUNT - 1);

	(void)pid;
	if (row == 0)
	{
		species = (short)((species + delta + FABER_SPECIES_COUNT) % FABER_SPECIES_COUNT);
		profile_list.armor.species = (byte)species;
		profile_list.armor_cursor = (short)PIN(profile_list.armor_cursor, 0, armor_hall_row_count(species) - 1);
		if (species == _faber_species_elite)
		{
			faber_armor_ensure_xbox_elites_extracted(FALSE);
			faber_armor_apply_elite_preset(&profile_list.armor,
				(short)PIN(profile_list.armor.elite_preset, 0, FABER_ELITE_PRESET_COUNT - 1));
		}
		else
		{
			faber_armor_apply_spartan_preset(&profile_list.armor,
				(short)PIN(profile_list.armor.spartan_preset, 0, FABER_SPARTAN_PRESET_COUNT - 1));
		}
		ui_play_audio_feedback_sound(SOUND_CURSOR);
	}
	else if (row == 1)
	{
		if (species == _faber_species_elite)
		{
			short p = (short)((profile_list.armor.elite_preset + delta + FABER_ELITE_PRESET_COUNT) % FABER_ELITE_PRESET_COUNT);
			faber_armor_apply_elite_preset(&profile_list.armor, p);
		}
		else
		{
			short p = (short)((profile_list.armor.spartan_preset + delta + FABER_SPARTAN_PRESET_COUNT) % FABER_SPARTAN_PRESET_COUNT);
			faber_armor_apply_spartan_preset(&profile_list.armor, p);
		}
		ui_play_audio_feedback_sound(SOUND_CURSOR);
	}
	else if (row >= 2 && row <= 9)
	{
		short slot = (short)(row - 2);
		short cnt = faber_armor_perm_count(species, slot);
		if (cnt <= 1)
		{
			ui_play_audio_feedback_sound(SOUND_ERROR);
			return;
		}
		profile_list.armor.region_perms[slot] = (byte)((profile_list.armor.region_perms[slot] + delta + cnt) % cnt);
		if (species == _faber_species_elite)
			profile_list.armor.elite_preset = _elite_preset_custom;
		ui_play_audio_feedback_sound(SOUND_CURSOR);
	}
	else if (row == 10)
	{
		profile_list.armor.primary_color = (byte)((profile_list.armor.primary_color + delta +
			FIREFIGHT_EMBLEM_COLOR_COUNT) % FIREFIGHT_EMBLEM_COLOR_COUNT);
		ui_play_audio_feedback_sound(SOUND_CURSOR);
	}
	else if (row == 11)
	{
		profile_list.armor.secondary_color = (byte)((profile_list.armor.secondary_color + delta +
			FIREFIGHT_EMBLEM_COLOR_COUNT) % FIREFIGHT_EMBLEM_COLOR_COUNT);
		ui_play_audio_feedback_sound(SOUND_CURSOR);
	}
	else if (row == 12)
	{
		profile_list.armor.visor_color = (byte)((profile_list.armor.visor_color + delta +
			FIREFIGHT_EMBLEM_COLOR_COUNT) % FIREFIGHT_EMBLEM_COLOR_COUNT);
		ui_play_audio_feedback_sound(SOUND_CURSOR);
	}
	else if (row == 13 && pid != NONE)
	{
		short cur_c = firefight_stats_get_country_code_idx(pid);
		short next_c = (short)((cur_c + delta + FIREFIGHT_NAMEPLATE_FLAG_COUNT) % FIREFIGHT_NAMEPLATE_FLAG_COUNT);
		firefight_stats_set_country_code_idx(pid, next_c);
		ui_play_audio_feedback_sound(SOUND_CURSOR);
	}
}

static boolean armor_hall_loadout_unlocked(long pid, struct faber_armor_loadout const *lo, char *out_req, size_t req_sz)
{
	short s;

	if (out_req && req_sz > 0)
		out_req[0] = '\0';
	if (!lo || pid == NONE)
		return TRUE;
	if (lo->species == _faber_species_elite)
		return faber_armor_elite_preset_unlocked(pid, lo->elite_preset, out_req, req_sz);
	for (s = 0; s < FABER_ARMOR_REGION_SLOTS; s++)
	{
		if (!faber_armor_spartan_slot_unlocked(pid, s, lo->region_perms[s], out_req, req_sz))
			return FALSE;
	}
	return TRUE;
}

static boolean armor_hall_commit_and_exit(struct widget_instance *list)
{
	long pid = (profile_list.chosen >= 0 && profile_list.chosen < profile_list.count)
		? profile_list.indices[profile_list.chosen] : NONE;
	char req_buf[128] = "";

	if (pid != NONE && !armor_hall_loadout_unlocked(pid, &profile_list.armor, req_buf, sizeof(req_buf)))
	{
		ui_play_audio_feedback_sound(SOUND_ERROR);
		return FALSE;
	}
	profile_list.armor_saved = profile_list.armor;
	if (pid != NONE && profile_list.chosen >= 0 && profile_list.chosen < profile_list.count)
	{
		struct player_profile *chosen = &profile_list.profiles[profile_list.chosen];
		chosen->primary_color_index = (short)PIN(profile_list.armor.primary_color, 0, COLOR_COUNT - 1);
		player_profile_save_synchronous(pid, chosen);
		player_ui_set_active_player_profile(0, pid, chosen);
		player_ui_remember_player1_profile(TRUE);
		faber_armor_set_loadout(pid, &profile_list.armor);
		firefight_stats_force_save(pid);
	}
	profile_list.step = PROFILE_STEP_EDIT_MENU;
	profile_list.edit_row = 3;
	if (list)
		focus_row(list, 3);
	ui_play_audio_feedback_sound(SOUND_FORWARD);
	return TRUE;
}

static short profile_list_rows(void)
{
	if (profile_list.step == PROFILE_STEP_EDIT_MENU)
		return faber_overlay_host_active() ? 2 : 4;
	if (profile_list.step == PROFILE_STEP_EMBLEM)
		return 8;
	if (profile_list.step == PROFILE_STEP_NAMEPLATE ||
		profile_list.step == PROFILE_STEP_EMBLEM_GRID ||
		profile_list.step == PROFILE_STEP_ARMOR)
		return 1;
	if (profile_list.step == PROFILE_STEP_COLOR)
		return COLOR_ROWS;
	return (short)MIN(profile_list.count + 1, PROFILE_ROWS);
}

/* "player profile list initialize": on player 1's profile */
static boolean profile_list_initialize(struct widget_instance *list)
{
	long active = player_ui_get_active_player_profile_index(0);
	short index;

	if (text_field_editing(NULL))
		text_field_end(FALSE);
	profile_list.step = PROFILE_STEP_SELECT;
	profile_list.edit_row = 0;
	profile_list.emblem_row = 0;
	profile_list_read(TRUE);
	if (active == NONE)
		active = player_ui_get_player1_last_used_profile_index();
	profile_list.chosen = 0;
	for (index = 0; index < profile_list.count; index++)
	{
		if (profile_list.indices[index] == active)
			profile_list.chosen = index;
	}
	profile_list.first = (short)PIN(profile_list.chosen - PROFILE_ROWS / 2, 0,
		MAX(0, profile_list.count + 1 - PROFILE_ROWS));
	focus_row(list, (short)(profile_list.chosen - profile_list.first));
	return TRUE;
}

static void profile_row_text(short row, wchar_t *text)
{
	if (profile_list.step == PROFILE_STEP_EDIT_MENU)
	{
		if (row == 0)
		{
			if (text_field_editing(NULL))
			{
				char const *typed = profile_text_field_poll();
				wchar_t wide[ROW_TEXT_LENGTH];
				short i;

				for (i = 0; typed && typed[i] && i < MAXIMUM_PLAYER_PROFILE_NAME_LENGTH; i++)
					wide[i] = (wchar_t)(unsigned char)typed[i];
				if ((system_milliseconds() / 500) % 2)
					wide[i++] = L'_';
				wide[i] = 0;
				usnprintf(text, ROW_TEXT_LENGTH - 1, L"Name: %s", wide);
				text[ROW_TEXT_LENGTH - 1] = 0;
			}
			else
			{
				ustrncpy(text, L"Change Name", ROW_TEXT_LENGTH - 1);
				text[ROW_TEXT_LENGTH - 1] = 0;
			}
		}
		else if (row == 1)
		{
			ustrncpy(text,
				faber_overlay_host_active() ? L"Change Colour" : L"Customise Emblem",
				ROW_TEXT_LENGTH - 1);
			text[ROW_TEXT_LENGTH - 1] = 0;
		}
		else if (row == 2)
		{
			ustrncpy(text, L"Change Colour", ROW_TEXT_LENGTH - 1);
			text[ROW_TEXT_LENGTH - 1] = 0;
		}
		else
		{
			long pid = (profile_list.chosen >= 0 && profile_list.chosen < profile_list.count)
				? profile_list.indices[profile_list.chosen] : NONE;
			struct faber_armor_loadout ar;

			faber_armor_get_loadout(pid, &ar);
			ustrncpy(text,
				(ar.species == _faber_species_elite) ? L"Model: Elite Major" : L"Model: Spartan",
				ROW_TEXT_LENGTH - 1);
			text[ROW_TEXT_LENGTH - 1] = 0;
		}
		return;
	}
	if (profile_list.step == PROFILE_STEP_EMBLEM)
	{
		long pid = (profile_list.chosen >= 0 && profile_list.chosen < profile_list.count)
			? profile_list.indices[profile_list.chosen] : NONE;
		short fg = (short)PIN(profile_list.emblem.foreground, 0, FIREFIGHT_EMBLEM_FOREGROUND_COUNT - 1);
		short bg = (short)PIN(profile_list.emblem.background, 0, FIREFIGHT_EMBLEM_BACKGROUND_COUNT - 1);
		short c1 = (short)PIN(profile_list.emblem.primary_color, 0, FIREFIGHT_EMBLEM_COLOR_COUNT - 1);
		short c2 = (short)PIN(profile_list.emblem.secondary_color, 0, FIREFIGHT_EMBLEM_COLOR_COUNT - 1);
		short c3 = (short)PIN(profile_list.emblem.background_color, 0, FIREFIGHT_EMBLEM_COLOR_COUNT - 1);
		short np = (short)PIN(profile_list.emblem.nameplate, 0, FIREFIGHT_NAMEPLATE_COUNT - 1);
		boolean fg_ok = (pid == NONE) || firefight_stats_emblem_fg_unlocked(pid, fg, NULL, 0, NULL, NULL);
		boolean bg_ok = (pid == NONE) || firefight_stats_emblem_bg_unlocked(pid, bg, NULL, 0, NULL, NULL);
		boolean np_ok = (pid == NONE) || firefight_stats_nameplate_unlocked(pid, np, NULL, 0, NULL, NULL);

		switch (row)
		{
		case 0:
			usnprintf(text, ROW_TEXT_LENGTH - 1, L"Emblem: %s%s >",
				fg_ok ? L"" : L"[LOCKED] ", g_emblem_fg_names[fg]);
			break;
		case 1:
			usnprintf(text, ROW_TEXT_LENGTH - 1, L"Toggle Detail: %s",
				profile_list.emblem.secondary_layer ? L"ON" : L"OFF");
			break;
		case 2:
			usnprintf(text, ROW_TEXT_LENGTH - 1, L"Background: %s%s",
				bg_ok ? L"" : L"[LOCKED] ", g_emblem_bg_names[bg]);
			break;
		case 3:
			usnprintf(text, ROW_TEXT_LENGTH - 1, L"Primary: %s", g_halo_color_names[c1]);
			break;
		case 4:
			usnprintf(text, ROW_TEXT_LENGTH - 1, L"Secondary: %s", g_halo_color_names[c2]);
			break;
		case 5:
			usnprintf(text, ROW_TEXT_LENGTH - 1, L"BG Colour: %s", g_halo_color_names[c3]);
			break;
		case 6:
			usnprintf(text, ROW_TEXT_LENGTH - 1, L"Nameplate: %s%s >",
				np_ok ? L"" : L"[LOCKED] ", g_mcc_nameplate_names[np]);
			break;
		default:
			usnprintf(text, ROW_TEXT_LENGTH - 1, L"Save & Return");
			break;
		}
		text[ROW_TEXT_LENGTH - 1] = 0;
		return;
	}
	if (profile_list.step == PROFILE_STEP_NAMEPLATE || profile_list.step == PROFILE_STEP_EMBLEM_GRID)
	{
		text[0] = 0;
		return;
	}
	if (profile_list.step == PROFILE_STEP_COLOR)
	{
		color_row_text(row, text);
		return;
	}
	{
		short item = (short)(profile_list.first + row);

		if (item < profile_list.count)
		{
			ustrncpy(text, profile_list.profiles[item].player_name, MAXIMUM_PLAYER_PROFILE_NAME_LENGTH);
			text[MAXIMUM_PLAYER_PROFILE_NAME_LENGTH] = 0;
		}
		else
		{
			string_get("pc\\main_menu\\player_profiles_select\\profile_description_labels", 4, text);
		}
	}
}

static void visible_set(struct widget_instance *widget, boolean visible)
{
	if (widget)
		widget->visible = visible;
}

static void profile_toggle_species(long pid, short profile_color_idx)
{
	struct faber_armor_loadout ar;

	faber_armor_get_loadout(pid, &ar);
	ar.species = (ar.species == _faber_species_elite) ? _faber_species_spartan : _faber_species_elite;
	if (ar.species == _faber_species_elite)
		ar.elite_preset = _elite_preset_major;
	ar.primary_color = (byte)PIN(profile_color_idx, 0, FIREFIGHT_EMBLEM_COLOR_COUNT - 1);
	ar.secondary_color = ar.primary_color;
	faber_armor_set_loadout(pid, &ar);
	ui_play_audio_feedback_sound(SOUND_CURSOR);
}

/* "3wide player profile list update": the rows, and the profile chosen:
its name, colour, current level, best difficulty and controls */
static void profile_list_update(struct widget_instance *list)
{
	struct widget_instance *description = list->parameters.list.extended_description;
	struct widget_instance *screen = screen_of(list);
	struct widget_instance *widget;
	short item;
	boolean profile;

	profile_list_read(FALSE);
	visible_set(named(screen, "header_select_profile", 0), profile_list.step == PROFILE_STEP_SELECT);
	visible_set(named(list, "profile_manager_button_new", 0), profile_list.step == PROFILE_STEP_SELECT);
	visible_set(named(list, "profile_manager_button_delete", 0), profile_list.step == PROFILE_STEP_SELECT);

	if (profile_list.step == PROFILE_STEP_SELECT)
	{
		item = list_scroll(list, &profile_list.first, (short)(profile_list.count + 1), profile_list_rows());
		if (item != NONE)
			profile_list.chosen = item;
	}
	else if (profile_list.step == PROFILE_STEP_EDIT_MENU)
	{
		short r = focused_row(list);
		boolean left_down = input_key_is_down(_key_left_arrow);
		boolean right_down = input_key_is_down(_key_right_arrow);

		short max_rows = faber_overlay_host_active() ? 2 : 4;

		if (r != NONE && r < max_rows)
			profile_list.edit_row = r;
		if (text_field_editing(NULL) && profile_list.edit_row != 0)
			text_field_end(TRUE);
		if (!faber_social_is_typing() && !text_field_editing(NULL))
		{
			if (input_has_gamepad(0))
			{
				struct gamepad_state const *gp = input_get_gamepad_state(0);
				if (gp)
				{
					left_down = left_down || gp->buttons[_gamepad_binary_button_dpad_left] > 0;
					right_down = right_down || gp->buttons[_gamepad_binary_button_dpad_right] > 0;
				}
			}
			if (!faber_overlay_host_active() && profile_list.edit_row == 3 &&
				((left_down && !profile_list.prev_left) || (right_down && !profile_list.prev_right)) &&
				profile_list.chosen >= 0 && profile_list.chosen < profile_list.count)
			{
				profile_toggle_species(profile_list.indices[profile_list.chosen],
					profile_list.profiles[profile_list.chosen].primary_color_index);
			}
		}
		profile_list.prev_left = left_down;
		profile_list.prev_right = right_down;
	}
	else if (profile_list.step == PROFILE_STEP_EMBLEM)
	{
		short r = focused_row(list);
		boolean left_down = input_key_is_down(_key_left_arrow);
		boolean right_down = input_key_is_down(_key_right_arrow);

		if (faber_social_is_typing())
		{
			profile_list.prev_left = left_down;
			profile_list.prev_right = right_down;
			return;
		}

		if (input_has_gamepad(0))
		{
			struct gamepad_state const *gp = input_get_gamepad_state(0);
			if (gp)
			{
				left_down = left_down || gp->buttons[_gamepad_binary_button_dpad_left] > 0;
				right_down = right_down || gp->buttons[_gamepad_binary_button_dpad_right] > 0;
			}
		}
		if (r != NONE && r < 8)
			profile_list.emblem_row = r;
		if (r != NONE && r >= 0 && r <= 6)
		{
			if (left_down && !profile_list.prev_left)
				profile_emblem_cycle(r, -1);
			else if (right_down && !profile_list.prev_right)
				profile_emblem_cycle(r, 1);
		}
		profile_list.prev_left = left_down;
		profile_list.prev_right = right_down;
	}
	else if (profile_list.step == PROFILE_STEP_NAMEPLATE)
	{
		short ids[FIREFIGHT_NAMEPLATE_COUNT];
		short cnt = np_grid_collect(profile_list.np_tab, ids);
		boolean left_down = input_key_is_down(_key_left_arrow);
		boolean right_down = input_key_is_down(_key_right_arrow);
		boolean up_down = input_key_is_down(_key_up_arrow);
		boolean down_down = input_key_is_down(_key_down_arrow);
		boolean q_down = input_key_is_down(_key_q) || input_key_is_down(_key_page_up);
		boolean e_down = input_key_is_down(_key_e) || input_key_is_down(_key_page_down);

		if (faber_social_is_typing())
		{
			profile_list.prev_left = left_down;
			profile_list.prev_right = right_down;
			profile_list.np_prev_up = up_down;
			profile_list.np_prev_down = down_down;
			profile_list.np_prev_q = q_down;
			profile_list.np_prev_e = e_down;
			return;
		}

		if (input_has_gamepad(0))
		{
			struct gamepad_state const *gp = input_get_gamepad_state(0);
			if (gp)
			{
				left_down = left_down || gp->buttons[_gamepad_binary_button_dpad_left] > 0;
				right_down = right_down || gp->buttons[_gamepad_binary_button_dpad_right] > 0;
				up_down = up_down || gp->buttons[_gamepad_binary_button_dpad_up] > 0;
				down_down = down_down || gp->buttons[_gamepad_binary_button_dpad_down] > 0;
				q_down = q_down || gp->analog_buttons[_gamepad_analog_button_white] > 64 || gp->analog_buttons[_gamepad_analog_button_left_trigger] > 64;
				e_down = e_down || gp->analog_buttons[_gamepad_analog_button_black] > 64 || gp->analog_buttons[_gamepad_analog_button_right_trigger] > 64;
			}
		}

		focus_row(list, 0);
		if (cnt > 0)
		{
			short prev_cur = profile_list.np_cursor;
			short prev_tab = profile_list.np_tab;

			if (q_down && !profile_list.np_prev_q)
			{
				profile_list.np_tab = (short)((profile_list.np_tab + 5) % 6);
				cnt = np_grid_collect(profile_list.np_tab, ids);
				profile_list.np_cursor = 0;
				profile_list.np_scroll = 0;
			}
			else if (e_down && !profile_list.np_prev_e)
			{
				profile_list.np_tab = (short)((profile_list.np_tab + 1) % 6);
				cnt = np_grid_collect(profile_list.np_tab, ids);
				profile_list.np_cursor = 0;
				profile_list.np_scroll = 0;
			}
			else if (left_down && !profile_list.prev_left)
			{
				if (profile_list.np_cursor > 0)
					profile_list.np_cursor--;
			}
			else if (right_down && !profile_list.prev_right)
			{
				if (profile_list.np_cursor + 1 < cnt)
					profile_list.np_cursor++;
			}
			else if (up_down && !profile_list.np_prev_up)
			{
				if (profile_list.np_cursor >= 2)
					profile_list.np_cursor -= 2;
			}
			else if (down_down && !profile_list.np_prev_down)
			{
				if (profile_list.np_cursor + 2 < cnt)
					profile_list.np_cursor += 2;
				else if (profile_list.np_cursor < cnt - 1 && (profile_list.np_cursor % 2) == 0 && (profile_list.np_cursor + 1) < cnt)
					profile_list.np_cursor = (short)(cnt - 1);
			}

			np_grid_ensure_scroll(cnt);
			if (profile_list.np_cursor != prev_cur || profile_list.np_tab != prev_tab)
				ui_play_audio_feedback_sound(SOUND_CURSOR);
			profile_list.emblem.nameplate = ids[profile_list.np_cursor];
		}

		profile_list.prev_left = left_down;
		profile_list.prev_right = right_down;
		profile_list.np_prev_up = up_down;
		profile_list.np_prev_down = down_down;
		profile_list.np_prev_q = q_down;
		profile_list.np_prev_e = e_down;
	}
	else if (profile_list.step == PROFILE_STEP_EMBLEM_GRID)
	{
		short ids[FIREFIGHT_EMBLEM_FOREGROUND_COUNT];
		short cnt = em_grid_collect(profile_list.em_tab, ids);
		boolean left_down = input_key_is_down(_key_left_arrow);
		boolean right_down = input_key_is_down(_key_right_arrow);
		boolean up_down = input_key_is_down(_key_up_arrow);
		boolean down_down = input_key_is_down(_key_down_arrow);
		boolean q_down = input_key_is_down(_key_q) || input_key_is_down(_key_page_up);
		boolean e_down = input_key_is_down(_key_e) || input_key_is_down(_key_page_down);

		if (faber_social_is_typing())
		{
			profile_list.prev_left = left_down;
			profile_list.prev_right = right_down;
			profile_list.em_prev_up = up_down;
			profile_list.em_prev_down = down_down;
			profile_list.em_prev_q = q_down;
			profile_list.em_prev_e = e_down;
			return;
		}

		if (input_has_gamepad(0))
		{
			struct gamepad_state const *gp = input_get_gamepad_state(0);
			if (gp)
			{
				left_down = left_down || gp->buttons[_gamepad_binary_button_dpad_left] > 0;
				right_down = right_down || gp->buttons[_gamepad_binary_button_dpad_right] > 0;
				up_down = up_down || gp->buttons[_gamepad_binary_button_dpad_up] > 0;
				down_down = down_down || gp->buttons[_gamepad_binary_button_dpad_down] > 0;
				q_down = q_down || gp->analog_buttons[_gamepad_analog_button_white] > 64 || gp->analog_buttons[_gamepad_analog_button_left_trigger] > 64;
				e_down = e_down || gp->analog_buttons[_gamepad_analog_button_black] > 64 || gp->analog_buttons[_gamepad_analog_button_right_trigger] > 64;
			}
		}

		focus_row(list, 0);
		if (cnt > 0)
		{
			short prev_cur = profile_list.em_cursor;
			short prev_tab = profile_list.em_tab;

			if (q_down && !profile_list.em_prev_q)
			{
				profile_list.em_tab = (short)((profile_list.em_tab + 3) % 4);
				cnt = em_grid_collect(profile_list.em_tab, ids);
				profile_list.em_cursor = 0;
				profile_list.em_scroll = 0;
			}
			else if (e_down && !profile_list.em_prev_e)
			{
				profile_list.em_tab = (short)((profile_list.em_tab + 1) % 4);
				cnt = em_grid_collect(profile_list.em_tab, ids);
				profile_list.em_cursor = 0;
				profile_list.em_scroll = 0;
			}
			else if (left_down && !profile_list.prev_left)
			{
				if (profile_list.em_cursor > 0)
					profile_list.em_cursor--;
			}
			else if (right_down && !profile_list.prev_right)
			{
				if (profile_list.em_cursor + 1 < cnt)
					profile_list.em_cursor++;
			}
			else if (up_down && !profile_list.em_prev_up)
			{
				if (profile_list.em_cursor >= 4)
					profile_list.em_cursor -= 4;
			}
			else if (down_down && !profile_list.em_prev_down)
			{
				if (profile_list.em_cursor + 4 < cnt)
					profile_list.em_cursor += 4;
				else if (profile_list.em_cursor < cnt - 1)
					profile_list.em_cursor = (short)(cnt - 1);
			}

			em_grid_ensure_scroll(cnt);
			if (profile_list.em_cursor != prev_cur || profile_list.em_tab != prev_tab)
				ui_play_audio_feedback_sound(SOUND_CURSOR);
			profile_list.emblem.foreground = ids[profile_list.em_cursor];
		}

		profile_list.prev_left = left_down;
		profile_list.prev_right = right_down;
		profile_list.em_prev_up = up_down;
		profile_list.em_prev_down = down_down;
		profile_list.em_prev_q = q_down;
		profile_list.em_prev_e = e_down;
	}
	else if (profile_list.step == PROFILE_STEP_ARMOR)
	{
		long pid = (profile_list.chosen >= 0 && profile_list.chosen < profile_list.count)
			? profile_list.indices[profile_list.chosen] : NONE;
		boolean left_down = input_key_is_down(_key_left_arrow);
		boolean right_down = input_key_is_down(_key_right_arrow);
		boolean up_down = input_key_is_down(_key_up_arrow);
		boolean down_down = input_key_is_down(_key_down_arrow);
		boolean q_down = input_key_is_down(_key_q);
		boolean e_down = input_key_is_down(_key_e);
		boolean a_down = input_key_is_down(_key_a);
		boolean d_down = input_key_is_down(_key_d);
		boolean r_down = input_key_is_down(_key_r);
		static boolean s_armor_prev_r = FALSE;

		if (faber_social_is_typing())
		{
			profile_list.prev_left = left_down;
			profile_list.prev_right = right_down;
			profile_list.np_prev_up = up_down;
			profile_list.np_prev_down = down_down;
			profile_list.np_prev_q = q_down;
			profile_list.np_prev_e = e_down;
			s_armor_prev_r = r_down;
			return;
		}

		if (a_down)
			menu_chief_rotate_by(-0.07f);
		if (d_down)
			menu_chief_rotate_by(0.07f);
		if (r_down && !s_armor_prev_r)
		{
			menu_chief_cycle_weapon(profile_list.armor.species);
			ui_play_audio_feedback_sound(SOUND_CURSOR);
		}
		s_armor_prev_r = r_down;

		if (input_has_gamepad(0))
		{
			struct gamepad_state const *gp = input_get_gamepad_state(0);
			if (gp)
			{
				left_down = left_down || gp->buttons[_gamepad_binary_button_dpad_left] > 0;
				right_down = right_down || gp->buttons[_gamepad_binary_button_dpad_right] > 0;
				up_down = up_down || gp->buttons[_gamepad_binary_button_dpad_up] > 0;
				down_down = down_down || gp->buttons[_gamepad_binary_button_dpad_down] > 0;
				q_down = q_down || gp->analog_buttons[_gamepad_analog_button_white] > 64;
				e_down = e_down || gp->analog_buttons[_gamepad_analog_button_black] > 64;
			}
		}

		focus_row(list, 0);
		{
			short row_cnt = armor_hall_row_count(profile_list.armor.species);
			short logical_row;
			profile_list.armor_cursor = (short)PIN(profile_list.armor_cursor, 0, row_cnt - 1);
			logical_row = armor_hall_logical_row(profile_list.armor.species, profile_list.armor_cursor);
			if (up_down && !profile_list.np_prev_up)
			{
				profile_list.armor_cursor = (short)((profile_list.armor_cursor + row_cnt - 1) % row_cnt);
				ui_play_audio_feedback_sound(SOUND_CURSOR);
			}
			else if (down_down && !profile_list.np_prev_down)
			{
				profile_list.armor_cursor = (short)((profile_list.armor_cursor + 1) % row_cnt);
				ui_play_audio_feedback_sound(SOUND_CURSOR);
			}
			else if (q_down && !profile_list.np_prev_q)
			{
				armor_hall_adjust(pid, 0, -1);
			}
			else if (e_down && !profile_list.np_prev_e)
			{
				armor_hall_adjust(pid, 0, 1);
			}
			else if (left_down && !profile_list.prev_left)
			{
				armor_hall_adjust(pid, logical_row, -1);
			}
			else if (right_down && !profile_list.prev_right)
			{
				armor_hall_adjust(pid, logical_row, 1);
			}
		}

		profile_list.prev_left = left_down;
		profile_list.prev_right = right_down;
		profile_list.np_prev_up = up_down;
		profile_list.np_prev_down = down_down;
		profile_list.np_prev_q = q_down;
		profile_list.np_prev_e = e_down;
	}
	else if (profile_list.step == PROFILE_STEP_COLOR)
	{
		short c = list_scroll(list, &color_list.first, COLOR_COUNT, COLOR_ROWS);
		if (c != NONE)
			color_list.color = (short)PIN(c, 0, COLOR_COUNT - 1);
	}

	rows_update(list, profile_list_rows(), profile_row_text);
	if (profile_list.step == PROFILE_STEP_SELECT ||
		profile_list.step == PROFILE_STEP_NAMEPLATE ||
		profile_list.step == PROFILE_STEP_ARMOR)
	{
		struct widget_instance *row_w;
		short r = 0;

		for (row_w = list->child; row_w && r < PROFILE_ROWS; row_w = row_w->next, r++)
		{
			short row_item = (short)(profile_list.first + r);

			if (strncmp(row_w->name, "list_item_", 10))
				break;
			if (profile_list.step == PROFILE_STEP_NAMEPLATE || profile_list.step == PROFILE_STEP_ARMOR)
			{
				row_w->alpha_modifier = 0.0f;
				visible_set(named(row_w, "list_item_text", 0), FALSE);
			}
			else
			{
				row_w->alpha_modifier = 1.0f;
				visible_set(named(row_w, "list_item_text", 0), row_item >= profile_list.count);
			}
		}
	}
	else if (list->child)
	{
		struct widget_instance *row_w;
		short r = 0;

		for (row_w = list->child; row_w && r < PROFILE_ROWS; row_w = row_w->next, r++)
		{
			if (strncmp(row_w->name, "list_item_", 10))
				break;
			row_w->alpha_modifier = 1.0f;
			visible_set(named(row_w, "list_item_text", 0), r < profile_list_rows());
		}
	}
	profile = profile_list.chosen < profile_list.count;
	{
		boolean use_large_spartan = profile;
		boolean show_stats = FALSE;
		(void)use_large_spartan;

		text_set(named(description, "player_profile_right_name", 0),
			profile ? profile_list.profiles[profile_list.chosen].player_name : L"");
		visible_set(named(description, "empty_profile_slot_text", 0), !profile);
		visible_set(named(description, "color_right_pic", 0), FALSE);
		visible_set(named(description, "qtr_screen_profile_color_pic", 0), FALSE);
		visible_set(named(description, "current_level_label", 0), show_stats);
		visible_set(named(description, "current_level", 0), show_stats);
		visible_set(named(description, "joystick_controls_label", 0), show_stats);
		visible_set(named(description, "joystick_controls", 0), show_stats);
		visible_set(named(description, "skill_level_label", 0), FALSE);
		visible_set(named(description, "skill_level", 0), FALSE);
		if (profile)
		{
			struct player_profile *chosen = &profile_list.profiles[profile_list.chosen];
			short level, difficulty;
			short shown_color = (profile_list.step == PROFILE_STEP_COLOR) ?
				color_list.color : chosen->primary_color_index;
			short clamped_color = (short)PIN(shown_color, 0, COLOR_COUNT - 1);

			if ((widget = named(description, "color_right_pic", 0)) != NULL)
				widget->animation.current_frame_index = clamped_color;
			if ((widget = named(description, "qtr_screen_profile_color_pic", 0)) != NULL)
				widget->animation.current_frame_index = clamped_color;
			if ((widget = named(description, "current_level", 0)) != NULL)
			{
				widget->parameters.text_box.string_list_index =
					(short)PIN(chosen->last_single_player_map_played, 0, NUMBER_OF_SINGLE_PLAYER_LEVELS - 1);
			}
			if ((widget = named(description, "joystick_controls", 0)) != NULL)
				widget->parameters.text_box.string_list_index = chosen->controller_settings.invert_look ? 1 : 0;
			player_profile_get_highest_completed_solo_level(chosen, &level, &difficulty);
			if (level != NONE && show_stats &&
				(widget = named(description, "skill_level", 0)) != NULL)
			{
				widget->parameters.text_box.string_list_index = difficulty;
				widget->visible = TRUE;
				visible_set(named(description, "skill_level_label", 0), TRUE);
			}
		}
	}
	profile_name_show(description);
}

/* "profile manager select": selecting a profile sets it as Player 1's active
profile and opens the 'EDIT PROFILE' menu (Change Name, Customise Emblem,
Change Colour). Returns FALSE only for the '[New Profile]' slot so the XML's
if_failed conditional opens pm_empty_selected. */
static boolean profile_choose(struct widget_instance *widget, short controller)
{
	struct widget_instance *list = widget ? named(screen_of(widget), "profile_manager_select_list_2", 0) : NULL;
	struct player_profile profile;

	if (list)
		profile_list_update(list);

	if (profile_list.step == PROFILE_STEP_SELECT)
	{
		if (profile_list.chosen >= profile_list.count ||
			!player_profile_get(profile_list.indices[profile_list.chosen], &profile))
		{
			return FALSE;
		}
		player_ui_set_active_player_profile(0, profile_list.indices[profile_list.chosen], &profile);
		player_ui_set_single_player_local_player_controller(0, controller);
		player_ui_remember_player1_profile(TRUE);
		firefight_stats_get_emblem(profile_list.indices[profile_list.chosen], &profile_list.emblem);
		profile_list.step = PROFILE_STEP_EDIT_MENU;
		profile_list.edit_row = 0;
		if (list)
			focus_row(list, 0);
		ui_play_audio_feedback_sound(SOUND_FORWARD);
		return TRUE;
	}

	if (profile_list.step == PROFILE_STEP_EDIT_MENU)
	{
		short row = list ? focused_row(list) : NONE;

		if (text_field_editing(NULL))
		{
			text_field_end(TRUE);
			if (row != NONE)
				return TRUE;
		}
		if (row == NONE)
		{
			/* Bottom OK button: commit & sync all profile edits and exit Edit Profile */
			if (profile_list.chosen >= 0 && profile_list.chosen < profile_list.count)
			{
				long pid = profile_list.indices[profile_list.chosen];
				struct player_profile *chosen = &profile_list.profiles[profile_list.chosen];
				struct faber_armor_loadout ar;

				player_profile_save_synchronous(pid, chosen);
				player_ui_set_active_player_profile(0, pid, chosen);
				player_ui_remember_player1_profile(TRUE);
				firefight_stats_set_emblem(pid, &profile_list.emblem);
				faber_armor_get_loadout(pid, &ar);
				ar.primary_color = (byte)PIN(chosen->primary_color_index, 0, FIREFIGHT_EMBLEM_COLOR_COUNT - 1);
				ar.secondary_color = ar.primary_color;
				faber_armor_set_loadout(pid, &ar);
				profile_list_read(TRUE);
			}
			profile_list.step = PROFILE_STEP_SELECT;
			if (list)
				focus_row(list, (short)PIN(profile_list.chosen - profile_list.first, 0, profile_list_rows() - 1));
			ui_play_audio_feedback_sound(SOUND_FORWARD);
			return TRUE;
		}
		if (row == 0)
		{
			/* Change Name */
			char current_name[MAXIMUM_PLAYER_PROFILE_NAME_LENGTH + 1];
			wide_to_text(profile_list.profiles[profile_list.chosen].player_name,
				current_name, sizeof(current_name));
			text_field_begin(list ? list->focused_child : widget, current_name,
				MAXIMUM_PLAYER_PROFILE_NAME_LENGTH - 1, profile_name_edit_done);
			ui_play_audio_feedback_sound(SOUND_FORWARD);
			return TRUE;
		}
		if (row == 1)
		{
			if (faber_overlay_host_active())
			{
				/* Change Colour (emblem/armor rows hidden when FaberOnline overlay manages cosmetics) */
				struct player_profile *chosen = &profile_list.profiles[profile_list.chosen];
				color_list.color = (short)PIN(chosen->primary_color_index, 0, COLOR_COUNT - 1);
				color_list.first = (short)PIN(color_list.color - COLOR_ROWS / 2, 0, COLOR_COUNT - COLOR_ROWS);
				profile_list.step = PROFILE_STEP_COLOR;
				if (list)
					focus_row(list, (short)(color_list.color - color_list.first));
				ui_play_audio_feedback_sound(SOUND_FORWARD);
				return TRUE;
			}
			/* Customise Emblem */
			firefight_stats_get_emblem(profile_list.indices[profile_list.chosen], &profile_list.emblem);
			profile_list.emblem_saved = profile_list.emblem;
			profile_list.step = PROFILE_STEP_EMBLEM;
			profile_list.emblem_row = 0;
			profile_list.prev_left = TRUE;
			profile_list.prev_right = TRUE;
			if (list)
				focus_row(list, 0);
			ui_play_audio_feedback_sound(SOUND_FORWARD);
			return TRUE;
		}
		if (row == 2 && !faber_overlay_host_active())
		{
			/* Change Colour */
			struct player_profile *chosen = &profile_list.profiles[profile_list.chosen];
			color_list.color = (short)PIN(chosen->primary_color_index, 0, COLOR_COUNT - 1);
			color_list.first = (short)PIN(color_list.color - COLOR_ROWS / 2, 0, COLOR_COUNT - COLOR_ROWS);
			profile_list.step = PROFILE_STEP_COLOR;
			if (list)
				focus_row(list, (short)(color_list.color - color_list.first));
			ui_play_audio_feedback_sound(SOUND_FORWARD);
			return TRUE;
		}
		if (row == 3 && !faber_overlay_host_active())
		{
			/* Quick Species Toggle: Spartan <-> Elite Major (Armor Hall disabled for now) */
			if (profile_list.chosen >= 0 && profile_list.chosen < profile_list.count)
			{
				profile_toggle_species(profile_list.indices[profile_list.chosen],
					profile_list.profiles[profile_list.chosen].primary_color_index);
			}
			return TRUE;
		}
		return TRUE;
	}

	if (profile_list.step == PROFILE_STEP_EMBLEM)
	{
		short row = list ? focused_row(list) : NONE;
		if (row == 0)
		{
			short ids[FIREFIGHT_EMBLEM_FOREGROUND_COUNT];
			short cnt, i;

			profile_list.em_tab = 0;
			profile_list.em_cursor = 0;
			profile_list.em_scroll = 0;
			cnt = em_grid_collect(0, ids);
			for (i = 0; i < cnt; i++)
			{
				if (ids[i] == profile_list.emblem.foreground)
				{
					profile_list.em_cursor = i;
					break;
				}
			}
			em_grid_ensure_scroll(cnt);
			profile_list.prev_left = TRUE;
			profile_list.prev_right = TRUE;
			profile_list.em_prev_up = TRUE;
			profile_list.em_prev_down = TRUE;
			profile_list.em_prev_q = TRUE;
			profile_list.em_prev_e = TRUE;
			profile_list.step = PROFILE_STEP_EMBLEM_GRID;
			if (list)
				focus_row(list, 0);
			ui_play_audio_feedback_sound(SOUND_FORWARD);
			return TRUE;
		}
		if (row == 6)
		{
			short ids[FIREFIGHT_NAMEPLATE_COUNT];
			short cnt, i;

			profile_list.np_tab = 0;
			profile_list.np_cursor = 0;
			profile_list.np_scroll = 0;
			cnt = np_grid_collect(0, ids);
			for (i = 0; i < cnt; i++)
			{
				if (ids[i] == profile_list.emblem.nameplate)
				{
					profile_list.np_cursor = i;
					break;
				}
			}
			np_grid_ensure_scroll(cnt);
			profile_list.prev_left = TRUE;
			profile_list.prev_right = TRUE;
			profile_list.np_prev_up = TRUE;
			profile_list.np_prev_down = TRUE;
			profile_list.np_prev_q = TRUE;
			profile_list.np_prev_e = TRUE;
			profile_list.step = PROFILE_STEP_NAMEPLATE;
			if (list)
				focus_row(list, 0);
			ui_play_audio_feedback_sound(SOUND_FORWARD);
			return TRUE;
		}
		if (row != NONE && row >= 0 && row <= 6)
		{
			profile_emblem_cycle(row, 1);
			return TRUE;
		}
		/* Row 9 ('Save & Return') or bottom OK button: never persist locked previews */
		profile_list.emblem = profile_list.emblem_saved;
		firefight_stats_set_emblem(profile_list.indices[profile_list.chosen], &profile_list.emblem_saved);
		profile_list.step = PROFILE_STEP_EDIT_MENU;
		profile_list.edit_row = 1;
		if (list)
			focus_row(list, 1);
		ui_play_audio_feedback_sound(SOUND_FORWARD);
		return TRUE;
	}

	if (profile_list.step == PROFILE_STEP_NAMEPLATE)
	{
		short ids[FIREFIGHT_NAMEPLATE_COUNT];
		short cnt = np_grid_collect(profile_list.np_tab, ids);
		long pid = (profile_list.chosen >= 0 && profile_list.chosen < profile_list.count)
			? profile_list.indices[profile_list.chosen] : NONE;

		if (cnt > 0)
		{
			short np_id = ids[PIN(profile_list.np_cursor, 0, cnt - 1)];
			boolean unlocked = (pid == NONE) ||
				firefight_stats_nameplate_unlocked(pid, np_id, NULL, 0, NULL, NULL);

			if (!unlocked)
			{
				ui_play_audio_feedback_sound(SOUND_ERROR);
				return TRUE;
			}
			profile_list.emblem.nameplate = np_id;
			profile_list.emblem_saved.nameplate = np_id;
			if (pid != NONE)
				firefight_stats_set_emblem(pid, &profile_list.emblem_saved);
		}
		profile_list.step = PROFILE_STEP_EMBLEM;
		profile_list.emblem_row = 6;
		if (list)
			focus_row(list, 6);
		ui_play_audio_feedback_sound(SOUND_FORWARD);
		return TRUE;
	}

	if (profile_list.step == PROFILE_STEP_EMBLEM_GRID)
	{
		short ids[FIREFIGHT_EMBLEM_FOREGROUND_COUNT];
		short cnt = em_grid_collect(profile_list.em_tab, ids);
		long pid = (profile_list.chosen >= 0 && profile_list.chosen < profile_list.count)
			? profile_list.indices[profile_list.chosen] : NONE;

		if (cnt > 0)
		{
			short fg_id = ids[PIN(profile_list.em_cursor, 0, cnt - 1)];
			boolean unlocked = (pid == NONE) ||
				firefight_stats_emblem_fg_unlocked(pid, fg_id, NULL, 0, NULL, NULL);

			if (!unlocked)
			{
				ui_play_audio_feedback_sound(SOUND_ERROR);
				return TRUE;
			}
			profile_list.emblem.foreground = fg_id;
			profile_list.emblem_saved.foreground = fg_id;
			if (pid != NONE)
				firefight_stats_set_emblem(pid, &profile_list.emblem_saved);
		}
		profile_list.step = PROFILE_STEP_EMBLEM;
		profile_list.emblem_row = 0;
		if (list)
			focus_row(list, 0);
		ui_play_audio_feedback_sound(SOUND_FORWARD);
		return TRUE;
	}

	if (profile_list.step == PROFILE_STEP_ARMOR)
	{
		armor_hall_commit_and_exit(list);
		return TRUE;
	}

	if (profile_list.step == PROFILE_STEP_COLOR)
	{
		if (profile_list.chosen >= 0 && profile_list.chosen < profile_list.count)
		{
			long pid = profile_list.indices[profile_list.chosen];
			struct player_profile *chosen = &profile_list.profiles[profile_list.chosen];
			struct faber_armor_loadout ar;

			chosen->primary_color_index = (short)PIN(color_list.color, 0, COLOR_COUNT - 1);
			player_profile_save_synchronous(pid, chosen);
			player_ui_set_active_player_profile(0, pid, chosen);
			player_ui_remember_player1_profile(TRUE);
			firefight_stats_set_emblem(pid, &profile_list.emblem);
			faber_armor_get_loadout(pid, &ar);
			ar.primary_color = (byte)PIN(color_list.color, 0, FIREFIGHT_EMBLEM_COLOR_COUNT - 1);
			ar.secondary_color = ar.primary_color;
			faber_armor_set_loadout(pid, &ar);
		}
		{
			short ret_row = faber_overlay_host_active() ? 1 : 2;
			profile_list.step = PROFILE_STEP_EDIT_MENU;
			profile_list.edit_row = ret_row;
			if (list)
				focus_row(list, ret_row);
		}
		ui_play_audio_feedback_sound(SOUND_FORWARD);
		return TRUE;
	}

	return TRUE;
}

/* "request del player profile" (before its question) */
static boolean profile_delete_request(void)
{
	if (profile_list.step != PROFILE_STEP_SELECT || profile_list.chosen >= profile_list.count)
		return campaign_fail();
	profile_list.to_delete = profile_list.indices[profile_list.chosen];
	return TRUE;
}

/* "final del player profile" (its OK): deleted, and if it was player 1's,
the first left is */
static boolean profile_delete(void)
{
	long index = profile_list.to_delete;
	boolean active = index == player_ui_get_active_player_profile_index(0);

	profile_list.to_delete = NONE;
	if (index == NONE || ((unsigned long)index & PROFILE_DEFAULT_BIT))
		return campaign_fail();
	player_profile_delete(index);
	profile_list_read(TRUE);
	if (active)
	{
		struct player_profile profile;

		if (profile_list.count && player_profile_get(profile_list.indices[0], &profile))
		{
			player_ui_set_active_player_profile(0, profile_list.indices[0], &profile);
			player_ui_remember_player1_profile(TRUE);
		}
		else
		{
			memset(&profile, 0, sizeof(profile));
			player_ui_set_active_player_profile(0, NONE, &profile);
		}
	}
	return TRUE;
}

/* ---------- Co-op: the campaign for two players on this machine, in split
screen (the Xbox's Cooperative Play, which the PC version has not):
Multiplayer's CO-OP CAMPAIGN ("port coop begin"), player 2's profile, chosen
with player 2's controller ("port coop player 2"), then New Game's levels
(those either has reached) and difficulty, with either player's controller
(ui_widget.c, widget_takes_events_of_controller). The main menu and
Multiplayer go back to one player (main_menu_initialize,
multiplayer_type_menu_initialize).
With one gamepad, it is player 2's (pc_menu_split_players) */

/* "port coop begin": two players, player 1 on its profile (campaign_profile)
and the controller that chose co-op */
static boolean coop_begin(short controller)
{
	struct player_profile profile;

	player_spawn_count = 1;
	player_ui_reset_single_player_local_player_controllers();
	if (!campaign_profile(controller, &profile))
		return campaign_fail();
	player_spawn_count = 2;
	return TRUE;
}

/* "port coop player 2 list initialize": on player 2's profile, else the first
that is not player 1's */
static boolean coop_player2_list_initialize(struct widget_instance *list)
{
	long player1 = player_ui_get_active_player_profile_index(0);
	long player2 = player_ui_get_active_player_profile_index(1);
	short index;

	profile_list.step = PROFILE_STEP_SELECT;
	profile_list_read(TRUE);
	profile_list.chosen = 0;
	for (index = profile_list.count - 1; index >= 0; index--)
	{
		if (profile_list.indices[index] != player1)
			profile_list.chosen = index;
	}
	for (index = 0; index < profile_list.count && player2 != NONE; index++)
	{
		if (profile_list.indices[index] == player2)
			profile_list.chosen = index;
	}
	profile_list.first = (short)PIN(profile_list.chosen - PROFILE_ROWS / 2, 0,
		MAX(0, profile_list.count + 1 - PROFILE_ROWS));
	focus_row(list, (short)(profile_list.chosen - profile_list.first));
	return TRUE;
}

/* "port coop player 2": the profile chosen made player 2's, on the controller
that chose it, which must not be player 1's */
static boolean coop_player2_choose(short controller)
{
	struct player_profile profile;

	if (player_spawn_count < 2 || profile_list.chosen >= profile_list.count ||
		!player_profile_get(profile_list.indices[profile_list.chosen], &profile))
	{
		return campaign_fail();
	}
	if (controller == player_ui_get_single_player_local_player_controller(0))
	{
		display_error_text_deferred(L"Player 2 chooses their\r\nprofile with their own\r\ncontroller.",
			NONE);
		return campaign_fail();
	}
	player_ui_set_single_player_local_player_controller(1, controller);
	player_ui_set_active_player_profile(1, profile_list.indices[profile_list.chosen], &profile);
	return TRUE;
}

/* ---------- Controls Setup: the keyboard and mouse's controls
(port/linux/include/halo_keyboard.h), shown a group at a time, two
bindings each */

#define CONTROL_BINDINGS 2
#define CONTROL_ROWS 7
#define CONTROL_NAME_LENGTH 32

static struct
{
	char const *setting;
	wchar_t const *label;
	short group;
} const controls[] =
{
	{ "controls.move_forward", L"MOVE FORWARD", 0 },
	{ "controls.move_backward", L"MOVE BACKWARD", 0 },
	{ "controls.strafe_left", L"STRAFE LEFT", 0 },
	{ "controls.strafe_right", L"STRAFE RIGHT", 0 },
	{ "controls.jump", L"JUMP", 0 },
	{ "controls.crouch", L"CROUCH", 0 },
	{ "controls.fire", L"FIRE", 1 },
	{ "controls.throw_grenade", L"THROW GRENADE", 1 },
	{ "controls.melee", L"MELEE", 1 },
	{ "controls.reload", L"RELOAD", 1 },
	{ "controls.zoom", L"ZOOM", 1 },
	{ "controls.switch_weapon", L"SWITCH WEAPON", 1 },
	{ "controls.switch_grenade", L"SWITCH GRENADE", 1 },
	{ "controls.action", L"ACTION", 2 },
	{ "controls.flashlight", L"FLASHLIGHT", 2 },
	{ "controls.scoreboard", L"SHOW SCORES", 2 },
	{ "controls.pause", L"PAUSE MENU", 2 },
	{ "controls.screenshot", L"SCREENSHOT", 2 },
	{ "controls.push_to_talk", L"PUSH TO TALK", 3 },
	{ "controls.chat", L"CHAT", 3 },
	{ "controls.team_chat", L"TEAM CHAT", 3 },
	{ "controls.vote_yes", L"VOTE YES", 3 },
	{ "controls.vote_no", L"VOTE NO", 3 },
};

static struct
{
	/* the bindings shown, until OK writes them */
	char bindings[NUMBEROF(controls)][CONTROL_BINDINGS][CONTROL_NAME_LENGTH];
	/* the binding left and right choose, and the one being set */
	short slot;
	short capturing_control;
	short capturing_slot;
} controls_screen = { { { { 0 } } }, 0, NONE, 0 };

/* a setting's bindings ("Left Ctrl, C") into the control's */
static void control_bindings_read(short control, char const *text)
{
	short slot;

	for (slot = 0; slot < CONTROL_BINDINGS; slot++)
	{
		char *binding = controls_screen.bindings[control][slot];
		unsigned int length;

		while (*text == ' ' || *text == ',')
			text++;
		length = (unsigned int)strcspn(text, ",");
		if (length >= CONTROL_NAME_LENGTH)
			length = CONTROL_NAME_LENGTH - 1;
		memcpy(binding, text, length);
		binding[length] = 0;
		while (length && binding[length - 1] == ' ')
			binding[--length] = 0;
		text += strcspn(text, ",");
	}
}

static void control_bindings_text(short control, char *text, unsigned int size)
{
	char const *first = controls_screen.bindings[control][0];
	char const *second = controls_screen.bindings[control][1];

	snprintf(text, size, "%s%s%s", *first ? first : second, *first && *second ? ", " : "", *first ? second : "");
}

/* "controls screen init" (and "controls screen defaults": the defaults) */
static boolean controls_load(boolean defaults)
{
	short control;

	for (control = 0; control < NUMBEROF(controls); control++)
	{
		char text[128];

		if (defaults)
			config_default(controls[control].setting, text, sizeof(text));
		else
			config_profile_text(settings_profile_folder(), controls[control].setting, text, sizeof(text));
		control_bindings_read(control, text);
	}
	controls_screen.capturing_control = NONE;
	return TRUE;
}

/* "controls screen change set" (OK): into the profile's own settings */
static boolean controls_save(void)
{
	char const *folder = settings_profile_folder();
	short control;
	boolean result = TRUE;

	for (control = 0; control < NUMBEROF(controls); control++)
	{
		char text[128];
		char saved[128];

		control_bindings_text(control, text, sizeof(text));
		config_profile_text(folder, controls[control].setting, saved, sizeof(saved));
		if (strcmp(text, saved))
		{
			if (config_profile_write(folder, controls[control].setting, text))
				platform_log("menus: %s = %s", controls[control].setting, text);
			else
				result = FALSE;
		}
	}
	return result;
}

static struct widget_instance *control_row(struct widget_instance *widget)
{
	for (; widget; widget = widget->parent)
	{
		if (!strncmp(widget->name, "op_command_", 11))
			return widget;
	}
	return NULL;
}

/* the control on the row (op_command_<n>) in the group shown, else NONE */
static short control_of_row(struct widget_instance *row, short group)
{
	short wanted = row ? (short)(atoi(row->name + 11) - 1) : NONE;
	short control;

	for (control = 0; control < NUMBEROF(controls) && wanted >= 0; control++)
	{
		if (controls[control].group == group && wanted-- == 0)
			return control;
	}
	return NONE;
}

static short controls_group(struct widget_instance *screen)
{
	struct widget_instance *spinner = named(screen, "group_spinner", 0);

	/* port: a Custom Edition map's controls screen has its command groups'
	spinner beside the "command_group_label" of its second row */
	if (!spinner && custom_edition_menu_widget(screen))
	{
		struct widget_instance *label = named(screen, "command_group_label", 0);

		if (label && label->parent)
		{
			spinner = label->parent->child;
			/* (2 is a spinner list: the type's name is not visible here) */
			while (spinner && spinner->type != 2)
				spinner = spinner->next;
		}
	}
	return spinner ? spinner->parameters.list.selected_index : 0;
}

/* "controls begin binding" (A on a row): the next key or button pressed */
static boolean control_capture_begin(struct widget_instance *widget)
{
	short control = control_of_row(control_row(widget), controls_group(screen_of(widget)));

	if (control == NONE)
		return FALSE;
	controls_screen.capturing_control = control;
	controls_screen.capturing_slot = controls_screen.slot;
	platform_binding_capture_begin();
	return TRUE;
}

/* the key or button taken (then bound to no other control), or cleared */
static void control_capture_poll(void)
{
	short control = controls_screen.capturing_control;
	short slot = controls_screen.capturing_slot;
	int input = -1;
	int result;

	if (control == NONE || !(result = platform_binding_capture_poll(&input)))
		return;
	controls_screen.capturing_control = NONE;
	if (result == 1)
	{
		char name[CONTROL_NAME_LENGTH];
		short other, other_slot;

		halo_input_name(input, name, sizeof(name));
		if (!*name)
			return;
		for (other = 0; other < NUMBEROF(controls); other++)
		{
			for (other_slot = 0; other_slot < CONTROL_BINDINGS; other_slot++)
			{
				if (!_stricmp(controls_screen.bindings[other][other_slot], name))
					controls_screen.bindings[other][other_slot][0] = 0;
			}
		}
		snprintf(controls_screen.bindings[control][slot], CONTROL_NAME_LENGTH, "%s", name);
	}
	else if (result == 2)
	{
		controls_screen.bindings[control][slot][0] = 0;
	}
}

/* "controls back handler" (B, Back): the key being set is left as it was,
else the screen is left */
static boolean controls_back(struct widget_instance *widget, boolean *widget_deleted)
{
	if (controls_screen.capturing_control != NONE)
	{
		controls_screen.capturing_control = NONE;
		platform_binding_capture_cancel();
		ui_play_audio_feedback_sound(SOUND_BACK);
		return TRUE;
	}
	ui_play_audio_feedback_sound(SOUND_BACK);
	ui_widget_port_go_back(widget);
	*widget_deleted = TRUE;
	return TRUE;
}

/* port: the string of a map's own action label (its list, in the map's
tag) for each of controls[], in order; NONE where it has none */
static short const control_label_strings[] =
{
	1, 2, 3, 4, 16, 17, 9, 10, 14, 13, 19, 12, 11, 20, 18, 26, 0x7000, 27, 23, 23, 24, 0x7001, 0x7002
};

/* "controls update menu": the group's rows, their bindings (the one left
and right choose marked on the row chosen), and the help */
static void controls_update(struct widget_instance *list)
{
	short group = controls_group(list);
	struct widget_instance *row;
	struct widget_instance *focused_row = control_row(list->focused_child);

	control_capture_poll();
	for (row = list->child; row; row = row->next)
	{
		short control = control_of_row(row, group);
		short slot;
		struct widget_instance *label;

		if (strncmp(row->name, "op_command_", 11))
			continue;
		row->visible = control != NONE;
		if (control == NONE)
		{
			if (row == focused_row)
				focus_row(list, 0);
			continue;
		}
		label = named(row, "command_label", 0);
		if (label)
			text_set(label, controls[control].label);
		else if (custom_edition_menu_widget(list))
		{
			/* port: a map's own label draws from its string list */
			label = named(row, "command_1_label", 0);
			if (label)
				label->parameters.text_box.string_list_index =
					control < (short)NUMBEROF(control_label_strings) ? control_label_strings[control] : NONE;
		}
		for (slot = 0; slot < CONTROL_BINDINGS; slot++)
		{
			char const *binding = controls_screen.bindings[control][slot];
			wchar_t text[ROW_TEXT_LENGTH];
			char name[CONTROL_NAME_LENGTH];
			char shown[64];
			short index;
			struct widget_instance *field;

			/* (the key as the keyboard's layout labels it: xinput_sdl.c) */
			if (*binding)
				halo_input_shown_name(binding, name, sizeof(name));
			else
				snprintf(name, sizeof(name), "%s", "-");
			if (controls_screen.capturing_control == control && controls_screen.capturing_slot == slot)
				snprintf(shown, sizeof(shown), "%s", "PRESS A KEY");
			else if (row == focused_row && controls_screen.slot == slot)
				snprintf(shown, sizeof(shown), "> %s <", name);
			else
				snprintf(shown, sizeof(shown), "%s", name);
			for (index = 0; shown[index] && index < ROW_TEXT_LENGTH - 1; index++)
				text[index] = (wchar_t)(unsigned char)shown[index];
			text[index] = 0;
			field = named(row, "command_binding", slot);
			if (!field && custom_edition_menu_widget(list))
				field = named(row, "command_mk_button_text", slot);
			if (field)
				text_set(field, text);
		}
	}
	if (list->parameters.list.extended_description)
	{
		list->parameters.list.extended_description->parameters.text_box.string_list_index =
			controls_screen.capturing_control != NONE ? 2 : focused_row ? 1 : 0;
	}
}

/* the map's controls screen uses its own action labels */
void pc_menu_controls_update(struct widget_instance *list)
{
	controls_update(list);
}

#include "controller_remap_menu.inl"

/* ---------- Mods (the main menu's: tools/port_settings.py's _mods), laid
out as the lobby is: the mods folder's mods, a row each (op_mod_<n>), as a
resource pack list is, the one that plays over the others at the top (the
load order upside down: the mod loaded last first), turned on or off and
moved up or down there, and in the frame beside them the mod chosen's
details; OK keeps it (port/linux/src/port_mods.c's load_order.toml) and
plays them on the map now (mods.c), Cancel forgets it */

#define MOD_ROWS 11
#define MOD_DETAILS_LENGTH 1024
/* the details' lines: as many as fit down the frame */
#define MOD_DETAILS_LINES 13
/* (from the shadow of each box's last character) */
#define MOD_TEXT_MARGIN 8

/* the text boxes whose lines are measured: the details' mod name and the
rest, and the rows' names */
enum
{
	_mod_details_name,
	_mod_details_text,
	_mod_row_name,
	NUMBER_OF_MOD_TEXT_BOXES
};

/* the text boxes' names, and as many characters as fit across each until
it has been drawn, and its font is known */
static char const *const mod_text_box_names[NUMBER_OF_MOD_TEXT_BOXES] = { "mod_details_name", "mod_details_text",
	"mod_name" };
static short const mod_text_box_characters[NUMBER_OF_MOD_TEXT_BOXES] = { 17, 30, 24 };

/* (port/linux/src/port_mods.c, port_mods.h's) */
enum
{
	_port_mod_fine,
	_port_mod_out_of_order,
	_port_mod_incompatible,
	_port_mod_unplayable,
};

long port_mods_count(void);
long port_mods_at(long position);
char const *port_mods_name(long index);
int port_mods_on(long index);
int port_mods_status(long index, char *text, unsigned long size);
int port_mods_details(long index, char *text, unsigned long size);
long port_mods_move(long position, long places);
void port_mods_turn(long index, int on);
int port_mods_save(void);
void port_mods_revert(void);
/* (mods.c) */
void mods_apply(void);

static struct
{
	/* the place on the list (0 the top: the mod loaded last) of the first
	row, and of the mod chosen last (MOVE UP and MOVE DOWN's, which take the
	focus from the rows) */
	short first;
	short chosen;
	/* the text boxes' fonts and widths as they were last drawn
	(menu_functions_text_box_drawn), which their lines are measured in;
	NONE before then */
	long fonts[NUMBER_OF_MOD_TEXT_BOXES];
	short widths[NUMBER_OF_MOD_TEXT_BOXES];
	/* what the details show (they are wrapped again when it changes), and
	the mod each row's name is of, in which font (NONE: none yet) */
	char shown[128];
	long row_mods[MOD_ROWS];
	long row_fonts[MOD_ROWS];
} mods_screen;

/* the row (op_mod_<n>) a widget is or is in, else NULL */
static struct widget_instance *mod_row(struct widget_instance *widget)
{
	for (; widget; widget = widget->parent)
	{
		if (!strncmp(widget->name, "op_mod_", 7))
			return widget;
	}
	return NULL;
}

/* the place on the list of the mod on a row, else NONE */
static short mod_row_place(struct widget_instance *row)
{
	short place = row ? (short)(mods_screen.first + atoi(row->name + 7) - 1) : NONE;

	return place >= 0 && place < port_mods_count() ? place : NONE;
}

/* the mod at a place on the list (its place in the load order counted from
the end), else NONE */
static long mod_at_place(short place)
{
	long count = port_mods_count();

	return place >= 0 && place < count ? port_mods_at(count - 1 - place) : NONE;
}

/* UTF-8 text (mod.toml's) as the menus' (a line break the game's \r\n; a
character the menus' UTF-16 cannot hold, or a broken one, a ?) */
static void mods_wide_text(char const *text, wchar_t *wide, short length)
{
	short index = 0;

	while (*text && index < length - 2)
	{
		unsigned char first = (unsigned char)*text++;
		unsigned long character = first;
		short following = first >= 0xF0 ? 3 : first >= 0xE0 ? 2 : first >= 0xC0 ? 1 : 0;

		if (first >= 0x80)
		{
			character = first & (0x3F >> following);
			for (; following > 0 && ((unsigned char)*text & 0xC0) == 0x80; following--)
				character = (character << 6) | ((unsigned char)*text++ & 0x3F);
			if (following || first < 0xC0 || character > 0xFFFF)
				character = '?';
		}
		if (character == '\n')
			wide[index++] = '\r';
		wide[index++] = (wchar_t)character;
	}
	wide[index] = 0;
}

/* the start of the UTF-8 character before `at` in text */
static size_t mods_character_before(char const *text, size_t at)
{
	if (at > 0)
		at--;
	while (at > 0 && ((unsigned char)text[at] & 0xC0) == 0x80)
		at--;
	return at;
}

/* whether `count` bytes of text fit across a text box (box): measured in
its font, from its left as it is drawn (leading spaces and all), else
counted */
static boolean mods_text_fits(short box, char const *text, size_t count)
{
	static real_argb_color const white = { 1.0f, 1.0f, 1.0f, 1.0f };
	char part[MOD_DETAILS_LENGTH];
	wchar_t wide[MOD_DETAILS_LENGTH];
	rectangle2d bounds;
	rectangle2d text_bounds;
	rectangle2d cursor;

	if (!count)
		return TRUE;
	if (mods_screen.fonts[box] == NONE)
		return count <= (size_t)mod_text_box_characters[box];
	if (count >= sizeof(part))
		return FALSE;
	memcpy(part, text, count);
	part[count] = 0;
	mods_wide_text(part, wide, NUMBEROF(wide));
	bounds.x0 = 0;
	bounds.y0 = 0;
	bounds.x1 = 0x3FFF;
	bounds.y1 = 480;
	draw_string_set_draw_mode(mods_screen.fonts[box], NONE, 0, 0, &white);
	draw_unicode_string_compute_bounds(&bounds, wide, &text_bounds, &cursor);
	return MAX(text_bounds.x1, cursor.x0) - bounds.x0 <= mods_screen.widths[box] - MOD_TEXT_MARGIN;
}

/* `count` bytes of text, as much of them as fits across a text box (box)
with "..." after it, into `shortened` */
static void mods_text_shorten(short box, char const *text, size_t count, char *shortened, size_t size)
{
	size_t kept = count;

	for (;;)
	{
		snprintf(shortened, size, "%.*s...", (int)kept, text);
		if (!kept || mods_text_fits(box, shortened, strlen(shortened)))
			return;
		kept = mods_character_before(text, kept);
	}
}

/* text, after what `wrapped` holds, in lines that fit across a text box
(box), broken at spaces and at its own line breaks (word by word: a word
too long for a line broken where it fits); `lines` lines in all at most,
the last cut short with "..." when there is more: how many it holds now */
static short mods_wrap(char const *text, char *wrapped, size_t size, short box, short lines, short line)
{
	size_t length = strlen(wrapped);

	while (line < lines && *text)
	{
		char const *end = strchr(text, '\n');
		size_t count = end ? (size_t)(end - text) : strlen(text);
		size_t cut = 0;
		boolean more;

		for (;;)
		{
			size_t next = cut;

			while (next < count && text[next] == ' ')
				next++;
			while (next < count && text[next] != ' ')
				next++;
			if (next == cut || !mods_text_fits(box, text, next))
				break;
			cut = next;
		}
		if (!cut && count)
		{
			for (cut = 0; cut < count && text[cut] == ' '; cut++)
			{
			}
			while (cut < count && text[cut] != ' ')
				cut++;
			while (cut > 1 && !mods_text_fits(box, text, cut))
				cut = mods_character_before(text, cut);
			if (!cut)
				cut = 1;
		}
		more = cut < count || (text[count] == '\n' && text[count + 1]);
		if (line == lines - 1 && more)
		{
			char shortened[MOD_DETAILS_LENGTH];

			mods_text_shorten(box, text, cut, shortened, sizeof(shortened));
			snprintf(wrapped + length, size - length, "%s%s", length ? "\n" : "", shortened);
			return lines;
		}
		snprintf(wrapped + length, size - length, "%s%.*s", length ? "\n" : "", (int)cut, text);
		length = strlen(wrapped);
		line++;
		text += cut;
		while (*text == ' ')
			text++;
		if (*text == '\n')
			text++;
	}
	return line;
}

/* "port mods init" (the list's created), and "port mods close" (its
deleted: what OK has not kept is forgotten) */
static boolean mods_screen_reset(void)
{
	short index;

	port_mods_revert();
	mods_screen.first = 0;
	mods_screen.chosen = 0;
	mods_screen.shown[0] = 0;
	for (index = 0; index < NUMBER_OF_MOD_TEXT_BOXES; index++)
	{
		mods_screen.fonts[index] = NONE;
		mods_screen.widths[index] = 0;
	}
	for (index = 0; index < MOD_ROWS; index++)
		mods_screen.row_mods[index] = NONE;
	return TRUE;
}

/* "port mods toggle" (A on a row; a mod that cannot be played stays as it
is, so that it is still off when it can be) */
static boolean mods_toggle(struct widget_instance *widget)
{
	struct widget_instance *row = mod_row(widget);
	/* (the list's north button: the one chosen) */
	short place = row ? mod_row_place(row) : (mods_screen.chosen < (short)port_mods_count() ? mods_screen.chosen : NONE);
	long mod = mod_at_place(place);

	if (place == NONE)
		return FALSE;
	if (port_mods_status(mod, NULL, 0) != _port_mod_unplayable)
		port_mods_turn(mod, !port_mods_on(mod));
	return TRUE;
}

/* "port mods move up" and "port mods move down" (left and right on a row,
and the buttons): the mod of the row, else the one chosen last, moved one
place on the list (up: later in the load order, over one more mod); the
focus follows it on its row */
static boolean mods_move(struct widget_instance *widget, short places)
{
	struct widget_instance *row = mod_row(widget);
	short count = (short)port_mods_count();
	short place = row ? mod_row_place(row) : mods_screen.chosen;
	short moved;

	/* (no mods: nothing to move) */
	if (!count)
		return TRUE;
	if (place == NONE || place >= count)
		return FALSE;
	moved = (short)(count - 1 - port_mods_move(count - 1 - place, -places));
	mods_screen.chosen = moved;
	if (moved < mods_screen.first)
		mods_screen.first = moved;
	else if (moved >= mods_screen.first + MOD_ROWS)
		mods_screen.first = (short)(moved - MOD_ROWS + 1);
	if (row && row->parent)
		focus_row(row->parent, (short)(moved - mods_screen.first));
	/* (the list's shoulders: its focus follows the mod too) */
	else if (!row && widget && !strcmp(widget->name + MAX(0, (long)strlen(widget->name) - 9), "mods_list"))
		focus_row(widget, (short)(moved - mods_screen.first));
	return TRUE;
}

/* the details of the mod at `place` on the list, in the frame (the list's
description): its name; what is wrong with it, beside its icon; whether it
is on and its priority (1 the top, the mod that wins); and what its
mod.toml says */
static void mods_details_show(struct widget_instance *details, short place, short count)
{
	long mod = mod_at_place(place);
	struct widget_instance *icon = named(details, "mod_details_status", 0);
	char problem[MOD_DETAILS_LENGTH];
	char about[MOD_DETAILS_LENGTH];
	char text[MOD_DETAILS_LENGTH];
	wchar_t wide[MOD_DETAILS_LENGTH];
	int status;
	short line;
	char shown[sizeof(mods_screen.shown)];

	/* (wrapped again only when what they show, or its fonts, change) */
	snprintf(shown, sizeof(shown), "%ld %d %d %d %d %ld %d %ld %d", mod, port_mods_status(mod, NULL, 0),
		port_mods_on(mod), place, count, mods_screen.fonts[_mod_details_name],
		mods_screen.widths[_mod_details_name], mods_screen.fonts[_mod_details_text],
		mods_screen.widths[_mod_details_text]);
	if (!strcmp(shown, mods_screen.shown))
		return;
	strcpy(mods_screen.shown, shown);
	if (mod < 0)
	{
		/* (no mods: where they go) */
		mods_wide_text(count ? "" : "No mods", wide, NUMBEROF(wide));
		text_set_length(named(details, "mod_details_name", 0), wide, NUMBEROF(wide));
		text[0] = 0;
		if (!count)
		{
			mods_wrap("Each mod is a folder of its own in the mods folder, beside the maps folder.", text,
				sizeof(text), _mod_details_text, MOD_DETAILS_LINES, 0);
		}
		mods_wide_text(text, wide, NUMBEROF(wide));
		text_set_length(named(details, "mod_details_text", 0), wide, NUMBEROF(wide));
		visible_set(icon, FALSE);
		return;
	}
	status = port_mods_status(mod, problem, sizeof(problem));
	text[0] = 0;
	mods_wrap(port_mods_name(mod), text, sizeof(text), _mod_details_name, 2, 0);
	mods_wide_text(text, wide, NUMBEROF(wide));
	text_set_length(named(details, "mod_details_name", 0), wide, NUMBEROF(wide));
	visible_set(icon, status != _port_mod_fine);
	if (icon)
		icon->animation.current_frame_index = status == _port_mod_out_of_order ? 1 : 2;
	text[0] = 0;
	line = 0;
	if (status != _port_mod_fine)
	{
		/* (its first line indented, for the icon) */
		snprintf(text, sizeof(text), "     %s", problem);
		strcpy(problem, text);
		text[0] = 0;
		line = mods_wrap(problem, text, sizeof(text), _mod_details_text, MOD_DETAILS_LINES, line);
		line = mods_wrap(" ", text, sizeof(text), _mod_details_text, MOD_DETAILS_LINES, line);
	}
	snprintf(about, sizeof(about), "%s\nPriority: %d of %d", status == _port_mod_unplayable ? "Cannot be played" :
		port_mods_on(mod) ? "On" : "Off", place + 1, count);
	line = mods_wrap(about, text, sizeof(text), _mod_details_text, MOD_DETAILS_LINES, line);
	line = mods_wrap(" ", text, sizeof(text), _mod_details_text, MOD_DETAILS_LINES, line);
	port_mods_details(mod, about, sizeof(about));
	mods_wrap(about, text, sizeof(text), _mod_details_text, MOD_DETAILS_LINES, line);
	mods_wide_text(text, wide, NUMBEROF(wide));
	text_set_length(named(details, "mod_details_text", 0), wide, NUMBEROF(wide));
}

/* "port mods update": the rows (the list moving on at its ends while there
are more mods past them), each mod's name (cut short where it is too long),
ON or OFF and its icon (out of the order it asks for; another says it cannot
be played with it, or it cannot be played), and the details of the mod
chosen */
static void mods_update(struct widget_instance *list)
{
	struct widget_instance *row;
	struct widget_instance *focused = mod_row(list->focused_child);
	short count = (short)port_mods_count();
	short focused_index = focused ? (short)(atoi(focused->name + 7) - 1) : NONE;

	if (focused_index == MOD_ROWS - 1 && mods_screen.first + MOD_ROWS < count && list_scrolls_at_end())
	{
		mods_screen.first++;
		focus_row(list, --focused_index);
	}
	else if (focused_index == 0 && mods_screen.first > 0 && list_scrolls_at_end())
	{
		mods_screen.first--;
		focus_row(list, ++focused_index);
	}
	if (mods_screen.first > 0 && mods_screen.first + MOD_ROWS > count)
		mods_screen.first = (short)MAX(0, count - MOD_ROWS);
	if (focused_index != NONE && mods_screen.first + focused_index < count)
		mods_screen.chosen = (short)(mods_screen.first + focused_index);
	for (row = list->child; row; row = row->next)
	{
		short place;
		short row_index;
		long mod;
		struct widget_instance *icon;
		int status;

		if (strncmp(row->name, "op_mod_", 7))
			continue;
		/* (its background: the focused one's outlined frame, which the
		engine shows only on a bitmap of two frames, as the browser's) */
		row->animation.current_frame_index = row == focused ? 1 : 0;
		place = mod_row_place(row);
		row->visible = place != NONE;
		if (place == NONE)
		{
			if (row == focused)
				focus_row(list, count ? (short)(count - 1 - mods_screen.first) : NONE);
			continue;
		}
		mod = mod_at_place(place);
		status = port_mods_status(mod, NULL, 0);
		row_index = (short)PIN(atoi(row->name + 7) - 1, 0, MOD_ROWS - 1);
		if (mods_screen.row_mods[row_index] != mod ||
			mods_screen.row_fonts[row_index] != mods_screen.fonts[_mod_row_name])
		{
			char const *name = port_mods_name(mod);
			char shortened[MOD_DETAILS_LENGTH];
			wchar_t wide[ROW_TEXT_LENGTH];

			if (mods_text_fits(_mod_row_name, name, strlen(name)))
				snprintf(shortened, sizeof(shortened), "%s", name);
			else
				mods_text_shorten(_mod_row_name, name, strlen(name), shortened, sizeof(shortened));
			mods_wide_text(shortened, wide, ROW_TEXT_LENGTH);
			text_set(named(row, "mod_name", 0), wide);
			mods_screen.row_mods[row_index] = mod;
			mods_screen.row_fonts[row_index] = mods_screen.fonts[_mod_row_name];
		}
		text_set(named(row, "mod_state", 0), port_mods_on(mod) ? L"ON" : L"OFF");
		icon = named(row, "mod_status", 0);
		visible_set(icon, status != _port_mod_fine);
		if (icon)
			icon->animation.current_frame_index = status == _port_mod_out_of_order ? 1 : 2;
	}
	mods_details_show(list->parameters.list.extended_description, count ? mods_screen.chosen : NONE, count);
}

/* "port mods save" (OK): kept, and played at once (port_mods_save keeps
what it cannot write until the game quits) */
static boolean mods_save(void)
{
	port_mods_save();
	mods_apply();
	return TRUE;
}

/* "port mods accept" (A, or Start, on a row): the Switch's and the PS5's
save and go back, as OK, the north button turning a mod on or off; a
touchscreen's tap, and the other platforms' A, turn it on or off */
static boolean mods_accept(struct widget_instance *widget, boolean *widget_deleted)
{
#if defined(HALO_SWITCH) || defined(HALO_PS5)
	mods_save();
	ui_play_audio_feedback_sound(SOUND_FORWARD);
	ui_widget_port_go_back(widget);
	*widget_deleted = TRUE;
	return TRUE;
#else
	(void)widget_deleted;
	return mods_toggle(widget);
#endif
}

/* ---------- Multiplayer (port/assets/menus' PLAN: Create Game > Internet
or LAN; Join Game > Server Browser (blank, for now), LAN, Direct Link): the
Xbox's networking, run by the engine's port entry points
(ui_widget_event_handler_functions.c) on our lists */

#define MAXIMUM_ADVERTISED_GAMES 9
#define GAMETYPE_ROWS 10
#define MAXIMUM_GAMETYPES 256
/* the server browser's source tab's words and arrows while another item
has the focus (lobby_browser_source) */
#define TAB_UNFOCUSED_ALPHA 0.45f
#define CLASSIC_LOBBY_ROWS 11
#define TEXT_FIELD_LENGTH 128
#define PLAYLIST_READ_ONLY_BIT 0x40000000UL
/* (a key stroke's modifier, as input_xbox.c has them: shift, control) */
#define KEY_MODIFIER_CONTROL_BIT 1
#define LOBBY_NAME "pc\\main_menu\\multiplayer_type_select\\lobby\\lobby_screen"
#define PREVIEW_NAME "pc\\main_menu\\multiplayer_type_select\\lobby\\preview_screen"
/* the server browser's password screen (tools/port_settings.py), and the
longest password */
#define PASSWORD_NAME "pc\\main_menu\\multiplayer_type_select\\join_game\\password\\password_screen"
#define LAN_DIRECT_NAME "pc\\main_menu\\multiplayer_type_select\\join_game\\lan_direct_screen"
#define PASSWORD_LENGTH 32
/* the lobby's panel's lines (the gametype, the players, the countdown, the
invite) */
#define LOBBY_TEXT_LENGTH (ROW_TEXT_LENGTH * 4)

enum
{
	_multiplayer_mode_server_browser,
	_multiplayer_mode_lan,
	_multiplayer_mode_direct_link,
	_multiplayer_mode_host_internet,
	_multiplayer_mode_host_lan,
	/* (Create Game's LOCAL: this machine alone, the bots' games) */
	_multiplayer_mode_host_local,
};

enum
{
	_gamemode_standard = 0,
	_gamemode_ranked = 1,
	_gamemode_firefight = 2,
	_gamemode_forge = 3,
	_gamemode_theater = 4,
};

enum
{
	_client_state_searching,
	_client_state_joining,
	_client_state_pregame,
	_client_state_ingame,
	_client_state_postgame,
};

/* a game the client found, as network_client_manager.c has it */
struct advertised_game
{
	byte key_id[8];
	byte key[16];
	/* XNADDR: size, flags, abEnet (the port's machine identifier), ina */
	byte xnaddr[12];
	byte nonce[8];
	unsigned long update_time;
	wchar_t game_name[16];
	long map_version;
	char map_name[0x80];
	short engine_type;
	word machine_count;
	word player_count;
	short maximum_player_count;
	short unknown100;
	short platform;
	boolean open;
	boolean valid;
	boolean has_teams;
	boolean oddball_variant;
};

typedef char verify_advertised_game_platform_offset[offsetof(struct advertised_game, platform) == 0xDE ? 1 : -1];
typedef char verify_advertised_game_open_offset[offsetof(struct advertised_game, open) == 0xE0 ? 1 : -1];

/* the engine's (port) */
short ui_widget_port_multiplayer_maps(char const *const **names, short *last_used);
short ui_widget_port_xbox_multiplayer_maps(char const *const **names);
boolean ui_widget_port_multiplayer_map_choose(short level_index);
boolean ui_widget_port_cooperative_level_choose(char const *map_name, short difficulty);
boolean ui_widget_port_campaign_map_for_gametype_choose(char const *map_name);
short ui_widget_port_gametypes(long *indices, short maximum, short *last_used);
boolean ui_widget_port_gametype_choose(long profile_index);
boolean ui_widget_port_host(struct widget_instance *widget, struct event_record *event, boolean *widget_deleted);
boolean ui_widget_port_host_local(struct widget_instance *widget, struct event_record *event, boolean *widget_deleted);
boolean ui_widget_port_browse(struct widget_instance *widget, struct event_record *event, boolean *widget_deleted);
boolean ui_widget_port_open(struct widget_instance *widget, char const *name, boolean *widget_deleted);
boolean network_game_client_advertised_game_in_progress(void *client, struct advertised_game *game);
byte network_game_client_advertised_game_kind(void *client, struct advertised_game *game);
boolean network_game_client_advertised_game_compatible(void *client, struct advertised_game const *game,
	boolean tell);
boolean network_game_client_advertised_game_dedicated(void *client, struct advertised_game *game);
boolean network_game_client_joined_dedicated(void);
void network_game_client_tell_version(unsigned int theirs, boolean distributed);
boolean ui_widget_port_join(struct widget_instance *widget, void *advertised_game, char const *lobby_name,
	unsigned long direct_address, boolean *widget_deleted);
struct network_game_client;
struct network_advertised_game;
boolean network_game_client_direct_start(unsigned long address);
struct network_advertised_game *network_game_client_direct_poll(struct network_game_client *client);
void network_game_client_direct_stop(void);
unsigned long network_game_client_advertised_game_address(long index);
int halo_parse_unicast_ipv4(const char *text, unsigned long *address); /* xnet.c */
boolean ui_widget_port_multiplayer_player(short controller_index, long profile_index);
boolean ui_widget_port_unjoin_player(struct widget_instance *widget, struct event_record *event,
	boolean *widget_deleted);
void network_game_server_port_set_settings(wchar_t const *name, long maximum_players);
void network_game_server_port_set_cooperative_friendly_fire(short friendly_fire);
void network_game_server_port_set_cooperative_player_collisions(boolean player_collisions);
void network_game_server_port_set_cooperative_ally_friendly_fire(boolean ally_friendly_fire);
void *global_network_game_client_get(void);
void *global_network_game_server_get(void);
boolean create_global_network_game_client(void);
void dispose_global_network_game_client(void);
void dispose_global_network_game_server(void);
boolean bink_playback_in_progress(void);
void bink_playback_stop(void);
int xnet_set_direct_join_target(const char *addr_port);
void xnet_clear_direct_join_target(void);
unsigned long xnet_get_direct_join_ip(void);
int xnet_direct_join_target_responded(void);
boolean network_game_is_splitscreen_local(void);
struct advertised_game *network_game_client_get_available_games(void *client);
boolean network_game_client_advertised_game_is_valid(struct advertised_game *game);
short network_game_client_get_state(void *client, short *state_data);
struct network_game *network_game_client_get_game(void *client);
struct network_game *network_game_server_get_game(void *server);
short network_game_client_get_local_machine_index(void);
short network_game_client_get_seconds_to_game_start(void *client);
boolean network_player_is_valid(struct network_player *player);
boolean playlist_profile_get(long index, struct game_variant *variant);
boolean playlist_profile_get_display_name(long index, wchar_t *name);
boolean playlist_profile_get_options(long index, struct game_variant_options *options);
boolean input_get_key(struct key_stroke *key);
boolean game_engine_running(void);
void game_engine_end_game(void);
void game_engine_override_map_name(char const *map_name);
void game_engine_override_game_variant(struct game_variant const *variant);
/* the platform layer's */
int p2p_join_invite(char const *text);
int p2p_join_listing(struct p2p_listing const *listing);
int p2p_invite_link(char *link, int size);
void p2p_set_hosting_allowed(int allowed);
int p2p_peer_address(unsigned char const *identifier, unsigned long *address);
int platform_clipboard_get(char *text, int size);
void platform_clipboard_set(char const *text);
void platform_text_field(int typing, int password);
int config_boolean(char const *name);
void ui_widget_port_post_button(short controller_index, short button_index);

static wchar_t const *const engine_names[] = { L"", L"CTF", L"SLAYER", L"ODDBALL", L"KING OF THE HILL", L"RACE", L"FIREFIGHT" };
static short const maximum_players[] = { 2, 4, 8, 12, 16, 24, 32, 48, 64, 96, 128 };
/* the most players a game hosted here may have: on the Switch 48, which the
console was measured to hold (a LAN game of 48 machines, its socket budget
and its frames: port/switch/host/host_main.c, host_net.c); elsewhere 128 */
#ifdef HALO_SWITCH
#define HOSTED_PLAYERS_LIMIT 48
#else
#define HOSTED_PLAYERS_LIMIT 128
#endif

static struct
{
	short mode;
	/* Create Game's gametype list */
	long gametypes[MAXIMUM_GAMETYPES];
	short gametype_count;
	/* (those of the bank the list's spinner shows: STANDARD, OPENCE, CUSTOM) */
	short bank[MAXIMUM_GAMETYPES], bank_count, bank_shown;
	short gametype_first, gametype_chosen;
	short gametype_frames[MAXIMUM_GAMETYPES];
	short rules_entry;
	wchar_t rules[192];
	/* the server settings */
	wchar_t game_name[16];
	short maximum_players_index;
	/* (co-op's own, so it leaves multiplayer's as it was: each game hosted
	starts with COOPERATIVE_DEFAULT_PLAYERS players at most) */
	short cooperative_maximum_players_index;
	boolean cooperative_maximum_players_set;
	/* the co-op game's FRIENDLY FIRE, and its PLAYER COLLISIONS OFF, as it
	starts (CO-OP OPTIONS': network.coop_friendly_fire's and
	network.coop_player_collisions': server_start) */
	short cooperative_friendly_fire;
	boolean cooperative_no_player_collisions;
	/* the browser's games */
	struct advertised_game *games[MAXIMUM_ADVERTISED_GAMES];
	short game_count, game_chosen;
	/* the lobby's */
	short lobby_first;
	struct lobby_pages lobby_pages;
	/* the game under way whose lobby is shown before joining it: its key
	(the client's slot it is in may come to hold another game) */
	byte preview_key_id[8];
	byte preview_xnaddr[12];
	struct lobby_pages preview_pages;
	struct network_preview const *preview;
	unsigned long preview_address;
	/* Server Setup's LISTING: PRIVATE (each new game starts with
	network.host_public's choice: PUBLIC unless set otherwise) */
	boolean game_private;
	/* Server Setup's PASSWORD (a public internet game's; empty: none), kept
	while the game runs, never written down */
	char game_password[PASSWORD_LENGTH + 1];
	/* GAMEMODE selection: FALSE = Standard PvP, TRUE = Firefight-Exclusive Mode */
	boolean firefight_mode;
	short gamemode;
} multiplayer = { .maximum_players_index = NONE, .gamemode = _gamemode_standard };

/* ---- a text field (Direct Link's link, the game's name): the keyboard
types into it (Ctrl+V pastes), its row's A (enter) is done, B (escape)
cancels */
static struct
{
	struct widget_instance *row;
	char text[TEXT_FIELD_LENGTH];
	char before[TEXT_FIELD_LENGTH];
	short maximum;
	void (*done)(char const *text);
	/* a password's: shown as stars (text_field_begin_masked) */
	boolean masked;
} text_field;

/* when the field was last shown (a field not shown for a while is let go
of: its screen has gone) */
static unsigned long text_field_shown_time;

static boolean text_field_editing(struct widget_instance *row)
{
	return text_field.row && (!row || text_field.row == row);
}

static void text_field_open(struct widget_instance *row, char const *text, short maximum,
	void (*done)(char const *text), boolean masked)
{
	struct key_stroke key;

	text_field.row = row;
	snprintf(text_field.text, sizeof(text_field.text), "%s", text);
	snprintf(text_field.before, sizeof(text_field.before), "%s", text);
	text_field.maximum = (short)MIN(maximum, TEXT_FIELD_LENGTH - 1);
	text_field.done = done;
	text_field.masked = masked;
	text_field_shown_time = system_milliseconds();
	while (input_get_key(&key))
		;
	platform_text_field(TRUE, masked);
}

static void text_field_begin(struct widget_instance *row, char const *text, short maximum,
	void (*done)(char const *text))
{
	text_field_open(row, text, maximum, done, FALSE);
}

/* a password's field: as text_field_begin, its text shown as stars */
static void text_field_begin_masked(struct widget_instance *row, char const *text, short maximum,
	void (*done)(char const *text))
{
	text_field_open(row, text, maximum, done, TRUE);
}

static void text_field_end(boolean keep)
{
	void (*done)(char const *text) = text_field.done;

	platform_text_field(FALSE, FALSE);
	text_field.row = NULL;
	text_field.done = NULL;
	if (!keep)
		snprintf(text_field.text, sizeof(text_field.text), "%s", text_field.before);
	else if (done)
		done(text_field.text);
}

static void text_field_insert(char const *text)
{
	size_t length = strlen(text_field.text);

	for (; *text && length < (size_t)text_field.maximum; text++)
	{
		if (*text >= ' ' && *text <= '~')
			text_field.text[length++] = *text;
	}
	text_field.text[length] = 0;
}

/* the keys typed since the last frame, and the field shown (a caret
blinking while it is edited) */

static void text_field_show(struct widget_instance *value, char const *text, boolean editing)
{
	wchar_t shown[TEXT_FIELD_LENGTH + 2];
	short index;

	if (editing)
	{
		struct key_stroke key;

		text_field_shown_time = system_milliseconds();
		while (input_get_key(&key))
		{
			size_t length = strlen(text_field.text);

			if (key.key_code == _key_backspace)
			{
				if (length)
					text_field.text[length - 1] = 0;
			}
			else if (TEST_FLAG(key.modifier_flags, KEY_MODIFIER_CONTROL_BIT) && key.key_code == _key_v)
			{
				char clipboard[TEXT_FIELD_LENGTH];

				if (platform_clipboard_get(clipboard, sizeof(clipboard)))
					text_field_insert(clipboard);
			}
			else if ((unsigned char)key.ascii_code >= ' ' && (unsigned char)key.ascii_code <= '~')
			{
				char character[2] = { key.ascii_code, 0 };

				text_field_insert(character);
			}
		}
		text = text_field.text;
	}
	for (index = 0; text[index] && index < TEXT_FIELD_LENGTH; index++)
		shown[index] = editing && text_field.masked ? L'*' : (wchar_t)(unsigned char)text[index];
	if (editing && (system_milliseconds() / 500) % 2)
		shown[index++] = L'_';
	shown[index] = 0;
	text_set(value, shown);
	/* (what is being typed shown as it is: streamer mode hides nothing of it,
	text_filter.c) */
	if (editing && value)
		text_filter_exempt(value->parameters.text_box.text);
	else if (!text_field_editing(NULL))
		text_filter_exempt(NULL);
}

static char const *profile_text_field_poll(void)
{
	if (text_field_editing(NULL))
	{
		struct key_stroke key;

		text_field_shown_time = system_milliseconds();
		while (input_get_key(&key))
		{
			size_t length = strlen(text_field.text);

			if (key.key_code == _key_backspace)
			{
				if (length)
					text_field.text[length - 1] = 0;
			}
			else if (TEST_FLAG(key.modifier_flags, KEY_MODIFIER_CONTROL_BIT) && key.key_code == _key_v)
			{
				char clipboard[TEXT_FIELD_LENGTH];

				if (platform_clipboard_get(clipboard, sizeof(clipboard)))
					text_field_insert(clipboard);
			}
			else if ((unsigned char)key.ascii_code >= ' ' && (unsigned char)key.ascii_code <= '~')
			{
				char character[2] = { key.ascii_code, 0 };

				text_field_insert(character);
			}
		}
	}
	return text_field.text;
}

void tag_injector_profiles_poll(void)
{
	static boolean initialized = FALSE;
	unsigned long before = 0, after = 0;

	if (!initialized)
	{
		initialized = TRUE;
		port_tag_profiles_shared_import_all();
	}
	if (tag_injector_profiles_unstored() > 0)
		tag_injector_profile_store_next(&before, &after);
}

void randomizer_profiles_poll(void)
{
}

void daily_menu_poll(void)
{
}

/* ---------- Theater Mode (Select GAMEMODE -> THEATER):
 * Browse saved films in replays/, inspect map/gametype/duration/size/server,
 * watch in Halo 1 CE Theater HUD with timeline transport & free-cam,
 * copy replay folder path, and toggle automatic recording. */

#define THEATER_ROWS 11
#define THEATER_MAXIMUM 64
#define THEATER_DETAILS_LENGTH 1024
#define THEATER_DETAILS_LINES 13

enum
{
	_theater_details_name,
	_theater_details_text,
	_theater_row_name,
	NUMBER_OF_THEATER_TEXT_BOXES
};

static char const *const theater_text_box_names[NUMBER_OF_THEATER_TEXT_BOXES] = {
	"theater_details_name",
	"theater_details_text",
	"theater_name"
};

static struct
{
	char names[THEATER_MAXIMUM][NETWORK_REPLAY_NAME_SIZE];
	struct network_replay_info infos[THEATER_MAXIMUM];
	short count;
	short first;
	short chosen;
	short confirm_delete;
	char status_note[256];
	long fonts[NUMBER_OF_THEATER_TEXT_BOXES];
	short widths[NUMBER_OF_THEATER_TEXT_BOXES];
	char shown[256];
} theater;

static struct widget_instance *theater_row(struct widget_instance *widget)
{
	for (; widget; widget = widget->parent)
	{
		if (!strncmp(widget->name, "op_theater_", 11))
			return widget;
	}
	return NULL;
}

static short theater_row_place(struct widget_instance *row)
{
	short place = row ? (short)(theater.first + atoi(row->name + 11) - 1) : NONE;

	return place >= 0 && place < theater.count ? place : NONE;
}

static void theater_details_show(struct widget_instance *details)
{
	long saved_name_font = mods_screen.fonts[_mod_details_name];
	short saved_name_width = mods_screen.widths[_mod_details_name];
	long saved_text_font = mods_screen.fonts[_mod_details_text];
	short saved_text_width = mods_screen.widths[_mod_details_text];
	char title[THEATER_DETAILS_LENGTH];
	char body[THEATER_DETAILS_LENGTH];
	char text[THEATER_DETAILS_LENGTH];
	wchar_t wide[THEATER_DETAILS_LENGTH];
	boolean rec_on = config_boolean("network.record_replays") != 0;
	char shown[sizeof(theater.shown)];

	if (!details)
		return;
	snprintf(shown, sizeof(shown), "%d %d %d %d %s %ld %d %ld %d",
		theater.count, theater.chosen, theater.confirm_delete,
		(int)rec_on, theater.status_note,
		theater.fonts[_theater_details_name], theater.widths[_theater_details_name],
		theater.fonts[_theater_details_text], theater.widths[_theater_details_text]);
	if (!strcmp(shown, theater.shown))
		return;
	strcpy(theater.shown, shown);

	if (theater.chosen < 0 || theater.chosen >= theater.count)
	{
		char folder[256] = "";
		network_replay_folder(folder, sizeof(folder));
		snprintf(title, sizeof(title), "NO SAVED FILMS");
		snprintf(body, sizeof(body),
			"Recording is %s.\nFolder: %s\n\nPlayed Campaign, Firefight, and Multiplayer matches are saved automatically while Recording is ON.\n\nHalo CE Theater Controls:\nSPACE: Pause / Resume\nLEFT / RIGHT: Seek -/+ 10s\nUP / DOWN: Speed (0.25x..4x)\nTAB: Cycle Player | V: 1P / 3P / Free Cam\nH: Toggle CE HUD",
			rec_on ? "ON" : "OFF",
			folder[0] ? folder : "replays");
	}
	else
	{
		struct network_replay_info const *info = &theater.infos[theater.chosen];
		char info_lines[512] = "";

		network_replay_info_text(info, info_lines, sizeof(info_lines));
		snprintf(title, sizeof(title), "%s", info->map[0] ? info->map : theater.names[theater.chosen]);
		snprintf(body, sizeof(body),
			"%s\nRecording: %s\n\n%s",
			info_lines,
			rec_on ? "ON" : "OFF",
			theater.confirm_delete == theater.chosen ?
				"PRESS DELETE AGAIN TO CONFIRM" :
			theater.status_note[0] ?
				theater.status_note :
				"WATCH: Play Film in CE Theater\nCOPY PATH: Copy Replays Folder Path\nREC: Toggle Auto-Save");
	}

	mods_screen.fonts[_mod_details_name] = theater.fonts[_theater_details_name];
	mods_screen.widths[_mod_details_name] = theater.widths[_theater_details_name];
	mods_screen.fonts[_mod_details_text] = theater.fonts[_theater_details_text];
	mods_screen.widths[_mod_details_text] = theater.widths[_theater_details_text];
	text[0] = 0;
	mods_wrap(title, text, sizeof(text), _mod_details_name, 2, 0);
	mods_wide_text(text, wide, NUMBEROF(wide));
	text_set_length(named(details, "theater_details_name", 0), wide, NUMBEROF(wide));
	text[0] = 0;
	mods_wrap(body, text, sizeof(text), _mod_details_text, THEATER_DETAILS_LINES, 0);
	mods_wide_text(text, wide, NUMBEROF(wide));
	text_set_length(named(details, "theater_details_text", 0), wide, NUMBEROF(wide));
	mods_screen.fonts[_mod_details_name] = saved_name_font;
	mods_screen.widths[_mod_details_name] = saved_name_width;
	mods_screen.fonts[_mod_details_text] = saved_text_font;
	mods_screen.widths[_mod_details_text] = saved_text_width;
}

static boolean theater_refresh(struct widget_instance *list)
{
	short index;

	theater.count = (short)network_replay_list(theater.names, THEATER_MAXIMUM);
	for (index = 0; index < theater.count; index++)
		network_replay_info(theater.names[index], &theater.infos[index]);
	theater.first = 0;
	theater.chosen = 0;
	theater.confirm_delete = NONE;
	theater.status_note[0] = 0;
	theater.shown[0] = 0;
	for (index = 0; index < NUMBER_OF_THEATER_TEXT_BOXES; index++)
	{
		theater.fonts[index] = NONE;
		theater.widths[index] = 0;
	}
	if (list && !strcmp(list->name, "theater_select_list"))
		focus_row(list, theater.count ? 0 : NONE);
	return TRUE;
}

static void theater_update(struct widget_instance *list)
{
	struct widget_instance *row;
	struct widget_instance *focused = theater_row(list->focused_child);
	struct widget_instance *record_button = named(list, "theater_button_record", 0);
	short count = theater.count;
	short focused_index = focused ? (short)(atoi(focused->name + 11) - 1) : NONE;

	if (focused_index == THEATER_ROWS - 1 && theater.first + THEATER_ROWS < count && list_scrolls_at_end())
	{
		theater.first++;
		focus_row(list, --focused_index);
	}
	else if (focused_index == 0 && theater.first > 0 && list_scrolls_at_end())
	{
		theater.first--;
		focus_row(list, ++focused_index);
	}
	if (theater.first > 0 && theater.first + THEATER_ROWS > count)
		theater.first = (short)MAX(0, count - THEATER_ROWS);
	if (focused_index != NONE && theater.first + focused_index < count &&
		theater.chosen != (short)(theater.first + focused_index))
	{
		theater.chosen = (short)(theater.first + focused_index);
		theater.confirm_delete = NONE;
		theater.status_note[0] = 0;
	}
	for (row = list->child; row; row = row->next)
	{
		short place;
		struct network_replay_info const *info;
		long saved_font;
		short saved_width;
		char label[128], shortened[THEATER_DETAILS_LENGTH];
		wchar_t wide[ROW_TEXT_LENGTH];

		if (strncmp(row->name, "op_theater_", 11))
			continue;
		row->animation.current_frame_index = row == focused ? 1 : 0;
		place = theater_row_place(row);
		row->visible = place != NONE;
		if (place == NONE)
		{
			if (row == focused)
				focus_row(list, count ? (short)(count - 1 - theater.first) : NONE);
			continue;
		}
		info = &theater.infos[place];
		snprintf(label, sizeof(label), "%s - %s",
			info->map[0] ? info->map : theater.names[place],
			info->variant[0] ? info->variant : "Film");
		saved_font = mods_screen.fonts[_mod_row_name];
		saved_width = mods_screen.widths[_mod_row_name];
		mods_screen.fonts[_mod_row_name] = theater.fonts[_theater_row_name];
		mods_screen.widths[_mod_row_name] = theater.widths[_theater_row_name];
		if (mods_text_fits(_mod_row_name, label, strlen(label)))
			snprintf(shortened, sizeof(shortened), "%s", label);
		else
			mods_text_shorten(_mod_row_name, label, strlen(label), shortened, sizeof(shortened));
		mods_screen.fonts[_mod_row_name] = saved_font;
		mods_screen.widths[_mod_row_name] = saved_width;
		mods_wide_text(shortened, wide, ROW_TEXT_LENGTH);
		text_set(named(row, "theater_name", 0), wide);
		mods_wide_text(info->short_date, wide, ROW_TEXT_LENGTH);
		text_set(named(row, "theater_date", 0), wide);
	}
	if (record_button)
		text_set(record_button, config_boolean("network.record_replays") ? L"REC: ON" : L"REC: OFF");
	theater_details_show(list->parameters.list.extended_description);
}

static boolean theater_delete(struct widget_instance *widget)
{
	struct widget_instance *list = named(screen_of(widget), "theater_select_list", 0);
	short i;

	if (theater.chosen < 0 || theater.chosen >= theater.count)
		return campaign_fail();
	if (theater.confirm_delete != theater.chosen)
	{
		theater.confirm_delete = theater.chosen;
		theater.status_note[0] = 0;
		ui_play_audio_feedback_sound(SOUND_CURSOR);
		return TRUE;
	}
	if (!network_replay_delete(theater.names[theater.chosen]))
		return campaign_fail();
	theater.count = (short)network_replay_list(theater.names, THEATER_MAXIMUM);
	for (i = 0; i < theater.count; i++)
		network_replay_info(theater.names[i], &theater.infos[i]);
	theater.confirm_delete = NONE;
	theater.status_note[0] = 0;
	if (theater.chosen >= theater.count)
		theater.chosen = (short)MAX(0, theater.count - 1);
	if (list)
		focus_row(list, theater.count ? (short)(theater.chosen - theater.first) : NONE);
	ui_play_audio_feedback_sound(SOUND_FORWARD);
	return TRUE;
}

static boolean theater_watch(struct widget_instance *widget)
{
	struct widget_instance *row = theater_row(widget);
	short place = row ? theater_row_place(row) : theater.chosen;
	char why[128] = "";

	if (place < 0 || place >= theater.count)
		return campaign_fail();
	theater.chosen = place;
	if (!network_replay_watch(theater.names[place], why, sizeof(why)))
	{
		snprintf(theater.status_note, sizeof(theater.status_note), "%s",
			why[0] ? why : "Cannot play this film.");
		theater.shown[0] = 0;
		return campaign_fail();
	}
	ui_play_audio_feedback_sound(SOUND_FORWARD);
	return TRUE;
}

static boolean theater_record(void)
{
	boolean next = !config_boolean("network.record_replays");

	config_write("network.record_replays", next ? "true" : "false");
	theater.shown[0] = 0;
	ui_play_audio_feedback_sound(SOUND_FORWARD);
	return TRUE;
}

static boolean theater_export(void)
{
	char folder[512] = "";

	network_replay_folder(folder, sizeof(folder));
	if (!folder[0])
		return campaign_fail();
	platform_clipboard_set(folder);
	theater.confirm_delete = NONE;
	snprintf(theater.status_note, sizeof(theater.status_note), "Copied Replays Folder to Clipboard:\n%s", folder);
	theater.shown[0] = 0;
	ui_play_audio_feedback_sound(SOUND_FORWARD);
	return TRUE;
}

/* ---- the menu */

static short spv3_pending_mp_mode = 0;

/* "mp type set mode": the item's (by its name) */
static void multiplayer_mode_set(struct widget_instance *widget)
{
	char const *name = widget->name;

	/* (an instance's name is cut to 31 characters:
	"multiplayer_type_create_interne") */
	multiplayer.mode =
		(strstr(name, "create_inter") || (spv3_mode_active() && strstr(name, "coop_item"))) ?
			_multiplayer_mode_host_internet :
		strstr(name, "create_lan") ? _multiplayer_mode_host_lan :
		strstr(name, "create_local") ? _multiplayer_mode_host_local :
		strstr(name, "join_lan") ? _multiplayer_mode_lan :
		strstr(name, "join_direct") ? _multiplayer_mode_direct_link : _multiplayer_mode_server_browser;
	if (spv3_mode_active())
	{
		if (strstr(name, "create_lan"))
			spv3_pending_mp_mode = 2;
		else if (strstr(name, "create_inter"))
			spv3_pending_mp_mode = 0;
	}
}

/* player 1's profile for the controller's player in a network game */
static boolean multiplayer_player(short controller)
{
	struct player_profile profile;

	if (!campaign_profile(controller, &profile))
		return campaign_fail();
	return ui_widget_port_multiplayer_player(controller, player_ui_get_active_player_profile_index(0));
}

/* Create Game's ("join controller to mp game", first): player 1 in, and
the server made: an internet one (an invite, Discord), a LAN one, or a
LOCAL one, which no other machine joins (the bots': bots.c) */
static boolean multiplayer_host(struct widget_instance *widget, struct event_record *event, short controller,
	boolean *widget_deleted)
{
	multiplayer_mode_set(widget);
	if (!multiplayer_player(controller))
		return FALSE;
	p2p_set_hosting_allowed(multiplayer.mode == _multiplayer_mode_host_internet);
	/* (in the server browser, if PUBLIC: Server Setup's LISTING, which a
	new game starts with as network.host_public says) */
	multiplayer.game_private = !config_boolean("network.host_public");
	p2p_set_hosting_public(multiplayer.mode == _multiplayer_mode_host_internet && !multiplayer.game_private);
	multiplayer.cooperative_maximum_players_set = FALSE;
	if (multiplayer.mode == _multiplayer_mode_host_local)
		return ui_widget_port_host_local(widget, event, widget_deleted);
	return ui_widget_port_host(widget, event, widget_deleted);
}

static boolean spv3_coop_mp_open(struct widget_instance *widget, struct event_record *event, short controller,
	boolean *widget_deleted)
{
	spv3_pending_mp_mode = 1;
	return multiplayer_host(widget, event, controller, widget_deleted);
}

/* ---- the map list (the Map screen's): its chooser's SINGLEPLAYER levels,
MULTIPLAYER maps, CUSTOM SINGLEPLAYER or CUSTOM MULTIPLAYER maps (the map
lists', above). A level or Custom Edition campaign map chosen lists the
difficulties (B goes back to the map) and is hosted as a network co-op game,
which goes to Server Setup; a multiplayer map goes on to the gametypes.
Split screen hosts only multiplayer maps, its chooser kept to the
multiplayer kinds. */

enum
{
	MAP_STEP_MAPS,
	MAP_STEP_DIFFICULTIES,
};

static struct
{
	short kind, step;
	short spv3_filter; /* 0=campaign only, 1=firefight only, 2=both */
	/* hosting over the network, which co-op needs */
	boolean hosting;
	/* the multiplayer maps (ui_widget_port_multiplayer_maps): the Xbox's,
	then the Custom Edition ones */
	short map_count;
	short first, chosen;
	/* the level or Custom Edition campaign map (the kind's entry) whose
	difficulties are listed */
	short level;
	/* the custom folder open, or empty at the top; category_entry is that
	folder's row, focused on the way out */
	char category[CUSTOM_EDITION_MAP_CATEGORY_LENGTH];
	short category_entry;
} map_list;

#define SERVER_SETUP_NAME "pc\\main_menu\\multiplayer_type_select\\server_settings\\server_settings_screen"

static short map_step_count(void)
{
	if (map_list.step == MAP_STEP_DIFFICULTIES)
		return NUMBER_OF_GAME_DIFFICULTY_LEVELS + 1;
	return map_kind_count(map_list.kind, map_list.map_count, map_list.category);
}

/* opens a step at the entry given */
static void map_step_open(struct widget_instance *list, short step, short entry)
{
	short count;

	map_list.step = step;
	count = map_step_count();
	map_list.chosen = (short)PIN(entry, 0, MAX(count - 1, 0));
	map_list.first = map_kind_first(map_list.chosen, count);
	map_kind_focus(list, map_list.first, map_list.chosen);
}

static void map_level_text(short level, wchar_t *text)
{
	char const *cid = ui_theme_campaign_map_id(level);
	struct ui_theme_map_card_override const *mc = cid ? ui_theme_map_card_get(cid) : NULL;

	if (mc && mc->has_name && mc->display_name[0])
	{
		mc_utf8_to_wide(mc->display_name, text, ROW_TEXT_LENGTH, FALSE);
		return;
	}
	string_get("pc\\main_menu\\map_list", level, text);
}

static void map_difficulty_text(short difficulty, wchar_t *text)
{
	if (difficulty == NUMBER_OF_GAME_DIFFICULTY_LEVELS)
	{
		ustrncpy(text, L"FIREFIGHT (GAMETYPES)", ROW_TEXT_LENGTH - 1);
		text[ROW_TEXT_LENGTH - 1] = 0;
		return;
	}
	string_get("pc\\main_menu\\player_profiles_select\\difficulty_names", difficulty, text);
}

static void map_list_custom_text(short entry, wchar_t *text)
{
	map_browse_text(map_list.kind == MAP_KIND_CUSTOM_SINGLEPLAYER, map_list.category, entry, text);
}

static boolean map_list_custom(void)
{
	return map_list.kind == MAP_KIND_CUSTOM_SINGLEPLAYER || map_list.kind == MAP_KIND_CUSTOM_MULTIPLAYER;
}

/* choosing a folder lists its maps */
static void map_folder_open(struct widget_instance *list, short entry)
{
	boolean campaign = map_list.kind == MAP_KIND_CUSTOM_SINGLEPLAYER;
	char const *name = map_browse_folder_name(campaign, map_list.category, entry);

	map_list.category_entry = entry;
	ui_play_audio_feedback_sound(SOUND_FORWARD);
	csstrncpy(map_list.category, name, sizeof(map_list.category) - 1);
	map_list.category[sizeof(map_list.category) - 1] = 0;
	map_browse_forget();
	map_list.step = MAP_STEP_MAPS;
	map_list.chosen = 0;
	map_list.first = 0;
	map_kind_focus(list, 0, 0);
}

/* difficulties, then an open folder, back to the list they were chosen
from. FALSE when Back should leave the screen. */
static boolean map_folder_back(struct widget_instance *list)
{
	short entry;

	if (map_list.step == MAP_STEP_DIFFICULTIES)
	{
		map_step_open(list, MAP_STEP_MAPS, map_list.level);
		return TRUE;
	}
	if (!map_list.category[0] || !map_list_custom())
		return FALSE;
	entry = map_list.category_entry;
	map_list.category[0] = 0;
	map_browse_forget();
	map_step_open(list, MAP_STEP_MAPS, entry);

	return TRUE;
}

static short spv3_difficulty_row_to_engine(short row)
{
	switch (row)
	{
	case 0: return 1; /* Normal */
	case 1: return 2; /* Heroic */
	case 2: return 3; /* Legendary */
	case 3: return 0; /* Noble (uses Easy slot in SPV3) */
	default: return 1;
	}
}

static short spv3_difficulty_engine_to_row(short difficulty)
{
	switch (difficulty)
	{
	case 1: return 0; /* Normal */
	case 2: return 1; /* Heroic */
	case 3: return 2; /* Legendary */
	case 0: return 3; /* Noble */
	default: return 0;
	}
}

static void spv3_difficulty_text(short row, wchar_t *text)
{
	static wchar_t const * const names[4] = { L"Normal", L"Heroic", L"Legendary", L"Noble" };
	ustrncpy(text, names[PIN(row, 0, 3)], ROW_TEXT_LENGTH - 1);
	text[ROW_TEXT_LENGTH - 1] = 0;
}

static wchar_t const *spv3_engine_difficulty_label(short difficulty)
{
	static wchar_t const * const labels[4] = { L"Noble", L"Normal", L"Heroic", L"Legendary" };
	return labels[PIN(difficulty, 0, 3)];
}

static struct
{
	short first, chosen, step, level;
	boolean multiplayer_only;
	boolean campaign;
} mcc_host_list;

static struct mcc_map_browser mcc_host_browsers[2];

static void lobby_browser_reset_for_mode_switch(void);

static struct
{
	short first, chosen, step, level;
	boolean multiplayer_only;
	boolean campaign;
} yelo_host_list;

static struct yelo_map_browser yelo_host_browsers[2];

void spv3_menu_reset_for_mode_switch(void)
{
	csmemset(&map_list, 0, sizeof(map_list));
	csmemset(&mcc_host_list, 0, sizeof(mcc_host_list));
	csmemset(&yelo_solo_list, 0, sizeof(yelo_solo_list));
	csmemset(yelo_solo_browsers, 0, sizeof(yelo_solo_browsers));
	csmemset(&yelo_host_list, 0, sizeof(yelo_host_list));
	csmemset(yelo_host_browsers, 0, sizeof(yelo_host_browsers));
	spv3_list_kind_current = 0;
	multiplayer.mode = 0;
	multiplayer.game_count = 0;
	multiplayer.game_chosen = 0;
	multiplayer.lobby_first = 0;
	multiplayer.cooperative_maximum_players_set = FALSE;
	spv3_pending_mp_mode = 0;
	lobby_browser_reset_for_mode_switch();
	halo_menus_art_invalidate_themed();
}

static void mcc_host_map_text(short row, wchar_t *text)
{
	mcc_map_browser_text(&mcc_host_browsers[mcc_host_list.campaign], row, text);
	mcc_menu_text_row(text);
}

static void mcc_host_list_update(struct widget_instance *list)
{
	struct widget_instance *description = list->parameters.list.extended_description;
	struct mcc_map_browser *browser = &mcc_host_browsers[mcc_host_list.campaign];
	short count = mcc_host_list.step == MAP_STEP_DIFFICULTIES ? NUMBER_OF_GAME_DIFFICULTY_LEVELS :
		browser->count;
	short row = map_kind_rows_update(list, &mcc_host_list.first, count,
		mcc_host_list.step == MAP_STEP_DIFFICULTIES ? map_difficulty_text : mcc_host_map_text);

	if (row != NONE)
	{
		mcc_host_list.chosen = row;
		if (mcc_host_list.step != MAP_STEP_DIFFICULTIES)
			mcc_map_browser_select(browser, row);
	}
	if (mcc_host_list.step == MAP_STEP_DIFFICULTIES)
		mcc_map_description_show(description, mcc_host_list.level);
	else
		mcc_browser_description(description, browser);
	profile_name_show(description);
}

static boolean mcc_host_list_choose(struct widget_instance *list, boolean *widget_deleted)
{
	struct mcc_map_browser *browser = &mcc_host_browsers[mcc_host_list.campaign];
	short index = mcc_host_list.step == MAP_STEP_DIFFICULTIES ? mcc_host_list.level :
		mcc_map_browser_index(browser, mcc_host_list.chosen);
	char const *level_name = mcc_maps_level_name(index);

	if (mcc_host_list.step != MAP_STEP_DIFFICULTIES && mcc_map_browser_enter(browser, mcc_host_list.chosen))
	{
		mcc_browser_focus(list, browser, &mcc_host_list.first, &mcc_host_list.chosen);
		ui_play_audio_feedback_sound(SOUND_FORWARD);
		return FALSE;
	}
	if (!level_name)
		return campaign_fail();
	if (mcc_host_list.step == MAP_STEP_DIFFICULTIES)
	{
		if (!ui_widget_port_mcc_cooperative_level_choose(level_name, mcc_host_list.chosen))
			return campaign_fail();
		return ui_widget_port_open(list, SERVER_SETUP_NAME, widget_deleted);
	}
	if (!mcc_maps_campaign(index))
		return ui_widget_port_mcc_multiplayer_map_choose(level_name);
	if (mcc_host_list.multiplayer_only)
		return campaign_fail();
	mcc_map_browser_select(browser, mcc_host_list.chosen);
	mcc_host_list.level = index;
	mcc_host_list.step = MAP_STEP_DIFFICULTIES;
	mcc_host_list.chosen = (short)PIN(main_get_difficulty(), 0, NUMBER_OF_GAME_DIFFICULTY_LEVELS - 1);
	mcc_host_list.first = 0;
	map_kind_focus(list, 0, mcc_host_list.chosen);
	ui_play_audio_feedback_sound(SOUND_FORWARD);
	return FALSE;
}

static void yelo_host_map_text(short row, wchar_t *text)
{
	yelo_map_browser_text(&yelo_host_browsers[yelo_host_list.campaign], row, text);
}

static void yelo_host_list_update(struct widget_instance *list)
{
	struct widget_instance *description = list->parameters.list.extended_description;
	struct yelo_map_browser *browser = &yelo_host_browsers[yelo_host_list.campaign];
	short count = yelo_host_list.step == MAP_STEP_DIFFICULTIES ? NUMBER_OF_GAME_DIFFICULTY_LEVELS :
		browser->count;
	short row = map_kind_rows_update(list, &yelo_host_list.first, count,
		yelo_host_list.step == MAP_STEP_DIFFICULTIES ? map_difficulty_text : yelo_host_map_text);

	if (row != NONE)
	{
		yelo_host_list.chosen = row;
		if (yelo_host_list.step != MAP_STEP_DIFFICULTIES)
			yelo_map_browser_select(browser, row);
	}
	if (yelo_host_list.step == MAP_STEP_DIFFICULTIES)
		map_description_show(description, NONE, (short)(YELO_MAPS_FIRST_DISPLAY_INDEX + yelo_host_list.level));
	else
		yelo_browser_description(description, browser);
	profile_name_show(description);
}

static boolean yelo_host_list_choose(struct widget_instance *list, boolean *widget_deleted)
{
	struct yelo_map_browser *browser = &yelo_host_browsers[yelo_host_list.campaign];
	short index = yelo_host_list.step == MAP_STEP_DIFFICULTIES ? yelo_host_list.level :
		yelo_map_browser_index(browser, yelo_host_list.chosen);
	char const *level_name = yelo_maps_level_name(index);

	if (yelo_host_list.step != MAP_STEP_DIFFICULTIES && yelo_map_browser_enter(browser, yelo_host_list.chosen))
	{
		yelo_browser_focus(list, browser, &yelo_host_list.first, &yelo_host_list.chosen);
		ui_play_audio_feedback_sound(SOUND_FORWARD);
		return FALSE;
	}
	if (!level_name)
		return campaign_fail();
	if (yelo_host_list.step == MAP_STEP_DIFFICULTIES)
	{
		if (!ui_widget_port_yelo_cooperative_level_choose(level_name, yelo_host_list.chosen))
			return campaign_fail();
		return ui_widget_port_open(list, SERVER_SETUP_NAME, widget_deleted);
	}
	if (!yelo_maps_campaign(index))
		return ui_widget_port_yelo_multiplayer_map_choose(level_name);
	if (yelo_host_list.multiplayer_only)
		return campaign_fail();
	yelo_map_browser_select(browser, yelo_host_list.chosen);
	yelo_host_list.level = index;
	yelo_host_list.step = MAP_STEP_DIFFICULTIES;
	yelo_host_list.chosen = (short)PIN(main_get_difficulty(), 0, NUMBER_OF_GAME_DIFFICULTY_LEVELS - 1);
	yelo_host_list.first = 0;
	map_kind_focus(list, 0, yelo_host_list.chosen);
	ui_play_audio_feedback_sound(SOUND_FORWARD);
	return FALSE;
}

/* "mp level list initialize": on the multiplayer map used last */
static boolean map_list_initialize(struct widget_instance *list)
{
	char const *const *names;
	short last_used = 0;
	short mcc_kind = map_list.kind;

	map_list.hosting = global_network_game_server_get() != NULL && !network_game_is_splitscreen_local();
	if (spv3_mode_active())
	{
		short pending = spv3_pending_mp_mode;
		struct widget_instance *kind_row = named(list, "list_item_0_map_kind", 0);

		spv3_maps_scan();
		map_list.spv3_filter = (pending >= 0 && pending <= 2) ? pending : 0;
		map_list.kind = (map_list.spv3_filter == 1) ? 1 : 0;
		map_list.step = MAP_STEP_MAPS;
		map_kind_set(list, map_list.kind);
		map_step_open(list, MAP_STEP_MAPS, 0);
		if (kind_row)
			kind_row->visible = (map_list.spv3_filter == 2);
		if (map_list.spv3_filter != 2 && focused_row(list) == 0)
			focus_row(list, 1);
		spv3_pending_mp_mode = 0;
		return TRUE;
	}
	mcc_maps_rescan();
	csmemset(&mcc_host_list, 0, sizeof(mcc_host_list));
	mcc_host_list.multiplayer_only = !map_list.hosting;
	yelo_maps_rescan();
	csmemset(&yelo_host_list, 0, sizeof(yelo_host_list));
	yelo_host_list.multiplayer_only = !map_list.hosting;
	/* (the maps folders looked for again as the list opens) */
	custom_edition_maps_look_again();
	map_browse_forget();
	map_list.map_count = ui_widget_port_multiplayer_maps(&names, &last_used);
	/* (a Custom Edition map's kind, when it was one) */
	map_list.kind = MAP_KIND_MULTIPLAYER;
	map_list.category[0] = 0;
	map_list.category_entry = 0;
	map_list.step = MAP_STEP_MAPS;
	if (last_used >= xbox_multiplayer_map_count(map_list.map_count))
	{
		char const *category;
		short flat;

		map_list.kind = MAP_KIND_CUSTOM_MULTIPLAYER;
		flat = (short)(last_used - xbox_multiplayer_map_count(map_list.map_count));
		category = custom_edition_maps_category(FALSE, flat);
		last_used = flat;
		if (category && category[0])
		{
			short folder_row = map_browse_find_folder(FALSE, category);
			short view;

			csstrncpy(map_list.category, category, sizeof(map_list.category) - 1);
			map_list.category[sizeof(map_list.category) - 1] = 0;
			map_list.category_entry = folder_row == NONE ? 0 : folder_row;
			view = map_browse_find(FALSE, map_list.category, flat);
			last_used = view == NONE ? 0 : view;
		}
	}
	map_kind_set(list, map_list.kind);
	map_step_open(list, MAP_STEP_MAPS, last_used);
	if (map_kind_mcc(mcc_kind) && ((!g_forge_session_enabled && map_list.hosting) || mcc_kind == MAP_KIND_MCC_MULTIPLAYER))
	{
		map_list.kind = mcc_kind;
		mcc_host_list.campaign = !g_forge_session_enabled && (mcc_kind == MAP_KIND_MCC_SINGLEPLAYER);
		mcc_map_browser_open(&mcc_host_browsers[mcc_host_list.campaign], mcc_host_list.campaign);
		map_kind_set(list, mcc_kind);
		mcc_browser_focus(list, &mcc_host_browsers[mcc_host_list.campaign],
			&mcc_host_list.first, &mcc_host_list.chosen);
	}
	else if (map_kind_yelo(mcc_kind) && ((!g_forge_session_enabled && map_list.hosting) || mcc_kind == MAP_KIND_YELO_MULTIPLAYER))
	{
		map_list.kind = mcc_kind;
		yelo_host_list.campaign = !g_forge_session_enabled && (mcc_kind == MAP_KIND_YELO_SINGLEPLAYER);
		yelo_map_browser_open(&yelo_host_browsers[yelo_host_list.campaign], yelo_host_list.campaign);
		map_kind_set(list, mcc_kind);
		yelo_browser_focus(list, &yelo_host_browsers[yelo_host_list.campaign],
			&yelo_host_list.first, &yelo_host_list.chosen);
	}
	return TRUE;
}

/* the menus' names for the stock maps, in the order of ui.map's mp_map_list
(0 to 18): the Xbox's 13, then Halo PC's six */
static wchar_t const *const stock_map_names[19] =
{
	L"Battle Creek", L"Sidewinder", L"Damnation", L"Rat Race", L"Prisoner", L"Hang 'Em High",
	L"Chill Out", L"Derelict", L"Boarding Action", L"Blood Gulch", L"Wizard", L"Chiron TL34",
	L"Longest", L"Ice Fields", L"Death Island", L"Danger Canyon", L"Infinity", L"Timberland",
	L"Gephyrophobia"
};

static short ce_menu_stock_map(short entry)
{
	static char const *const leaves[] =
	{
		"beavercreek", "sidewinder", "damnation", "ratrace", "prisoner", "hangemhigh",
		"chillout", "carousel", "boardingaction", "bloodgulch", "wizard", "putput",
		"longest", "icefields", "deathisland", "dangercanyon", "infinity", "timberland",
		"gephyrophobia"
	};
	char const *const *names;
	char const *leaf;
	short count = ui_widget_port_multiplayer_maps(&names, NULL);
	short index;

	if (entry < 0 || entry >= count)
		return NONE;
	leaf = strrchr(names[entry], '\\');
	leaf = leaf ? leaf + 1 : names[entry];
	for (index = 0; index < NUMBEROF(leaves); index++)
	{
		if (!_stricmp(leaf, leaves[index]))
			return index;
	}
	return NONE;
}

/* port: a map's own screen has no port string list: the names the
multiplayer maps list gives (the leaf of the level path) */
static void map_screen_row_text(short entry, wchar_t *text)
{
	char const *const *names;
	short last_used;
	short count = ui_widget_port_multiplayer_maps(&names, &last_used);
	char const *name;
	char const *leaf;
	short index;
	short stock = ce_menu_stock_map(entry);

	text[0] = 0;
	if (entry < 0 || entry >= count)
		return;
	if (stock != NONE)
	{
		multiplayer_map_text(stock, text);
		return;
	}
	name = names[entry];
	{
		char cid[64];
		struct ui_theme_map_card_override const *mc;
		ui_theme_canonical_map_id(name, cid, sizeof(cid));
		mc = ui_theme_map_card_get(cid);
		if (mc && mc->has_name && mc->display_name[0])
		{
			mc_utf8_to_wide(mc->display_name, text, ROW_TEXT_LENGTH, FALSE);
			return;
		}
	}
	leaf = strrchr(name, '\\');
	leaf = leaf ? leaf + 1 : name;
	for (index = 0; leaf[index] && index < ROW_TEXT_LENGTH - 1; index++)
		text[index] = (wchar_t)(unsigned char)leaf[index];
	text[index] = 0;
}

/* port: the row clicked on a map's own New Game screen (not just hovered) */
static void map_list_update(struct widget_instance *list)
{
	struct widget_instance *description = list->parameters.list.extended_description;
	short kind, count, entry, shown;
	short display = NONE;
	boolean own_screen;
	boolean custom;

	if (spv3_mode_active())
	{
		struct widget_instance *kind_row = named(list, "list_item_0_map_kind", 0);
		struct widget_instance *spinner = named(list, "list_item_0_map_kind_spinner", 0);
		boolean locked = (map_list.spv3_filter != 2);

		if (locked)
		{
			if (kind_row)
				kind_row->visible = FALSE;
			if (focused_row(list) == 0)
				focus_row(list, 1);
			kind = map_list.spv3_filter;
		}
		else
		{
			if (kind_row)
				kind_row->visible = TRUE;
			kind = spinner ? (short)(spinner->parameters.list.selected_index & 1) : (short)(map_list.kind & 1);
		}
		if (kind != map_list.kind)
		{
			map_list.kind = kind;
			map_list.step = MAP_STEP_MAPS;
			map_list.first = map_list.chosen = 0;
		}
		spv3_list_kind_current = kind;
		count = map_step_count();
		entry = map_kind_rows_update(list, &map_list.first, count,
			map_list.step == MAP_STEP_DIFFICULTIES ? spv3_difficulty_text : spv3_current_map_text);
		if (entry != NONE)
			map_list.chosen = entry;
		visible_set(named(description, "mp_map_right_item", 0), map_list.chosen < count);
		shown = map_list.step == MAP_STEP_DIFFICULTIES ? map_list.level : map_list.chosen;
		if (map_list.step == MAP_STEP_DIFFICULTIES)
		{
			map_description_show(description, NONE,
				(short)(SPV3_DIFFICULTY_DISPLAY_BASE + PIN(map_list.chosen, 0, 3)));
		}
		else
		{
			map_description_show(description, NONE,
				map_list.chosen < count ? map_kind_display_index(kind, shown) : NONE);
		}
		profile_name_show(description);
		return;
	}
	kind = pc_menu_map_selection_active(screen_of(list)) ? map_list.kind : map_kind_shown(list, !g_forge_session_enabled, map_list.kind);
	if (g_forge_session_enabled && map_kind_singleplayer(kind))
		kind = (short)(kind | 1);
	own_screen = custom_edition_menu_widget(list) && !strcmp(list->name, "select_screen_list_template");

	if (own_screen)
	{
		/* port: a map's own screen has no chooser, so its kind never changes */
		kind = map_list.kind;
	}
	custom = kind == MAP_KIND_CUSTOM_SINGLEPLAYER || kind == MAP_KIND_CUSTOM_MULTIPLAYER;
	if (kind != map_list.kind)
	{
		if (map_kind_mcc(kind))
		{
			boolean chooser = focused_row(list) == 0;

			csmemset(&mcc_host_list, 0, sizeof(mcc_host_list));
			mcc_host_list.multiplayer_only = !map_list.hosting;
			mcc_host_list.campaign = kind == MAP_KIND_MCC_SINGLEPLAYER;
			mcc_map_browser_open(&mcc_host_browsers[mcc_host_list.campaign], mcc_host_list.campaign);
			mcc_browser_focus(list, &mcc_host_browsers[mcc_host_list.campaign],
				&mcc_host_list.first, &mcc_host_list.chosen);
			if (chooser)
				focus_row(list, 0);
		}
		else if (map_kind_yelo(kind))
		{
			boolean chooser = focused_row(list) == 0;

			csmemset(&yelo_host_list, 0, sizeof(yelo_host_list));
			yelo_host_list.multiplayer_only = !map_list.hosting;
			yelo_host_list.campaign = kind == MAP_KIND_YELO_SINGLEPLAYER;
			yelo_map_browser_open(&yelo_host_browsers[yelo_host_list.campaign], yelo_host_list.campaign);
			yelo_browser_focus(list, &yelo_host_browsers[yelo_host_list.campaign],
				&yelo_host_list.first, &yelo_host_list.chosen);
			if (chooser)
				focus_row(list, 0);
		}
		map_list.kind = kind;
		map_list.step = MAP_STEP_MAPS;
		map_list.category[0] = 0;
		map_list.first = map_list.chosen = 0;
	}
	if (map_kind_mcc(kind))
	{
		mcc_host_list_update(list);
		return;
	}
	if (map_kind_yelo(kind))
	{
		yelo_host_list_update(list);
		return;
	}
	count = map_step_count();
	if (own_screen)
	{
		char const *const *screen_names;
		short screen_last_used;

		count = ui_widget_port_multiplayer_maps(&screen_names, &screen_last_used);
		entry = map_kind_rows_update(list, &map_list.first, count, map_screen_row_text);
	}
	else
	entry = map_kind_rows_update(list, &map_list.first, count, map_list.step == MAP_STEP_DIFFICULTIES ?
		map_difficulty_text : kind == MAP_KIND_SINGLEPLAYER ? map_level_text :
		kind == MAP_KIND_MULTIPLAYER ? multiplayer_map_text : map_list_custom_text);
	if (entry != NONE)
		map_list.chosen = entry;
	if (own_screen)
	{
		visible_set(named(description, "mp_map_right_item", 0), map_list.chosen < count);
		/* port: entries 0 to 18 are the stock maps, in the strings' order; any other map is "Unknown Level" (19) */
		map_description_show(description, NONE, ce_menu_stock_map(map_list.chosen) != NONE ?
			ce_menu_stock_map(map_list.chosen) : 19);
		profile_name_show(description);
		return;
	}
	/* (the map whose difficulties are listed, else the one chosen) */
	shown = map_list.step == MAP_STEP_DIFFICULTIES ? map_list.level : map_list.chosen;
	if (kind == MAP_KIND_SINGLEPLAYER)
	{
		visible_set(named(description, "mp_map_right_item", 0), map_list.chosen < count);
		map_description_show(description, shown, NONE);
		level_description(description, "replay_level", shown, FALSE, NULL, NONE);
	}
	else
	{
		if (custom)
		{
			short flat = map_browse_flat(kind == MAP_KIND_CUSTOM_SINGLEPLAYER, map_list.category, shown);

			if (flat != NONE && (map_list.step == MAP_STEP_DIFFICULTIES || map_list.chosen < count))
				display = custom_edition_maps_display_index_of(kind == MAP_KIND_CUSTOM_SINGLEPLAYER, flat);
		}
		else if (map_list.step == MAP_STEP_DIFFICULTIES || map_list.chosen < count)
		{
			display = map_kind_display_index(kind, shown);
		}
		visible_set(named(description, "mp_map_right_item", 0), display != NONE);
		map_description_show(description, NONE, display);
	}
	profile_name_show(description);
}

/* "mp level select" (the list's OK): the map chosen, or a level's
difficulties, or the level at the difficulty chosen. FALSE stays on the Map
screen (the gametypes open on TRUE). */
static boolean map_list_choose(struct widget_instance *list, boolean *widget_deleted)
{
	short chosen;
	boolean custom_campaign;
	short flat = NONE;

	map_list_update(list);
	chosen = map_list.chosen;
	custom_campaign = map_list.kind == MAP_KIND_CUSTOM_SINGLEPLAYER;

	if (spv3_mode_active())
	{
		if (chosen >= map_step_count())
			return campaign_fail();
		if (map_list.step == MAP_STEP_DIFFICULTIES)
		{
			char const *map_name = custom_map_level_name(map_list.kind, map_list.level);
			short difficulty = spv3_difficulty_row_to_engine(chosen);

			if (!ui_widget_port_cooperative_level_choose(map_name, difficulty))
				return campaign_fail();
			return ui_widget_port_open(list, SERVER_SETUP_NAME, widget_deleted);
		}
		ui_play_audio_feedback_sound(SOUND_FORWARD);
		map_list.level = chosen;
		map_step_open(list, MAP_STEP_DIFFICULTIES, spv3_difficulty_engine_to_row(main_get_difficulty()));
		return FALSE;
	}
	if (map_kind_mcc(map_list.kind))
		return mcc_host_list_choose(list, widget_deleted);
	if (map_kind_yelo(map_list.kind))
		return yelo_host_list_choose(list, widget_deleted);

	if (chosen >= map_step_count())
		return campaign_fail();
	if (map_list.step == MAP_STEP_MAPS && map_list_custom() &&
		map_browse_folder(custom_campaign, map_list.category, chosen))
	{
		map_folder_open(list, chosen);
		return FALSE;
	}
	if (map_list_custom())
		flat = map_browse_flat(custom_campaign, map_list.category,
			map_list.step == MAP_STEP_DIFFICULTIES ? map_list.level : chosen);
	if (map_list.step == MAP_STEP_DIFFICULTIES)
	{
		char const *map_name = map_list.kind == MAP_KIND_SINGLEPLAYER ? main_get_solo_level_name(map_list.level) :
			custom_map_level_name(map_list.kind, flat);

		if (chosen == NUMBER_OF_GAME_DIFFICULTY_LEVELS)
		{
			if (!ui_widget_port_campaign_map_for_gametype_choose(map_name))
				return campaign_fail();
			return TRUE;
		}
		/* the co-op game set up, then Server Setup in the gametypes' place */
		if (!ui_widget_port_cooperative_level_choose(map_name, chosen))
			return campaign_fail();
		return ui_widget_port_open(list, SERVER_SETUP_NAME, widget_deleted);
	}
	/* (a multiplayer map: the Xbox's, then the Custom Edition ones, in the
	multiplayer maps) */
	if (map_list.kind == MAP_KIND_MULTIPLAYER)
		return ui_widget_port_multiplayer_map_choose(chosen);
	if (map_list.kind == MAP_KIND_CUSTOM_MULTIPLAYER)
		return ui_widget_port_multiplayer_map_choose((short)(xbox_multiplayer_map_count(map_list.map_count) + flat));
	if (!map_list.hosting || multiplayer.firefight_mode)
	{
		char const *map_name = map_list.kind == MAP_KIND_SINGLEPLAYER ? main_get_solo_level_name(chosen) :
			custom_map_level_name(map_list.kind, flat);

		if (!ui_widget_port_campaign_map_for_gametype_choose(map_name))
			return campaign_fail();
		return TRUE;
	}
	ui_play_audio_feedback_sound(SOUND_FORWARD);
	map_list.level = chosen;
	map_step_open(list, MAP_STEP_DIFFICULTIES, (short)PIN(main_get_difficulty(), 0, NUMBER_OF_GAME_DIFFICULTY_LEVELS - 1));
	return FALSE;
}

/* "port map list back" (B on the list): from the difficulties back to the
level, from a folder back to the folders, else out of the Map screen */
static boolean map_list_back(struct widget_instance *list, boolean *widget_deleted)
{
	if (map_kind_mcc(map_list.kind) && mcc_host_list.step == MAP_STEP_DIFFICULTIES)
	{
		mcc_host_list.step = MAP_STEP_MAPS;
		mcc_browser_focus(list, &mcc_host_browsers[mcc_host_list.campaign],
			&mcc_host_list.first, &mcc_host_list.chosen);
		ui_play_audio_feedback_sound(SOUND_BACK);
		return TRUE;
	}
	if (map_kind_mcc(map_list.kind) && mcc_map_browser_back(&mcc_host_browsers[mcc_host_list.campaign]))
	{
		mcc_browser_focus(list, &mcc_host_browsers[mcc_host_list.campaign],
			&mcc_host_list.first, &mcc_host_list.chosen);
		ui_play_audio_feedback_sound(SOUND_BACK);
		return TRUE;
	}
	if (map_kind_yelo(map_list.kind) && yelo_host_list.step == MAP_STEP_DIFFICULTIES)
	{
		yelo_host_list.step = MAP_STEP_MAPS;
		yelo_browser_focus(list, &yelo_host_browsers[yelo_host_list.campaign],
			&yelo_host_list.first, &yelo_host_list.chosen);
		ui_play_audio_feedback_sound(SOUND_BACK);
		return TRUE;
	}
	if (map_kind_yelo(map_list.kind) && yelo_map_browser_back(&yelo_host_browsers[yelo_host_list.campaign]))
	{
		yelo_browser_focus(list, &yelo_host_browsers[yelo_host_list.campaign],
			&yelo_host_list.first, &yelo_host_list.chosen);
		ui_play_audio_feedback_sound(SOUND_BACK);
		return TRUE;
	}
	ui_play_audio_feedback_sound(SOUND_BACK);
	if (map_folder_back(list))
		return TRUE;
	ui_widget_port_go_back(list);
	*widget_deleted = TRUE;
	return TRUE;
}

unsigned char menu_port_back(void *screen)
{
	struct widget_instance *widget = screen;
	struct widget_instance *list = named(widget, "mp_map_select_list_2", 0);
	struct widget_instance *solo_list = named(widget, "solo_level_select_list", 0);
	struct widget_instance *prof_list = named(widget, "profile_manager_select_list_2", 0);

	if (text_field_editing(NULL))
	{
		text_field_end(FALSE);
		ui_play_audio_feedback_sound(SOUND_BACK);
		return 1;
	}
	if (faber_social_handle_back())
	{
		ui_play_audio_feedback_sound(SOUND_BACK);
		return 1;
	}
	if (list && map_kind_mcc(map_list.kind))
	{
		if (mcc_host_list.step == MAP_STEP_DIFFICULTIES)
		{
			mcc_host_list.step = MAP_STEP_MAPS;
			mcc_browser_focus(list, &mcc_host_browsers[mcc_host_list.campaign],
				&mcc_host_list.first, &mcc_host_list.chosen);
			ui_play_audio_feedback_sound(SOUND_BACK);
			return 1;
		}
		if (mcc_map_browser_back(&mcc_host_browsers[mcc_host_list.campaign]))
		{
			mcc_browser_focus(list, &mcc_host_browsers[mcc_host_list.campaign],
				&mcc_host_list.first, &mcc_host_list.chosen);
			ui_play_audio_feedback_sound(SOUND_BACK);
			return 1;
		}
	}
	if (list && map_folder_back(list))
	{
		ui_play_audio_feedback_sound(SOUND_BACK);
		return 1;
	}
	if (solo_list && map_kind_mcc(level_list.kind) &&
		mcc_map_browser_back(&mcc_solo_browsers[mcc_solo_list.campaign]))
	{
		mcc_browser_focus(solo_list, &mcc_solo_browsers[mcc_solo_list.campaign],
			&mcc_solo_list.first, &mcc_solo_list.chosen);
		ui_play_audio_feedback_sound(SOUND_BACK);
		return 1;
	}
	if (solo_list && level_folder_back(solo_list))
	{
		ui_play_audio_feedback_sound(SOUND_BACK);
		return 1;
	}
	if (prof_list && profile_list.step != PROFILE_STEP_SELECT)
	{
		if (text_field_editing(NULL))
		{
			text_field_end(FALSE);
			ui_play_audio_feedback_sound(SOUND_BACK);
			return 1;
		}
		if (profile_list.step == PROFILE_STEP_NAMEPLATE)
		{
			profile_list.emblem.nameplate = profile_list.emblem_saved.nameplate;
			profile_list.step = PROFILE_STEP_EMBLEM;
			profile_list.emblem_row = 6;
			focus_row(prof_list, 6);
			ui_play_audio_feedback_sound(SOUND_BACK);
			return 1;
		}
		if (profile_list.step == PROFILE_STEP_EMBLEM_GRID)
		{
			profile_list.emblem.foreground = profile_list.emblem_saved.foreground;
			profile_list.step = PROFILE_STEP_EMBLEM;
			profile_list.emblem_row = 0;
			focus_row(prof_list, 0);
			ui_play_audio_feedback_sound(SOUND_BACK);
			return 1;
		}
		if (profile_list.step == PROFILE_STEP_EMBLEM)
		{
			profile_list.emblem = profile_list.emblem_saved;
			if (profile_list.chosen >= 0 && profile_list.chosen < profile_list.count)
				firefight_stats_set_emblem(profile_list.indices[profile_list.chosen], &profile_list.emblem_saved);
			profile_list.step = PROFILE_STEP_EDIT_MENU;
			profile_list.edit_row = 1;
			focus_row(prof_list, 1);
			ui_play_audio_feedback_sound(SOUND_BACK);
			return 1;
		}
		if (profile_list.step == PROFILE_STEP_ARMOR)
		{
			profile_list.armor = profile_list.armor_saved;
			profile_list.step = PROFILE_STEP_EDIT_MENU;
			profile_list.edit_row = 3;
			focus_row(prof_list, 3);
			ui_play_audio_feedback_sound(SOUND_BACK);
			return 1;
		}
		if (profile_list.step == PROFILE_STEP_COLOR)
		{
			profile_list.step = PROFILE_STEP_EDIT_MENU;
			profile_list.edit_row = 2;
			focus_row(prof_list, 2);
			ui_play_audio_feedback_sound(SOUND_BACK);
			return 1;
		}
		if (profile_list.step == PROFILE_STEP_EDIT_MENU)
		{
			profile_list.step = PROFILE_STEP_SELECT;
			focus_row(prof_list, (short)(profile_list.chosen - profile_list.first));
			ui_play_audio_feedback_sound(SOUND_BACK);
			return 1;
		}
	}
	return 0;
}

void pc_menus_shell_loaded(void)
{
}

static struct
{
	char map_name[256];
	short controller;
	short difficulty;
} campaign_pending;

static struct skull_set skulls_menu_set;
static long skulls_menu_back_tag = NONE;
static struct
{
	short tab;       /* 0=ALL (40), 1=LEGENDARY (10), 2=ELITE (9), 3=FIREFIGHT (10), 4=MILESTONES (11) */
	short cursor;    /* index in filtered array */
	short scroll;    /* top visible row (4 columns x 4 rows) */
	short focus_bar; /* -1=grid, 0=TOGGLE ALL, 1=CLEAR ALL, 2=OK, 3=BACK */
	boolean prev_q;
	boolean prev_e;
} skulls_ui;
static struct
{
	boolean asked;
	boolean open;
} skulls_setup;
static boolean campaign_screens_for_server;
static boolean campaign_bots_screen_active = FALSE;

static boolean skulls_open(struct widget_instance *widget, boolean *widget_deleted);
static boolean campaign_bots_open(struct widget_instance *widget, boolean *widget_deleted);
static short campaign_level_of(char const *map_name);

extern boolean ui_widget_port_error_showing(void);
extern struct widget_instance *ui_widget_port_active_screen(void);
extern char *tag_get_name(long tag_index);

static boolean setting_show_saved(struct widget_instance *spinner, struct pc_menu_setting *setting)
{
	(void)setting;
	setting_load(spinner);
	return TRUE;
}

static boolean randomizer_spinner_is(struct widget_instance *list, char const *spinner, char const *value)
{
	struct widget_instance *widget = named(list, spinner, 0);
	struct pc_menu_setting *setting = widget ? pc_menu_setting_get(widget->definition_tag_index) : NULL;
	short index = widget ? widget->parameters.list.selected_index : NONE;

	return setting && index >= 0 && index < setting->value_count && !strcmp(setting->values[index], value);
}

static short skulls_ui_collect(short tab, short out_skulls[NUMBER_OF_SKULLS])
{
	short n = 0;
	int skull;

	for (skull = 0; skull < NUMBER_OF_SKULLS; skull++)
	{
		struct skull_unlock_info info;

		if (tab == 0)
		{
			out_skulls[n++] = (short)skull;
			continue;
		}
		skulls_get_unlock_info(skull, &info);
		if ((tab == 1 && info.category == _skull_cat_legendary_map) ||
			(tab == 2 && info.category == _skull_cat_super_elite) ||
			(tab == 3 && info.category == _skull_cat_firefight_set) ||
			(tab == 4 && (info.category == _skull_cat_starter || info.category == _skull_cat_milestone)))
		{
			out_skulls[n++] = (short)skull;
		}
	}
	return n;
}

static void skulls_ui_ensure_scroll(short count)
{
	short total_rows = (short)((count + 3) / 4);
	short max_scroll = (short)MAX(0, total_rows - 4);
	short cur_row;

	skulls_ui.cursor = (short)PIN(skulls_ui.cursor, 0, MAX(0, count - 1));
	cur_row = (short)(skulls_ui.cursor / 4);
	if (cur_row < skulls_ui.scroll)
		skulls_ui.scroll = cur_row;
	else if (cur_row >= skulls_ui.scroll + 4)
		skulls_ui.scroll = (short)(cur_row - 3);
	skulls_ui.scroll = (short)PIN(skulls_ui.scroll, 0, max_scroll);
}

static boolean skulls_open_over(long back_tag, boolean *widget_deleted)
{
	char const *screen = "pc\\main_menu\\difficulty_select\\skulls\\skulls_screen";

	skulls_evaluate_deterministic_unlocks(FALSE);
	skulls_menu_back_tag = back_tag;
	skulls_setup.open = FALSE;
	skulls_ui.tab = 0;
	skulls_ui.cursor = 0;
	skulls_ui.scroll = 0;
	skulls_ui.focus_bar = -1;
	skulls_ui.prev_q = TRUE;
	skulls_ui.prev_e = TRUE;
	skulls_menu_set = skull_set_intersection(skulls_set_from_text(config_string("game.skulls_active")),
		skulls_unlocked_set());
	if (!ui_widget_load_by_name_or_tag(screen, NONE, NULL, NONE, back_tag, NONE, NONE))
		return FALSE;
	*widget_deleted = TRUE;
	return TRUE;
}

static boolean skulls_open(struct widget_instance *widget, boolean *widget_deleted)
{
	return skulls_open_over(screen_of(widget)->definition_tag_index, widget_deleted);
}

static boolean campaign_bots_open(struct widget_instance *widget, boolean *widget_deleted)
{
	char const *screen = "pc\\main_menu\\multiplayer_type_select\\server_settings\\bots_options\\bots_options_screen";
	long back_tag = screen_of(widget)->definition_tag_index;

	campaign_bots_screen_active = TRUE;
	if (!ui_widget_load_by_name_or_tag(screen, NONE, NULL, NONE, back_tag, NONE, NONE))
	{
		campaign_bots_screen_active = FALSE;
		return FALSE;
	}
	*widget_deleted = TRUE;
	return TRUE;
}

static boolean skulls_unlock_choose(struct widget_instance *widget, boolean play, boolean instant,
	boolean lose_on_death, boolean *widget_deleted)
{
	if (!config_write("game.skulls_unlock_mode", "play") ||
		!config_write("game.skulls_all_unlocked", play ? "false" : "true") ||
		!config_write("game.skulls_instant_unlock", instant ? "true" : "false") ||
		!config_write("game.skulls_lose_on_death", lose_on_death ? "true" : "false"))
	{
		platform_log("skulls: could not write game.skulls_unlock_mode");
	}
	ui_play_audio_feedback_sound(SOUND_FORWARD);
	if (skulls_setup.open)
	{
		skulls_setup.open = FALSE;
		ui_widget_port_go_back(widget);
		*widget_deleted = TRUE;
		return TRUE;
	}
	return skulls_open_over(skulls_menu_back_tag, widget_deleted);
}

static boolean skulls_question_open(char const *screen, boolean forward, boolean *widget_deleted)
{
	(void)screen;
	(void)forward;
	return skulls_open_over(skulls_menu_back_tag, widget_deleted);
}

static boolean skull_disables_achievements(int skull)
{
	return skull == _skull_bandanna || skull == _skull_scarab || skull == _skull_envy;
}

static boolean skulls_start(struct widget_instance *widget, boolean *widget_deleted);

static boolean skull_toggle(struct widget_instance *widget, boolean *widget_deleted)
{
	short list_skulls[NUMBER_OF_SKULLS];
	short cnt;
	int skull;
	struct skull_set unlocked = skulls_unlocked_set();

	if (skulls_ui.focus_bar == 0)
	{
		struct skull_set on = skull_set_intersection(skulls_menu_set, unlocked);
		skulls_menu_set = skull_set_is_empty(&on) ? unlocked : skull_set_none();
		ui_play_audio_feedback_sound(skull_set_is_empty(&on) ? SOUND_FORWARD : SOUND_BACK);
		return TRUE;
	}
	if (skulls_ui.focus_bar == 1)
	{
		skulls_menu_set = skull_set_none();
		ui_play_audio_feedback_sound(SOUND_BACK);
		return TRUE;
	}
	if (skulls_ui.focus_bar == 2)
		return skulls_start(widget, widget_deleted);
	if (skulls_ui.focus_bar == 3)
	{
		ui_widget_port_go_back(widget);
		*widget_deleted = TRUE;
		ui_play_audio_feedback_sound(SOUND_BACK);
		return TRUE;
	}

	cnt = skulls_ui_collect(skulls_ui.tab, list_skulls);
	if (cnt <= 0)
		return FALSE;
	skull = list_skulls[PIN(skulls_ui.cursor, 0, cnt - 1)];
	if (!skull_set_has(&unlocked, skull))
	{
		ui_play_audio_feedback_sound(SOUND_ERROR);
		return TRUE;
	}
	if (skull_set_has(&skulls_menu_set, skull))
		skulls_menu_set = skull_set_difference(skulls_menu_set, skull_set_of(skull));
	else
	{
		skull_set_add(&skulls_menu_set, skull);
		if (skull_disables_achievements(skull))
		{
			display_error_text_deferred(
				L"\rActivating this skull will\rdisable achievements.",
				0);
		}
	}
	ui_play_audio_feedback_sound(skull_set_has(&skulls_menu_set, skull) ? SOUND_FORWARD : SOUND_BACK);
	return TRUE;
}

#define SKULL_COLUMNS 4
#define SKULL_BUTTONS 3

void ui_widget_port_give_focus(struct widget_instance *widget);

static boolean skulls_move(struct widget_instance *widget, short across, short down)
{
	short list_skulls[NUMBER_OF_SKULLS];
	short cnt = skulls_ui_collect(skulls_ui.tab, list_skulls);

	(void)widget;
	if (cnt <= 0)
		return TRUE;

	if (skulls_ui.focus_bar >= 0)
	{
		if (across != 0)
			skulls_ui.focus_bar = (short)PIN(skulls_ui.focus_bar + across, 0, 3);
		else if (down < 0)
		{
			short last_row = (short)((cnt - 1) / 4);
			skulls_ui.cursor = (short)MIN(cnt - 1, last_row * 4 + MIN(skulls_ui.focus_bar, 3));
			skulls_ui.focus_bar = -1;
			skulls_ui_ensure_scroll(cnt);
		}
		else if (down > 0)
		{
			skulls_ui.cursor = (short)MIN(cnt - 1, MIN(skulls_ui.focus_bar, 3));
			skulls_ui.focus_bar = -1;
			skulls_ui_ensure_scroll(cnt);
		}
		ui_play_audio_feedback_sound(SOUND_CURSOR);
		return TRUE;
	}

	if (across < 0 && skulls_ui.cursor > 0)
		skulls_ui.cursor--;
	else if (across > 0 && skulls_ui.cursor + 1 < cnt)
		skulls_ui.cursor++;
	else if (down < 0)
	{
		if (skulls_ui.cursor >= 4)
			skulls_ui.cursor -= 4;
		else
			skulls_ui.focus_bar = (short)(skulls_ui.cursor % 4);
	}
	else if (down > 0)
	{
		if (skulls_ui.cursor + 4 < cnt)
			skulls_ui.cursor += 4;
		else
			skulls_ui.focus_bar = (short)PIN(skulls_ui.cursor % 4, 0, 3);
	}

	if (skulls_ui.focus_bar < 0)
		skulls_ui_ensure_scroll(cnt);
	ui_play_audio_feedback_sound(SOUND_CURSOR);
	return TRUE;
}

static boolean skulls_start(struct widget_instance *widget, boolean *widget_deleted)
{
	char text[SKULLS_TEXT_LENGTH];

	skulls_text_from_set(skull_set_intersection(skulls_menu_set, skulls_unlocked_set()), text, sizeof(text));
	if (!config_write("game.skulls_active", text))
		platform_log("skulls: could not write game.skulls_active");
	if (campaign_screens_for_server)
	{
		ui_play_audio_feedback_sound(SOUND_FORWARD);
		ui_widget_port_go_back(widget);
		*widget_deleted = TRUE;
		return TRUE;
	}
	if (campaign_bots_open(widget, widget_deleted))
	{
		ui_play_audio_feedback_sound(SOUND_FORWARD);
		return TRUE;
	}
	campaign_start(campaign_pending.map_name, campaign_pending.difficulty, campaign_pending.controller, FALSE);
	return TRUE;
}

static void text_widen(wchar_t *text, unsigned int length, char const *ascii)
{
	unsigned int index;

	for (index = 0; ascii[index] && index + 1 < length; index++)
		text[index] = (wchar_t)(unsigned char)ascii[index];
	text[index] = 0;
}

static void skulls_screen_update(struct widget_instance *list)
{
	struct widget_instance *screen = screen_of(list);
	struct widget_instance *help = list->parameters.list.extended_description;
	struct widget_instance *anchor = NULL;
	boolean q_down = input_key_is_down(_key_q) || input_key_is_down(_key_page_up);
	boolean e_down = input_key_is_down(_key_e) || input_key_is_down(_key_page_down);
	char line[96];
	int skull;

	if (input_has_gamepad(0))
	{
		struct gamepad_state const *gp = input_get_gamepad_state(0);
		if (gp)
		{
			q_down = q_down || gp->analog_buttons[_gamepad_analog_button_white] > 64 || gp->analog_buttons[_gamepad_analog_button_left_trigger] > 64;
			e_down = e_down || gp->analog_buttons[_gamepad_analog_button_black] > 64 || gp->analog_buttons[_gamepad_analog_button_right_trigger] > 64;
		}
	}

	if (q_down && !skulls_ui.prev_q)
	{
		skulls_ui.tab = (short)((skulls_ui.tab + 4) % 5);
		skulls_ui.cursor = 0;
		skulls_ui.scroll = 0;
		skulls_ui.focus_bar = -1;
		ui_play_audio_feedback_sound(SOUND_CURSOR);
	}
	else if (e_down && !skulls_ui.prev_e)
	{
		skulls_ui.tab = (short)((skulls_ui.tab + 1) % 5);
		skulls_ui.cursor = 0;
		skulls_ui.scroll = 0;
		skulls_ui.focus_bar = -1;
		ui_play_audio_feedback_sound(SOUND_CURSOR);
	}
	skulls_ui.prev_q = q_down;
	skulls_ui.prev_e = e_down;

	/* Keep a single invisible focus anchor so directional/A/B events route through skull_anger */
	visible_set(named(screen, "header_skulls", 0), FALSE);
	visible_set(help, FALSE);
	visible_set(named(list, "button_toggle_all", 0), FALSE);
	visible_set(named(list, "button_ok", 0), FALSE);
	visible_set(named(list, "button_cancel", 0), FALSE);

	for (skull = 0; skull < NUMBER_OF_SKULLS; skull++)
	{
		struct widget_instance *item;

		snprintf(line, sizeof(line), "skull_%s", skull_descriptions[skull].key);
		item = named(list, line, 0);
		if (!item)
			continue;
		if (skull == _skull_armistice)
		{
			anchor = item;
			item->visible = TRUE;
			item->alpha_modifier = 0.0f;
			text_set(item, L"");
		}
		else
		{
			item->visible = FALSE;
		}
	}
	if (anchor && list->focused_child != anchor)
		ui_widget_port_give_focus(anchor);
}

static enum
{
	_skulls_reset_none,
	_skulls_reset_asked,
	_skulls_reset_done
} skulls_reset_state;

static void skulls_reset_progress(struct widget_instance *widget)
{
	if (skulls_reset_state != _skulls_reset_asked)
	{
		skulls_reset_state = _skulls_reset_asked;
		ui_play_audio_feedback_sound(SOUND_FORWARD);
		return;
	}
	if (!config_write("game.skulls_unlocked", "") || !config_write("game.skulls_active", "") ||
		!config_write("game.skulls_all_unlocked", "false") || !config_write("game.skulls_unlock_mode", "play") ||
		!config_write("game.skulls_lose_on_death", "true"))
	{
		platform_log("skulls: could not reset the skulls' progress");
		skulls_reset_state = _skulls_reset_none;
		ui_play_audio_feedback_sound(SOUND_ERROR);
		return;
	}
	platform_log("menus: skull progress reset");
	skulls_reset_state = _skulls_reset_done;
	skulls_setup.asked = TRUE;
	settings_each(screen_of(widget), setting_show_saved);
	ui_play_audio_feedback_sound(SOUND_BACK);
}

static void gameplay_screen_update(struct widget_instance *list)
{
	struct widget_instance *all_row = named(list, "op_skulls_all_unlocked", 0);
	struct widget_instance *instant_row = named(list, "op_skulls_instant_unlock", 0);
	struct widget_instance *death_row = named(list, "op_skulls_lose_on_death", 0);
	struct widget_instance *count_row = named(list, "op_skulls_drop_count", 0);
	struct widget_instance *chance_row = named(list, "op_skulls_drop_chance", 0);
	struct widget_instance *reset_row = named(list, "op_reset_progress", 0);
	struct widget_instance *help = list->parameters.list.extended_description;
	boolean answered = randomizer_spinner_is(list, "skulls_spinner", "true") &&
		skulls_unlock_mode() != _skulls_unlock_unset;

	if (all_row)
		all_row->visible = answered;
	if (instant_row)
		instant_row->visible = answered && !randomizer_spinner_is(list, "skulls_all_unlocked_spinner", "true");
	if (death_row)
	{
		death_row->visible = answered && !randomizer_spinner_is(list, "skulls_all_unlocked_spinner", "true") &&
			!randomizer_spinner_is(list, "skulls_instant_unlock_spinner", "true");
	}
	if (count_row)
		count_row->visible = answered && !randomizer_spinner_is(list, "skulls_all_unlocked_spinner", "true");
	if (chance_row)
		chance_row->visible = answered && !randomizer_spinner_is(list, "skulls_all_unlocked_spinner", "true");
	if (!reset_row || list->focused_child != reset_row)
	{
		skulls_reset_state = _skulls_reset_none;
		return;
	}
	if (help && skulls_reset_state != _skulls_reset_none && reset_row->child)
	{
		short label = pc_menu_string_index(reset_row->child->definition_tag_index);

		if (label != NONE)
			help->parameters.text_box.string_list_index = (short)(label + 1 + skulls_reset_state);
	}
}

static boolean difficulty_start_with_screens(struct widget_instance *widget, short difficulty, short controller,
	boolean *widget_deleted)
{
	struct player_profile profile;
	char const *map_name = main_get_map_name();

	if (!campaign_profile(controller, &profile))
		return campaign_fail();
	if (!mcc_maps_level_campaign(map_name) && !custom_edition_maps_level_campaign(map_name))
		map_name = main_get_solo_level_name(0);
	difficulty = PIN(difficulty, 0, 3);
	snprintf(campaign_pending.map_name, sizeof(campaign_pending.map_name), "%s", map_name);
	campaign_pending.controller = controller;
	campaign_pending.difficulty = difficulty;
	campaign_screens_for_server = FALSE;
	main_set_difficulty(difficulty);
	if (config_boolean("game.skulls"))
	{
		if (skulls_open(widget, widget_deleted))
			return TRUE;
	}
	if (campaign_bots_open(widget, widget_deleted))
		return TRUE;
	campaign_start(map_name, difficulty, controller, FALSE);
	return TRUE;
}

static boolean server_campaign_screen(struct widget_instance *widget, boolean *widget_deleted)
{
	campaign_screens_for_server = TRUE;
	return skulls_open(widget, widget_deleted);
}

#define MAIN_MENU_NAME "ui\\shell\\main_menu\\main_menu"
#define SKULLS_UNLOCK_SCREEN_NAME "pc\\main_menu\\difficulty_select\\skulls\\unlock_screen"
#define SETTINGS_SCREEN_PREFIX "pc\\main_menu\\settings_select\\"

void skulls_setup_poll(boolean main_menu)
{
	(void)main_menu;
}

/* Screens consume B before forwarding events to their list children. */
static boolean mcc_host_back(struct widget_instance *widget, boolean *widget_deleted)
{
	struct widget_instance *list = named(widget, "mp_map_select_list_2", 0);

	if (list && (map_kind_mcc(map_list.kind) || map_kind_yelo(map_list.kind)))
		return map_list_back(list, widget_deleted);
	if (list && map_folder_back(list))
	{
		ui_play_audio_feedback_sound(SOUND_BACK);
		return TRUE;
	}
	ui_play_audio_feedback_sound(SOUND_BACK);
	ui_widget_port_go_back(widget);
	*widget_deleted = TRUE;
	return TRUE;
}
/* (the gametype editor's: Server Setup's copy of the game's gametype) */
static void gametype_setup_begin(void);
static void gametype_setup_end(void);
static boolean gametype_setup_apply(void);
static void gametype_setup_type(wchar_t *text);

/* ---- the gametype list: its spinner's bank (STANDARD: the Xbox's built-in
ones, OPENCE: OpenCE's built-in ones, game_modes.c, CUSTOM: those saved,
FIREFIGHT: built-in and custom Firefight variants) in its first row, then
the bank's gametypes */

enum
{
	GAMETYPE_BANK_STANDARD = 0,
	GAMETYPE_BANK_OPENCE,
	GAMETYPE_BANK_CUSTOM,
	NUMBER_OF_GAMETYPE_BANKS,
	GAMETYPE_BANK_FIREFIGHT = NUMBER_OF_GAMETYPE_BANKS,
	GAMETYPE_BANK_RANKED,
	GAMETYPE_BANK_FORGE,
};

/* a gametype's bank */
static short gametype_bank(long profile_index)
{
	struct game_variant variant;
	struct game_variant_options options;

	if (playlist_profile_get(profile_index, &variant))
	{
		if (variant.game_engine_index == game_engine_firefight)
			return GAMETYPE_BANK_FIREFIGHT;
	}
	if (!((unsigned long)profile_index & PLAYLIST_READ_ONLY_BIT))
		return GAMETYPE_BANK_CUSTOM;
	if (playlist_profile_get(profile_index, &variant) && playlist_profile_get_options(profile_index, &options))
	{
		if (game_modes_variant_is_ranked(&variant, &options))
			return GAMETYPE_BANK_RANKED;
		if (game_modes_variant_is_opence(&variant, &options))
			return GAMETYPE_BANK_OPENCE;
	}
	return GAMETYPE_BANK_STANDARD;
}

static boolean gametype_profile_matches_gamemode(long profile_index)
{
	short bank = gametype_bank(profile_index);

	if (multiplayer.gamemode == _gamemode_firefight || multiplayer.firefight_mode)
		return bank == GAMETYPE_BANK_FIREFIGHT;
	if (multiplayer.gamemode == _gamemode_ranked)
		return bank == GAMETYPE_BANK_RANKED;
	if (multiplayer.gamemode == _gamemode_forge)
		return bank == GAMETYPE_BANK_FORGE;
	return bank == GAMETYPE_BANK_STANDARD || bank == GAMETYPE_BANK_OPENCE || bank == GAMETYPE_BANK_CUSTOM || bank == GAMETYPE_BANK_FIREFIGHT;
}

/* what the gametype lists (their own and Edit Gametypes') show of the
gametypes, read once rather than every frame: the settings of the one whose
rules are shown (a saved gametype's are its file on the card, opened, read
and its checksum worked out), and the rows' names (each read from the saved
games' index file, z:\saved\hdmu.map, opened for every name: ten rows of
them took some 50 ms a frame on the Switch) */
static struct
{
	long profile;
	boolean valid;
	struct game_variant variant;
	short name_count;
	long name_profiles[MAXIMUM_GAMETYPES];
	wchar_t names[MAXIMUM_GAMETYPES][ROW_TEXT_LENGTH];
} gametype_shown = { NONE };

static struct game_variant const *gametype_shown_get(long profile)
{
	if (profile != gametype_shown.profile)
	{
		gametype_shown.profile = profile;
		gametype_shown.valid = playlist_profile_get(profile, &gametype_shown.variant);
	}
	return gametype_shown.valid ? &gametype_shown.variant : NULL;
}

/* (read again next time: the lists read again, or a gametype saved) */
static void gametype_shown_forget(void)
{
	gametype_shown.profile = NONE;
	gametype_shown.name_count = 0;
}

static boolean gametype_name_has_prefix_ci(wchar_t const *name, wchar_t const *prefix)
{
	size_t i;

	if (!name || !prefix)
		return FALSE;
	for (i = 0; prefix[i] != 0; i++)
	{
		wchar_t a = name[i];
		wchar_t b = prefix[i];
		if (!a)
			return FALSE;
		if (a >= L'A' && a <= L'Z') a = (wchar_t)(a - L'A' + L'a');
		if (b >= L'A' && b <= L'Z') b = (wchar_t)(b - L'A' + L'a');
		if (a != b)
			return FALSE;
	}
	return TRUE;
}

static boolean gametype_name_eq_ci(wchar_t const *a, wchar_t const *b)
{
	size_t i;

	if (!a || !b)
		return FALSE;
	for (i = 0; a[i] != 0 && b[i] != 0; i++)
	{
		wchar_t ca = a[i];
		wchar_t cb = b[i];
		if (ca >= L'A' && ca <= L'Z') ca = (wchar_t)(ca - L'A' + L'a');
		if (cb >= L'A' && cb <= L'Z') cb = (wchar_t)(cb - L'A' + L'a');
		if (ca != cb)
			return FALSE;
	}
	return a[i] == 0 && b[i] == 0;
}

static boolean spv3_gametype_allowed_for_active_mode(long profile_index)
{
	struct game_variant variant;
	wchar_t name[MAX_GAMENAME];
	boolean is_builtin = ((unsigned long)profile_index & PLAYLIST_READ_ONLY_BIT) != 0;

	if (!playlist_profile_get(profile_index, &variant))
		return FALSE;
	if (!playlist_profile_get_display_name(profile_index, name))
		name[0] = 0;
	if (spv3_mode_active())
	{
		if (!is_builtin)
		{
			return gametype_name_has_prefix_ci(name, L"SPV3") ||
				gametype_name_has_prefix_ci(name, L"[SPV3]");
		}
		return FALSE;
	}
	if (!is_builtin &&
		(gametype_name_has_prefix_ci(name, L"[SPV3]") ||
		gametype_name_has_prefix_ci(name, L"SPV3 ")))
	{
		return FALSE;
	}
	return TRUE;
}

static short filter_gametypes_for_active_mode(long *indices, short count, short *last_io)
{
	boolean spv3 = spv3_mode_active();
	long last_profile = (last_io && *last_io >= 0 && *last_io < count) ? indices[*last_io] : NONE;
	short new_count = 0;
	short new_last = 0;
	short i;

	for (i = 0; i < count; i++)
	{
		if (spv3_gametype_allowed_for_active_mode(indices[i]))
		{
			if (indices[i] == last_profile)
				new_last = new_count;
			indices[new_count++] = indices[i];
		}
	}
	if (new_count == 0 && spv3)
	{
		for (i = 0; i < count; i++)
		{
			wchar_t name[MAX_GAMENAME];
			if (playlist_profile_get_display_name(indices[i], name) && gametype_name_eq_ci(name, L"Slayer"))
			{
				indices[0] = indices[i];
				new_count = 1;
				new_last = 0;
				break;
			}
		}
	}
	if (last_io)
		*last_io = new_last;
	return new_count;
}

static void gametype_bank_read(short bank)
{
	short index;

	multiplayer.bank_shown = bank;
	multiplayer.bank_count = 0;
	for (index = 0; index < multiplayer.gametype_count; index++)
	{
		if (gametype_bank(multiplayer.gametypes[index]) == bank &&
			spv3_gametype_allowed_for_active_mode(multiplayer.gametypes[index]))
			multiplayer.bank[multiplayer.bank_count++] = index;
	}
	if (spv3_mode_active() && multiplayer.bank_count == 0 && bank == GAMETYPE_BANK_STANDARD)
	{
		for (index = 0; index < multiplayer.gametype_count; index++)
		{
			wchar_t name[MAX_GAMENAME];
			if (gametype_bank(multiplayer.gametypes[index]) == bank &&
				playlist_profile_get_display_name(multiplayer.gametypes[index], name) &&
				gametype_name_eq_ci(name, L"Slayer"))
			{
				multiplayer.bank[multiplayer.bank_count++] = index;
				break;
			}
		}
	}
	multiplayer.gametype_first = 0;
	multiplayer.gametype_chosen = 0;
	gametype_shown_forget();
}

#define GAME_VARIANT_DESCRIPTIONS "ui\\shell\\strings\\game_variant_descriptions"
/* the Xbox's built-in gametypes (playlist_profile.c), whose descriptions follow the ten generic ones */
#define NUMBER_OF_XBOX_GAMETYPES 26
#define GAMETYPE_DESCRIPTION_LENGTH 192

/* the gametype picture's frames, as the Xbox's own code has them (ui_widget_game_data_input_functions.c's
multiplayer_game_bitmap_frame): not the game engines' order */
enum
{
	GAMETYPE_FRAME_CTF,
	GAMETYPE_FRAME_KING,
	GAMETYPE_FRAME_SLAYER,
	GAMETYPE_FRAME_ODDBALL,
	GAMETYPE_FRAME_RACE,
	GAMETYPE_FRAME_UNKNOWN
};

static short gametype_picture_frame(long engine)
{
	switch (engine)
	{
	case game_engine_ctf: return GAMETYPE_FRAME_CTF;
	case game_engine_king: return GAMETYPE_FRAME_KING;
	case game_engine_slayer: return GAMETYPE_FRAME_SLAYER;
	case game_engine_oddball: return GAMETYPE_FRAME_ODDBALL;
	case game_engine_race: return GAMETYPE_FRAME_RACE;
	}
	return GAMETYPE_FRAME_UNKNOWN;
}

/* the gametype's description from the tag: a built-in one's own, else its game engine's and teams' */
static boolean gametype_description_text(struct game_variant const *variant, wchar_t *text, short size)
{
	long tag_index = tag_loaded('ustr', GAME_VARIANT_DESCRIPTIONS);
	wchar_t const *string;
	long string_index;

	if (tag_index == NONE)
		return FALSE;
	if ((variant->flags & 1) && (variant->flags >> 8) < NUMBER_OF_XBOX_GAMETYPES)
	{
		string_index = 10 + (variant->flags >> 8);
	}
	else
	{
		switch (variant->game_engine_index)
		{
		case game_engine_ctf: string_index = 0; break;
		case game_engine_slayer: string_index = 2; break;
		case game_engine_oddball: string_index = 4; break;
		case game_engine_king: string_index = 6; break;
		case game_engine_race: string_index = 8; break;
		default: return FALSE;
		}
		string_index += variant->universal_variant.teams ? 1 : 0;
	}
	string = unicode_string_list_get_string(tag_index, (short)string_index);
	if (!string || string == (wchar_t const *)-1)
		return FALSE;
	ustrncpy(text, string, size - 1);
	text[size - 1] = 0;
	return TRUE;
}

/* a gametype's kind and rules, for the description beside a list: its game
engine's name (or its OpenCE gametype's), teams, and what wins */
static void gametype_rules_text(long profile_index, wchar_t *text, short size)
{
	struct game_variant variant;
	struct game_variant_options options;
	wchar_t const *kind;
	long engine;

	text[0] = 0;
	if (!playlist_profile_get(profile_index, &variant))
		return;
	if (!playlist_profile_get_options(profile_index, &options))
		game_variant_options_default(&variant, &options);
	engine = PIN(variant.game_engine_index, 0, 6);
	if (engine == game_engine_firefight)
	{
		short sets = variant.game_engine_variant.firefight.set_limit;
		short lives = variant.game_engine_variant.firefight.starting_lives;
		wchar_t set_buf[16];
		wchar_t life_buf[16];

		if (sets <= 0)
			usnprintf(set_buf, NUMBEROF(set_buf) - 1, L"Unlimited");
		else
			usnprintf(set_buf, NUMBEROF(set_buf) - 1, L"%d", (int)sets);
		set_buf[NUMBEROF(set_buf) - 1] = 0;

		if (lives < 0)
			usnprintf(life_buf, NUMBEROF(life_buf) - 1, L"Unlimited");
		else
			usnprintf(life_buf, NUMBEROF(life_buf) - 1, L"%d", (int)lives);
		life_buf[NUMBEROF(life_buf) - 1] = 0;

		usnprintf(text, size - 1, L"%s\r\nSets: %s\r\nLives: %s | Gen: %d",
			engine_names[engine], set_buf, life_buf,
			(int)variant.game_engine_variant.firefight.generator_count);
		text[size - 1] = 0;
		return;
	}
	/* port: the tag's description (OpenCE's/Ranked gametypes have none: theirs follows) */
	if (!game_modes_variant_is_opence(&variant, &options) &&
		!game_modes_variant_is_ranked(&variant, &options) &&
		gametype_description_text(&variant, text, size))
	{
		return;
	}
	kind = game_modes_variant_kind_name(&variant, &options);
	if (game_modes_variant_is_ranked(&variant, &options))
	{
		wchar_t const *playlist_name = game_modes_ranked_playlist_name(options.ranked_playlist);
		wchar_t const *playlist_format = game_modes_ranked_playlist_format(options.ranked_playlist);
		wchar_t const *score_unit = (engine == game_engine_ctf) ? L"captures" :
			((engine == game_engine_oddball || engine == game_engine_king) ? L"min" : L"kills");

		usnprintf(text, size - 1, L"%s - %s\r\n%s\r\nScore to win: %ld %s",
			playlist_name ? playlist_name : L"Ranked",
			kind ? kind : engine_names[engine],
			playlist_format ? playlist_format : (variant.universal_variant.teams ? L"Teams" : L"Free for all"),
			variant.universal_variant.score_to_win,
			score_unit);
		text[size - 1] = 0;
		return;
	}
	switch (game_modes_variant_mode(&variant, &options))
	{
	case _game_mode_infection:
		if (options.time_limit > 0)
			usnprintf(text, size - 1, L"%s\r\nTeams\r\nRound time: %d min", kind, options.time_limit);
		else
			usnprintf(text, size - 1, L"%s\r\nTeams\r\nUntil no human is left", kind);
		break;
	case _game_mode_gun_game:
		usnprintf(text, size - 1, L"%s\r\nFree for all\r\nA kill with each weapon", kind);
		break;
	case _game_mode_headhunter:
	{
		wchar_t const *players = variant.universal_variant.teams ? L"Teams" : L"Free for all";

		if (variant.universal_variant.score_to_win > 0)
			usnprintf(text, size - 1, L"%s\r\n%s\r\nSkulls to win: %ld", kind, players,
				variant.universal_variant.score_to_win);
		else
			usnprintf(text, size - 1, L"%s\r\n%s\r\nNo skull limit", kind, players);
		break;
	}
	default:
		usnprintf(text, size - 1, L"%s\r\n%s\r\nScore to win: %ld", kind ? kind : engine_names[engine],
			variant.universal_variant.teams ? L"Teams" : L"Free for all", variant.universal_variant.score_to_win);
		break;
	}
	text[size - 1] = 0;
}

/* port: whether the gametype list has more gametypes than rows, in which case its first and last rows
are scroll rows (like the map list's) and only the rows between them hold gametypes. Only the list with
the bank chooser (the menus' own) does this. */
static boolean gametype_selection_list(struct widget_instance *list)
{
	return list && list->name && (!strcmp(list->name, "gametype_select_list_2") ||
		!strcmp(list->name, "playlist_select_list")) && pc_menu_map_selection_active(list->parent);
}

static boolean gametype_list_scrolls(struct widget_instance *list)
{
	return multiplayer.bank_count > GAMETYPE_ROWS && !gametype_selection_list(list) &&
		named(list, "list_item_0_chooser_spinner", 0) != NULL;
}

/* ui_widget.c: whether the row is one of the gametype list's scroll rows right now */
boolean pc_menu_gametype_scroll_row(struct widget_instance *row)
{
	/* port: by place, not name: the second row's definition is named list_item_0 */
	return row && row->parent && gametype_list_scrolls(row->parent) &&
		(sibling_index(row) == 1 || sibling_index(row) == GAMETYPE_ROWS);
}


/* -1: the focus is on the up row, 1: on the down row, 0: neither */
static short gametype_scroll_focused(struct widget_instance *list)
{
	short row = focused_row(list);

	if (!gametype_list_scrolls(list) || row == NONE)
		return 0;
	return row == 1 ? -1 : row == GAMETYPE_ROWS ? 1 : 0;
}

static void gametype_page(short direction)
{
	short count = (short)(GAMETYPE_ROWS - 2);
	short first = (short)PIN(multiplayer.gametype_first + direction * count, 0,
		MAX(0, multiplayer.bank_count - count));

	if (first != multiplayer.gametype_first)
	{
		multiplayer.gametype_first = first;
		ui_play_audio_feedback_sound(SOUND_CURSOR);
	}
}

/* ui_widget.c: a click on a scroll row: the up row pages back, the down row pages on */
void pc_menu_gametype_scroll_click(struct widget_instance *row)
{
	if (!pc_menu_gametype_scroll_row(row))
		return;
	gametype_page((short)(sibling_index(row) == 1 ? -1 : 1));
}

/* "mp profiles list initialize": on the gametype used last */
static boolean gametype_list_initialize(struct widget_instance *list)
{
	struct widget_instance *chooser = named(list, "list_item_0_chooser", 0);
	struct widget_instance *spinner = named(list, "list_item_0_chooser_spinner", 0);
	boolean exclusive_mode = multiplayer.gamemode != _gamemode_standard || multiplayer.firefight_mode ||
		(!map_list.hosting && map_kind_singleplayer(map_list.kind));
	short last, index, initial_bank;

	multiplayer.gametype_count = ui_widget_port_gametypes(multiplayer.gametypes, MAXIMUM_GAMETYPES, &last);
	initial_bank = multiplayer.gametype_count ? gametype_bank(multiplayer.gametypes[last]) : GAMETYPE_BANK_STANDARD;
	if (multiplayer.gamemode == _gamemode_firefight || multiplayer.firefight_mode ||
		(!map_list.hosting && map_kind_singleplayer(map_list.kind)))
	{
		initial_bank = GAMETYPE_BANK_FIREFIGHT;
	}
	else if (multiplayer.gamemode == _gamemode_ranked)
	{
		initial_bank = GAMETYPE_BANK_RANKED;
	}
	else if (multiplayer.gamemode == _gamemode_forge)
	{
		initial_bank = GAMETYPE_BANK_FORGE;
	}
	else if (initial_bank >= NUMBER_OF_GAMETYPE_BANKS)
	{
		initial_bank = GAMETYPE_BANK_STANDARD;
	}
	if (chooser)
	{
		chooser->visible = !exclusive_mode;
		chooser->disabled = exclusive_mode;
	}
	gametype_bank_read(initial_bank);
	if (spv3_mode_active() && multiplayer.bank_count == 0)
		gametype_bank_read(GAMETYPE_BANK_STANDARD);
	for (index = 0; index < multiplayer.bank_count; index++)
	{
		if (multiplayer.bank[index] == last)
			multiplayer.gametype_chosen = index;
	}
	if (gametype_selection_list(list))
	{
		csmemset(multiplayer.gametype_frames, 0xFF, sizeof(multiplayer.gametype_frames));
		multiplayer.gametype_first = (short)PIN(multiplayer.gametype_chosen - menu_map_selection_rows() / 2, 0,
			MAX(multiplayer.bank_count - menu_map_selection_rows(), 0));
		map_kind_focus(list, multiplayer.gametype_first, multiplayer.gametype_chosen);
		return TRUE;
	}
	{
		/* port: with scroll rows, 8 gametypes a page, from the second row */
		boolean scrolls = gametype_list_scrolls(list);
		short count = scrolls ? (short)(GAMETYPE_ROWS - 2) : GAMETYPE_ROWS;

		multiplayer.gametype_first = (short)PIN(multiplayer.gametype_chosen - count / 2, 0,
			MAX(0, multiplayer.bank_count - count));
		if (spinner)
			spinner->parameters.list.selected_index = (short)PIN(multiplayer.bank_shown, 0, NUMBER_OF_GAMETYPE_BANKS - 1);
		focus_row(list, (short)((scrolls ? 2 : 1) + multiplayer.gametype_chosen - multiplayer.gametype_first));
	}
	return TRUE;
}

/* a gametype's name, in a row's text (the name's own buffer is longer:
playlist_profile_get_display_name fills MAX_GAMENAME characters) */
static void gametype_display_name(long profile_index, wchar_t *text)
{
	wchar_t name[MAX_GAMENAME];
	short index;

	for (index = 0; index < gametype_shown.name_count; index++)
	{
		if (gametype_shown.name_profiles[index] == profile_index)
		{
			ustrncpy(text, gametype_shown.names[index], ROW_TEXT_LENGTH - 1);
			text[ROW_TEXT_LENGTH - 1] = 0;
			return;
		}
	}
	text[0] = 0;
	if (playlist_profile_get_display_name(profile_index, name))
	{
		ustrncpy(text, name, ROW_TEXT_LENGTH - 1);
		text[ROW_TEXT_LENGTH - 1] = 0;
	}
	if (gametype_shown.name_count < MAXIMUM_GAMETYPES)
	{
		gametype_shown.name_profiles[gametype_shown.name_count] = profile_index;
		ustrncpy(gametype_shown.names[gametype_shown.name_count], text, ROW_TEXT_LENGTH - 1);
		gametype_shown.names[gametype_shown.name_count][ROW_TEXT_LENGTH - 1] = 0;
		gametype_shown.name_count++;
	}
}

static void gametype_name(short item, wchar_t *text)
{
	text[0] = 0;
	if (item >= 0 && item < multiplayer.bank_count)
		gametype_display_name(multiplayer.gametypes[multiplayer.bank[item]], text);
}

/* "gt select list update": the bank shown, its rows (from the second), and
the gametype chosen: its name, picture and rules */
static void gametype_list_update(struct widget_instance *list)
{
	struct widget_instance *description = list->parameters.list.extended_description;
	struct widget_instance *chooser = named(list, "list_item_0_chooser", 0);
	struct widget_instance *spinner = named(list, "list_item_0_chooser_spinner", 0);
	struct widget_instance *row;
	struct widget_instance *widget;
	boolean exclusive_mode = multiplayer.gamemode != _gamemode_standard || multiplayer.firefight_mode ||
		(!map_list.hosting && map_kind_singleplayer(map_list.kind));
	short row_index = 0, focused = NONE, scroll_focus = 0, count, lead;
	boolean scrolls;

	if (chooser)
	{
		chooser->visible = !exclusive_mode;
		chooser->disabled = exclusive_mode;
	}
	if (multiplayer.gamemode == _gamemode_firefight || multiplayer.firefight_mode ||
		(!map_list.hosting && map_kind_singleplayer(map_list.kind)))
	{
		if (multiplayer.bank_shown != GAMETYPE_BANK_FIREFIGHT)
			gametype_bank_read(GAMETYPE_BANK_FIREFIGHT);
	}
	else if (multiplayer.gamemode == _gamemode_ranked)
	{
		if (multiplayer.bank_shown != GAMETYPE_BANK_RANKED)
			gametype_bank_read(GAMETYPE_BANK_RANKED);
	}
	else if (multiplayer.gamemode == _gamemode_forge)
	{
		if (multiplayer.bank_shown != GAMETYPE_BANK_FORGE)
			gametype_bank_read(GAMETYPE_BANK_FORGE);
	}
	else if (spinner)
	{
		if (spinner->parameters.list.selected_index >= NUMBER_OF_GAMETYPE_BANKS)
			spinner->parameters.list.selected_index = (short)PIN(multiplayer.bank_shown, 0, NUMBER_OF_GAMETYPE_BANKS - 1);
		if (spinner->parameters.list.selected_index != multiplayer.bank_shown)
			gametype_bank_read((short)PIN(spinner->parameters.list.selected_index, 0, NUMBER_OF_GAMETYPE_BANKS - 1));
	}
	if (gametype_selection_list(list))
	{
		short entry = map_kind_rows_update(list, &multiplayer.gametype_first, multiplayer.bank_count, gametype_name);

		if (entry != NONE)
			multiplayer.gametype_chosen = entry;
		visible_set(named(description, "gametype_right_item", 0), FALSE);
		profile_name_show(description);
		return;
	}
	/* port: too many gametypes for the rows: the first and last rows scroll, the 8 between hold gametypes */
	scrolls = gametype_list_scrolls(list);
	lead = scrolls ? 1 : 0;
	count = scrolls ? (short)(GAMETYPE_ROWS - 2) : (short)MIN(multiplayer.bank_count, GAMETYPE_ROWS);
	multiplayer.gametype_first = (short)PIN(multiplayer.gametype_first, 0, MAX(0, multiplayer.bank_count - count));
	for (row = list->child; row; row = row->next, row_index++)
	{
		if (row != list->focused_child || row_index < 1 || row_index > GAMETYPE_ROWS)
			continue;
		if (scrolls && row_index == 1)
			scroll_focus = -1;
		else if (scrolls && row_index == GAMETYPE_ROWS)
			scroll_focus = 1;
		else if (row_index - 1 - lead < count)
			focused = (short)(row_index - 1 - lead);
	}
	if (scrolls)
	{
		/* (the d-pad onto a scroll row pages by one and goes back onto the gametype row; the pointer's
		click pages in gametype_choose) */
		if (scroll_focus > 0 && multiplayer.gametype_first + count < multiplayer.bank_count && list_scrolls_at_end())
		{
			multiplayer.gametype_first++;
			ui_play_audio_feedback_sound(SOUND_CURSOR);
			focus_row(list, (short)(lead + count));
			focused = (short)(count - 1);
		}
		else if (scroll_focus < 0 && multiplayer.gametype_first > 0 && list_scrolls_at_end())
		{
			multiplayer.gametype_first--;
			ui_play_audio_feedback_sound(SOUND_CURSOR);
			focus_row(list, (short)(1 + lead));
			focused = 0;
		}
	}
	else if (focused == count - 1 && multiplayer.gametype_first + count < multiplayer.bank_count &&
		list_scrolls_at_end())
	{
		multiplayer.gametype_first++;
		ui_play_audio_feedback_sound(SOUND_CURSOR);
		focus_row(list, (short)focused);
		focused--;
	}
	else if (focused == 0 && multiplayer.gametype_first > 0 && list_scrolls_at_end())
	{
		multiplayer.gametype_first--;
		ui_play_audio_feedback_sound(SOUND_CURSOR);
		focus_row(list, 2);
		focused++;
	}
	if (focused != NONE)
		multiplayer.gametype_chosen = (short)(multiplayer.gametype_first + focused);
	for (row = list->child, row_index = 0; row; row = row->next, row_index++)
	{
		wchar_t text[ROW_TEXT_LENGTH];
		short slot = (short)(row_index - 1 - lead);
		boolean is_scroll = scrolls && (row_index == 1 || row_index == GAMETYPE_ROWS);

		if (row_index < 1 || row_index > GAMETYPE_ROWS)
			continue;
		row->visible = is_scroll || (slot >= 0 && slot < count);
		/* (every row at the same left: the last was 5 units left of the others) */
		row->horizontal_offset = 20;
		gametype_name((short)(multiplayer.gametype_first + slot), text);
		text_set(named(row, "list_item_text", 0), is_scroll ? L"" : text);
		visible_set(named(row, "list_item_text", 0), !is_scroll);
		if (row->animation.number_of_sprite_frames == 2 || row->animation.number_of_sprite_frames == 3)
		{
			row->animation.current_frame_index =
				(!is_scroll && (short)(multiplayer.gametype_first + slot) == multiplayer.gametype_chosen) ? 1 : 0;
		}
		if (named(row, "list_item_arrows", 0))
			named(row, "list_item_arrows", 0)->visible = row == list->focused_child && !is_scroll;
		scroll_button_set(row, "scroll_up_button", is_scroll && row_index == 1, multiplayer.gametype_first > 0);
		scroll_button_set(row, "scroll_down_button", is_scroll && row_index == GAMETYPE_ROWS,
			multiplayer.gametype_first + count < multiplayer.bank_count);
	}
	visible_set(named(description, "locked_gametype_icon", 0), FALSE);
	visible_set(named(description, "gametype_right_item", 0), multiplayer.bank_count > 0);
	if (multiplayer.gametype_chosen < multiplayer.bank_count)
	{
		long profile = multiplayer.gametypes[multiplayer.bank[multiplayer.gametype_chosen]];
		struct game_variant const *variant = gametype_shown_get(profile);
		wchar_t text[GAMETYPE_DESCRIPTION_LENGTH];

		gametype_name(multiplayer.gametype_chosen, text);
		text_set(named(description, "gametype_right_name", 0), text);
		if (variant)
		{
			long engine = PIN(variant->game_engine_index, 0, 6);

			if ((widget = named(description, "gametype_right_pic", 0)) != NULL)
				widget->animation.current_frame_index = gametype_picture_frame(engine);
			gametype_rules_text(multiplayer.gametypes[multiplayer.bank[multiplayer.gametype_chosen]], text,
				NUMBEROF(text));
			text_set_length(named(description, "gametype_right_data", 0), text, GAMETYPE_DESCRIPTION_LENGTH);
		}
	}
	profile_name_show(description);
}

/* "mp profile set for game" */
static boolean gametype_choose(struct widget_instance *list)
{
	long profile_index;
	struct game_variant_options options;
	short scroll;

	gametype_list_update(list);
	/* port: A or a click on a scroll row pages the list; nothing is chosen (FALSE: the screen stays) */
	scroll = gametype_scroll_focused(list);
	if (scroll)
	{
		gametype_page(scroll);
		return FALSE;
	}
	gametype_setup_end();
	if (multiplayer.gametype_chosen >= multiplayer.bank_count)
		return campaign_fail();
	profile_index = multiplayer.gametypes[multiplayer.bank[multiplayer.gametype_chosen]];
	if (playlist_profile_get_options(profile_index, &options) && options.ranked_max_players > 0)
	{
		short idx;
		for (idx = 0; idx < NUMBEROF(maximum_players); idx++)
		{
			if (maximum_players[idx] == (short)options.ranked_max_players)
			{
				multiplayer.maximum_players_index = idx;
				break;
			}
		}
	}
	return ui_widget_port_gametype_choose(profile_index);
}

/* ---------- Modern Map, Level & Gametype Selection (gated on UI_THEME_LAYOUT_MAP_SELECTION) */

static struct widget_instance *gametype_profile_list(struct widget_instance *screen)
{
	struct widget_instance *list = named(screen, "gametype_select_list_2", 0);

	return list ? list : named(screen, "playlist_select_list", 0);
}

static boolean gametype_selection_screen(struct widget_instance *screen)
{
	return screen && screen->name &&
		(!strcmp(screen->name, "gametype_select_screen_wrapper") ||
		(!strcmp(screen->name, "gametype_select_screen") && gametype_profile_list(screen)));
}

static boolean gametype_exclusive_mode(wchar_t const **label_out)
{
	if (multiplayer.gamemode == _gamemode_firefight || multiplayer.firefight_mode ||
		(!map_list.hosting && map_kind_singleplayer(map_list.kind)))
	{
		if (label_out)
			*label_out = L"FIREFIGHT";
		return TRUE;
	}
	if (multiplayer.gamemode == _gamemode_ranked)
	{
		if (label_out)
			*label_out = L"RANKED";
		return TRUE;
	}
	if (multiplayer.gamemode == _gamemode_forge)
	{
		if (label_out)
			*label_out = L"FORGE";
		return TRUE;
	}
	if (label_out)
		*label_out = NULL;
	return FALSE;
}

boolean pc_menu_map_selection_active(struct widget_instance *screen)
{
	if (!ui_theme_menu_uses_modern(UI_THEME_LAYOUT_MAP_SELECTION) || spv3_mode_active())
		return FALSE;
	return screen && screen->name &&
		(!strcmp(screen->name, "solo_level_select_screen") || !strcmp(screen->name, "mp_map_select_screen") ||
		!strcmp(screen->name, "connected_map_select_wrapper") || gametype_selection_screen(screen)) &&
		pc_menu_tag(screen->definition_tag_index);
}

static boolean map_selection_difficulty(boolean solo)
{
	if (solo)
		return FALSE;
	if (map_kind_mcc(map_list.kind))
		return mcc_host_list.step == MAP_STEP_DIFFICULTIES;
	if (map_kind_yelo(map_list.kind))
		return yelo_host_list.step == MAP_STEP_DIFFICULTIES;
	return map_list.step == MAP_STEP_DIFFICULTIES;
}

void pc_menu_map_selection_hit_bounds(struct widget_instance *widget, rectangle2d *bounds)
{
	struct widget_instance *list = widget->parent;

	if (list && list->name && widget->name && !strncmp(widget->name, "list_item_", 10) &&
		pc_menu_map_selection_active(list->parent))
	{
		boolean single_header = strcmp(list->name, "mp_map_select_list_2") != 0;

		menu_map_selection_bounds(single_header, !single_header && map_selection_difficulty(FALSE),
			sibling_index(widget) - 1, bounds);
	}
}

static struct widget_instance *map_selection_list(struct widget_instance *screen, boolean solo)
{
	if (gametype_selection_screen(screen))
		return gametype_profile_list(screen);
	return named(screen, solo ? "solo_level_select_list" : "mp_map_select_list_2", 0);
}

static boolean gametype_selection_change(struct widget_instance *list, short tab)
{
	short bank;

	if (gametype_exclusive_mode(NULL))
		return FALSE;
	bank = tab < 0 ? (short)((multiplayer.bank_shown + NUMBER_OF_GAMETYPE_BANKS - 1) % NUMBER_OF_GAMETYPE_BANKS) :
		tab >= NUMBER_OF_GAMETYPE_BANKS ? (short)((multiplayer.bank_shown + 1) % NUMBER_OF_GAMETYPE_BANKS) : tab;
	if (bank != multiplayer.bank_shown)
	{
		gametype_bank_read(bank);
		focus_row(list, multiplayer.bank_count ? 1 : NONE);
		ui_play_audio_feedback_sound(SOUND_CURSOR);
	}
	return TRUE;
}

static boolean map_selection_change(struct widget_instance *screen, boolean category, short tab)
{
	boolean solo = !strcmp(screen->name, "solo_level_select_screen");
	struct widget_instance *list = map_selection_list(screen, solo);
	short previous, kind;

	if (gametype_selection_screen(screen))
		return list && !category && gametype_selection_change(list, tab);
	if (!list || map_selection_difficulty(solo) || (category && (solo || !map_list.hosting || g_forge_session_enabled)))
		return FALSE;
	previous = solo ? level_list.kind : map_list.kind;
	kind = map_kind_tab(previous, category, tab);
	if (g_forge_session_enabled && map_kind_singleplayer(kind))
		kind = (short)(kind | 1);
	if (kind == previous)
		return TRUE;
	if (solo)
	{
		level_list.kind = kind;
		level_list.category[0] = 0;
		if (map_kind_mcc(kind))
		{
			mcc_solo_list.campaign = kind == MAP_KIND_MCC_SINGLEPLAYER;
			mcc_map_browser_open(&mcc_solo_browsers[mcc_solo_list.campaign], mcc_solo_list.campaign);
			mcc_browser_focus(list, &mcc_solo_browsers[mcc_solo_list.campaign],
				&mcc_solo_list.first, &mcc_solo_list.chosen);
		}
		else if (map_kind_yelo(kind))
		{
			yelo_solo_list.campaign = kind == MAP_KIND_YELO_SINGLEPLAYER;
			yelo_map_browser_open(&yelo_solo_browsers[yelo_solo_list.campaign], yelo_solo_list.campaign);
			yelo_browser_focus(list, &yelo_solo_browsers[yelo_solo_list.campaign],
				&yelo_solo_list.first, &yelo_solo_list.chosen);
		}
		else
		{
			level_list.first = level_list.chosen = 0;
			map_kind_focus(list, 0, 0);
		}
		level_list_update(list);
	}
	else
	{
		map_list.kind = kind;
		map_list.step = MAP_STEP_MAPS;
		map_list.category[0] = 0;
		if (map_kind_mcc(kind))
		{
			csmemset(&mcc_host_list, 0, sizeof(mcc_host_list));
			mcc_host_list.multiplayer_only = !map_list.hosting;
			mcc_host_list.campaign = kind == MAP_KIND_MCC_SINGLEPLAYER;
			mcc_map_browser_open(&mcc_host_browsers[mcc_host_list.campaign], mcc_host_list.campaign);
			mcc_browser_focus(list, &mcc_host_browsers[mcc_host_list.campaign],
				&mcc_host_list.first, &mcc_host_list.chosen);
		}
		else if (map_kind_yelo(kind))
		{
			csmemset(&yelo_host_list, 0, sizeof(yelo_host_list));
			yelo_host_list.multiplayer_only = !map_list.hosting;
			yelo_host_list.campaign = kind == MAP_KIND_YELO_SINGLEPLAYER;
			yelo_map_browser_open(&yelo_host_browsers[yelo_host_list.campaign], yelo_host_list.campaign);
			yelo_browser_focus(list, &yelo_host_browsers[yelo_host_list.campaign],
				&yelo_host_list.first, &yelo_host_list.chosen);
		}
		else
			map_step_open(list, MAP_STEP_MAPS, 0);
		map_list_update(list);
	}
	ui_play_audio_feedback_sound(SOUND_CURSOR);
	return TRUE;
}

boolean pc_menu_map_selection_click(struct widget_instance *screen, short x, short y)
{
	short category, tab, max_format_tab;
	boolean gametype, categories;

	if (!pc_menu_map_selection_active(screen))
		return FALSE;
	gametype = gametype_selection_screen(screen);
	if (gametype && gametype_exclusive_mode(NULL))
		return FALSE;
	categories = !gametype && strcmp(screen->name, "solo_level_select_screen") != 0;
	max_format_tab = gametype ? 3 : (yelo_maps_count() > 0 ? 4 : 3);
	for (category = 0; category <= categories; category++)
	{
		short max_tab = category ? 2 : max_format_tab;

		for (tab = -1; tab <= max_tab; tab++)
		{
			rectangle2d bounds;

			menu_map_selection_tab(gametype, category, tab, &bounds);
			if (x >= bounds.x0 && x < bounds.x1 && y >= bounds.y0 && y < bounds.y1)
				return map_selection_change(screen, category, tab);
		}
	}
	return FALSE;
}

static boolean map_selection_move(struct widget_instance *screen, short delta, boolean wheel)
{
	boolean solo = !strcmp(screen->name, "solo_level_select_screen");
	struct widget_instance *list = map_selection_list(screen, solo);
	short *first, count, chosen, row;

	if (!list)
		return FALSE;
	row = focused_row(list);
	if (row < 1 && !wheel)
		return FALSE;
	if (gametype_selection_screen(screen))
	{
		first = &multiplayer.gametype_first;
		chosen = multiplayer.gametype_chosen;
		count = multiplayer.bank_count;
	}
	else if (solo)
	{
		if (map_kind_mcc(level_list.kind))
		{
			first = &mcc_solo_list.first;
			chosen = mcc_solo_list.chosen;
			count = mcc_solo_browsers[mcc_solo_list.campaign].count;
		}
		else if (map_kind_yelo(level_list.kind))
		{
			first = &yelo_solo_list.first;
			chosen = yelo_solo_list.chosen;
			count = yelo_solo_browsers[yelo_solo_list.campaign].count;
		}
		else
		{
			first = &level_list.first;
			chosen = level_list.chosen;
			count = map_kind_count(level_list.kind, level_list.map_count, level_list.category);
		}
	}
	else if (map_kind_mcc(map_list.kind))
	{
		first = &mcc_host_list.first;
		chosen = mcc_host_list.chosen;
		count = mcc_host_list.step == MAP_STEP_DIFFICULTIES ? NUMBER_OF_GAME_DIFFICULTY_LEVELS :
			mcc_host_browsers[mcc_host_list.campaign].count;
	}
	else if (map_kind_yelo(map_list.kind))
	{
		first = &yelo_host_list.first;
		chosen = yelo_host_list.chosen;
		count = yelo_host_list.step == MAP_STEP_DIFFICULTIES ? NUMBER_OF_GAME_DIFFICULTY_LEVELS :
			yelo_host_browsers[yelo_host_list.campaign].count;
	}
	else
	{
		first = &map_list.first;
		chosen = map_list.chosen;
		count = map_step_count();
	}
	if (!count)
		return wheel;
	if (row > 0)
		chosen = *first + row - 1;
	if (!wheel && (chosen + delta < 0 || chosen + delta >= count))
		return FALSE;
	chosen = (short)PIN(chosen + delta, 0, count - 1);
	*first = map_kind_scroll(*first, chosen, count);
	map_kind_focus(list, *first, chosen);
	ui_play_audio_feedback_sound(SOUND_CURSOR);
	return TRUE;
}

boolean pc_menu_map_selection_scroll(struct widget_instance *screen, short steps)
{
	return pc_menu_map_selection_active(screen) && map_selection_move(screen, (short)(-steps), TRUE);
}

boolean pc_menu_map_selection_button(struct widget_instance *screen, short button)
{
	if (!pc_menu_map_selection_active(screen))
		return FALSE;
	switch (button)
	{
	case _gamepad_analog_button_white:
	case _gamepad_analog_button_black:
		return map_selection_change(screen, FALSE, button == _gamepad_analog_button_white ? -1 : 99);
	case _gamepad_analog_button_left_trigger:
	case _gamepad_analog_button_right_trigger:
		return map_selection_change(screen, TRUE, button == _gamepad_analog_button_left_trigger ? -1 : 99);
	case _gamepad_binary_button_dpad_up:
	case _gamepad_binary_button_dpad_down:
		return map_selection_move(screen, button == _gamepad_binary_button_dpad_up ? -1 : 1, FALSE);
	}
	return FALSE;
}

static void map_selection_description(struct map_selection_view *view, short kind)
{
	wchar_t const *words = NULL;
	short index = view->selected == NONE ? NONE : view->pictures[view->selected];

	if (view->yelo_browser)
	{
		index = yelo_map_browser_index(view->yelo_browser, index);
		if (index == NONE)
			words = L"Open folder to choose a map.";
		else
			words = yelo_maps_description(index);
	}
	else if (view->browser)
	{
		char author[WORKSHOP_AUTHORS_NAME_SIZE];

		index = mcc_map_browser_index(view->browser, index);
		if (index == NONE)
		{
			short length = (short)ustrlen(view->title);

			if (length >= 2 && view->title[0] == L'[' && view->title[length - 1] == L']')
			{
				memmove(view->title, view->title + 1, (length - 2) * sizeof(wchar_t));
				view->title[length - 2] = 0;
			}
			mcc_folder_help_text(view->browser, view->description, MCC_FOLDER_HELP_LENGTH);
			return;
		}
		words = mcc_maps_description(index);
		if (workshop_authors_get(mcc_maps_item_id(index), author, sizeof(author)))
		{
			wchar_t wide[WORKSHOP_AUTHORS_NAME_SIZE + 1];

			mods_wide_text(author, wide, NUMBEROF(wide));
			text_append(view->publisher, NUMBEROF(view->publisher), L"Publisher: ");
			text_append(view->publisher, NUMBEROF(view->publisher), wide);
		}
		if (view->campaign)
		{
			long profile = player_ui_get_active_player_profile_index(0);
			unsigned flags;
			short marker;

			if (profile == NONE)
				profile = player_ui_get_player1_last_used_profile_index();
			flags = mcc_progress_menu_flags(profile, mcc_maps_level_name(index), system_milliseconds());
			for (marker = 0; marker < NUMBEROF(view->finished); marker++)
				view->finished[marker] = (flags & (1u << (marker + 1))) != 0;
		}
	}
	else if (view->selected == NONE)
		words = L"No maps found in this category.";
	else if (view->format == P2P_MAP_CE)
	{
		boolean custom_sp = (kind == MAP_KIND_CUSTOM_SINGLEPLAYER);
		char const *cat = view->solo ? level_list.category : map_list.category;
		short flat = map_browse_flat(custom_sp, cat, (short)(view->first + view->selected));

		if (flat == NONE)
			words = L"Open folder to choose a map.";
		else
			words = custom_edition_maps_description(custom_edition_maps_display_index_of(custom_sp, flat));
	}
	else
	{
		long tag = tag_loaded('ustr', view->campaign ? "pc\\main_menu\\solo_level_select\\map_data" :
			"pc\\main_menu\\multiplayer_type_select\\mp_map_select\\map_data");

		if (view->solo && index >= 0 && index < NUMBER_OF_SINGLE_PLAYER_LEVELS)
		{
			memcpy(view->finished, campaign.levels[index].finished, sizeof(view->finished));
			if (index == campaign.saved_level)
				index = LEVEL_IN_PROGRESS;
		}
		if (tag != NONE)
			words = unicode_string_list_get_string(tag, index);
	}
	if (words)
	{
		ustrncpy(view->description, words, NUMBEROF(view->description) - 1);
		view->description[NUMBEROF(view->description) - 1] = 0;
	}
	/* Apply active FaberCE map_cards.toml title/description override if present */
	if (s_active_mc_id[0])
	{
		struct ui_theme_map_card_override const *mc = ui_theme_map_card_get(s_active_mc_id);

		if (mc)
		{
			if (mc->has_name && mc->display_name[0])
				mc_utf8_to_wide(mc->display_name, view->title, NUMBEROF(view->title), FALSE);
			if (mc->has_description && mc->description[0])
				mc_utf8_to_wide(mc->description, view->description, NUMBEROF(view->description), TRUE);
		}
	}
}

static void selection_rows(struct widget_instance *list, struct map_selection_view *view, short chosen)
{
	struct widget_instance *row;
	short rows = menu_map_selection_rows();

	view->port = controller_of(list);
	for (row = list->child; row && view->count < rows; row = row->next)
	{
		struct widget_instance *text;

		if (!row->visible || strncmp(row->name, "list_item_", 10))
			continue;
		text = named(row, "list_item_text", 0);
		if (text)
			view->names[view->count++] = text->parameters.text_box.text;
	}
	view->selected = chosen >= view->first && chosen < view->first + view->count ? (short)(chosen - view->first) : NONE;
	if (view->selected != NONE && view->names[view->selected])
	{
		ustrncpy(view->title, view->names[view->selected], NUMBEROF(view->title) - 1);
		view->title[NUMBEROF(view->title) - 1] = 0;
	}
}

static void gametype_selection_rules(struct map_selection_view *view, wchar_t const *rules)
{
	short used = 0;
	size_t title = ustrlen(view->title);

	if (title && !memcmp(view->title, rules, title * sizeof(wchar_t)) && rules[title] == L'\r')
		rules += title;
	while (*rules && used < NUMBEROF(view->description) - 3)
	{
		wchar_t c = *rules++;

		view->description[used++] = c;
		if ((c == L'.' && *rules && *rules <= L' ') ||
			(c == L'\n' && view->bank == GAMETYPE_BANK_OPENCE))
		{
			view->description[used++] = L'\n';
			view->description[used++] = L'\n';
		}
	}
	view->description[used] = 0;
}

static void gametype_selection_draw(struct widget_instance *list, point2d offset)
{
	struct widget_instance *description = list->parameters.list.extended_description;
	struct map_selection_view view = { 0 };
	short chosen = multiplayer.gametype_chosen;
	boolean strip = menu_map_selection_rows() < GAMETYPE_ROWS;
	wchar_t const *excl_label = NULL;
	short row;

	view.gametype = TRUE;
	view.preview_def_tag = NONE;
	view.exclusive_bank = gametype_exclusive_mode(&excl_label);
	view.exclusive_bank_label = excl_label;
	view.bank = multiplayer.bank_shown;
	view.first = multiplayer.gametype_first;
	selection_rows(list, &view, chosen);
	view.count = (short)MIN(view.count, multiplayer.bank_count - view.first);
	for (row = 0; row < view.count; row++)
	{
		short slot = multiplayer.bank[view.first + row];

		if (multiplayer.gametype_frames[slot] == NONE && (strip || row == view.selected))
		{
			struct game_variant variant;

			multiplayer.gametype_frames[slot] = playlist_profile_get(multiplayer.gametypes[slot], &variant) ?
				gametype_picture_frame(variant.game_engine_index) : GAMETYPE_FRAME_UNKNOWN;
		}
		view.pictures[row] = multiplayer.gametype_frames[slot];
	}
	if (view.selected >= 0 && view.selected < view.count)
	{
		if (multiplayer.rules_entry != chosen)
		{
			gametype_rules_text(multiplayer.gametypes[multiplayer.bank[chosen]],
				multiplayer.rules, NUMBEROF(multiplayer.rules));
			multiplayer.rules_entry = chosen;
		}
		view.locked = !strcmp(list->name, "playlist_select_list") &&
			((unsigned long)multiplayer.gametypes[multiplayer.bank[chosen]] & PLAYLIST_READ_ONLY_BIT) != 0;
		gametype_selection_rules(&view, multiplayer.rules);
	}
	else
	{
		view.selected = NONE;
		ustrncpy(view.description, L"No gametypes in this category.", NUMBEROF(view.description) - 1);
	}
	visible_set(named(description, "gametype_right_item", 0), FALSE);
	menu_map_selection_draw(&view, offset);
}

static void map_selection_draw_list(struct widget_instance *list, point2d offset, boolean solo)
{
	struct widget_instance *description = list->parameters.list.extended_description;
	short row;
	struct map_selection_view view = { 0 };
	short kind = solo ? level_list.kind : map_list.kind;
	short chosen = solo ? level_list.chosen : map_list.chosen;
	char const *category = solo ? level_list.category : map_list.category;

	if (g_forge_session_enabled && map_kind_singleplayer(kind))
		kind = (short)(kind | 1);
	view.solo = solo || g_forge_session_enabled;
	view.campaign = g_forge_session_enabled ? FALSE : map_kind_singleplayer(kind);
	view.hosting = !solo && map_list.hosting;
	view.first = solo ? level_list.first : map_list.first;
	view.format = (short)(P2P_MAP_XBOX + kind / 2);
	view.preview_def_tag = s_active_mc_pic_widget ? s_active_mc_pic_widget->definition_tag_index : NONE;
	if (map_kind_mcc(kind))
	{
		view.format = P2P_MAP_MCC;
		view.browser = solo ? &mcc_solo_browsers[mcc_solo_list.campaign] : &mcc_host_browsers[mcc_host_list.campaign];
		view.first = solo ? mcc_solo_list.first : mcc_host_list.first;
		chosen = solo ? mcc_solo_list.chosen : mcc_host_list.chosen;
	}
	else if (map_kind_yelo(kind))
	{
		view.format = 4;
		view.yelo_browser = solo ? &yelo_solo_browsers[yelo_solo_list.campaign] : &yelo_host_browsers[yelo_host_list.campaign];
		view.first = solo ? yelo_solo_list.first : yelo_host_list.first;
		chosen = solo ? yelo_solo_list.chosen : yelo_host_list.chosen;
	}
	visible_set(named(description, solo ? "replay_level_right_item" : "mp_map_right_item", 0), FALSE);
	if (map_selection_difficulty(solo))
	{
		menu_map_difficulty_draw(chosen, offset);
		return;
	}
	selection_rows(list, &view, chosen);
	for (row = 0; row < view.count; row++)
	{
		short entry = (short)(view.first + row);

		if (solo && kind == MAP_KIND_SINGLEPLAYER &&
			(entry >= NUMBER_OF_SINGLE_PLAYER_LEVELS || !campaign.levels[entry].available))
		{
			entry = LEVEL_UNAVAILABLE;
		}
		if (view.format == P2P_MAP_CE && !view.browser && !view.yelo_browser)
		{
			boolean custom_sp = (kind == MAP_KIND_CUSTOM_SINGLEPLAYER);
			short flat = map_browse_flat(custom_sp, category, entry);

			view.pictures[row] = flat == NONE ? NONE : custom_edition_maps_display_index_of(custom_sp, flat);
		}
		else
			view.pictures[row] = map_kind_display_index(kind, entry);
	}
	map_selection_description(&view, kind);
	menu_map_selection_draw(&view, offset);
}

boolean pc_menu_map_selection_draw(struct widget_instance *widget, point2d offset)
{
	struct widget_instance *parent = widget->parent;

	if (!parent || !widget->name)
		return FALSE;
	if (!strncmp(widget->name, "list_item_", 10))
		return pc_menu_map_selection_active(parent->parent);
	if (!pc_menu_map_selection_active(parent))
		return FALSE;
	if (!strcmp(widget->name, "header_select_map") && map_selection_difficulty(FALSE))
	{
		menu_map_difficulty_header(offset);
		return TRUE;
	}
	if (!strcmp(widget->name, "sel_list_desc_bkd"))
		return TRUE;
	if (!strcmp(widget->name, "gametype_select_list_2") || !strcmp(widget->name, "playlist_select_list"))
		gametype_selection_draw(widget, offset);
	else if (!strcmp(widget->name, "solo_level_select_list") || !strcmp(widget->name, "mp_map_select_list_2"))
		map_selection_draw_list(widget, offset, !strcmp(widget->name, "solo_level_select_list"));
	return FALSE;
}

/* ---- the server settings */

static void game_name_done(char const *text)
{
	short index;

	for (index = 0; text[index] && index < NUMBEROF(multiplayer.game_name) - 1; index++)
		multiplayer.game_name[index] = (wchar_t)(unsigned char)text[index];
	multiplayer.game_name[index] = 0;
}

/* Whether a network game is co-op: a campaign level or a Custom Edition
campaign map, with no game engine (set up by
ui_widget_port_cooperative_level_choose). A Custom Edition map this machine
has not is taken to be one: co-op is the only game with no game engine. */
static boolean game_cooperative(struct network_game const *game)
{
	if (game && spv3_coop_is_spv3_map(game->map.name))
		return !game->variant.game_engine_index;
	if (game && mcc_level_name(game->map.name))
		return !game->variant.game_engine_index &&
			(mcc_maps_level_campaign(game->map.name) || mcc_maps_find(game->map.name) == NONE);
	if (game && yelo_level_name(game->map.name))
		return !game->variant.game_engine_index &&
			(yelo_maps_level_campaign(game->map.name) || yelo_maps_find(game->map.name) == NONE);
	return game && !game->variant.game_engine_index &&
		(custom_edition_maps_level_campaign(game->map.name) ||
		(custom_edition_level_name(game->map.name) && custom_edition_maps_display_index(game->map.name) == NONE));
}

/* the same, for the game this machine is hosting */
static boolean hosting_cooperative(void)
{
	void *server = global_network_game_server_get();

	return server && game_cooperative(network_game_server_get_game(server));
}

boolean multiplayer_gamemode_is_ranked(void)
{
	if (game_engine_running() &&
		game_modes_variant_is_ranked(game_engine_get_variant(), game_variant_options_get()))
	{
		return TRUE;
	}
	return !hosting_cooperative() && multiplayer.gamemode == _gamemode_ranked;
}

/* Server Setup's gametype rows, which co-op hides */
static char const *const server_settings_gametype_rows[] =
{
	"op_game_type", "op_player_options", "op_item_options", "op_vehicle_options", "op_indicator_options",
	"op_team_options",
};

/* the most players a co-op game hosted starts with (maximum_players') */
#define COOPERATIVE_DEFAULT_PLAYERS 16
/* Server Setup's help for co-op's options' rows (CO-OP OPTIONS, VOICE AND
VOTING), PASSWORD's, MAP SHARING's and BOTS' (its help_strings, tools/port_settings.py) */
#define COOPERATIVE_OPTIONS_HELP 12
#define COOPERATIVE_VOICE_OPTIONS_HELP 13
#define SERVER_PASSWORD_HELP 14
#define MAP_SHARE_OPTIONS_HELP 15
#define BOTS_SETUP_HELP 16
#define FF_PLAYER_SCALE_HELP 17
#define SCORING_SETUP_HELP 18
/* (LISTING's PUBLIC on a machine with a publisher key: server_master.c) */
#define SERVER_LISTING_PUBLISHER_HELP 19

/* whether this machine has a publisher key (read as Server Setup opens) */
static boolean server_settings_publisher;
enum { SERVER_SETTINGS_VISIBLE_ROWS = 9 };
static short server_settings_first_row;

static short const ff_player_scale_percents[] =
{
	0, 5, 10, 20, 50
};

/* co-op's EXTRA ENEMIES' choices (network.coop_enemies_mode's values, as
gametype_options' coop_extra_enemies_spinner has them, in this order): its
amount's row is the choice's */
enum
{
	_cooperative_enemies_per_player,
	_cooperative_enemies_multiplier,
	_cooperative_enemies_none,
	NUMBER_OF_COOPERATIVE_ENEMIES_MODES
};

/* co-op's FRIENDLY FIRE's choices (network.coop_friendly_fire's values, as
gametype_options' coop_friendly_fire_spinner and server_start have them, in
this order) */
static short const cooperative_friendly_fire_modes[] =
{
	_friendly_fire_off, _friendly_fire_on, _friendly_fire_shields_only, _friendly_fire_explosives_only
};

/* the most players Server Setup shows and sets: the multiplayer game's, or
the co-op game's (COOPERATIVE_DEFAULT_PLAYERS the first time in each game
hosted: multiplayer_host) */
/* the count of Server Setup's choices of the most players: those up to
HOSTED_PLAYERS_LIMIT */
static short maximum_players_choices(void)
{
	short count = 0;

	while (count < NUMBEROF(maximum_players) && maximum_players[count] <= HOSTED_PLAYERS_LIMIT)
		count++;
	return count;
}

static short *server_settings_maximum_players_index(void)
{
	short index;

	if (!hosting_cooperative())
	{
		/* (the most there is, the first time) */
		if (multiplayer.maximum_players_index == NONE)
			multiplayer.maximum_players_index = (short)(maximum_players_choices() - 1);
		return &multiplayer.maximum_players_index;
	}
	if (!multiplayer.cooperative_maximum_players_set)
	{
		multiplayer.cooperative_maximum_players_index = NUMBEROF(maximum_players) - 1;
		for (index = 0; index < NUMBEROF(maximum_players); index++)
		{
			if (maximum_players[index] == COOPERATIVE_DEFAULT_PLAYERS)
				multiplayer.cooperative_maximum_players_index = index;
		}
		multiplayer.cooperative_maximum_players_set = TRUE;
	}
	return &multiplayer.cooperative_maximum_players_index;
}

/* Server Setup's LISTING, PRIVATE: the multiplayer game's (as
network.host_public started it), or co-op's, saved in network.coop_public */
static boolean server_settings_private(void)
{
	return hosting_cooperative() ? !config_boolean("network.coop_public") : multiplayer.game_private;
}

static void server_settings_private_set(boolean private_game)
{
	if (!hosting_cooperative())
		multiplayer.game_private = private_game;
	else if (private_game != server_settings_private() &&
		!config_write("network.coop_public", private_game ? "false" : "true"))
	{
		platform_log("menus: could not write network.coop_public to config.toml");
	}
}

static void setting_options_each(struct widget_instance *list, boolean save);

/* "server settings init": the game's name (player 1's, else the one given
last), the most players, the gametype's copy (once: the screen is made
again on coming back from an option's screen) */
static boolean server_settings_initialize(struct widget_instance *list)
{
	struct widget_instance *spinner = named(list, "max_players_spinner", 0);

	campaign_bots_screen_active = FALSE;
	server_settings_first_row = 0;
	/* (co-op has no gametype to edit) */
	if (!hosting_cooperative())
		gametype_setup_begin();
	if (!multiplayer.game_name[0] && player_ui_get_active_player_profile_index(0) != NONE)
	{
		struct player_profile profile;

		player_ui_get_active_player_profile(0, &profile);
		ustrncpy(multiplayer.game_name, profile.player_name, NUMBEROF(multiplayer.game_name) - 1);
	}
	if (spinner)
	{
		/* (the choices up to HOSTED_PLAYERS_LIMIT: the spinner's left and
		right wrap at its count of items) */
		spinner->parameters.list.number_of_items = (word)MIN(spinner->parameters.list.number_of_items,
			maximum_players_choices());
		*server_settings_maximum_players_index() = (short)PIN(*server_settings_maximum_players_index(), 0,
			maximum_players_choices() - 1);
		spinner->parameters.list.selected_index = *server_settings_maximum_players_index();
	}
	/* (PUBLIC or PRIVATE: this game's; the screen is made again on coming
	back from an option's screen) */
	if ((spinner = named(list, "listing_spinner", 0)) != NULL)
		spinner->parameters.list.selected_index = server_settings_private() ? 1 : 0;
	if ((spinner = named(list, "ff_player_scale_spinner", 0)) != NULL)
	{
		short pct = firefight_server_player_scale_percent_get();
		short idx, chosen = 0;

		for (idx = 0; idx < NUMBEROF(ff_player_scale_percents); idx++)
		{
			if (ff_player_scale_percents[idx] == pct)
				chosen = idx;
		}
		spinner->parameters.list.selected_index = chosen;
	}
	if ((spinner = named(list, "scoring_spinner", 0)) != NULL)
		spinner->parameters.list.selected_index = config_boolean("game.campaign_score") ? 0 : 1;
	p2p_set_hosting_public(multiplayer.mode == _multiplayer_mode_host_internet && !server_settings_private());
	{
		unsigned char public_key[SERVER_MASTER_PUBLIC_KEY_SIZE];
		char key_id[2 * SERVER_MASTER_KEY_ID_SIZE + 1];

		server_settings_publisher = server_master_publisher(public_key, key_id) != 0;
	}
	return TRUE;
}

static void wide_to_text(wchar_t const *wide, char *text, short size)
{
	short index;

	for (index = 0; wide[index] && index < size - 1; index++)
		text[index] = wide[index] < 0x80 ? (char)wide[index] : '?';
	text[index] = 0;
}

/* Keep the native row art, text and hit area together as the focus moves.
Offscreen options stay in the list so the d-pad, wheel and touch can reach them. */
static void server_settings_place_rows(struct widget_instance *list)
{
	enum { row_pitch = 30, first_top = 73 };
	struct widget_instance *row;
	short count = 0, focused = NONE, index = 0;

	for (row = list->child; row && row->next; row = row->next)
	{
		if (!row->visible)
			continue;
		if (row == list->focused_child)
			focused = count;
		count++;
	}
	if (focused != NONE)
		server_settings_first_row = PIN(server_settings_first_row,
			focused - SERVER_SETTINGS_VISIBLE_ROWS + 1, focused);
	server_settings_first_row = (short)PIN(server_settings_first_row, 0, MAX(0, count - SERVER_SETTINGS_VISIBLE_ROWS));
	for (row = list->child; row && row->next; row = row->next)
	{
		short place;

		if (!row->visible)
			continue;
		place = index++ - server_settings_first_row;
		row->vertical_offset = place >= 0 && place < SERVER_SETTINGS_VISIBLE_ROWS ? (short)(first_top + place * row_pitch) : -480;
	}
	visible_set(named(list->parent, "scroll_up_arrow", 0), server_settings_first_row > 0);
	visible_set(named(list->parent, "scroll_down_arrow", 0), server_settings_first_row + SERVER_SETTINGS_VISIBLE_ROWS < count);
}

/* A click on a scroll arrow focuses the next option beyond the visible rows. */
struct widget_instance *pc_menu_setup_scroll_target(struct widget_instance *arrow)
{
	struct widget_instance *list, *row;
	short index = 0, wanted;

	if (!arrow->parent || strcmp(arrow->parent->name, "server_settings_screen"))
		return NULL;
	if (!strcmp(arrow->name, "scroll_up_arrow"))
		wanted = server_settings_first_row - 1;
	else if (!strcmp(arrow->name, "scroll_down_arrow"))
		wanted = server_settings_first_row + SERVER_SETTINGS_VISIBLE_ROWS;
	else
		return NULL;
	if (!pc_menu_tag(arrow->definition_tag_index))
		return NULL;
	list = named(arrow->parent, "options_menu", 0);
	for (row = list ? list->child : NULL; row && row->next; row = row->next)
	{
		if (row->visible && index++ == wanted)
			return row;
	}
	return NULL;
}

/* "server settings update" */
static void server_settings_update(struct widget_instance *list)
{
	struct widget_instance *spinner = named(list, "max_players_spinner", 0);
	struct widget_instance *row = named(list, "op_server_name", 0);
	char text[TEXT_FIELD_LENGTH];

	if (spinner)
		*server_settings_maximum_players_index() = (short)PIN(spinner->parameters.list.selected_index, 0,
			maximum_players_choices() - 1);
	if ((spinner = named(list, "ff_player_scale_spinner", 0)) != NULL)
	{
		short idx = (short)PIN(spinner->parameters.list.selected_index, 0,
			NUMBEROF(ff_player_scale_percents) - 1);
		firefight_server_player_scale_percent_set(ff_player_scale_percents[idx]);
	}
	if ((spinner = named(list, "scoring_spinner", 0)) != NULL &&
		named(list, "op_scoring", 0) && named(list, "op_scoring", 0)->visible)
	{
		boolean on = spinner->parameters.list.selected_index == 0;
		if ((config_boolean("game.campaign_score") != 0) != (on != 0))
			config_write("game.campaign_score", on ? "true" : "false");
	}
	wide_to_text(multiplayer.game_name, text, sizeof(text));
	text_field_show(named(list, "server_name_value", 0), text, text_field_editing(row));
	if (multiplayer.mode == _multiplayer_mode_host_local)
		snprintf(text, sizeof(text), "NONE: A LOCAL GAME");
	else if (multiplayer.mode != _multiplayer_mode_host_internet)
		snprintf(text, sizeof(text), "NONE: A LAN GAME");
	else if (!config_boolean("network.online"))
		snprintf(text, sizeof(text), "INTERNET PLAY IS OFF (SETTINGS)");
	else if (!p2p_invite_link(text, sizeof(text)))
		snprintf(text, sizeof(text), "MADE WHEN THE GAME STARTS");
#ifdef LINK_PAGE
	/* (the Switch and the PS5 show the link as a QR code for a phone instead: invite_copy) */
	else
		snprintf(text, sizeof(text), "CLICK TO OPEN A QR WITH THE LINK");
#endif
	text_field_show(named(list, "invite_value", 0), text, FALSE);
	{
		wchar_t type[ROW_TEXT_LENGTH];

		gametype_setup_type(type);
		text_set(named(list, "game_type_value", 0), type);
	}
	settings_help(list);
	{
		struct game_variant spec_variant;
		boolean cooperative = hosting_cooperative();
		boolean is_firefight = !cooperative && player_ui_game_variant_specified(&spec_variant) &&
			spec_variant.game_engine_index == game_engine_firefight;
		boolean is_ranked = !cooperative && multiplayer.gamemode == _gamemode_ranked;
		short row;

		for (row = 0; row < NUMBEROF(server_settings_gametype_rows); row++)
		{
			boolean show_row = !cooperative && !(is_ranked && row > 0);
			visible_set(named(list, server_settings_gametype_rows[row], 0), show_row);
		}
		visible_set(named(list, "op_ff_player_scale", 0), is_firefight);
		if (is_firefight)
		{
			visible_set(named(list, "op_player_options", 0), FALSE);
			visible_set(named(list, "op_item_options", 0), FALSE);
			visible_set(named(list, "op_vehicle_options", 0), FALSE);
		}
		/* co-op's options in their place, rows opening their screens
		(tools/port_settings.py's COOP_SETUP_SCREENS), each its help */
		{
			struct widget_instance *help = list->parameters.list.extended_description;

			visible_set(named(list, "op_coop_options", 0), cooperative);
			visible_set(named(list, "op_voice_options", 0), cooperative);
			if (help && list->focused_child == named(list, "op_coop_options", 0))
				help->parameters.text_box.string_list_index = COOPERATIVE_OPTIONS_HELP;
			else if (help && list->focused_child == named(list, "op_voice_options", 0))
				help->parameters.text_box.string_list_index = COOPERATIVE_VOICE_OPTIONS_HELP;
			/* (MAP SHARING's, any game's: map_share.c) */
			else if (help && list->focused_child == named(list, "op_map_share_options", 0))
				help->parameters.text_box.string_list_index = MAP_SHARE_OPTIONS_HELP;
			else if (help && list->focused_child == named(list, "op_ff_player_scale", 0))
				help->parameters.text_box.string_list_index = FF_PLAYER_SCALE_HELP;
			else if (help && list->focused_child == named(list, "op_scoring", 0))
				help->parameters.text_box.string_list_index = SCORING_SETUP_HELP;
		}
		/* BOTS and SCORING on Server Setup (Standard Multiplayer, Firefight, and Co-op Campaign) */
		{
			boolean local = multiplayer.mode == _multiplayer_mode_host_local;
			boolean show_bots = !is_ranked;
			boolean pve_bots = cooperative || is_firefight;
			struct widget_instance *help = list->parameters.list.extended_description;

			visible_set(named(list, "op_map_share_options", 0), !local);
			visible_set(named(list, "op_bots_options", 0), show_bots);
			visible_set(named(list, "op_scoring", 0), pve_bots);
			if (help && show_bots && list->focused_child == named(list, "op_bots_options", 0))
				help->parameters.text_box.string_list_index = BOTS_SETUP_HELP;
			if (show_bots)
			{
				short max_p = maximum_players[PIN(*server_settings_maximum_players_index(), 0, NUMBEROF(maximum_players) - 1)];
				long max_bots = pve_bots ? 3L : (long)MAX(0, max_p - 1);
				long count = PIN(config_integer("bots.count"), 0, MIN((long)BOTS_MAXIMUM, max_bots));
				char const *skill = config_string("bots.skill");
				char value[64];
				short index;

				if (!count)
					snprintf(value, sizeof(value), "NONE");
				else if (pve_bots)
				{
					float pen = bots_difficulty_multiplier_penalty(bots_difficulty_from_string(skill));
					snprintf(value, sizeof(value), "%ld, %s (-%.1fX)", count, skill ? skill : "NORMAL", pen);
				}
				else
				{
					snprintf(value, sizeof(value), "%ld, %s, %s", count, skill ? skill : "NORMAL",
						config_boolean("bots.replace_on_join") ? "REPLACE" : "KEEP");
				}
				for (index = 0; value[index]; index++)
					value[index] = (char)toupper((unsigned char)value[index]);
				text_field_show(named(list, "bots_options_value", 0), value, FALSE);
			}
		}
	}
	/* LISTING (an internet game's): PUBLIC, listed in everyone's server
	browser, or PRIVATE, for this game. Its help is its choice's */
	visible_set(named(list, "op_listing", 0), multiplayer.mode == _multiplayer_mode_host_internet &&
		config_boolean("network.online") && config_boolean("network.public_lobby"));
	if ((spinner = named(list, "listing_spinner", 0)) != NULL && named(list, "op_listing", 0) &&
		named(list, "op_listing", 0)->visible)
	{
		boolean public = spinner->parameters.list.selected_index == 0;
		struct widget_instance *help = list->parameters.list.extended_description;

		server_settings_private_set(!public);
		p2p_set_hosting_public(public);
		/* (PUBLIC: through the brokers, and the master servers too with a
		publisher key) */
		if (help && list->focused_child == named(list, "op_listing", 0))
		{
			help->parameters.text_box.string_list_index = public && server_settings_publisher ?
				SERVER_LISTING_PUBLISHER_HELP : (short)(10 + spinner->parameters.list.selected_index);
		}
	}
	/* PASSWORD (a PUBLIC internet game's): its stars, NONE if it has none */
	row = named(list, "op_password", 0);
	visible_set(row, named(list, "op_listing", 0) && named(list, "op_listing", 0)->visible &&
		!server_settings_private());
	if (row && !row->visible && text_field_editing(row))
		text_field_end(FALSE);
	if (row && row->visible)
	{
		struct widget_instance *help = list->parameters.list.extended_description;
		short index;

		for (index = 0; multiplayer.game_password[index] && index < (short)sizeof(text) - 1; index++)
			text[index] = '*';
		text[index] = 0;
		text_field_show(named(list, "password_value", 0), index ? text : "NONE", text_field_editing(row));
		if (help && list->focused_child == row)
			help->parameters.text_box.string_list_index = SERVER_PASSWORD_HELP;
	}
	server_settings_place_rows(list);
}

static void server_password_done(char const *text)
{
	snprintf(multiplayer.game_password, sizeof(multiplayer.game_password), "%s", text);
}

/* "ss edit server password" (its row's A: begins, or ends) */
static boolean server_password_edit(struct widget_instance *row)
{
	if (text_field_editing(row))
	{
		text_field_end(TRUE);
		return TRUE;
	}
	text_field_begin_masked(row, multiplayer.game_password, PASSWORD_LENGTH, server_password_done);
	return TRUE;
}

/* "ss edit server name" (its row's A: begins, or ends) */
static boolean server_name_edit(struct widget_instance *row)
{
	char text[TEXT_FIELD_LENGTH];

	if (text_field_editing(row))
	{
		text_field_end(TRUE);
		return TRUE;
	}
	wide_to_text(multiplayer.game_name, text, sizeof(text));
	text_field_begin(row, text, NUMBEROF(multiplayer.game_name) - 1, game_name_done);
	return TRUE;
}

#define INVITE_QR_NAME "pc\\main_menu\\multiplayer_type_select\\server_settings\\invite_qr\\invite_qr_screen"

/* "ss copy invite": the invite link copied; on the Switch and the PS5, whose
clipboard nothing else reads, its QR code on a screen of its own
(invite_qr_draw), which only B closes ("ss invite qr back") */
static boolean invite_copy(struct widget_instance *widget, boolean *widget_deleted)
{
	char link[TEXT_FIELD_LENGTH];

	if (!p2p_invite_link(link, sizeof(link)))
		return campaign_fail();
#ifdef LINK_PAGE
	ui_play_audio_feedback_sound(SOUND_FORWARD);
	return ui_widget_port_open(widget, INVITE_QR_NAME, widget_deleted);
#else
	(void)widget;
	(void)widget_deleted;
	platform_clipboard_set(link);
	ui_play_audio_feedback_sound(SOUND_FORWARD);
	return TRUE;
#endif
}

/* "ss invite qr back" (B, the screen's one handler): back to Server Setup */
static boolean invite_qr_back(struct widget_instance *widget, boolean *widget_deleted)
{
	ui_widget_port_go_back(widget);
	*widget_deleted = TRUE;
	return TRUE;
}

/* "ss start game": the settings given the server, then the lobby */
/* the co-op game's settings, as CO-OP OPTIONS left them in config.toml
(network.coop_friendly_fire, in cooperative_friendly_fire_modes' order,
network.coop_player_collisions and network.coop_ally_friendly_fire), given
the game's server: Server Setup's START, and a dedicated server's co-op
entry (server_director.c's server_apply_entry) */
void ui_widget_port_cooperative_settings_apply(void)
{
	static char const *const friendly_fire_names[] = { "off", "on", "shields_only", "explosives_only" };
	char const *friendly_fire = config_string("network.coop_friendly_fire");
	short index;

	multiplayer.cooperative_friendly_fire = _friendly_fire_on;
	for (index = 0; friendly_fire && index < (short)NUMBEROF(friendly_fire_names); index++)
	{
		if (!strcmp(friendly_fire, friendly_fire_names[index]))
			multiplayer.cooperative_friendly_fire = cooperative_friendly_fire_modes[index];
	}
	multiplayer.cooperative_no_player_collisions = !config_boolean("network.coop_player_collisions");
	network_game_server_port_set_cooperative_friendly_fire(multiplayer.cooperative_friendly_fire);
	network_game_server_port_set_cooperative_player_collisions(!multiplayer.cooperative_no_player_collisions);
	network_game_server_port_set_cooperative_ally_friendly_fire(config_boolean("network.coop_ally_friendly_fire"));
}

static boolean server_start(void)
{
	if (text_field_editing(NULL))
		text_field_end(TRUE);
	network_game_server_port_set_settings(multiplayer.game_name,
		maximum_players[PIN(*server_settings_maximum_players_index(), 0, maximum_players_choices() - 1)]);
	/* (its listing's password: a PUBLIC internet game's, else none) */
	p2p_set_hosting_password(multiplayer.mode == _multiplayer_mode_host_internet && !server_settings_private() ?
		multiplayer.game_password : NULL);
	/* the gametype as Server Setup's options left it (co-op keeps its own,
	and its FRIENDLY FIRE) */
	if (hosting_cooperative())
	{
		gametype_setup_end();
		ui_widget_port_cooperative_settings_apply();
	}
	else if (!gametype_setup_apply())
		return campaign_fail();
	return global_network_game_server_get() != NULL;
}

/* ---- the browser (Join Game > Server Browser, LAN, Direct Link): the
games found on the LAN, or (Direct Link) from internet play's peers
(reached by an invite link, the clipboard, or Discord) */

#define JOIN_GAME_LABELS "pc\\main_menu\\multiplayer_type_select\\join_game\\join_game_ticker_labels"
enum { _join_game_label_servers = 6, _join_game_label_players, _join_game_label_page };

static boolean game_from_peer(struct advertised_game const *game)
{
	unsigned long address;

	return p2p_peer_address(game->xnaddr + 2, &address) != 0;
}

int campaign_levels_all_unlocked(void)
{
	char const *progression = config_string("game.campaign_progression");

	return progression && !_stricmp(progression, "all_unlocked");
}

/* (network_test.c's probe) whether the client's advertised game at the
index is a peer's (game_from_peer) */
boolean menu_advertised_game_from_peer(long index)
{
	void *client = global_network_game_client_get();
	struct advertised_game *games = client ? network_game_client_get_available_games(client) : NULL;

	return games && index >= 0 && index < MAXIMUM_ADVERTISED_GAMES && game_from_peer(&games[index]);
}

static boolean advertised_in_progress(struct advertised_game *game)
{
	return network_game_client_advertised_game_in_progress(global_network_game_client_get(), game);
}

static void browser_games_read(void)
{
	void *client = global_network_game_client_get();
	struct advertised_game *games = client ? network_game_client_get_available_games(client) : NULL;
	short pass, index;

	multiplayer.game_count = 0;
	if (!games || multiplayer.mode == _multiplayer_mode_server_browser)
		return;
	/* (the open games, then those under way) */
	for (pass = 0; pass < 2; pass++)
	{
		for (index = 0; index < MAXIMUM_ADVERTISED_GAMES; index++)
		{
			struct advertised_game *game = &games[index];

			if (network_game_client_advertised_game_is_valid(game) && !advertised_in_progress(game) == (pass == 0) &&
				game_from_peer(game) == (multiplayer.mode == _multiplayer_mode_direct_link) &&
				(!game->map_name[0] || spv3_coop_is_spv3_map(game->map_name) == spv3_mode_active()))
			{
				if (multiplayer.mode == _multiplayer_mode_lan)
				{
					if (multiplayer.gamemode == _gamemode_ranked)
						continue;
					if ((game->engine_type == game_engine_firefight) !=
						(multiplayer.gamemode == _gamemode_firefight || multiplayer.firefight_mode != FALSE))
					{
						continue;
					}
				}
				multiplayer.games[multiplayer.game_count++] = game;
			}
		}
	}
	if (multiplayer.game_chosen >= multiplayer.game_count)
		multiplayer.game_chosen = (short)MAX(0, multiplayer.game_count - 1);
}

static short browser_row_index(struct widget_instance *row)
{
	return row && !strncmp(row->name, "server_item_", 12) ? (short)(atoi(row->name + 12) - 1) : NONE;
}

/* unavailable campaign levels are dark blue; the ping each server row shows
(-1: none) is green under PING_GOOD milliseconds, yellow under PING_FAIR,
red above; a row's status word (JOINING, NEWER, OLDER) is yellow (marked),
and a game of another network version's row grey */
static short browser_row_pings[BROWSER_ROWS];
static boolean browser_row_marked[BROWSER_ROWS];
static boolean browser_row_greyed[BROWSER_ROWS];
enum
{
	PING_GOOD = 80,
	PING_FAIR = 160,
};
#define PING_COLOR_GOOD 0x5ED38CFFUL
#define PING_COLOR_FAIR 0xE8C547FFUL
#define PING_COLOR_POOR 0xE86A5AFFUL
#define ROW_COLOR_GREYED 0x8A8F99FFUL

/* ui_widget.c: a text's colour in place of its own: unavailable campaign
levels and the server browser's ping and status rows */
boolean pc_menu_text_color(struct widget_instance *widget, real_argb_color *color)
{
	short row = widget->parent ? browser_row_index(widget->parent) : NONE;
	short campaign_row, level;
	short ping;
	unsigned long rgba;

	if (widget->parent && widget->parent->parent && !strcmp(widget->name, "list_item_text") &&
		!strcmp(widget->parent->parent->name, "solo_level_select_list") &&
		!strncmp(widget->parent->name, "list_item_", 10) && level_list.kind == MAP_KIND_SINGLEPLAYER)
	{
		campaign_row = (short)atoi(widget->parent->name + 10);
		if (campaign_row > 0 && campaign_row < MAXIMUM_ROWS)
		{
			level = (short)(level_list.first + campaign_row - 1);
			if (level >= 0 && level < NUMBER_OF_SINGLE_PLAYER_LEVELS && !campaign.levels[level].available)
			{
				rgba = 0x0C3D70FFUL;
				color->red = (real)((rgba >> 24) & 0xFF) / 255.0f;
				color->green = (real)((rgba >> 16) & 0xFF) / 255.0f;
				color->blue = (real)((rgba >> 8) & 0xFF) / 255.0f;
				return TRUE;
			}
		}
	}
	if (row < 0 || row >= BROWSER_ROWS || strncmp(widget->name, "server_item_", 12))
		return FALSE;
	ping = browser_row_pings[row];
	if (strcmp(widget->name, "server_item_ping"))
		rgba = ROW_COLOR_GREYED;
	else if (browser_row_marked[row])
		rgba = PING_COLOR_FAIR;
	else if (ping >= 0)
		rgba = ping < PING_GOOD ? PING_COLOR_GOOD : ping < PING_FAIR ? PING_COLOR_FAIR : PING_COLOR_POOR;
	else
		rgba = ROW_COLOR_GREYED;
	if (rgba == ROW_COLOR_GREYED && !browser_row_greyed[row])
		return FALSE;
	color->red = (real)((rgba >> 24) & 0xFF) / 255.0f;
	color->green = (real)((rgba >> 16) & 0xFF) / 255.0f;
	color->blue = (real)((rgba >> 8) & 0xFF) / 255.0f;
	return TRUE;
}

/* a bar of buttons' focus, off one hidden: on its first one shown */
static void focus_off_hidden(struct widget_instance *bar)
{
	struct widget_instance *button;
	short button_index = 0;

	for (button = bar && bar->focused_child && !bar->focused_child->visible ? bar->child : NULL; button;
		button = button->next, button_index++)
	{
		if (button->visible)
		{
			bar->focused_child = button;
			bar->parameters.list.selected_index = button_index;
			break;
		}
	}
}

/* whether the browser's list's child can take focus (once visible): the
server browser's tab (its source) and column titles (its order) too */
static boolean browser_item_usable(struct widget_instance *child)
{
	return browser_row_index(child) != NONE || !strcmp(child->name, "join_game_button_bar") ||
		(multiplayer.mode == _multiplayer_mode_server_browser &&
			(!strcmp(child->name, "op_browser_mode") || !strcmp(child->name, "join_game_header")));
}

/* the browser's focus, off what cannot have it (at the start, or a row whose
game went): the first game, else the buttons (off those hidden); the row of
the game chosen is `chosen_row` (NONE: none shown) */
static void browser_focus(struct widget_instance *list, short chosen_row)
{
	char const *const choices[] = { "server_item_1", "join_game_button_bar" };
	struct widget_instance *focused = list->focused_child;
	struct widget_instance *row;
	short index;

	/* (the rows' backgrounds, as Custom Edition's: the chosen game's
	outlined in yellow, the focused one's in blue. The engine shows a list
	item's focus only on a bitmap of two frames, and theirs has three:
	normal, focused, selected) */
	for (row = list->child; row; row = row->next)
	{
		short row_index = browser_row_index(row);

		if (row_index != NONE)
			row->animation.current_frame_index = row_index == chosen_row ? 2 : row == focused ? 1 : 0;
	}
	focus_off_hidden(named(list, "join_game_button_bar", 0));
	if (focused && focused->visible && !focused->disabled)
		return;
	for (index = 0; index < NUMBEROF(choices); index++)
	{
		struct widget_instance *child;
		short child_index = 0;

		for (child = list->child; child; child = child->next, child_index++)
		{
			if (!strcmp(child->name, choices[index]) && child->visible)
			{
				list->focused_child = child;
				list->parameters.list.selected_index = child_index;
				return;
			}
		}
	}
}

static void lobby_browser_begin(void);
static void lobby_browser_modern_begin(void);
static void browser_modern_focus(struct widget_instance *list);
static void browser_stop_join(void);
static void lobby_browser_update(struct widget_instance *list);
static boolean lobby_browser_select(struct widget_instance *widget, short controller, short row,
	boolean *widget_deleted);
static void browser_list_show(struct widget_instance *screen, boolean shown);

/* "gamespy screen init": the mode's title and parts; the games' client */
static boolean browser_initialize(struct widget_instance *screen, struct event_record *event,
	boolean *widget_deleted)
{
	if (screen_is_modern(screen))
	{
		char const *const titles[] = { "header_server_browser", "header_lan", "header_direct_link" };
		struct widget_instance *list = named(screen, "join_game_items_list", 0);
		struct widget_instance *button = named(screen, "button_clipboard", 0);
		short index;

		/* pc_menus_route_layout_tag routes LAN & Direct Link through server_browser_screen too;
		preserve LAN/Direct Link mode if set by multiplayer_type_select */
		if (multiplayer.mode >= _multiplayer_mode_host_internet || multiplayer.mode < 0)
			multiplayer.mode = _multiplayer_mode_lan;
		lan_mode = multiplayer.mode == _multiplayer_mode_lan;
		server_browser_initialize(screen);
		visible_set(named(screen, "header_internet", 0), FALSE);
		for (index = 0; index < NUMBEROF(titles); index++)
			visible_set(named(screen, titles[index], 0), index == multiplayer.mode);
		visible_set(named(screen, "button_refresh", 0), multiplayer.mode == _multiplayer_mode_server_browser);
		visible_set(button, multiplayer.mode == _multiplayer_mode_direct_link);
#ifndef HALO_WEB
		if (button && multiplayer.mode == _multiplayer_mode_lan)
		{
			visible_set(button, TRUE);
			button->parameters.text_box.string_list_index = 1;
		}
#endif
		if (list)
		{
			struct widget_instance *surface = named(list, "browser_surface", 0);

			if (surface)
				surface->disabled = TRUE;
			browser_modern_focus(list);
		}
		lobby_browser_modern_begin();
		return ui_widget_port_browse(screen, event, widget_deleted);
	}
	{
	char const *title = multiplayer.mode == _multiplayer_mode_lan ? "header_lan" :
		multiplayer.mode == _multiplayer_mode_direct_link ? "header_direct_link" : "header_server_browser";
	char const *const titles[] = { "header_internet", "header_lan", "header_direct_link", "header_server_browser" };
	char const *const unused[] = { "op_browser_mode", "join_game_button_update", "join_game_button_filters" };
	boolean server_browser = multiplayer.mode == _multiplayer_mode_server_browser;
	short index;

	server_browser_initialize(screen);
	for (index = 0; index < NUMBEROF(titles); index++)
		visible_set(named(screen, titles[index], 0), !strcmp(titles[index], title));
	/* (the server browser's tab, its source of games, and FILTERS are its
	own; Update stays hidden: REFRESH does what it did) */
	for (index = 0; index < NUMBEROF(unused); index++)
		visible_set(named(screen, unused[index], 0), server_browser && index != 1);
	if (server_browser && named(screen, "browser_mode_spinner", 0))
		setting_load(named(screen, "browser_mode_spinner", 0));
#ifdef LINK_PAGE
	/* (the Switch's and the PS5's clipboard is the game's own: the link comes from the link page's QR code
	instead) */
	visible_set(named(screen, "button_clipboard", 0), FALSE);
#else
	visible_set(named(screen, "button_clipboard", 0), multiplayer.mode == _multiplayer_mode_direct_link);
#endif
	visible_set(named(screen, "join_game_button_refresh", 0), multiplayer.mode == _multiplayer_mode_server_browser);
	/* (the Switch's and the PS5's hints in the buttons' place: the mode's) */
	browser_list_show(screen, TRUE);
	{
		struct widget_instance *list = named(screen, "join_game_items_list", 0);
		struct widget_instance *child;

		/* (only the games' rows, the buttons and the server browser's tab
		and column titles take focus: not the ticker) */
		for (child = list ? list->child : NULL; child; child = child->next)
			child->disabled = !browser_item_usable(child);
		if (list)
			browser_focus(list, NONE);
	}
	visible_set(named(screen, "scroll_up_button", 0), FALSE);
	visible_set(named(screen, "scroll_down_button", 0), FALSE);
	/* (the columns' sort arrows, both of each over its title: LAN's and
	Direct Link's lists are not sorted; the server browser shows its order's,
	lobby_browser_sort_arrows) */
	for (index = 0; named(screen, "header_sort_arrows", index); index++)
		visible_set(named(screen, "header_sort_arrows", index), FALSE);
	multiplayer.game_chosen = 0;
	/* (the server browser's games are internet play's listings; joining
	one reaches its host, whose game the client then finds as Direct Link's) */
	if (multiplayer.mode == _multiplayer_mode_server_browser)
		lobby_browser_begin();
	return ui_widget_port_browse(screen, event, widget_deleted);
	}
}

/* a scenario's name without its path */
static char const *scenario_name(char const *path)
{
	char const *name = strrchr(path, '\\');

	return name ? name + 1 : path;
}

/* the campaign level whose scenario a path or name is (a network co-op
game's map), else NONE */
static short campaign_level_of(char const *map_name)
{
	short level;

	if (mcc_level_name(map_name) || yelo_level_name(map_name))
		return NONE;

	/* (a Custom Edition map, custom_maps\a30, is never one) */
	if (map_name &&
		(_strnicmp(map_name, CUSTOM_EDITION_LEVEL_NAME_PREFIX, csstrlen(CUSTOM_EDITION_LEVEL_NAME_PREFIX)) == 0 ||
		 custom_edition_level_name(map_name)))
		return NONE;
	for (level = 0; level < NUMBER_OF_SINGLE_PLAYER_LEVELS; level++)
	{
		if (!_stricmp(scenario_name(main_get_solo_level_name(level)), scenario_name(map_name)))
			return level;
	}
	return NONE;
}

/* a game's type as the browsers and lobby show it: its engine's name, or
CO-OP for one with none (network co-op: ui_widget_port_cooperative_level_choose) */
static wchar_t const *game_type_name(long engine_type)
{
	return engine_type == 0 ? L"CO-OP" : engine_names[PIN(engine_type, 0, 6)];
}

/* ... or its OpenCE gametype's kind (its advertisement's or listing's:
game_modes.h), "HC" for Hardcore in the browsers' narrow column */
static wchar_t const *game_kind_name(long engine_type, byte kind, boolean abbreviated)
{
	wchar_t const *name = game_modes_kind_name(engine_type, kind, abbreviated);

	return name ? name : game_type_name(engine_type);
}

/* an advertised (LAN, Direct Link) game's kind */
static byte advertised_game_kind(struct advertised_game *game)
{
	return network_game_client_advertised_game_kind(global_network_game_client_get(), game);
}

static char const *browser_resolve_spv3_map(
	char const *map,
	char *resolved,
	size_t size)
{
	if (!map || !map[0] || strchr(map, '\\') || strchr(map, '/'))
		return map;
	if (spv3_mode_active())
	{
		snprintf(resolved, size, SPV3_LEVEL_NAME_PREFIX "%s", map);
		if (spv3_maps_find_display_index(resolved) != NONE)
			return resolved;
	}
	return map;
}

/* a map's name as the menus show it (a campaign level's too, hosted as
network co-op; its scenario's name, if not one of theirs), from its
scenario's path or name */
static void map_display_name(char const *map_name, wchar_t *text);

void menus_map_display_name(char const *map_name, wchar_t *text, short size)
{
	wchar_t buf[ROW_TEXT_LENGTH];

	if (!text || size <= 0)
		return;
	map_display_name(map_name, buf);
	ustrncpy(text, buf, size - 1);
	text[size - 1] = 0;
}

static void map_display_name(char const *map_name, wchar_t *text)
{
	char resolved_buf[128];
	char const *resolved;
	char const *const *names;
	short index;
	short count = ui_widget_port_xbox_multiplayer_maps(&names);

	if (mcc_level_name(map_name))
	{
		short mcc_index = mcc_maps_find(map_name);

		if (mcc_index != NONE)
			ustrncpy(text, mcc_maps_name(mcc_index), ROW_TEXT_LENGTH - 1);
		else
		{
			for (index = 0; map_name[index] && index < ROW_TEXT_LENGTH - 1; index++)
				text[index] = (wchar_t)(unsigned char)map_name[index];
			text[index] = 0;
		}
		text[ROW_TEXT_LENGTH - 1] = 0;
		return;
	}
	if (yelo_level_name(map_name))
	{
		short yelo_index = yelo_maps_find(map_name);

		if (yelo_index != NONE)
			ustrncpy(text, yelo_maps_name(yelo_index), ROW_TEXT_LENGTH - 1);
		else
		{
			char const *stem = scenario_name(map_name);

			for (index = 0; stem[index] && index < ROW_TEXT_LENGTH - 1; index++)
				text[index] = (wchar_t)(unsigned char)stem[index];
			text[index] = 0;
		}
		text[ROW_TEXT_LENGTH - 1] = 0;
		return;
	}

	resolved = browser_resolve_spv3_map(map_name, resolved_buf, sizeof(resolved_buf));
	if (spv3_coop_is_spv3_map(resolved))
	{
		short di = spv3_maps_find_display_index(resolved);
		wchar_t const *name = di != NONE ? spv3_maps_name(di) : NULL;

		if (name)
		{
			ustrncpy(text, name, ROW_TEXT_LENGTH - 1);
			text[ROW_TEXT_LENGTH - 1] = 0;
			return;
		}
	}

	/* (a Custom Edition map's, if this machine has it: custom_edition_maps.c) */
	{
		short display_index = custom_edition_maps_display_index(map_name);

		if (custom_edition_level_name(map_name) || display_index != NONE)
		{
			wchar_t const *name = display_index != NONE ? custom_edition_maps_name(display_index) : NULL;

			if (name)
			{
				ustrncpy(text, name, ROW_TEXT_LENGTH - 1);
				text[ROW_TEXT_LENGTH - 1] = 0;
				return;
			}
			map_name = scenario_name(map_name);
			count = 0;
		}
	}
	for (index = 0; index < count; index++)
	{
		if (!_stricmp(scenario_name(names[index]), scenario_name(map_name)))
		{
			string_get("pc\\main_menu\\mp_map_list", index, text);
			return;
		}
	}
	if ((index = campaign_level_of(map_name)) != NONE)
	{
		string_get("pc\\main_menu\\map_list", index, text);
		return;
	}
	for (index = 0; map_name[index] && index < ROW_TEXT_LENGTH - 1; index++)
		text[index] = (wchar_t)(unsigned char)map_name[index];
	text[index] = 0;
}

static void game_map_name(struct advertised_game const *game, wchar_t *text)
{
	map_display_name(game->map_name, text);
}

/* ---- Join Game > Server Browser: internet play's public games (their
hosts' listings, p2p_lobby.c: the brokers' player-hosted games and the
master servers' dedicated servers, master_list.c). Joining one joins its
invite (as Direct Link's PASTE LINK); once its host is reached its game is
among the client's, and an A press (posted) joins it, or shows its lobby if
under way.

What it shows of them is the network.browser_* settings': the top-left tab
(ALL GAMES, DEDICATED, P2P GAMES), the Filters screen (CE's, which
Network Setup's SERVER BROWSER sets too) and the column titles, which sort
the rows (again: the other way). A game of another network version is
shown greyed, NEWER or OLDER, and is not joined. The line below the rows
says where the chosen game was listed and, while it is joined, how the join
goes (p2p_join_progress); the error panel covers the list when nothing can
be listed */

#define LOBBY_BROWSER_GAMES 256
/* milliseconds: a host not reached in this long is given up (p2p's own
wait is longer) */
#define LOBBY_BROWSER_JOIN_TIMEOUT 30000
#define BROWSER_MAP_HINT_LIFETIME 300000
/* how long the browser looks before it says it found none, and shows a
join that failed; and before it says nothing answers */
#define LOBBY_BROWSER_LOOK_TIME 6000
#define LOBBY_BROWSER_FAILED_TIME 8000
/* seconds: a clock off by more is wrong (p2p_lobby.c's retained window; the
Switch's updater says it too, host_update.c) */
#define LOBBY_BROWSER_CLOCK_TOLERANCE 600
#define LOBBY_BROWSER_UNREACHABLE_TIME 15000
/* the longest the line below the rows says it is refreshing */
#define LOBBY_BROWSER_REFRESH_TIME 10000
/* the line below the rows: two rows' worth */
#define TICKER_TEXT_LENGTH (ROW_TEXT_LENGTH * 2)
/* between the parts of the line below the rows */
#define TICKER_SEPARATOR L" \x00B7 "

/* the browser's words (tools/port_settings.py's BROWSER_WORDS, in order) */
#define BROWSER_WORDS "pc\\main_menu\\multiplayer_type_select\\join_game\\browser_words"
enum
{
	_browser_word_of,
	_browser_word_players,
	_browser_word_player,
	_browser_word_under_way,
	_browser_word_full,
	_browser_word_dedicated_by,
	_browser_word_listed_on,
	_browser_word_master,
	_browser_word_masters,
	_browser_word_dedicated_server,
	_browser_word_player_hosted,
	_browser_word_password,
	_browser_word_newer_build,
	_browser_word_older_build,
	_browser_word_asking,
	_browser_word_answered,
	_browser_word_connected,
	_browser_word_no_answer,
	_browser_word_no_route,
	_browser_word_refused_full,
	_browser_word_refused_closed,
	_browser_word_refused_banned,
	_browser_word_refused_password,
	_browser_word_refused_version,
	_browser_word_refused_token,
	_browser_word_strict_nat,
	_browser_word_online_off,
	_browser_word_lobby_off,
	_browser_word_looking,
	_browser_word_newer_games,
	_browser_word_none_found,
	_browser_word_none_match,
	_browser_word_masters_down,
	_browser_word_dedicated,
	_browser_word_joining,
	_browser_word_newer,
	_browser_word_older,
	_browser_word_failed,
	_browser_word_live,
	_browser_word_closed,
	_browser_word_error_online_off,
	_browser_word_error_unreachable,
	_browser_word_refused_name,
	_browser_word_refused_vpn,
	_browser_word_refused_vpn_blocked,
	_browser_word_refused_link,
	_browser_word_refused_link_age,
	_browser_word_refused_link_in_use,
	_browser_word_refused_vpn_master,
	_browser_word_refused_address_full,
	_browser_word_refreshing,
	_browser_word_no_favourites,
	_browser_word_favourites_full,
	_browser_word_favourites_failed,
};

/* the words p2p_join_progress gives a join that failed, and the browser's
for each */
static struct
{
	char const *reason;
	short word;
} const join_failures[] =
{
	{ "no_answer", _browser_word_no_answer },
	{ "no_route", _browser_word_no_route },
	{ "full", _browser_word_refused_full },
	{ "closed", _browser_word_refused_closed },
	{ "banned", _browser_word_refused_banned },
	{ "name", _browser_word_refused_name },
	{ "vpn", _browser_word_refused_vpn },
	{ "vpn_blocked", _browser_word_refused_vpn_blocked },
	{ "link", _browser_word_refused_link },
	{ "link_age", _browser_word_refused_link_age },
	{ "link_in_use", _browser_word_refused_link_in_use },
	{ "vpn_master", _browser_word_refused_vpn_master },
	{ "address_full", _browser_word_refused_address_full },
	{ "password", _browser_word_refused_password },
	{ "version", _browser_word_refused_version },
	{ "token", _browser_word_refused_token },
};

/* the column titles (their widgets' names) and the order each sorts by
(NONE: none; the dedicated servers' icon's is the default order) */
static struct
{
	char const *name;
	short order;
} const sort_headers[] =
{
	{ "op_sort_header_server_name", P2P_LOBBY_SORT_NAME },
	{ "op_sort_header_map", P2P_LOBBY_SORT_MAP },
	{ "op_sort_header_type", P2P_LOBBY_SORT_TYPE },
	{ "op_sort_header_players", P2P_LOBBY_SORT_PLAYERS },
	{ "op_sort_header_locked", P2P_LOBBY_SORT_LOCKED },
	{ "op_sort_header_dedicated", P2P_LOBBY_SORT_DEDICATED },
	{ "op_sort_header_classic", NONE },
	{ "op_sort_header_ping", NONE },
};

static struct
{
	char const *name;
	short order;
} const modern_sort_headers[] =
{
	{ "browser_server_name", P2P_LOBBY_SORT_NAME },
	{ "browser_map", P2P_LOBBY_SORT_MAP },
	{ "browser_type", P2P_LOBBY_SORT_TYPE },
	{ "browser_players", P2P_LOBBY_SORT_PLAYERS },
	{ "browser_bots", P2P_LOBBY_SORT_BOTS },
	{ "browser_ping", P2P_LOBBY_SORT_PING },
};

static struct
{
	char const *setting;
	wchar_t const *label;
} const browser_sources[NUMBER_OF_P2P_LOBBY_SOURCES] =
{
	{ "all", L"ALL GAMES" },
	{ "favourites", L"FAVOURITES" },
	{ "bots", L"BOTS" },
	{ "humans", L"HUMANS ONLY" },
	{ "dedicated", L"DEDICATED" },
	{ "players", L"P2P GAMES" },
	{ "coop", L"CO-OP" },
};

struct browser_map_hint
{
	byte key[P2P_LISTING_KEY_HASH_SIZE];
	char map[P2P_LISTING_MAP_SIZE + 1];
	byte format;
	unsigned long learned;
};

/* the columns the d-pad's left and right go through, as they are on the
screen, left to right (sort_headers' indices: those that sort) */
static short const sort_columns[] = { 4, 5, 0, 1, 2, 3 };

static struct
{
	struct p2p_listing games[LOBBY_BROWSER_GAMES];
	struct p2p_local_game local[MAXIMUM_ADVERTISED_GAMES];
	char local_favourites[4097];
	struct browser_view view;
	/* the games shown (of those found), the first on the rows, the one last
	focused (Join's) */
	short count, found, first, chosen;
	char changed_favourite[2 * P2P_LISTING_KEY_HASH_SIZE + 1];
	/* whether it has shown a game (the first has the focus) */
	boolean shown;
	unsigned long begin_time;
	/* the order (network.browser_sort's); the source the tab showed */
	short order;
	boolean reverse;
	/* the column the d-pad's left and right highlight, which its up and
	down sort by (a sort_columns' index; NONE: the order's) */
	short column;
	short source;
	/* the error panel was shown since the browser opened */
	boolean error_shown;
	/* a game being joined: its host, its name, since when, the controller
	that asked; ready: its game reached (the A press posted) */
	boolean joining, ready;
	unsigned long search_address, search_attempt;
	struct browser_map_hint selected_map;
	struct browser_map_hint hints[16];
	short next_hint;
	unsigned char identifier[6];
	char name[P2P_LISTING_NAME_SIZE + 1];
	unsigned long join_time;
	short controller;
	/* whether the game joined is a dedicated server's (the lobby's line) */
	boolean joining_dedicated;
	/* when the press was posted (again if it was lost) */
	unsigned long ready_time;
	/* the press was posted: the host's game may yet refuse the join, which
	the browser says when it opens again */
	boolean refusal_watched;
	/* the last that failed, when, and why (a _browser_word_*) */
	char failed_name[P2P_LISTING_NAME_SIZE + 1];
	unsigned long failed_time;
	short failed_word;
	/* a game with a password chosen: the password screen's (its own copy:
	the rows' are read again each frame), and a join it began, which the
	browser takes up again as it comes back */
	struct p2p_listing password_game;
	boolean password_joined;
	/* cached polling and Classic UI refresh tracking (avoids per-render-frame p2p_lock & widget churn) */
	unsigned long last_poll_time;
	unsigned long last_lobby_gen;
	int cached_hidden, cached_hidden_newer, cached_hidden_clock;
	boolean dirty;
	boolean ui_dirty;
	short last_ui_first, last_ui_chosen, last_ui_count;
	short last_ui_source, last_ui_order, last_ui_column;
	boolean last_ui_reverse, last_ui_joining, last_ui_ready, last_ui_masters_down;
	boolean last_ui_failed, last_ui_refreshing, last_ui_looking;
	unsigned long last_ui_dots_phase, last_ui_join_seconds;
	int last_ui_join_stage;
	short last_modern_margin, last_modern_focused, last_modern_hovered;
	short last_modern_header_focus, last_modern_nav_focus;
	boolean last_modern_internet;
} lobby_browser;

/* whether the game this machine joined last is a dedicated server's: its
advertisement's flag, or its listing's (the lobby's line, lobby_update) */
static boolean lobby_joined_dedicated;

static void lobby_browser_reset_for_mode_switch(void)
{
	csmemset(&lobby_browser, 0, sizeof(lobby_browser));
	lobby_joined_dedicated = FALSE;
}

static void lobby_dedicated_set(struct advertised_game *game, boolean listed)
{
	void *client = global_network_game_client_get();

	lobby_joined_dedicated = listed ||
		(game && client && network_game_client_advertised_game_dedicated(client, game));
}

/* one of the browser's words, of up to length characters */
static void browser_word(short word, wchar_t *text, short length)
{
	words_get(BROWSER_WORDS, word, text, length);
}

/* the word appended to the text (of size characters) */
static void text_append(wchar_t *text, short size, wchar_t const *word)
{
	size_t length = ustrlen(text);

	if ((short)length < size - 1)
		usnprintf(text + length, size - 1 - length, L"%s", word);
	text[size - 1] = 0;
}

static void text_append_word(wchar_t *text, short size, short word)
{
	wchar_t piece[TICKER_TEXT_LENGTH];

	browser_word(word, piece, NUMBEROF(piece));
	text_append(text, size, piece);
}

/* the row of the browser's chosen game, NONE if it is not on the rows */
static short browser_chosen_row(boolean modern)
{
	boolean use_lobby = modern || multiplayer.mode == _multiplayer_mode_server_browser;
	short chosen = use_lobby ? lobby_browser.chosen : multiplayer.game_chosen;
	short row = use_lobby ? (short)(chosen - lobby_browser.first) : chosen;

	return chosen < (use_lobby ? lobby_browser.count : multiplayer.game_count) && row >= 0 &&
		row < BROWSER_ROWS ? row : NONE;
}

/* the word of a join's failure (p2p_join_progress's reason), NONE if none */
static short join_failure_word(char const *reason)
{
	short index;

	for (index = 0; index < NUMBEROF(join_failures); index++)
	{
		if (!strcmp(reason, join_failures[index].reason))
			return join_failures[index].word;
	}
	return NONE;
}

/* "3h 12 min", "25 min" */
static void duration_text(long seconds, wchar_t *text, short size)
{
	long minutes = (seconds + 30) / 60;

	if (minutes >= 48 * 60)
		usnprintf(text, size - 1, L"%ld days", (minutes + 12 * 60) / (24 * 60));
	else if (minutes >= 60)
		usnprintf(text, size - 1, L"%ldh %ld min", minutes / 60, minutes % 60);
	else
		usnprintf(text, size - 1, L"%ld min", minutes);
	text[size - 1] = 0;
}

/* how far this machine's clock is off, if the platform learned it and it is
wrong (p2p_lobby_clock_offset): positive if it is behind */
static boolean lobby_browser_clock_wrong(long *offset)
{
	return p2p_lobby_clock_offset(offset) &&
		(*offset > LOBBY_BROWSER_CLOCK_TOLERANCE || *offset < -LOBBY_BROWSER_CLOCK_TOLERANCE);
}

/* whether the player has been told the clock is wrong: once a run (the
dialog closing opens the browser again, which would tell them again) */
static boolean lobby_browser_clock_warned = FALSE;

static void browser_modern_focus(struct widget_instance *list)
{
	char const *const choices[] = { "server_item_1", "join_game_button_bar" };
	struct widget_instance *focused = list->focused_child;
	short index;

	focus_off_hidden(named(list, "join_game_button_bar", 0));
	if (focused && focused->visible && !focused->disabled)
		return;
	for (index = 0; index < NUMBEROF(choices); index++)
	{
		struct widget_instance *child;
		short child_index = 0;

		for (child = list->child; child; child = child->next, child_index++)
		{
			if (!strcmp(child->name, choices[index]) && child->visible)
			{
				list->focused_child = child;
				list->parameters.list.selected_index = child_index;
				return;
			}
		}
	}
}

static void lobby_browser_modern_begin(void)
{
	long offset;
	int reverse;

	if (!lobby_browser_clock_warned && lobby_browser_clock_wrong(&offset))
	{
		static wchar_t text[256];
		wchar_t duration[32];

		duration_text(offset < 0 ? -offset : offset, duration, NUMBEROF(duration));
		lobby_browser_clock_warned = TRUE;
		usnprintf(text, NUMBEROF(text) - 1, L"This console's clock is %s %s, no games can be joined. Set the "
			L"console's date and time in the settings.", duration, offset < 0 ? L"ahead" : L"behind");
		text[NUMBEROF(text) - 1] = 0;
		platform_log("menus: the server browser opened with the clock %ld s %s", offset < 0 ? -offset : offset,
			offset < 0 ? "ahead" : "behind");
		display_error_text_deferred(text, NONE);
	}
	lobby_browser.count = 0;
	lobby_browser.found = 0;
	lobby_browser.first = 0;
	lobby_browser.chosen = 0;
	lobby_browser.shown = FALSE;
	lobby_browser.changed_favourite[0] = 0;
	lobby_browser.error_shown = FALSE;
	lobby_browser.source = P2P_LOBBY_SOURCE_ALL;
	if (multiplayer.mode == _multiplayer_mode_server_browser)
	{
		short i;
		char const *source = config_string("network.browser_source");

		for (i = 0; i < NUMBEROF(browser_sources); i++)
			if (!strcmp(source, browser_sources[i].setting))
				lobby_browser.source = i;
	}
	lobby_browser.order = (short)p2p_lobby_sort_parse(config_string("network.browser_sort"), &reverse);
	lobby_browser.reverse = reverse != 0;
	lobby_browser.column = NONE;
	lobby_browser.joining = multiplayer.mode == _multiplayer_mode_server_browser && lobby_browser.password_joined;
	lobby_browser.ready = FALSE;
	lobby_browser.password_joined = FALSE;
	lobby_browser.begin_time = system_milliseconds();
	lobby_browser.last_poll_time = 0;
	lobby_browser.last_modern_margin = -1;
	lobby_browser.dirty = TRUE;
	lobby_browser.ui_dirty = TRUE;
	if (multiplayer.mode != _multiplayer_mode_server_browser)
	{
		lobby_browser.failed_time = 0;
		return;
	}
	if (lobby_browser.refusal_watched)
	{
		char reason[16];
		int stage;
		short word;

		lobby_browser.refusal_watched = FALSE;
		p2p_join_progress(&stage, reason, sizeof(reason));
		word = stage == P2P_JOIN_FAILED ? join_failure_word(reason) : NONE;
		if (word != NONE)
		{
			csmemcpy(lobby_browser.failed_name, lobby_browser.name, sizeof(lobby_browser.failed_name));
			lobby_browser.failed_word = word;
			lobby_browser.failed_time = lobby_browser.begin_time ? lobby_browser.begin_time : 1;
		}
	}
	p2p_lobby_browse(TRUE);
}

static void browser_stop_join(void)
{
	if (lobby_browser.search_address)
	{
		network_game_client_direct_stop();
		lobby_browser.search_address = 0;
	}
	lobby_browser.joining = FALSE;
}

static void lobby_browser_begin(void)
{
	long offset;
	int reverse;

	/* (a clock that is wrong sees no game: the player told, the first time
	the browser opens) */
	if (!lobby_browser_clock_warned && lobby_browser_clock_wrong(&offset))
	{
		static wchar_t text[256];
		wchar_t duration[32];

		duration_text(offset < 0 ? -offset : offset, duration, NUMBEROF(duration));
		lobby_browser_clock_warned = TRUE;
		usnprintf(text, NUMBEROF(text) - 1, L"This console's clock is %s %s, no games can be joined. Set the "
			L"console's date and time in the settings.", duration, offset < 0 ? L"ahead" : L"behind");
		text[NUMBEROF(text) - 1] = 0;
		platform_log("menus: the server browser opened with the clock %ld s %s", offset < 0 ? -offset : offset,
			offset < 0 ? "ahead" : "behind");
		display_error_text_deferred(text, NONE);
	}
	lobby_browser.count = 0;
	lobby_browser.found = 0;
	lobby_browser.first = 0;
	lobby_browser.chosen = 0;
	lobby_browser.shown = FALSE;
	lobby_browser.error_shown = FALSE;
	lobby_browser.source = NONE;
	lobby_browser.order = (short)p2p_lobby_sort_parse(config_string("network.browser_sort"), &reverse);
	lobby_browser.reverse = reverse != 0;
	lobby_browser.column = NONE;
	/* (going on with the join the password screen began) */
	lobby_browser.joining = lobby_browser.password_joined;
	lobby_browser.ready = FALSE;
	lobby_browser.password_joined = FALSE;
	lobby_browser.begin_time = system_milliseconds();
	lobby_browser.last_poll_time = 0;
	lobby_browser.last_ui_column = -2;
	lobby_browser.dirty = TRUE;
	lobby_browser.ui_dirty = TRUE;
	/* (the host's game refused the join posted last time: why, now) */
	if (lobby_browser.refusal_watched)
	{
		char reason[16];
		int stage;
		short word;

		lobby_browser.refusal_watched = FALSE;
		p2p_join_progress(&stage, reason, sizeof(reason));
		word = stage == P2P_JOIN_FAILED ? join_failure_word(reason) : NONE;
		if (word != NONE)
		{
			csmemcpy(lobby_browser.failed_name, lobby_browser.name, sizeof(lobby_browser.failed_name));
			lobby_browser.failed_word = word;
			lobby_browser.failed_time = lobby_browser.begin_time ? lobby_browser.begin_time : 1;
		}
	}
	p2p_lobby_browse(TRUE);
}

/* "gamespy screen dispose" */
static void lobby_browser_end(void)
{
	browser_stop_join();
	lobby_browser.ready = FALSE;
	forge_set_ocem_lobby_client(0);
	p2p_lobby_browse(FALSE);
}

static void text_to_wide(char const *text, wchar_t *wide, short size)
{
	short index;

	for (index = 0; text[index] && index < size - 1; index++)
		wide[index] = (wchar_t)(unsigned char)text[index];
	wide[index] = 0;
}

/* a master server's region label as shown, in capitals (EU, NA-E) */
static void region_to_wide(char const *region, wchar_t *wide, short size)
{
	short index;

	text_to_wide(region, wide, size);
	for (index = 0; wide[index]; index++)
	{
		if (wide[index] >= 'a' && wide[index] <= 'z')
			wide[index] = (wchar_t)(wide[index] - 'a' + 'A');
	}
}

/* the games whose names are valid, as a host keeps the names of the
machines and players that join it (network_game_server_clean_name): each
name cleaned (player_name_clean), and a game whose name has nothing left
that names it left out; returns how many are left */
static short lobby_browser_valid_games(struct p2p_listing *games, short count, int policy)
{
	boolean spv3 = spv3_mode_active();
	short read;
	short written = 0;

	for (read = 0; read < count; read++)
	{
		char resolved_buf[128];
		char const *resolved_map;
		wchar_t name[P2P_LISTING_NAME_SIZE + 1];
		short index;

		if ((policy == _master_listings_masters && !games[read].master) ||
			(policy == _master_listings_brokers && games[read].master))
		{
			continue;
		}
		if (multiplayer.gamemode == _gamemode_ranked)
			continue;
		if ((games[read].engine_type == game_engine_firefight) !=
			(multiplayer.gamemode == _gamemode_firefight || multiplayer.firefight_mode != FALSE))
		{
			continue;
		}
		resolved_map = browser_resolve_spv3_map(games[read].map, resolved_buf, sizeof(resolved_buf));
		if (games[read].map[0] && spv3_coop_is_spv3_map(resolved_map) != spv3)
			continue;
		text_to_wide(games[read].name, name, NUMBEROF(name));
		if (!player_name_clean(name, NUMBEROF(name)))
			continue;
		/* (ASCII still: the listing's names are) */
		for (index = 0; name[index]; index++)
			games[read].name[index] = (char)name[index];
		games[read].name[index] = 0;
		if (written != read)
			games[written] = games[read];
		written++;
	}
	return written;
}

static char const *browser_map_level(char const *map, int format)
{
	if (format == P2P_MAP_CE)
	{
		short index = custom_edition_maps_find_name(map);

		return index == NONE ? NULL : custom_edition_maps_level_name(index);
	}
	if (format == P2P_MAP_MCC)
		return NULL;
	return map;
}

/* what a game's map is to this machine (p2p_lobby_filter): a Custom
Edition map it has not can be downloaded as it joins, if map downloads are
on (its host shares it, as hosts do unless they turned it off) */
static int lobby_browser_map_state(char const *map, int format)
{
	char resolved_buf[128];
	char const *resolved;
	char const *const *names;
	short index;
	short count;

	resolved = browser_resolve_spv3_map(map, resolved_buf, sizeof(resolved_buf));
	if (spv3_coop_is_spv3_map(resolved))
		return custom_edition_map_file_present(resolved) ? P2P_LOBBY_MAP_INSTALLED : P2P_LOBBY_MAP_MISSING;
	if (format == P2P_MAP_CE)
	{
		if (custom_edition_maps_find_name(map) != NONE)
			return P2P_LOBBY_MAP_INSTALLED;
		return config_boolean("network.map_download") ? P2P_LOBBY_MAP_DOWNLOADABLE : P2P_LOBBY_MAP_MISSING;
	}
	if (format == P2P_MAP_MCC)
		return P2P_LOBBY_MAP_MISSING;
	if (custom_edition_level_name(map))
	{
		if (custom_edition_maps_display_index(map) != NONE)
			return P2P_LOBBY_MAP_INSTALLED;
		return config_boolean("network.map_download") ? P2P_LOBBY_MAP_DOWNLOADABLE : P2P_LOBBY_MAP_MISSING;
	}
	count = ui_widget_port_xbox_multiplayer_maps(&names);
	for (index = 0; index < count; index++)
	{
		if (!_stricmp(scenario_name(names[index]), scenario_name(map)))
			return P2P_LOBBY_MAP_INSTALLED;
	}
	return campaign_level_of(map) != NONE ? P2P_LOBBY_MAP_INSTALLED : P2P_LOBBY_MAP_MISSING;
}

static char const *browser_favourites(void)
{
	return multiplayer.mode == _multiplayer_mode_server_browser ?
		config_string("network.browser_favourites") : lobby_browser.local_favourites;
}

/* the settings' choices of games shown (the tab's source: source) */
static void lobby_browser_choices(struct p2p_lobby_choices *choices, short source, char const *favourites)
{
	static char const *const engines[] = { "any", "ctf", "slayer", "oddball", "king", "race" };
	char const *maps = config_string("network.browser_maps");
	char const *engine = config_string("network.browser_gametype");
	short index;

	csmemset(choices, 0, sizeof(*choices));
	choices->source = source;
	choices->favourites = favourites;
	choices->show_empty = config_boolean("network.browser_show_empty");
	choices->show_full = config_boolean("network.browser_show_full");
	choices->engine_type = 0;
	for (index = 0; index < NUMBEROF(engines); index++)
	{
		if (!strcmp(engine, engines[index]))
			choices->engine_type = index;
	}
	choices->maps = !strcmp(maps, "no") ? P2P_LOBBY_MAPS_NO :
		!strcmp(maps, "downloadable") ? P2P_LOBBY_MAPS_DOWNLOADABLE : P2P_LOBBY_MAPS_YES;
}

/* the top-left tab: the source of the games shown (network.browser_source,
written as it changes); under network.listings = "masters" the dedicated
servers alone, under "brokers" the games players host alone (the tab and
its setting kept as they were) */
static short lobby_browser_source(struct widget_instance *list)
{
	struct widget_instance *spinner = named(list, "browser_mode_spinner", 0);
	struct pc_menu_setting *setting = spinner ? pc_menu_setting_get(spinner->definition_tag_index) : NULL;
	short source;

	if (!spinner || !setting)
		return P2P_LOBBY_SOURCE_ALL;
	/* (CE's box behind the tab, whose highlight showed it had the focus, is
	gone: its outline clashed with the screen's own. The tab is dimmed
	instead, its words and arrows, but while it has the focus) */
	spinner->alpha_modifier = list->focused_child == spinner->parent ? 1.0f : TAB_UNFOCUSED_ALPHA;
	if (master_list_policy() == _master_listings_masters)
		spinner->parameters.list.selected_index = P2P_LOBBY_SOURCE_DEDICATED;
	else if (master_list_policy() == _master_listings_brokers)
		spinner->parameters.list.selected_index = P2P_LOBBY_SOURCE_PLAYERS;
	source = (short)PIN(spinner->parameters.list.selected_index, 0, setting->value_count - 1);
	if (lobby_browser.source != NONE && source != lobby_browser.source &&
		master_list_policy() == _master_listings_both)
	{
		config_write("network.browser_source", setting->values[source]);
		/* (a list of other games: from its top) */
		lobby_browser.first = 0;
		lobby_browser.chosen = 0;
		lobby_browser.dirty = TRUE;
		lobby_browser.ui_dirty = TRUE;
	}
	lobby_browser.source = source;
	return source;
}

/* the game being joined, once its host is reached (the client's game from
it), else NULL */
static struct advertised_game *lobby_browser_joined_game(void)
{
	void *client = global_network_game_client_get();
	struct advertised_game *games = client ? network_game_client_get_available_games(client) : NULL;
	short index;

	for (index = 0; games && index < MAXIMUM_ADVERTISED_GAMES; index++)
	{
		if (network_game_client_advertised_game_is_valid(&games[index]) &&
			!memcmp(games[index].xnaddr + 2, lobby_browser.identifier, sizeof(lobby_browser.identifier)))
		{
			return &games[index];
		}
	}
	return NULL;
}

/* the focus on a game's row (0 to BROWSER_ROWS - 1) */
static void lobby_browser_focus_row(struct widget_instance *list, short row)
{
	struct widget_instance *child;
	short child_index = 0;
	char name[16];

	sprintf(name, "server_item_%d", row + 1);
	for (child = list->child; child; child = child->next, child_index++)
	{
		if (!strcmp(child->name, name))
		{
			list->focused_child = child;
			list->parameters.list.selected_index = child_index;
			return;
		}
	}
}

/* the column titles' arrows: the one the list is sorted by shows the way
(up: A to Z, or the fewest first), in white (its bitmaps' second frame: the
first, blue, is lost on the title's blue) */
/* the column highlighted: the d-pad's, else the order's */
static short lobby_browser_column(void)
{
	short index;

	if (lobby_browser.column != NONE)
		return lobby_browser.column;
	for (index = 0; index < NUMBEROF(sort_columns); index++)
	{
		if (sort_headers[sort_columns[index]].order == lobby_browser.order)
			return index;
	}
	return 0;
}

static void lobby_browser_sort_arrows(struct widget_instance *list)
{
	short index;
	short highlighted = sort_columns[lobby_browser_column()];

	for (index = 0; index < NUMBEROF(sort_headers); index++)
	{
		struct widget_instance *header = named(list, sort_headers[index].name, 0);
		struct widget_instance *arrows = named(header, "header_sort_arrows", 0);
		short order = sort_headers[index].order;
		boolean sorted = order != NONE && order == lobby_browser.order;
		/* (names, maps and types first go A to Z; players and the others
		the most first) */
		boolean up = (order == P2P_LOBBY_SORT_NAME || order == P2P_LOBBY_SORT_MAP || order == P2P_LOBBY_SORT_TYPE) !=
			lobby_browser.reverse;
		struct widget_instance *up_arrow = named(arrows, "header_sort_up_arrow", 0);
		struct widget_instance *down_arrow = named(arrows, "header_sort_down_arrow", 0);

		visible_set(arrows, sorted);
		visible_set(up_arrow, up);
		visible_set(down_arrow, !up);
		/* (the column the d-pad highlights as it is, the others dimmed, as
		the source tab while it has not the focus) */
		if (header)
			header->alpha_modifier = index == highlighted ? 1.0f : TAB_UNFOCUSED_ALPHA;
		if (up_arrow)
			up_arrow->animation.current_frame_index = 1;
		if (down_arrow)
			down_arrow->animation.current_frame_index = 1;
	}
}

/* the list and the title, hidden under a panel (their backgrounds let
them through) */
static void browser_list_show(struct widget_instance *screen, boolean shown)
{
	boolean server_browser = multiplayer.mode == _multiplayer_mode_server_browser;

	visible_set(named(screen, "join_game_items_list", 0), shown);
	visible_set(named(screen, "header_join_game", 0), shown);
	/* (the Switch's and the PS5's hints with it, the mode's: under a panel
	its own buttons are the ones to press; LAN's and Direct Link's join and
	go back alone) */
	visible_set(named(screen, "browser_hint_join", 0), shown);
	visible_set(named(screen, "browser_hint_back", 0), shown);
	visible_set(named(screen, "browser_hint_refresh", 0), shown && server_browser);
	visible_set(named(screen, "browser_hint_filters", 0), shown && server_browser);
	visible_set(named(screen, "browser_hint_mode", 0), shown && server_browser);
	visible_set(named(screen, "browser_hint_l_switch", 0), shown && server_browser);
	visible_set(named(screen, "browser_hint_r_switch", 0), shown && server_browser);
	visible_set(named(screen, "browser_hint_l_ps5", 0), shown && server_browser);
	visible_set(named(screen, "browser_hint_r_ps5", 0), shown && server_browser);
	visible_set(named(screen, "browser_hint_sort", 0), shown && server_browser);
	visible_set(named(screen, "browser_hint_dpad_switch", 0), shown && server_browser);
	visible_set(named(screen, "browser_hint_dpad_ps5", 0), shown && server_browser);
}

/* the error panel over the list, with its words (NONE: hidden, the focus
back on the list) */
static void lobby_browser_error(struct widget_instance *screen, short word)
{
	struct widget_instance *panel = named(screen, "gamespy_error_fullscreen", 0);
	struct widget_instance *list = named(screen, "join_game_items_list", 0);

	if (!panel)
		return;
	if (word != NONE)
	{
		wchar_t text[TICKER_TEXT_LENGTH];
		long tag_index = tag_loaded('ustr', BROWSER_WORDS);
		wchar_t const *string = tag_index != NONE ? unicode_string_list_get_string(tag_index, word) : NULL;

		/* (its line breaks kept: the panel's text is a box) */
		ustrncpy(text, string ? string : L"", NUMBEROF(text) - 1);
		text[NUMBEROF(text) - 1] = 0;
		text_set_length(named(panel, "error_words", 0), text, TICKER_TEXT_LENGTH);
		visible_set(named(panel, "error_text_box", 0), FALSE);
		lobby_browser.error_shown = TRUE;
		ui_play_audio_feedback_sound(SOUND_ERROR);
	}
	panel->visible = word != NONE;
	browser_list_show(screen, word == NONE);
	if (word != NONE)
		screen->focused_child = panel;
	else if (list && screen->focused_child == panel)
		screen->focused_child = list;
}

/* the Filters screen over the list (filters_show) or not: shown, it shows
the settings; its OK writes those changed ("gamespy update filter
settings"), and CANCEL or B leaves them */
static boolean setting_shown_load(struct widget_instance *spinner, struct pc_menu_setting *setting)
{
	(void)setting;
	return setting_load(spinner);
}

static void filters_show(struct widget_instance *screen, boolean show, boolean save)
{
	struct widget_instance *filters = named(screen, "filters_screen", 0);
	struct widget_instance *list = named(screen, "join_game_items_list", 0);

	if (!filters)
		return;
	if (show)
		settings_each(filters, setting_shown_load);
	else if (save && filters->visible)
	{
		settings_each(filters, setting_changed_save);
		lobby_browser.dirty = TRUE;
		lobby_browser.ui_dirty = TRUE;
	}
	filters->visible = show;
	browser_list_show(screen, !show);
	if (show)
		screen->focused_child = filters;
	else if (list && screen->focused_child == filters)
		screen->focused_child = list;
}

/* "gamespy back handler" (B) and "gamespy dismiss error/filters": a panel
over the server browser closed, if one is shown; FALSE if none is */
static boolean browser_panel_close(struct widget_instance *widget)
{
	struct widget_instance *screen = screen_of(widget);
	struct widget_instance *filters = named(screen, "filters_screen", 0);
	struct widget_instance *panel = named(screen, "gamespy_error_fullscreen", 0);

	if (filters && filters->visible)
	{
		filters_show(screen, FALSE, FALSE);
		return TRUE;
	}
	if (panel && panel->visible)
	{
		lobby_browser_error(screen, NONE);
		return TRUE;
	}
	return FALSE;
}

/* whether the server browser's source tab has the list's focus */
static boolean list_focused_tab(struct widget_instance *screen)
{
	struct widget_instance *list = named(screen, "join_game_items_list", 0);

	return list && list->focused_child && !strcmp(list->focused_child->name + MAX(0,
		(long)strlen(list->focused_child->name) - 15), "op_browser_mode");
}

/* halo_linux_source_fixups.h: the server browser's list sorts with the
d-pad's up and down (its stick goes through the rows) */
unsigned char ui_widget_port_dpad_updown_taken(void *instance)
{
	struct widget_instance *widget = instance;
	size_t length = widget && widget->name ? strlen(widget->name) : 0;

	return multiplayer.mode == _multiplayer_mode_server_browser && length >= 20 &&
		!strcmp(widget->name + length - 20, "join_game_items_list");
}

/* the server browser's buttons by the controller's, whatever row has the
focus (tools/port_settings.py: the north refreshes, the west opens the
filters, the shoulders change the source tab); nothing while a panel is up
over the list, a join is under way, or in LAN's and Direct Link's lists */
static boolean browser_shortcut(struct widget_instance *widget, char const *name)
{
	struct widget_instance *screen = screen_of(widget);
	struct widget_instance *filters = named(screen, "filters_screen", 0);
	struct widget_instance *panel = named(screen, "gamespy_error_fullscreen", 0);

	if (multiplayer.mode != _multiplayer_mode_server_browser || lobby_browser.joining ||
		(filters && filters->visible) || (panel && panel->visible))
	{
		return TRUE;
	}
	/* (the d-pad's left and right on the source tab change it, as its own
	did: the list takes them from its rows) */
	if ((!strcmp(name, "port browser column previous") || !strcmp(name, "port browser column next")) &&
		list_focused_tab(screen))
	{
		name = !strcmp(name, "port browser column next") ? "port browser mode next" : "port browser mode previous";
	}
	if (!strcmp(name, "port browser column previous") || !strcmp(name, "port browser column next"))
	{
		short count = (short)NUMBEROF(sort_columns);

		lobby_browser.column = (short)((lobby_browser_column() + (!strcmp(name, "port browser column next") ? 1 : -1) +
			count) % count);
		ui_play_audio_feedback_sound(SOUND_CURSOR);
		return TRUE;
	}
	if (!strcmp(name, "port browser sort decreasing") || !strcmp(name, "port browser sort increasing"))
	{
		short order = sort_headers[sort_columns[lobby_browser_column()]].order;
		/* (names, maps and types first go A to Z, increasing; players and
		the others the most first, decreasing: lobby_browser_sort_arrows) */
		boolean text = order == P2P_LOBBY_SORT_NAME || order == P2P_LOBBY_SORT_MAP || order == P2P_LOBBY_SORT_TYPE;
		boolean decreasing = !strcmp(name, "port browser sort decreasing");
		char text_order[32];

		lobby_browser.order = order;
		lobby_browser.reverse = text == decreasing;
		lobby_browser.dirty = TRUE;
		lobby_browser.ui_dirty = TRUE;
		p2p_lobby_sort_text(lobby_browser.order, lobby_browser.reverse, text_order, sizeof(text_order));
		config_write("network.browser_sort", text_order);
		ui_play_audio_feedback_sound(SOUND_CURSOR);
		return TRUE;
	}
	if (!strcmp(name, "port browser refresh"))
	{
		p2p_lobby_refresh();
		lobby_browser.begin_time = system_milliseconds();
		lobby_browser.last_poll_time = 0;
		lobby_browser.dirty = TRUE;
		lobby_browser.ui_dirty = TRUE;
		ui_play_audio_feedback_sound(SOUND_FORWARD);
	}
	else if (!strcmp(name, "port browser filters"))
	{
		filters_show(screen, TRUE, FALSE);
		ui_play_audio_feedback_sound(SOUND_FORWARD);
	}
	else
	{
		/* (the tab's spinner one way or the other, round; the list's update
		takes it up: lobby_browser_source) */
		struct widget_instance *spinner = named(screen, "browser_mode_spinner", 0);
		struct pc_menu_setting *setting = spinner ? pc_menu_setting_get(spinner->definition_tag_index) : NULL;
		short step = !strcmp(name, "port browser mode next") ? 1 : -1;

		if (!spinner || !setting || setting->value_count <= 0 || master_list_policy() != _master_listings_both)
			return TRUE;
		spinner->parameters.list.selected_index = (short)((spinner->parameters.list.selected_index + step +
			setting->value_count) % setting->value_count);
		ui_play_audio_feedback_sound(SOUND_CURSOR);
	}
	return TRUE;
}

/* Filters' help: its row's, for the value shown (the PC version's
cap_filter_options: empty and full servers' NO and YES, the game type's,
and missing maps' NO, YES and the port's IF DOWNLOADABLE) */
static void filters_help(struct widget_instance *list)
{
	struct widget_instance *description = list->parameters.list.extended_description;
	static struct
	{
		char const *row;
		short first;
		boolean by_value;
	} const helps[] =
	{
		{ "op_empty_servers", 0, TRUE },
		{ "op_full_servers", 2, TRUE },
		{ "op_game_type", 5, FALSE },
		{ "op_installed_maps", 9, TRUE },
	};
	struct widget_instance *row = list->focused_child;
	short index;

	if (strcmp(list->name, "filters_options_menu"))
		return;
	for (index = 0; row && description && index < NUMBEROF(helps); index++)
	{
		struct widget_instance *spinner;

		if (strcmp(row->name, helps[index].row))
			continue;
		for (spinner = row->child; spinner && spinner->type != 2 /* spinner */; spinner = spinner->next)
			;
		description->parameters.text_box.string_list_index = (short)(helps[index].first +
			(helps[index].by_value && spinner ? spinner->parameters.list.selected_index : 0));
	}
}

/* "gamespy select header": the list sorted by the column chosen; the one
it is sorted by, the other way (network.browser_sort) */
static boolean lobby_browser_sort_choose(struct widget_instance *header)
{
	boolean modern = screen_is_modern(screen_of(header));
	char text[32];
	short index;

	if (modern)
	{
		for (index = 0; index < NUMBEROF(modern_sort_headers); index++)
		{
			if (strcmp(header->name, modern_sort_headers[index].name))
				continue;
			lobby_browser.reverse = modern_sort_headers[index].order == lobby_browser.order ? !lobby_browser.reverse : FALSE;
			lobby_browser.order = modern_sort_headers[index].order;
			lobby_browser.first = lobby_browser.chosen = 0;
			lobby_browser.dirty = TRUE;
			lobby_browser.ui_dirty = TRUE;
			p2p_lobby_sort_text(lobby_browser.order, lobby_browser.reverse, text, sizeof(text));
			config_write("network.browser_sort", text);
			ui_play_audio_feedback_sound(SOUND_CURSOR);
			return TRUE;
		}
		return TRUE;
	}
	for (index = 0; index < NUMBEROF(sort_headers); index++)
	{
		if (strcmp(header->name, sort_headers[index].name))
			continue;
		if (sort_headers[index].order == NONE)
			return TRUE;
		lobby_browser.reverse = sort_headers[index].order == lobby_browser.order ? !lobby_browser.reverse : FALSE;
		lobby_browser.order = sort_headers[index].order;
		lobby_browser.dirty = TRUE;
		lobby_browser.ui_dirty = TRUE;
		p2p_lobby_sort_text(lobby_browser.order, lobby_browser.reverse, text, sizeof(text));
		config_write("network.browser_sort", text);
		ui_play_audio_feedback_sound(SOUND_CURSOR);
		return TRUE;
	}
	return TRUE;
}

/* the line below the rows of the chosen game: its players, map, type and
region, and where it was listed (or what it needs) */
static void lobby_browser_game_lines(struct p2p_listing const *game, wchar_t *players, wchar_t *rules, short size)
{
	wchar_t word[TICKER_TEXT_LENGTH], map[ROW_TEXT_LENGTH];

	usnprintf(players, size - 1, L"%d ", game->player_count);
	text_append_word(players, size, _browser_word_of);
	usnprintf(word, NUMBEROF(word) - 1, L" %d ", game->maximum_player_count);
	text_append(players, size, word);
	text_append_word(players, size, game->maximum_player_count == 1 ? _browser_word_player : _browser_word_players);
	map_display_name(game->map, map);
	text_append(players, size, TICKER_SEPARATOR);
	text_append(players, size, map);
	text_append(players, size, TICKER_SEPARATOR);
	text_append(players, size, game_kind_name(game->engine_type, game->kind, FALSE));
	if (game->region[0])
	{
		region_to_wide(game->region, word, NUMBEROF(word));
		text_append(players, size, TICKER_SEPARATOR);
		text_append(players, size, word);
	}
	if (!game->open || game->in_progress)
	{
		text_append(players, size, TICKER_SEPARATOR);
		text_append_word(players, size, !game->open ? _browser_word_full : _browser_word_under_way);
	}
	rules[0] = 0;
	if (!HALO_PORT_NETWORK_VERSION_PLAYS(game->network_version, FALSE))
	{
		text_append_word(rules, size, game->network_version > HALO_PORT_NETWORK_VERSION ?
			_browser_word_newer_build : _browser_word_older_build);
		return;
	}
	if (game->dedicated && game->master)
	{
		/* (the publisher's name, which only this line shows: an operator
		cannot pass for a server by its name) */
		text_append_word(rules, size, game->publisher[0] ? _browser_word_dedicated_by : _browser_word_dedicated_server);
		if (game->publisher[0])
		{
			text_to_wide(game->publisher, word, NUMBEROF(word));
			text_append(rules, size, L" ");
			text_append(rules, size, word);
		}
		text_append(rules, size, L", ");
		text_append_word(rules, size, _browser_word_listed_on);
		usnprintf(word, NUMBEROF(word) - 1, L" %d ", MAX(1, game->master_count));
		text_append(rules, size, word);
		text_append_word(rules, size, game->master_count > 1 ? _browser_word_masters : _browser_word_master);
	}
	else
		text_append_word(rules, size, game->dedicated ? _browser_word_dedicated_server : _browser_word_player_hosted);
	if (game->locked)
	{
		text_append(rules, size, TICKER_SEPARATOR);
		text_append_word(rules, size, _browser_word_password);
	}
}

/* whether a game's ping cell shows dots: its host timed with no ping yet,
or timed again after Refresh (a known ping stays while the two-minute probe
runs) */
static boolean browser_ping_dots(struct p2p_listing const *game)
{
	return game->probing && (game->ping < 0 || game->refreshing);
}

/* a game's ping cell (the dots without a colour: pc_menu_text_color
colours a number only) */
static void browser_ping_text(struct p2p_listing const *game, unsigned long now, wchar_t *text, short length)
{
	static wchar_t const dots[3][4] = { L".", L"..", L"..." };

	if (game->failed)
		browser_word(_browser_word_failed, text, length);
	else if (browser_ping_dots(game))
		ustrncpy(text, dots[(now / 300) % 3], length - 1);
	else if (game->ping >= 0)
		usnprintf(text, length - 1, L"%d", game->ping);
	else if (game->master && game->region[0])
		region_to_wide(game->region, text, length);
	else if (!game->open)
		browser_word(_browser_word_closed, text, length);
	else if (game->in_progress)
		browser_word(_browser_word_live, text, length);
	else
		usnprintf(text, length - 1, L"-");
}

/* whether a game Refresh asked to be timed again still waits for its ping */
static boolean browser_refreshing(void)
{
	short index;

	for (index = 0; index < lobby_browser.count; index++)
	{
		if (lobby_browser.games[index].refreshing)
			return TRUE;
	}
	return FALSE;
}

/* ---------- modern server browser navigation and display */

/* A host broadcasts at most once per 250 ms and echoes just one searcher's
nonce. A search from a temporary port also gets its own reply on older hosts. */
static struct advertised_game *lobby_browser_joined_game_modern(void)
{
	struct network_game_client *client = global_network_game_client_get();
	struct advertised_game *games;
	unsigned long address, now;
	short index;

	if (!client || !p2p_joined_listed_host() || !p2p_peer_address(lobby_browser.identifier, &address))
		return NULL;
	/* The tunnel returns a socket address. The game's transport uses host order. */
	address = SWAP4(address);
	now = system_milliseconds();
	if (lobby_browser.search_address != address &&
		(!lobby_browser.search_attempt || now - lobby_browser.search_attempt >= 1000))
	{
		lobby_browser.search_attempt = now;
		lobby_browser.search_address = network_game_client_direct_start(address) ? address : 0;
	}
	if (lobby_browser.search_address == address)
		network_game_client_direct_poll(client);

	/* Both reply paths populate the same list. Ignore earlier searches and
	advertisements from another connection, even if the identifier matches. */
	games = network_game_client_get_available_games(client);
	for (index = 0; games && index < MAXIMUM_ADVERTISED_GAMES; index++)
	{
		if (network_game_client_advertised_game_is_valid(&games[index]) &&
			(long)(games[index].update_time - lobby_browser.join_time) >= 0 &&
			network_game_client_advertised_game_address(index) == address &&
			!memcmp(games[index].xnaddr + 2, lobby_browser.identifier, sizeof(lobby_browser.identifier)))
		{
			return &games[index];
		}
	}
	return NULL;
}

static void browser_choose(struct widget_instance *list, short index, boolean focus)
{
	short row;

	if (index < 0 || index >= lobby_browser.count)
		return;
	lobby_browser.chosen = index;
	row = index % BROWSER_ROWS;
	lobby_browser.first = index - row;
	if (focus)
		lobby_browser_focus_row(list, row);
}

static void browser_favourite(struct widget_instance *widget)
{
	short row = browser_row_index(widget);
	short index = lobby_browser.first + row;
	struct p2p_listing const *game;
	char saved[4097];
	short error = NONE;

	if (row < 0 || row >= BROWSER_ROWS || index >= lobby_browser.count || lobby_browser.joining)
		return;
	game = &lobby_browser.games[index];
	if (!p2p_listing_toggle_favourite(game, browser_favourites(), saved, sizeof(saved)))
		error = _browser_word_favourites_full;
	else if (game->local)
		snprintf(lobby_browser.local_favourites, sizeof(lobby_browser.local_favourites), "%s", saved);
	else if (!config_write("network.browser_favourites", saved))
		error = _browser_word_favourites_failed;
	if (error != NONE)
	{
		csmemcpy(lobby_browser.failed_name, game->name, sizeof(lobby_browser.failed_name));
		lobby_browser.failed_time = system_milliseconds();
		lobby_browser.failed_word = error;
		ui_play_audio_feedback_sound(SOUND_ERROR);
		return;
	}
	lobby_browser.failed_time = 0;
	lobby_browser.dirty = TRUE;
	lobby_browser.ui_dirty = TRUE;
	csmemcpy(lobby_browser.changed_favourite, game->favourite_id, sizeof(game->favourite_id));
	ui_play_audio_feedback_sound(SOUND_CURSOR);
}

boolean pc_menu_browser_star_click(struct widget_instance *widget, short x)
{
	short left = lobby_browser.view.margin;
	struct widget_instance *screen;

	if (!widget)
		return FALSE;
	screen = screen_of(widget);
	if (!screen_is_modern(screen))
		return FALSE;
	if (x < left || x >= left + BROWSER_STAR_WIDTH ||
		!widget->name || browser_row_index(widget) == NONE || !pc_menu_tag(widget->definition_tag_index) ||
		!widget->parent || !widget->parent->name || strcmp(widget->parent->name, "join_game_items_list"))
	{
		return FALSE;
	}
	browser_favourite(widget);
	return TRUE;
}

static boolean browser_page(struct widget_instance *widget, struct event_record *event)
{
	boolean row = browser_row_index(widget) != NONE;
	struct widget_instance *list = row ? widget->parent : widget->parent->parent;
	short direction = strstr(widget->name, "_prev") ? -1 : 1;

	if (row)
	{
		if (event->type == 1)
			direction = event->data.stick.x < 0 ? -1 : 1;
		else
			direction = event->data.button.index == _gamepad_binary_button_dpad_left ? -1 : 1;
	}
	if (!strncmp(widget->name, "browser_source_", 15))
	{
		short count = NUMBEROF(browser_sources);

		do
		{
			lobby_browser.source = (lobby_browser.source + count + direction) % count;
		} while (multiplayer.mode != _multiplayer_mode_server_browser &&
			(lobby_browser.source == P2P_LOBBY_SOURCE_BOTS || lobby_browser.source == P2P_LOBBY_SOURCE_HUMANS));
		if (multiplayer.mode == _multiplayer_mode_server_browser)
			config_write("network.browser_source", browser_sources[lobby_browser.source].setting);
		lobby_browser.first = lobby_browser.chosen = 0;
		lobby_browser.dirty = TRUE;
		lobby_browser.ui_dirty = TRUE;
	}
	else
	{
		short first = lobby_browser.first + direction * BROWSER_ROWS;

		if (first < 0 || first >= lobby_browser.count)
			return TRUE;
		browser_choose(list, first, row);
		lobby_browser.ui_dirty = TRUE;
	}
	ui_play_audio_feedback_sound(SOUND_CURSOR);
	return TRUE;
}

void pc_menu_widget_set_size(long tag, short width, short height);

static void browser_layout(struct widget_instance *list, struct browser_view *view, boolean layout_dirty)
{
	struct widget_instance *bar, *button;
	short margin = 22 - (short)PIN((halo_screen_ui_offset_current() - 64) * 33 / 42, 0, 33);
	short width = 640 - 2 * margin;
	short i;

	view->margin = margin;
	view->header_focus = view->nav_focus = view->sorted = NONE;
	view->ascending = (lobby_browser.order == P2P_LOBBY_SORT_NAME || lobby_browser.order == P2P_LOBBY_SORT_MAP ||
		lobby_browser.order == P2P_LOBBY_SORT_TYPE || lobby_browser.order == P2P_LOBBY_SORT_PING) != lobby_browser.reverse;
	bar = named(list, "join_game_header", 0);
	for (i = 0, button = bar ? bar->child : NULL; button && i < NUMBEROF(modern_sort_headers); button = button->next, i++)
	{
		if (layout_dirty)
		{
			short left = menu_browser_edge(i, margin);

			button->horizontal_offset = left;
			pc_menu_widget_set_size(button->definition_tag_index, menu_browser_edge(i + 1, margin) - left, 27);
		}
		if (modern_sort_headers[i].order == lobby_browser.order)
			view->sorted = i;
		if (list->focused_child == bar && bar->focused_child == button)
			view->header_focus = i;
	}
	bar = named(list, "browser_navigation", 0);
	for (i = 0, button = bar ? bar->child : NULL; button; button = button->next, i++)
	{
		if (layout_dirty)
		{
			short x = i < 2 ? margin + 20 + i * 124 : 640 - margin - 104 + (i - 2) * 84;

			button->horizontal_offset = i == 1 ? margin + 36 : x - 16;
			if (i == 1)
				pc_menu_widget_set_size(button->definition_tag_index, 124, 28);
		}
		if (list->focused_child == bar && bar->focused_child == button)
			view->nav_focus = i;
	}
	if (layout_dirty)
	{
		bar = named(list, "join_game_button_bar", 0);
		/* Refresh and the connection button share the first position. */
		for (i = 0, button = bar ? bar->child : NULL; button; button = button->next, i++)
			button->horizontal_offset = i < 2 ? margin : 640 - margin - 128 - (4 - i) * 136;
		for (button = list->child; button; button = button->next)
		{
			i = browser_row_index(button);
			if (i == NONE)
				continue;
			button->horizontal_offset = margin;
			pc_menu_widget_set_size(button->definition_tag_index, width, menu_browser_row_top(i + 1) - menu_browser_row_top(i));
			button->visible = lobby_browser.first + i < lobby_browser.count;
		}
	}
}

/* The two local lists share discovery. A game reached through a tunnel
belongs to Direct Link. Keep the full level for the preview and filters,
and sort by the same map title the player sees. */
static short browser_local_games(struct p2p_listing *list)
{
	void *client = global_network_game_client_get();
	struct advertised_game *games = client ? network_game_client_get_available_games(client) : NULL;
	boolean direct = multiplayer.mode == _multiplayer_mode_direct_link;
	short index, count = 0;

	for (index = 0; games && index < MAXIMUM_ADVERTISED_GAMES; index++)
	{
		struct advertised_game *game = &games[index];
		struct p2p_listing *listing = &list[count];
		struct p2p_local_game *local = &lobby_browser.local[index];
		byte const *id = game->xnaddr + 2;
		wchar_t title[ROW_TEXT_LENGTH];

		if (!network_lobby_listing(index, local, listing) || game_from_peer(game) != direct ||
			(!direct && (listing->kind & ~0x80) == 0x46))
		{
			continue;
		}
		csmemcpy(local->key_id, game->key_id, sizeof(local->key_id));
		csmemcpy(listing->identifier, id, sizeof(listing->identifier));
		snprintf(listing->favourite_id, sizeof(listing->favourite_id), "%02x%02x%02x%02x%02x%02x",
			id[0], id[1], id[2], id[3], id[4], id[5]);
		wide_to_text(local->name, listing->name, sizeof(listing->name));
		map_display_name(local->level, title);
		wide_to_text(title, listing->map, sizeof(listing->map));
		listing->ping = direct ? (short)p2p_peer_ping(id) : NONE;
		count++;
	}
	return count;
}

static void browser_population(struct browser_view *view, struct p2p_listing const *games, short count)
{
	short i;

	view->count = count;
	view->players = view->bots = 0;
	view->games_reporting_bots = 0;
	for (i = 0; i < count; i++)
	{
		view->players += games[i].player_count;
		if (games[i].bot_count < 0)
			continue;
		view->games_reporting_bots++;
		view->bots += games[i].bot_count;
	}
}

static struct browser_map_hint *browser_find_hint(byte const *key)
{
	short i;

	for (i = 0; i < NUMBEROF(lobby_browser.hints); i++)
	{
		struct browser_map_hint *hint = &lobby_browser.hints[i];

		if (hint->format && !memcmp(hint->key, key, sizeof(hint->key)))
			return hint;
	}
	return NULL;
}

/* A host can rotate while the invite connects. Older hosts list the
scenario's leaf or the first 32 characters of an MCC title in ASCII. */
static boolean browser_map_matches(char const *map, char const *level)
{
	wchar_t const *title;
	short i;

	if (!map[0] || !level[0])
		return FALSE;
	if (!strcmp(map, scenario_name(level)))
		return TRUE;
	if (!mcc_level_name(level))
		return FALSE;
	title = mcc_server_map_title(level);
	if (!title)
		return FALSE;
	for (i = 0; i < P2P_LISTING_MAP_SIZE && title[i]; i++)
	{
		if (map[i] != player_name_character_ascii(title[i]))
			return FALSE;
	}
	return !map[i];
}

static void browser_remember_map(char const *level, unsigned long now)
{
	struct browser_map_hint *selected = &lobby_browser.selected_map;
	struct browser_map_hint *hint;

	hint = browser_find_hint(selected->key);
	if (!browser_map_matches(selected->map, level))
	{
		if (hint)
			hint->format = P2P_MAP_UNKNOWN;
		return;
	}
	if (!hint)
	{
		hint = &lobby_browser.hints[lobby_browser.next_hint++];
		if (lobby_browser.next_hint == NUMBEROF(lobby_browser.hints))
			lobby_browser.next_hint = 0;
	}
	*hint = *selected;
	hint->format = (byte)network_lobby_map_format(level);
	hint->learned = now;
}

/* Only the glyph uses a remembered format. It says nothing about which
local file to load or whether the player has the map. */
static byte browser_map_format(struct p2p_listing const *game, unsigned long now)
{
	struct browser_map_hint *hint;

	if (game->local)
		return game->map_format;
	hint = browser_find_hint(game->key_hash);
	if (hint)
	{
		if (!game->map_format && !strcmp(hint->map, game->map) && now - hint->learned < BROWSER_MAP_HINT_LIFETIME)
			return hint->format;
		hint->format = P2P_MAP_UNKNOWN;
	}
	return game->map_format;
}

static void browser_show_row(struct browser_row *row, struct p2p_listing const *game, unsigned long now)
{
	if (game->local)
		ustrncpy(row->name, game->local->name, NUMBEROF(row->name) - 1);
	else
		text_to_wide(game->name, row->name, NUMBEROF(row->name));
	row->map_format = browser_map_format(game, now);
	if (game->local)
		map_display_name(game->local->level, row->map);
	else if (game->map_format == P2P_MAP_CE || game->map_format == P2P_MAP_MCC)
		text_to_wide(game->map, row->map, NUMBEROF(row->map));
	else
		map_display_name(game->map, row->map);
	row->mode = game_kind_name(game->engine_type, game->kind, TRUE);
	row->players = game->player_count;
	row->maximum = game->maximum_player_count;
	row->bots = (short)game->bot_count;
	row->locked = game->locked;
	row->dedicated = game->dedicated;
	row->favourite = game->favourite;
	row->grey = !HALO_PORT_NETWORK_VERSION_PLAYS(game->network_version, FALSE);
	row->marked = TRUE;
	if (lobby_browser.joining && !memcmp(game->identifier, lobby_browser.identifier, 6))
		browser_word(_browser_word_joining, row->ping, NUMBEROF(row->ping));
	else if (row->grey)
		browser_word(game->network_version > HALO_PORT_NETWORK_VERSION ? _browser_word_newer : _browser_word_older,
			row->ping, NUMBEROF(row->ping));
	else
	{
		row->marked = game->failed || (game->ping >= 90 && !browser_ping_dots(game));
		if (!game->failed && !browser_ping_dots(game) && game->ping >= 0)
			usnprintf(row->ping, NUMBEROF(row->ping) - 1, L"%d ms", game->ping);
		else
			browser_ping_text(game, now, row->ping, NUMBEROF(row->ping));
	}
}

static void browser_details(struct browser_view *view, unsigned long now, int stage, boolean masters_down)
{
	short length = NUMBEROF(view->notice);
	boolean internet = multiplayer.mode == _multiplayer_mode_server_browser;
	wchar_t text[32];

	view->notice[0] = view->reason[0] = 0;
	view->map = NULL;
	view->map_display_index = NONE;
	if (lobby_browser.joining)
	{
		short word = stage == P2P_JOIN_CONNECTED ? _browser_word_connected :
			stage == P2P_JOIN_ANSWERED ? _browser_word_answered : _browser_word_asking;

		text_to_wide(lobby_browser.name, view->notice, length);
		browser_word(word, view->reason, length);
		usnprintf(text, NUMBEROF(text), L" %lu s", (now - lobby_browser.join_time) / 1000);
		text_append(view->reason, length, text);
	}
	else if (lobby_browser.failed_time && now - lobby_browser.failed_time < LOBBY_BROWSER_FAILED_TIME)
	{
		text_to_wide(lobby_browser.failed_name, view->notice, length);
		browser_word(lobby_browser.failed_word, view->reason, length);
	}
	else if (!internet && view->selected == NONE)
	{
		if (lobby_browser.source == P2P_LOBBY_SOURCE_FAVOURITES)
			browser_word(_browser_word_no_favourites, view->notice, length);
		else if (lobby_browser.found)
			browser_word(_browser_word_none_match, view->notice, length);
		else
			ustrncpy(view->notice, multiplayer.mode == _multiplayer_mode_direct_link ?
				L"Copy an invite link and PASTE LINK, or accept a Discord invite" :
				L"Looking for games on your LAN...", length - 1);
	}
	else if (internet && !config_boolean("network.online"))
		browser_word(_browser_word_online_off, view->notice, length);
	else if (internet && !config_boolean("network.public_lobby"))
		browser_word(_browser_word_lobby_off, view->notice, length);
	else if (internet && now - lobby_browser.begin_time < LOBBY_BROWSER_REFRESH_TIME && browser_refreshing())
		browser_word(_browser_word_refreshing, view->notice, length);
	else if (view->selected == NONE)
	{
		int newer = lobby_browser.cached_hidden_newer;

		if (now - lobby_browser.begin_time < LOBBY_BROWSER_LOOK_TIME)
			browser_word(_browser_word_looking, view->notice, length);
		else if (lobby_browser.source == P2P_LOBBY_SOURCE_FAVOURITES)
			browser_word(_browser_word_no_favourites, view->notice, length);
		else if (newer)
		{
			browser_word(_browser_word_newer_games, view->notice, length);
			usnprintf(text, NUMBEROF(text), L" %d", newer);
			text_append(view->notice, length, text);
		}
		else
			browser_word(lobby_browser.found ? _browser_word_none_match : _browser_word_none_found, view->notice, length);
		if (masters_down)
			browser_word(_browser_word_masters_down, view->reason, length);
	}
	else
	{
		struct p2p_listing const *game = &lobby_browser.games[lobby_browser.chosen];

		if (masters_down)
			browser_word(_browser_word_masters_down, view->reason, length);
		view->map = game->local ? game->local->level : browser_map_level(game->map, game->map_format);
		view->map_display_index = view->map ? menu_map_display_index(view->map) : NONE;
		view->mode = !game->engine_type ? L"CO-OP CAMPAIGN" :
			game->engine_type == 1 && !game->kind ? L"CAPTURE THE FLAG" :
			game->engine_type == 2 && !game->kind && game->has_teams ? L"TEAM SLAYER" :
			game_kind_name(game->engine_type, game->kind, FALSE);
		view->status = p2p_listing_full(game) ? L"Game full" :
			!game->open ? L"Closed" : game->locked ? L"Password required" :
			game->in_progress ? L"Game in progress" : L"Waiting for players";
	}
}

static void lobby_browser_modern_update(struct widget_instance *list)
{
	struct browser_view *view = &lobby_browser.view;
	struct widget_instance *screen = screen_of(list);
	short focused = browser_row_index(list->focused_child);
	unsigned long now = system_milliseconds();
	struct p2p_lobby_choices choices;
	int join_stage = P2P_JOIN_NONE;
	int masters, masters_answered, masters_asked;
	boolean internet = multiplayer.mode == _multiplayer_mode_server_browser;
	int policy = internet ? master_list_policy() : 0;
	unsigned long lobby_gen = internet ? p2p_lobby_generation() : 0;
	boolean should_poll;
	boolean masters_down = FALSE;
	boolean failed_active, refreshing_active, looking_active;
	boolean layout_dirty, modern_ui_dirty;
	boolean any_visible_probing = FALSE;
	unsigned long dots_phase = 0, join_seconds = 0;
	short margin;
	short index;

	should_poll = !internet || lobby_browser.dirty || !lobby_browser.last_poll_time ||
		(lobby_gen != lobby_browser.last_lobby_gen &&
			(now - lobby_browser.last_poll_time >= 150 || lobby_browser.count == 0)) ||
		(now - lobby_browser.last_poll_time >= 500);
	if (should_poll)
	{
		if (internet)
			lobby_browser.found = lobby_browser_valid_games(lobby_browser.games,
				(short)p2p_lobby_games(lobby_browser.games, LOBBY_BROWSER_GAMES), policy);
		else
			lobby_browser.found = browser_local_games(lobby_browser.games);
		lobby_browser_choices(&choices, lobby_browser.source, browser_favourites());
		lobby_browser.count = (short)p2p_lobby_filter(lobby_browser.games, lobby_browser.found, &choices,
			lobby_browser_map_state);
		p2p_lobby_sort(lobby_browser.games, lobby_browser.count, lobby_browser.order, lobby_browser.reverse);
		if (internet)
		{
			p2p_lobby_shown(lobby_browser.games, lobby_browser.count);
			lobby_browser.cached_hidden = p2p_lobby_hidden_games(&lobby_browser.cached_hidden_newer,
				&lobby_browser.cached_hidden_clock);
			lobby_browser.last_poll_time = now ? now : 1;
			lobby_browser.last_lobby_gen = lobby_gen;
			lobby_browser.dirty = FALSE;
		}
		lobby_browser.ui_dirty = TRUE;
	}
	if (!lobby_browser.count)
		lobby_browser.chosen = lobby_browser.first = 0;
	else if (!lobby_browser.shown)
	{
		lobby_browser.shown = TRUE;
		browser_choose(list, 0, TRUE);
	}
	else if (lobby_browser.chosen >= lobby_browser.count || lobby_browser.first + focused >= lobby_browser.count)
		browser_choose(list, lobby_browser.count - 1, focused != NONE);
	else if (focused != NONE && !ui_widget_port_hover_focused())
		lobby_browser.chosen = (short)(lobby_browser.first + focused);
	if (lobby_browser.changed_favourite[0])
	{
		for (index = 0; index < lobby_browser.count; index++)
		{
			if (!strcmp(lobby_browser.games[index].favourite_id, lobby_browser.changed_favourite))
			{
				browser_choose(list, index, TRUE);
				break;
			}
		}
		lobby_browser.changed_favourite[0] = 0;
	}
	if (internet)
	{
		if (lobby_browser.joining)
		{
			char reason[16];

			p2p_join_progress(&join_stage, reason, sizeof(reason));
			if (now - lobby_browser.join_time > LOBBY_BROWSER_JOIN_TIMEOUT || join_stage == P2P_JOIN_FAILED)
			{
				short word = join_stage == P2P_JOIN_FAILED ? join_failure_word(reason) : NONE;

				if (word == NONE)
				{
					word = (join_stage == P2P_JOIN_CONNECTED || join_stage == P2P_JOIN_ANSWERED) ?
						(p2p_nat_strict() ? _browser_word_strict_nat : _browser_word_no_route) :
						_browser_word_no_answer;
				}
				p2p_lobby_mark_failed(lobby_browser.identifier);
				csmemcpy(lobby_browser.failed_name, lobby_browser.name, sizeof(lobby_browser.failed_name));
				lobby_browser.failed_time = now ? now : 1;
				lobby_browser.failed_word = word;
				browser_stop_join();
				forge_set_ocem_lobby_client(0);
				lobby_browser.ui_dirty = TRUE;
				platform_log("menus: server browser join failed after %lu ms (%s)", now - lobby_browser.join_time,
					join_stage == P2P_JOIN_CONNECTED ? "connected, no matching game advertisement" :
					join_stage == P2P_JOIN_FAILED ? reason : "host not reached");
				ui_play_audio_feedback_sound(SOUND_ERROR);
			}
		}
		if (!lobby_browser.error_shown && !config_boolean("network.online"))
			lobby_browser_error(screen, _browser_word_error_online_off);
		master_list_counts(&masters, &masters_answered, &masters_asked);
		masters_down = policy != _master_listings_brokers && masters > 0 && masters_asked >= masters &&
			!masters_answered;
		if (!lobby_browser.error_shown && !lobby_browser.found && config_boolean("network.online") &&
			config_boolean("network.public_lobby") && now - lobby_browser.begin_time > LOBBY_BROWSER_UNREACHABLE_TIME)
		{
			boolean brokers = policy != _master_listings_masters && p2p_lobby_brokers_reached();
			boolean masters_reached = policy != _master_listings_brokers && masters > 0 && !masters_down;

			if (!brokers && !masters_reached)
				lobby_browser_error(screen, _browser_word_error_unreachable);
		}
	}
	margin = 22 - (short)PIN((halo_screen_ui_offset_current() - 64) * 33 / 42, 0, 33);
	layout_dirty = lobby_browser.ui_dirty ||
		margin != lobby_browser.last_modern_margin ||
		lobby_browser.first != lobby_browser.last_ui_first ||
		lobby_browser.count != lobby_browser.last_ui_count ||
		lobby_browser.order != lobby_browser.last_ui_order ||
		lobby_browser.reverse != lobby_browser.last_ui_reverse;
	browser_layout(list, view, layout_dirty);
	view->first = lobby_browser.first;
	view->selected = browser_chosen_row(TRUE);
	view->focused = browser_row_index(list->focused_child);
	view->hovered = ui_widget_port_hover_focused() ? focused : NONE;
	view->source = browser_sources[lobby_browser.source].label;
	failed_active = lobby_browser.failed_time && now - lobby_browser.failed_time < LOBBY_BROWSER_FAILED_TIME;
	refreshing_active = internet && now - lobby_browser.begin_time < LOBBY_BROWSER_REFRESH_TIME && browser_refreshing();
	looking_active = internet && now - lobby_browser.begin_time < LOBBY_BROWSER_LOOK_TIME;
	for (index = 0; index < BROWSER_ROWS && view->first + index < lobby_browser.count; index++)
	{
		if (browser_ping_dots(&lobby_browser.games[view->first + index]))
		{
			any_visible_probing = TRUE;
			break;
		}
	}
	dots_phase = any_visible_probing ? (now / 300) : 0;
	join_seconds = lobby_browser.joining ? (now - lobby_browser.join_time) / 1000 : 0;
	modern_ui_dirty = lobby_browser.ui_dirty ||
		lobby_browser.last_ui_first != lobby_browser.first ||
		lobby_browser.last_ui_chosen != lobby_browser.chosen ||
		lobby_browser.last_ui_count != lobby_browser.count ||
		lobby_browser.last_ui_source != lobby_browser.source ||
		lobby_browser.last_ui_order != lobby_browser.order ||
		lobby_browser.last_ui_reverse != lobby_browser.reverse ||
		lobby_browser.last_modern_internet != internet ||
		lobby_browser.last_modern_margin != margin ||
		lobby_browser.last_modern_focused != view->focused ||
		lobby_browser.last_modern_hovered != view->hovered ||
		lobby_browser.last_modern_header_focus != view->header_focus ||
		lobby_browser.last_modern_nav_focus != view->nav_focus ||
		lobby_browser.last_ui_joining != lobby_browser.joining ||
		lobby_browser.last_ui_masters_down != masters_down ||
		lobby_browser.last_ui_failed != failed_active ||
		lobby_browser.last_ui_refreshing != refreshing_active ||
		lobby_browser.last_ui_looking != looking_active ||
		lobby_browser.last_ui_dots_phase != dots_phase ||
		lobby_browser.last_ui_join_seconds != join_seconds ||
		lobby_browser.last_ui_join_stage != join_stage;
	if (modern_ui_dirty)
	{
		lobby_browser.ui_dirty = FALSE;
		lobby_browser.last_ui_first = lobby_browser.first;
		lobby_browser.last_ui_chosen = lobby_browser.chosen;
		lobby_browser.last_ui_count = lobby_browser.count;
		lobby_browser.last_ui_source = lobby_browser.source;
		lobby_browser.last_ui_order = lobby_browser.order;
		lobby_browser.last_ui_reverse = lobby_browser.reverse;
		lobby_browser.last_modern_internet = internet;
		lobby_browser.last_modern_margin = margin;
		lobby_browser.last_modern_focused = view->focused;
		lobby_browser.last_modern_hovered = view->hovered;
		lobby_browser.last_modern_header_focus = view->header_focus;
		lobby_browser.last_modern_nav_focus = view->nav_focus;
		lobby_browser.last_ui_joining = lobby_browser.joining;
		lobby_browser.last_ui_masters_down = masters_down;
		lobby_browser.last_ui_failed = failed_active;
		lobby_browser.last_ui_refreshing = refreshing_active;
		lobby_browser.last_ui_looking = looking_active;
		lobby_browser.last_ui_dots_phase = dots_phase;
		lobby_browser.last_ui_join_seconds = join_seconds;
		lobby_browser.last_ui_join_stage = join_stage;
		browser_population(view, lobby_browser.games, lobby_browser.count);
		for (index = 0; index < BROWSER_ROWS && view->first + index < view->count; index++)
			browser_show_row(&view->rows[index], &lobby_browser.games[view->first + index], now);
		browser_details(view, now, internet ? join_stage : P2P_JOIN_NONE, internet ? masters_down : FALSE);
	}
	browser_modern_focus(list);
}

/* "gamespy screen update" for the server browser: the games shown, the
rows (scrolled on at their ends), the line below them, the counts over the
titles, the titles' arrows; a join going on; the error panel */
static void lobby_browser_update(struct widget_instance *list)
{
	struct widget_instance *stats = list->parameters.list.extended_description;
	struct widget_instance *screen = screen_of(list);
	struct widget_instance *row;
	short focused = browser_row_index(list->focused_child);
	wchar_t text[TICKER_TEXT_LENGTH], rules[TICKER_TEXT_LENGTH];
	unsigned long now = system_milliseconds();
	struct p2p_lobby_choices choices;
	int join_stage = P2P_JOIN_NONE;
	int masters, masters_answered, masters_asked;
	short source = lobby_browser_source(list);
	unsigned long lobby_gen = p2p_lobby_generation();
	boolean should_poll;
	boolean masters_down;
	boolean failed_active, refreshing_active, looking_active;
	unsigned long dots_phase, join_seconds;
	short chosen;

	should_poll = lobby_browser.dirty || !lobby_browser.last_poll_time ||
		(lobby_gen != lobby_browser.last_lobby_gen &&
			(now - lobby_browser.last_poll_time >= 150 || lobby_browser.count == 0)) ||
		(now - lobby_browser.last_poll_time >= 500);
	if (should_poll)
	{
		lobby_browser.found = lobby_browser_valid_games(lobby_browser.games,
			(short)p2p_lobby_games(lobby_browser.games, LOBBY_BROWSER_GAMES), master_list_policy());
		lobby_browser_choices(&choices, source, config_string("network.browser_favourites"));
		lobby_browser.count = (short)p2p_lobby_filter(lobby_browser.games, lobby_browser.found, &choices,
			lobby_browser_map_state);
		p2p_lobby_sort(lobby_browser.games, lobby_browser.count, lobby_browser.order, lobby_browser.reverse);
		p2p_lobby_shown(lobby_browser.games, lobby_browser.count);
		lobby_browser.cached_hidden = p2p_lobby_hidden_games(&lobby_browser.cached_hidden_newer,
			&lobby_browser.cached_hidden_clock);
		lobby_browser.last_poll_time = now ? now : 1;
		lobby_browser.last_lobby_gen = lobby_gen;
		lobby_browser.dirty = FALSE;
		lobby_browser.ui_dirty = TRUE;
	}
	if (focused == BROWSER_ROWS - 1 && lobby_browser.first + BROWSER_ROWS < lobby_browser.count && list_scrolls_at_end())
	{
		lobby_browser.first++;
		lobby_browser_focus_row(list, --focused);
		lobby_browser.ui_dirty = TRUE;
	}
	else if (focused == 0 && lobby_browser.first > 0 && list_scrolls_at_end())
	{
		lobby_browser.first--;
		lobby_browser_focus_row(list, ++focused);
		lobby_browser.ui_dirty = TRUE;
	}
	lobby_browser.first = (short)PIN(lobby_browser.first, 0, MAX(0, lobby_browser.count - BROWSER_ROWS));
	/* (the first game found takes the focus from the buttons, which had it
	while there were none) */
	if (lobby_browser.count && !lobby_browser.shown)
	{
		struct widget_instance *first_row = named(list, "server_item_1", 0);

		lobby_browser.shown = TRUE;
		lobby_browser.ui_dirty = TRUE;
		if (first_row)
		{
			first_row->visible = TRUE;
			lobby_browser_focus_row(list, 0);
			focused = 0;
			lobby_browser.chosen = lobby_browser.first;
		}
	}
	if (focused != NONE && !ui_widget_port_hover_focused())
		lobby_browser.chosen = (short)(lobby_browser.first + focused);
	chosen = lobby_browser.chosen;
	/* joining: once the host is reached, its game joined (by an A press, on
	its row); given up after a while, or once p2p says it failed */
	if (lobby_browser.ready && now - lobby_browser.ready_time > 3000 &&
		now - lobby_browser.join_time <= LOBBY_BROWSER_JOIN_TIMEOUT)
	{
		lobby_browser.ready_time = now;
		ui_widget_port_post_button(lobby_browser.controller, BUTTON_A);
	}
	if (lobby_browser.joining)
	{
		char reason[16];

		p2p_join_progress(&join_stage, reason, sizeof(reason));
		if (lobby_browser.ready)
		{
			/* (its press posted: waiting for it, or for the timeout) */
			if (now - lobby_browser.join_time > LOBBY_BROWSER_JOIN_TIMEOUT)
			{
				lobby_browser.joining = lobby_browser.ready = FALSE;
				lobby_browser.ui_dirty = TRUE;
				forge_set_ocem_lobby_client(0);
			}
		}
		else if (lobby_browser_joined_game())
		{
			short index;

			lobby_browser.ready = TRUE;
			lobby_browser.refusal_watched = TRUE;
			lobby_browser.ui_dirty = TRUE;
			for (index = 0; index < lobby_browser.count; index++)
			{
				if (!memcmp(lobby_browser.games[index].identifier, lobby_browser.identifier, 6) &&
					index >= lobby_browser.first && index < lobby_browser.first + BROWSER_ROWS)
				{
					lobby_browser_focus_row(list, (short)(index - lobby_browser.first));
				}
			}
			lobby_browser.ready_time = now;
			ui_widget_port_post_button(lobby_browser.controller, BUTTON_A);
		}
		else if (now - lobby_browser.join_time > LOBBY_BROWSER_JOIN_TIMEOUT || join_stage == P2P_JOIN_FAILED)
		{
			/* (why: p2p's word, else the stage it got to. A strict NAT is
			what stops a host that answered: the router's UPnP, or a
			forwarded network.tunnel_port, lets it through) */
			short word = join_stage == P2P_JOIN_FAILED ? join_failure_word(reason) : NONE;

			if (word == NONE)
				word = join_stage == P2P_JOIN_ANSWERED ? _browser_word_no_route : _browser_word_no_answer;
			if (word == _browser_word_no_route && p2p_nat_strict())
				word = _browser_word_strict_nat;
			p2p_lobby_mark_failed(lobby_browser.identifier);
			csmemcpy(lobby_browser.failed_name, lobby_browser.name, sizeof(lobby_browser.failed_name));
			lobby_browser.failed_time = now ? now : 1;
			lobby_browser.failed_word = word;
			lobby_browser.joining = FALSE;
			lobby_browser.dirty = TRUE;
			lobby_browser.ui_dirty = TRUE;
			forge_set_ocem_lobby_client(0);
			platform_log("menus: could not reach the server browser's game %s", lobby_browser.name);
			ui_play_audio_feedback_sound(SOUND_ERROR);
		}
	}
	/* the master servers: none answered while the brokers do is told on the
	line; nothing answering at all, and internet play off, on the panel */
	if (!lobby_browser.error_shown && !config_boolean("network.online"))
		lobby_browser_error(screen, _browser_word_error_online_off);
	master_list_counts(&masters, &masters_answered, &masters_asked);
	masters_down = master_list_policy() != _master_listings_brokers && masters > 0 && masters_asked >= masters &&
		!masters_answered;
	if (!lobby_browser.error_shown && !lobby_browser.found && config_boolean("network.online") &&
		config_boolean("network.public_lobby") && now - lobby_browser.begin_time > LOBBY_BROWSER_UNREACHABLE_TIME)
	{
		boolean brokers = master_list_policy() != _master_listings_masters && p2p_lobby_brokers_reached();
		boolean masters_reached = master_list_policy() != _master_listings_brokers && masters > 0 && !masters_down;

		if (!brokers && !masters_reached)
			lobby_browser_error(screen, _browser_word_error_unreachable);
	}
	failed_active = lobby_browser.failed_time && now - lobby_browser.failed_time < LOBBY_BROWSER_FAILED_TIME;
	refreshing_active = now - lobby_browser.begin_time < LOBBY_BROWSER_REFRESH_TIME && browser_refreshing();
	looking_active = now - lobby_browser.begin_time < LOBBY_BROWSER_LOOK_TIME;
	{
		boolean any_visible_probing = FALSE;
		short ri;

		for (ri = 0; ri < BROWSER_ROWS && lobby_browser.first + ri < lobby_browser.count; ri++)
		{
			if (browser_ping_dots(&lobby_browser.games[lobby_browser.first + ri]))
			{
				any_visible_probing = TRUE;
				break;
			}
		}
		dots_phase = any_visible_probing ? (now / 300) : 0;
	}
	join_seconds = lobby_browser.joining ? (now - lobby_browser.join_time) / 1000 : 0;
	if (lobby_browser.ui_dirty ||
		lobby_browser.last_ui_first != lobby_browser.first ||
		lobby_browser.last_ui_chosen != chosen ||
		lobby_browser.last_ui_count != lobby_browser.count ||
		lobby_browser.last_ui_source != source ||
		lobby_browser.last_ui_order != lobby_browser.order ||
		lobby_browser.last_ui_column != lobby_browser.column ||
		lobby_browser.last_ui_reverse != lobby_browser.reverse ||
		lobby_browser.last_ui_joining != lobby_browser.joining ||
		lobby_browser.last_ui_ready != lobby_browser.ready ||
		lobby_browser.last_ui_masters_down != masters_down ||
		lobby_browser.last_ui_failed != failed_active ||
		lobby_browser.last_ui_refreshing != refreshing_active ||
		lobby_browser.last_ui_looking != looking_active ||
		lobby_browser.last_ui_dots_phase != dots_phase ||
		lobby_browser.last_ui_join_seconds != join_seconds ||
		lobby_browser.last_ui_join_stage != join_stage)
	{
		lobby_browser.ui_dirty = FALSE;
		lobby_browser.last_ui_first = lobby_browser.first;
		lobby_browser.last_ui_chosen = chosen;
		lobby_browser.last_ui_count = lobby_browser.count;
		lobby_browser.last_ui_source = source;
		lobby_browser.last_ui_order = lobby_browser.order;
		lobby_browser.last_ui_column = lobby_browser.column;
		lobby_browser.last_ui_reverse = lobby_browser.reverse;
		lobby_browser.last_ui_joining = lobby_browser.joining;
		lobby_browser.last_ui_ready = lobby_browser.ready;
		lobby_browser.last_ui_masters_down = masters_down;
		lobby_browser.last_ui_failed = failed_active;
		lobby_browser.last_ui_refreshing = refreshing_active;
		lobby_browser.last_ui_looking = looking_active;
		lobby_browser.last_ui_dots_phase = dots_phase;
		lobby_browser.last_ui_join_seconds = join_seconds;
		lobby_browser.last_ui_join_stage = join_stage;
	for (row = list->child; row; row = row->next)
	{
		short index = browser_row_index(row);
		short place;
		struct p2p_listing const *game;
		boolean other_version;

		if (index == NONE)
			continue;
		place = index;
		index = (short)(index + lobby_browser.first);
		row->visible = index < lobby_browser.count;
		if (index >= lobby_browser.count)
			continue;
		game = &lobby_browser.games[index];
		other_version = !HALO_PORT_NETWORK_VERSION_PLAYS(game->network_version, FALSE);
		text_to_wide(game->name, text, ROW_TEXT_LENGTH);
		text_set(named(row, "server_item_server_name", 0), text);
		map_display_name(game->map, text);
		text_set(named(row, "server_item_map", 0), text);
		text_set(named(row, "server_item_type", 0), game_kind_name(game->engine_type, game->kind, TRUE));
		usnprintf(text, ROW_TEXT_LENGTH - 1, L"%d/%d", game->player_count, game->maximum_player_count);
		text_set(named(row, "server_item_players", 0), text);
		/* (its status: JOINING, NEWER or OLDER, in yellow; its host's ping,
		once probed (p2p_lobby.c), else FAILED, CLOSED, LIVE; a master
		server's, which is not probed, its region) */
		browser_row_pings[place] = game->failed || other_version || browser_ping_dots(game) ? -1 : game->ping;
		browser_row_greyed[place] = other_version;
		browser_row_marked[place] = TRUE;
		if (lobby_browser.joining && !memcmp(game->identifier, lobby_browser.identifier, 6))
			browser_word(_browser_word_joining, text, ROW_TEXT_LENGTH);
		else if (other_version)
		{
			browser_word(game->network_version > HALO_PORT_NETWORK_VERSION ? _browser_word_newer : _browser_word_older,
				text, ROW_TEXT_LENGTH);
		}
		else
		{
			browser_row_marked[place] = FALSE;
			browser_ping_text(game, now, text, ROW_TEXT_LENGTH);
		}
		text_set(named(row, "server_item_ping", 0), text);
		/* (the lock: a game with a password; the server: a dedicated
		server's (CE's own icon). Their bitmaps' first frame is empty, the
		PC version's for none; the next is the icon, in the menus' blue) */
		{
			struct widget_instance *lock = named(row, "server_item_locked", 0);
			struct widget_instance *dedicated = named(row, "server_item_dedicated", 0);

			visible_set(lock, game->locked);
			if (lock)
				lock->animation.current_frame_index = 1;
			visible_set(dedicated, game->dedicated);
			if (dedicated)
				dedicated->animation.current_frame_index = 1;
		}
		visible_set(named(row, "server_item_classic", 0), FALSE);
	}
	/* the line below the rows: the chosen game's (or the list's state), and
	where it was listed, or how its join goes */
	{
		wchar_t name[P2P_LISTING_NAME_SIZE + 1];
		int newer = lobby_browser.cached_hidden_newer;
		int wrong_clock = lobby_browser.cached_hidden_clock;
		int hidden = lobby_browser.cached_hidden;

		text[0] = rules[0] = 0;
		if (!config_boolean("network.online"))
			browser_word(_browser_word_online_off, text, NUMBEROF(text));
		else if (!config_boolean("network.public_lobby"))
			browser_word(_browser_word_lobby_off, text, NUMBEROF(text));
		else if (refreshing_active)
			browser_word(_browser_word_refreshing, text, NUMBEROF(text));
		else if (!lobby_browser.count)
		{
			/* (an old build, or a wrong clock, sees none of the games: it
			says why; the line below counts them) */
			long offset;

			if (looking_active)
				browser_word(_browser_word_looking, text, NUMBEROF(text));
			else if (lobby_browser_clock_wrong(&offset))
			{
				wchar_t duration[32];

				duration_text(offset < 0 ? -offset : offset, duration, NUMBEROF(duration));
				usnprintf(text, NUMBEROF(text) - 1, L"The console's clock is %s %s: set it to see the games",
					duration, offset < 0 ? L"ahead" : L"behind");
			}
			else if (newer)
			{
				browser_word(_browser_word_newer_games, text, NUMBEROF(text));
				usnprintf(name, NUMBEROF(name) - 1, L" %d", newer);
				text_append(text, NUMBEROF(text), name);
			}
			else if (hidden)
				usnprintf(text, NUMBEROF(text) - 1, L"No public games this version can join");
			else
				browser_word(lobby_browser.found ? _browser_word_none_match : _browser_word_none_found, text, NUMBEROF(text));
		}
		else if (chosen < lobby_browser.count)
			lobby_browser_game_lines(&lobby_browser.games[chosen], text, rules, NUMBEROF(rules));
		if (lobby_browser.joining)
		{
			/* (its stage, and for how long: p2p_join_progress) */
			short word = join_stage == P2P_JOIN_CONNECTED || lobby_browser.ready ? _browser_word_connected :
				join_stage == P2P_JOIN_ANSWERED ? _browser_word_answered : _browser_word_asking;

			text_to_wide(lobby_browser.name, name, NUMBEROF(name));
			browser_word(word, rules, NUMBEROF(rules));
			usnprintf(text, NUMBEROF(text) - 1, L" %lu s", join_seconds);
			text_append(rules, NUMBEROF(rules), text);
			text_set_length(named(list, "ticker_rules_info", 0), rules, TICKER_TEXT_LENGTH);
			/* (the game joined's own line, wherever the focus is) */
			text[0] = 0;
			for (chosen = 0; chosen < lobby_browser.count; chosen++)
			{
				if (!memcmp(lobby_browser.games[chosen].identifier, lobby_browser.identifier, 6))
				{
					lobby_browser_game_lines(&lobby_browser.games[chosen], text, rules, NUMBEROF(rules));
					break;
				}
			}
			if (!text[0])
				ustrncpy(text, name, NUMBEROF(text) - 1);
			chosen = lobby_browser.chosen;
			text[NUMBEROF(text) - 1] = 0;
			text_set_length(named(list, "ticker_player_info", 0), text, TICKER_TEXT_LENGTH);
		}
		else
		{
			if (failed_active)
			{
				text_to_wide(lobby_browser.failed_name, text, NUMBEROF(text));
				browser_word(lobby_browser.failed_word, rules, NUMBEROF(rules));
			}
			else if (masters_down && (!lobby_browser.count ||
				(chosen < lobby_browser.count && !lobby_browser.games[chosen].dedicated)))
			{
				browser_word(_browser_word_masters_down, rules, NUMBEROF(rules));
			}
			/* (the games heard that are not shown, and why) */
			else if (hidden && config_boolean("network.online") && config_boolean("network.public_lobby"))
			{
				if (!newer || !wrong_clock)
				{
					usnprintf(rules, NUMBEROF(rules) - 1, L"%d not shown: %s", hidden,
						newer ? L"on a newer or test version" : L"their clock or this console's is wrong");
				}
				else
				{
					usnprintf(rules, NUMBEROF(rules) - 1, L"%d not shown: %d on a newer or test version, %d with a "
						L"wrong clock", hidden, newer, wrong_clock);
				}
				rules[NUMBEROF(rules) - 1] = 0;
			}
			text_set_length(named(list, "ticker_player_info", 0), text, TICKER_TEXT_LENGTH);
			text_set_length(named(list, "ticker_rules_info", 0), rules, TICKER_TEXT_LENGTH);
		}
	}
	/* the counts over the titles: the players beside the page (the tab holds
	the source), the servers and how many are dedicated */
	if (stats)
	{
		wchar_t label[ROW_TEXT_LENGTH], word[ROW_TEXT_LENGTH];
		long players = 0;
		short index, dedicated = 0;
		boolean one_page = lobby_browser.count <= BROWSER_ROWS;

		for (index = 0; index < lobby_browser.count; index++)
		{
			players += lobby_browser.games[index].player_count;
			dedicated += lobby_browser.games[index].dedicated ? 1 : 0;
		}
		/* (the page only when there are more than one, and the dedicated
		servers' count when every game is listed on one: the tab is not wide
		enough for all of them. The players as far in from the panel's left
		edge, 301, as the servers are from its right, 630 (their place is
		CE's); the page centred, at 466, between them) */
		if (named(stats, "player_count_label", 0))
			named(stats, "player_count_label", 0)->horizontal_offset = 312;
		if (named(stats, "page_count_label", 0))
			named(stats, "page_count_label", 0)->horizontal_offset = 466 - 170 / 2;
		visible_set(named(stats, "page_count_label", 0), !one_page);
		string_get(JOIN_GAME_LABELS, _join_game_label_players, label);
		usnprintf(text, ROW_TEXT_LENGTH - 1, L"%s %ld", label, players);
		text_set(named(stats, "player_count_label", 0), text);
		string_get(JOIN_GAME_LABELS, _join_game_label_page, label);
		usnprintf(text, ROW_TEXT_LENGTH - 1, L"%s %d/%d", label, chosen / BROWSER_ROWS + 1,
			MAX(1, (lobby_browser.count + BROWSER_ROWS - 1) / BROWSER_ROWS));
		text_set(named(stats, "page_count_label", 0), text);
		string_get(JOIN_GAME_LABELS, _join_game_label_servers, label);
		usnprintf(text, ROW_TEXT_LENGTH - 1, L"%s %d", label, lobby_browser.count);
		if (dedicated && one_page && lobby_browser.source == P2P_LOBBY_SOURCE_ALL)
		{
			browser_word(_browser_word_dedicated, word, NUMBEROF(word));
			usnprintf(label, ROW_TEXT_LENGTH - 1, L" (%d %s)", dedicated, word);
			text_append(text, ROW_TEXT_LENGTH, label);
		}
		text_set(named(stats, "server_count_label", 0), text);
	}
	lobby_browser_sort_arrows(list);
	}
	browser_focus(list, browser_chosen_row(FALSE));
}

/* the game's host reached by its invite (joined, once it is reached:
lobby_browser_update) */
static boolean lobby_browser_join(struct p2p_listing const *game, short controller)
{
	forge_set_ocem_lobby_client(game->network_version == OCEM_FABER_LOBBY_NETWORK_VERSION ? 1 : 0);
	if (!p2p_join_listing(game))
	{
		forge_set_ocem_lobby_client(0);
		return FALSE;
	}
	csmemcpy(lobby_browser.identifier, game->identifier, sizeof(lobby_browser.identifier));
	csmemcpy(lobby_browser.name, game->name, sizeof(lobby_browser.name));
	csmemcpy(lobby_browser.selected_map.key, game->key_hash, sizeof(game->key_hash));
	csmemcpy(lobby_browser.selected_map.map, game->map, sizeof(game->map));
	if (game->map_format)
		lobby_browser.selected_map.map[0] = 0;
	lobby_browser.search_attempt = 0;
	lobby_browser.joining = TRUE;
	lobby_browser.ready = FALSE;
	lobby_browser.refusal_watched = FALSE;
	lobby_browser.failed_time = 0;
	lobby_browser.joining_dedicated = game->dedicated != 0;
	lobby_browser.join_time = system_milliseconds();
	lobby_browser.controller = controller;
	lobby_browser.ui_dirty = TRUE;
	ui_play_audio_feedback_sound(SOUND_FORWARD);
	return TRUE;
}

/* the server browser's rows and buttons: Refresh asks the hosts and the
master servers again; Filters shows its screen; a row (or Join) joins its
game's invite, a game with a password once its screen has it, one of
another network version not at all (the player is told why); the A press
posted once its host is reached joins its game (or shows its lobby, if
under way) */
static boolean lobby_browser_select(struct widget_instance *widget, short controller, short row,
	boolean *widget_deleted)
{
	struct p2p_listing const *game;
	short index;

	/* (the press posted: whatever has the focus) */
	if (lobby_browser.ready)
	{
		struct advertised_game *found = lobby_browser_joined_game();

		lobby_browser.joining = lobby_browser.ready = FALSE;
		if (!found)
		{
			forge_set_ocem_lobby_client(0);
			return campaign_fail();
		}
		lobby_dedicated_set(found, lobby_browser.joining_dedicated);
		if (advertised_in_progress(found))
		{
			/* (player 1 joining it: others join them there) */
			if (!multiplayer_player(controller))
				return FALSE;
			csmemcpy(multiplayer.preview_key_id, found->key_id, sizeof(multiplayer.preview_key_id));
			csmemcpy(multiplayer.preview_xnaddr, found->xnaddr, sizeof(multiplayer.preview_xnaddr));
			return ui_widget_port_open(widget, PREVIEW_NAME, widget_deleted);
		}
		if (!found->open)
			return campaign_fail();
		if (!multiplayer_player(controller))
			return FALSE;
		return ui_widget_port_join(widget, found, LOBBY_NAME, 0, widget_deleted);
	}
	if (strstr(widget->name, "button_refresh"))
	{
		p2p_lobby_refresh();
		lobby_browser.begin_time = system_milliseconds();
		lobby_browser.last_poll_time = 0;
		lobby_browser.dirty = TRUE;
		lobby_browser.ui_dirty = TRUE;
		ui_play_audio_feedback_sound(SOUND_FORWARD);
		return TRUE;
	}
	if (strstr(widget->name, "button_filters"))
	{
		filters_show(screen_of(widget), TRUE, FALSE);
		ui_play_audio_feedback_sound(SOUND_FORWARD);
		return TRUE;
	}
	if (row == NONE && !strstr(widget->name, "button_join"))
		return TRUE;
	if (lobby_browser.joining)
		return TRUE;
	index = row != NONE ? (short)(lobby_browser.first + row) : lobby_browser.chosen;
	if (index >= lobby_browser.count)
		return campaign_fail();
	game = &lobby_browser.games[index];
	if (!HALO_PORT_NETWORK_VERSION_PLAYS(game->network_version, FALSE))
	{
		network_game_client_tell_version(game->network_version, TRUE);
		return campaign_fail();
	}
	if (!game->open || !config_boolean("network.online"))
		return campaign_fail();
	/* (a game with a password: its screen asks for it, then joins) */
	if (game->locked)
	{
		lobby_browser.password_game = *game;
		lobby_browser.controller = controller;
		return ui_widget_port_open(widget, PASSWORD_NAME, widget_deleted);
	}
	return lobby_browser_join(game, controller) || campaign_fail();
}

static void preview_reset(void)
{
	network_preview_reset();
	csmemset(&multiplayer.preview_pages, 0, sizeof(multiplayer.preview_pages));
	multiplayer.preview = NULL;
}

/* (player 1 joins locally before the others pick their profiles here) */
static boolean preview_open(struct widget_instance *widget, struct advertised_game const *game,
	short controller, unsigned long direct_address, boolean *widget_deleted)
{
	if (!multiplayer_player(controller))
		return FALSE;
	preview_reset();
	csmemcpy(multiplayer.preview_key_id, game->key_id, sizeof(multiplayer.preview_key_id));
	csmemcpy(multiplayer.preview_xnaddr, game->xnaddr, sizeof(multiplayer.preview_xnaddr));
	if (!ui_widget_port_open(widget, PREVIEW_NAME, widget_deleted))
		return FALSE;
	multiplayer.preview_address = direct_address;
	return TRUE;
}

/* A search may have reused the slot since the player chose this row. */
static struct advertised_game *browser_local_game(struct p2p_listing const *listing)
{
	void *client = global_network_game_client_get();
	struct advertised_game *games = client ? network_game_client_get_available_games(client) : NULL;
	struct p2p_local_game const *local = listing->local;
	struct advertised_game *game;

	if (!games || !local || local->index < 0 || local->index >= MAXIMUM_ADVERTISED_GAMES)
		return NULL;
	game = &games[local->index];
	if (!network_game_client_advertised_game_is_valid(game) ||
		memcmp(game->key_id, local->key_id, sizeof(local->key_id)) ||
		memcmp(game->xnaddr + 2, listing->identifier, sizeof(listing->identifier)) ||
		game_from_peer(game) != (multiplayer.mode == _multiplayer_mode_direct_link))
	{
		return NULL;
	}
	return game;
}

static boolean browser_join_game(struct widget_instance *widget, short controller, struct advertised_game *game,
	boolean dedicated, boolean *widget_deleted)
{
	if (!game)
		return campaign_fail();
	lobby_dedicated_set(game, dedicated);
	if (advertised_in_progress(game))
	{
		/* The preview keeps the search alive until JOIN GAME or BACK. */
		unsigned long address = lobby_browser.search_address;

		lobby_browser.search_address = 0;
		if (preview_open(widget, game, controller, address, widget_deleted))
			return TRUE;
		if (address)
			network_game_client_direct_stop();
		return FALSE;
	}
	if (!game->open)
		return campaign_fail();
	if (!multiplayer_player(controller))
		return FALSE;
	return ui_widget_port_join(widget, game, LOBBY_NAME, 0, widget_deleted);
}

static boolean lobby_browser_modern_select(struct widget_instance *widget, short controller, short row,
	boolean *widget_deleted)
{
	struct p2p_listing const *game;
	short index;

	if (multiplayer.mode == _multiplayer_mode_server_browser && !strcmp(widget->name, "button_refresh"))
	{
		p2p_lobby_refresh();
		lobby_browser.begin_time = system_milliseconds();
		lobby_browser.last_poll_time = 0;
		lobby_browser.dirty = TRUE;
		lobby_browser.ui_dirty = TRUE;
		ui_play_audio_feedback_sound(SOUND_FORWARD);
		return TRUE;
	}
	if (strstr(widget->name, "button_filters"))
	{
		filters_show(screen_of(widget), TRUE, FALSE);
		ui_play_audio_feedback_sound(SOUND_FORWARD);
		return TRUE;
	}
	if (row == NONE && !strstr(widget->name, "button_join"))
		return TRUE;
	if (lobby_browser.joining)
		return TRUE;
	index = row != NONE ? (short)(lobby_browser.first + row) : lobby_browser.chosen;
	if (index >= lobby_browser.count)
		return campaign_fail();
	game = &lobby_browser.games[index];
	if (multiplayer.mode != _multiplayer_mode_server_browser)
		return browser_join_game(widget, controller, browser_local_game(game), FALSE, widget_deleted);
	if (!HALO_PORT_NETWORK_VERSION_PLAYS(game->network_version, FALSE))
	{
		network_game_client_tell_version(game->network_version, TRUE);
		return campaign_fail();
	}
	if (!game->open || !config_boolean("network.online"))
		return campaign_fail();
	if (game->locked)
	{
		lobby_browser.password_game = *game;
		lobby_browser.controller = controller;
		return ui_widget_port_open(widget, PASSWORD_NAME, widget_deleted);
	}
	return lobby_browser_join(game, controller) || campaign_fail();
}

/* ---- the LAN browser's Connect by IP prompt */

static struct
{
	char text[TEXT_FIELD_LENGTH];
	wchar_t const *status;
	unsigned long address, started;
	short controller;
} lan_direct;

static void lan_direct_save(char const *text)
{
	snprintf(lan_direct.text, sizeof(lan_direct.text), "%s", text);
}

static void lan_direct_edit(struct widget_instance *screen)
{
	struct widget_instance *row = named(screen, "lan_direct_ip", 0);

	if (row)
		text_field_begin(row, lan_direct.text, sizeof(lan_direct.text) - 1, lan_direct_save);
}

static void lan_direct_dispose(struct widget_instance *screen)
{
	struct widget_instance *row = named(screen, "lan_direct_ip", 0);

	if (row && text_field_editing(row))
		text_field_end(FALSE);
	if (lan_direct.address)
	{
		network_game_client_direct_stop();
		lan_direct.address = 0;
	}
}

static boolean lan_direct_submit(struct widget_instance *screen)
{
	unsigned long address;

	if (lan_direct.address)
		return TRUE;
	if (text_field_editing(NULL))
		text_field_end(TRUE);
	if (!halo_parse_unicast_ipv4(lan_direct.text, &address))
		lan_direct.status = L"Enter an IPv4 address.";
	else if (!network_game_client_direct_start(address))
		lan_direct.status = L"Could not send to that address.";
	else
	{
		lan_direct.address = address;
		lan_direct.started = system_milliseconds();
		lan_direct.status = L"Looking for a game...";
		return TRUE;
	}
	lan_direct_edit(screen);
	return campaign_fail();
}

static boolean sr_pending_hub_redirect = FALSE;

/* opening the preview or lobby replaces this screen before the UI walks it */
boolean pc_menu_join_update(struct widget_instance *screen)
{
	struct widget_instance *row;

	if (sr_pending_hub_redirect)
	{
		sr_pending_hub_redirect = FALSE;
		ui_play_audio_feedback_sound(SOUND_FORWARD);
		ui_widget_port_go_back(screen);
		return TRUE;
	}
	if (!screen || !screen->name)
		return FALSE;
	if (lobby_browser.joining && !strcmp(screen->name, "server_browser_screen"))
	{
		struct advertised_game *game = lobby_browser_joined_game_modern();
		boolean deleted = FALSE;

		if (!game)
			return FALSE;
		browser_remember_map(game->map_name, system_milliseconds());
		lobby_browser.joining = FALSE;
		lobby_browser.refusal_watched = TRUE;
		browser_join_game(screen, lobby_browser.controller, game, lobby_browser.joining_dedicated, &deleted);
		if (!deleted)
			forge_set_ocem_lobby_client(0);
		browser_stop_join();
		return deleted;
	}
	if (strcmp(screen->name, "lan_direct_screen"))
		return FALSE;
	if (lan_direct.address)
	{
		struct advertised_game *game = (void *)network_game_client_direct_poll(global_network_game_client_get());

		if (game)
		{
			boolean deleted = FALSE;
			unsigned long address = lan_direct.address;

			lobby_dedicated_set(game, FALSE);
			if (game->open && advertised_in_progress(game))
			{
				/* (the preview keeps probing after the prompt is deleted) */
				lan_direct.address = 0;
				if (preview_open(screen, game, lan_direct.controller, address, &deleted))
					return TRUE;
				network_game_client_direct_stop();
			}
			else
			{
				lan_direct_dispose(screen);
				if (game->open && multiplayer_player(lan_direct.controller) &&
					ui_widget_port_join(screen, game, LOBBY_NAME, address, &deleted))
					return TRUE;
			}
			lan_direct.status = game->open ? L"Could not join this game." : L"This game is not open for joining.";
			lan_direct_edit(screen);
		}
		else if (system_milliseconds() - lan_direct.started >= 4000)
		{
			lan_direct_dispose(screen);
			lan_direct.status = L"No game answered.";
			lan_direct_edit(screen);
		}
	}
	row = named(screen, "lan_direct_ip", 0);
	text_field_show(row, lan_direct.text, row && text_field_editing(row));
	text_set(named(screen, "lan_direct_status", 0), lan_direct.status);
	return FALSE;
}

/* ---- the server browser's password screen (a game with a password
chosen: lobby_browser_select, tools/port_settings.py): its password typed at
once, shown as stars; JOIN GAME, or Enter, joins the game with it if it is
the game's (the browser, back again, goes on with the join), else its help
says it is not and the typing begins again */

/* its help's lines (tools/port_settings.py's) */
enum
{
	_password_help_ask = 1,
	_password_help_wrong,
	_password_help_failed,
};

static struct
{
	char text[PASSWORD_LENGTH + 1];
	short help;
} password_screen;

static void password_screen_done(char const *text)
{
	snprintf(password_screen.text, sizeof(password_screen.text), "%s", text);
}

/* "port password init" */
static boolean password_screen_initialize(struct widget_instance *list)
{
	struct widget_instance *row = named(list, "op_password", 0);

	password_screen.text[0] = 0;
	password_screen.help = _password_help_ask;
	if (row)
		text_field_begin_masked(row, "", PASSWORD_LENGTH, password_screen_done);
	return TRUE;
}

/* "port password update" */
static void password_screen_update(struct widget_instance *list)
{
	struct widget_instance *help = list->parameters.list.extended_description;
	char stars[PASSWORD_LENGTH + 1];
	short index;

	for (index = 0; password_screen.text[index] && index < PASSWORD_LENGTH; index++)
		stars[index] = '*';
	stars[index] = 0;
	text_field_show(named(list, "password_value", 0), stars, text_field_editing(named(list, "op_password", 0)));
	if (help)
		help->parameters.text_box.string_list_index = password_screen.help;
}

/* "port password join" (JOIN GAME, and Enter: password_screen_edit) */
static boolean password_screen_join(struct widget_instance *widget, boolean *widget_deleted)
{
	struct p2p_listing game = lobby_browser.password_game;
	struct widget_instance *row = named(screen_of(widget), "op_password", 0);

	if (text_field_editing(NULL))
		text_field_end(TRUE);
	if (!p2p_listing_unlock(&game, password_screen.text))
	{
		password_screen.help = _password_help_wrong;
		password_screen.text[0] = 0;
		if (row)
			text_field_begin_masked(row, "", PASSWORD_LENGTH, password_screen_done);
		return campaign_fail();
	}
	if (!lobby_browser_join(&game, lobby_browser.controller))
	{
		password_screen.help = _password_help_failed;
		return campaign_fail();
	}
	password_screen.text[0] = 0;
	lobby_browser.password_joined = TRUE;
	ui_widget_port_go_back(widget);
	*widget_deleted = TRUE;
	return TRUE;
}

/* "port password back" (B, Escape): back to the browser at once, though the
password is being typed */
static boolean password_screen_back(struct widget_instance *widget, boolean *widget_deleted)
{
	if (text_field_editing(NULL))
		text_field_end(FALSE);
	password_screen.text[0] = 0;
	ui_widget_port_go_back(widget);
	*widget_deleted = TRUE;
	return TRUE;
}

/* "port password edit" (the field's row's A: the typing begins; Enter, its
end, joins) */
static boolean password_screen_edit(struct widget_instance *row, boolean *widget_deleted)
{
	if (text_field_editing(row))
		return password_screen_join(row, widget_deleted);
	text_field_begin_masked(row, password_screen.text, PASSWORD_LENGTH, password_screen_done);
	return TRUE;
}

/* "gamespy screen update": the games' rows (name, map, gametype, players),
the one chosen's line, the counts over the titles (the PC version's: its
players, page, servers) */
static void browser_update(struct widget_instance *list)
{
#ifdef LINK_PAGE
	/* (the link page while Direct Link's page is up: link_page.c) */
	if (multiplayer.mode == _multiplayer_mode_direct_link)
		link_page_wanted();
#endif
	struct widget_instance *row;
	struct widget_instance *stats = list->parameters.list.extended_description;
	short focused = browser_row_index(list->focused_child);

	if (screen_is_modern(screen_of(list)))
	{
		lobby_browser_modern_update(list);
		return;
	}
	if (multiplayer.mode == _multiplayer_mode_server_browser)
	{
		lobby_browser_update(list);
		return;
	}
	browser_games_read();
	if (focused != NONE && focused < multiplayer.game_count && !ui_widget_port_hover_focused())
		multiplayer.game_chosen = focused;
	for (row = list->child; row; row = row->next)
	{
		short index = browser_row_index(row);
		struct advertised_game *game;
		wchar_t text[ROW_TEXT_LENGTH];
		int ping;

		if (index == NONE)
			continue;
		row->visible = index < multiplayer.game_count;
		if (index >= multiplayer.game_count)
			continue;
		game = multiplayer.games[index];
		ustrncpy(text, game->game_name, NUMBEROF(game->game_name) - 1);
		text[NUMBEROF(game->game_name) - 1] = 0;
		text_set(named(row, "server_item_server_name", 0), text);
		game_map_name(game, text);
		text_set(named(row, "server_item_map", 0), text);
		text_set(named(row, "server_item_type", 0),
			game_kind_name(game->engine_type, advertised_game_kind(game), TRUE));
		usnprintf(text, ROW_TEXT_LENGTH - 1, L"%d/%d", game->player_count, game->maximum_player_count);
		text_set(named(row, "server_item_players", 0), text);
		/* (a Direct Link game's host: the tunnel's ping) */
		ping = multiplayer.mode == _multiplayer_mode_direct_link ? p2p_peer_ping(game->xnaddr + 2) : -1;
		browser_row_pings[index] = (short)ping;
		browser_row_marked[index] = browser_row_greyed[index] = FALSE;
		usnprintf(text, ROW_TEXT_LENGTH - 1, L"%d", ping);
		text_set(named(row, "server_item_ping", 0), ping >= 0 ? text : advertised_in_progress(game) ? L"LIVE" : L"");
		visible_set(named(row, "server_item_locked", 0), FALSE);
		visible_set(named(row, "server_item_dedicated", 0), FALSE);
		visible_set(named(row, "server_item_classic", 0), FALSE);
	}
	{
		wchar_t text[ROW_TEXT_LENGTH * 2];

		if (multiplayer.mode == _multiplayer_mode_server_browser)
			text[0] = 0;
#ifdef LINK_PAGE
		/* (Direct Link's way in: the link page, on the local network, and its QR code above this line) */
		else if (multiplayer.mode == _multiplayer_mode_direct_link && !multiplayer.game_count)
		{
			if (link_page_address()[0])
			{
				wchar_t address[64];
				short index;

				for (index = 0; index < NUMBEROF(address) - 1 && link_page_address()[index]; index++)
					address[index] = (wchar_t)link_page_address()[index];
				address[index] = 0;
				usnprintf(text, NUMBEROF(text) - 1, L"Scan with your phone, or open %s",
					address);
			}
			else if (!config_boolean("network.link_page"))
				usnprintf(text, NUMBEROF(text) - 1, L"%s", L"The link page is off (network.link_page in config.toml)");
#ifdef HALO_PS5
			else
				usnprintf(text, NUMBEROF(text) - 1, L"%s", L"Connect the PS5 to a network to send it an invite link");
#else
			else
				usnprintf(text, NUMBEROF(text) - 1, L"%s", L"Connect the Switch to a network to send it an invite link");
#endif
		}
#endif
		else if (!multiplayer.game_count)
		{
			usnprintf(text, NUMBEROF(text) - 1, L"%s", multiplayer.mode == _multiplayer_mode_direct_link ?
				L"Copy an invite link and PASTE LINK, or accept a Discord invite" :
				L"Looking for games on your LAN...");
		}
		else
		{
			struct advertised_game *game = multiplayer.games[multiplayer.game_chosen];

			usnprintf(text, NUMBEROF(text) - 1, L"%d players of %d, on %d machines%s", game->player_count,
				game->maximum_player_count, game->machine_count, advertised_in_progress(game) ? L": under way" : L"");
		}
		text[NUMBEROF(text) - 1] = 0;
		text_set_length(named(list, "ticker_player_info", 0), text, TICKER_TEXT_LENGTH);
		text_set_length(named(list, "ticker_rules_info", 0), L"", TICKER_TEXT_LENGTH);
	}
	if (stats)
	{
		wchar_t label[ROW_TEXT_LENGTH], text[ROW_TEXT_LENGTH];
		long players = 0;
		short index;

		for (index = 0; index < multiplayer.game_count; index++)
			players += multiplayer.games[index]->player_count;
		string_get(JOIN_GAME_LABELS, _join_game_label_players, label);
		usnprintf(text, ROW_TEXT_LENGTH - 1, L"%s %ld", label, players);
		text_set(named(stats, "player_count_label", 0), text);
		/* (one page: the list holds every game found) */
		string_get(JOIN_GAME_LABELS, _join_game_label_page, label);
		usnprintf(text, ROW_TEXT_LENGTH - 1, L"%s 1/1", label);
		text_set(named(stats, "page_count_label", 0), text);
		string_get(JOIN_GAME_LABELS, _join_game_label_servers, label);
		usnprintf(text, ROW_TEXT_LENGTH - 1, L"%s %d", label, multiplayer.game_count);
		text_set(named(stats, "server_count_label", 0), text);
	}
	browser_focus(list, browser_chosen_row(FALSE));
}

/* "direct ip connect go" (Direct Link's PASTE LINK): the invite
link on the clipboard reached, its game then in the list */
static boolean direct_link_from_clipboard(void)
{
	char text[TEXT_FIELD_LENGTH];
	char *link = text;
	size_t length;

	if (!platform_clipboard_get(text, sizeof(text)))
		text[0] = 0;
	while (*link == ' ' || *link == '\t' || *link == '\r' || *link == '\n')
		link++;
	for (length = strlen(link); length && (link[length - 1] == ' ' || link[length - 1] == '\t' ||
		link[length - 1] == '\r' || link[length - 1] == '\n'); length--)
		link[length - 1] = 0;
	if (!*link || !p2p_join_invite(link))
	{
		platform_log("menus: the clipboard has no invite link");
		return campaign_fail();
	}
	return TRUE;
}

/* joining the game chosen: player 1 in, then the lobby */
static boolean browser_join(struct widget_instance *widget, short controller, boolean *widget_deleted)
{
	if (multiplayer.game_chosen >= multiplayer.game_count)
		return campaign_fail();
	if (!multiplayer_player(controller))
		return FALSE;
	lobby_dedicated_set(multiplayer.games[multiplayer.game_chosen], FALSE);
	return ui_widget_port_join(widget, multiplayer.games[multiplayer.game_chosen], LOBBY_NAME, 0, widget_deleted);
}

/* "gamespy select item" (a row: chooses its game, or joins it once chosen)
and "gamespy select button" (Join) */
static boolean browser_select(struct widget_instance *widget, struct event_record *event, short controller,
	boolean *widget_deleted)
{
	short row = browser_row_index(widget);

	if (screen_is_modern(screen_of(widget)))
	{
		if (row != NONE && row != browser_chosen_row(TRUE))
		{
			lobby_browser.chosen = (short)(lobby_browser.first + row);
			ui_play_audio_feedback_sound(SOUND_CURSOR);
			return TRUE;
		}
		return lobby_browser_modern_select(widget, controller, row, widget_deleted);
	}
	/* (a row not chosen, clicked after the pointer passed over it: chosen,
	as Custom Edition's; a click on it chosen, a double click, A or JOIN
	joins its game. Not the A press a join posts: lobby_browser_select) */
	if (row != NONE && row != browser_chosen_row(FALSE) && !lobby_browser.ready)
	{
		if (multiplayer.mode == _multiplayer_mode_server_browser)
			lobby_browser.chosen = (short)(lobby_browser.first + row);
		else
			multiplayer.game_chosen = row;
		ui_play_audio_feedback_sound(SOUND_CURSOR);
		return TRUE;
	}
	if (multiplayer.mode == _multiplayer_mode_server_browser)
		return lobby_browser_select(widget, controller, row, widget_deleted);
	if (row != NONE)
		multiplayer.game_chosen = row;
	if (row != NONE || strstr(widget->name, "button_join"))
	{
		/* (a game under way: its lobby first, then JOIN GAME) */
		if (multiplayer.game_chosen < multiplayer.game_count &&
			advertised_in_progress(multiplayer.games[multiplayer.game_chosen]))
		{
			/* (player 1 joining it: others join them there) */
			if (!multiplayer_player(controller))
				return FALSE;
			csmemcpy(multiplayer.preview_key_id, multiplayer.games[multiplayer.game_chosen]->key_id,
				sizeof(multiplayer.preview_key_id));
			csmemcpy(multiplayer.preview_xnaddr, multiplayer.games[multiplayer.game_chosen]->xnaddr,
				sizeof(multiplayer.preview_xnaddr));
			return ui_widget_port_open(widget, PREVIEW_NAME, widget_deleted);
		}
		return browser_join(widget, controller, widget_deleted);
	}
	return TRUE;
}

/* "player profile save changes" (Settings' OK, the profile being edited):
saved if it has changes, as the Xbox's (the saving screen follows); if it
has none (the settings' own screens write theirs to config.toml as their OK
is chosen), editing ends and the previous screen comes back, as CANCEL
(the Xbox's called that a failure, and closed every screen) */
static boolean profile_save_changes(struct widget_instance *widget, boolean *widget_deleted)
{
	if (player_ui_edit_profile_is_dirty())
	{
		if (player_ui_save_profile())
			return TRUE;
		platform_log("menus: could not save the profile's changes");
		return campaign_fail();
	}
	player_ui_end_editing_profile();
	ui_play_audio_feedback_sound(SOUND_FORWARD);
	ui_widget_port_go_back(widget);
	*widget_deleted = TRUE;
	return TRUE;
}

/* "port profile settings save" (Gamepads' OK in a single-player campaign:
menu_tags.c's pause_settings_patch): the profile saved at once, not on
Settings' OK, so that the campaign's next save of the player's profile
keeps it; saving makes it the player's own (player_ui_save_profile), and it
is edited again from what was saved, for Settings to go on with */
static boolean profile_settings_save(struct widget_instance *widget)
{
	long index;
	short controller;

	settings_each(screen_of(widget), setting_changed_save);
	if (!player_ui_get_edit_player_profile() || !player_ui_edit_profile_is_dirty())
		return TRUE;
	/* (saving ends the edit and releases the controller that opened Settings) */
	index = player_ui_get_edit_profile_index();
	controller = mcc_ui_settings_controller();
	if (!player_ui_save_profile())
	{
		platform_log("menus: could not save the profile's changes");
		return campaign_fail();
	}
	player_ui_begin_editing_profile(index);
	mcc_ui_settings_profile_reopen(controller, index);
	return TRUE;
}

/* "port pause end game" (the in-game pause menu's END GAME, the host's:
menu_tags.c's pause_patch): the game ends as its time limit would, its
players staying for the next (the carnage report, then the host's PICK GAME) */
static boolean pause_end_game(void)
{
	if (!global_network_game_server_get() || !game_engine_running())
		return campaign_fail();
	game_engine_end_game();
	return TRUE;
}

/* "port coop friendly fire" (network co-op's pause menu's FRIENDLY FIRE,
menu_tags.c): switches this machine's own friendly fire, from now on */
static boolean coop_friendly_fire_change(void)
{
	char const *choice = config_boolean("network.coop_own_friendly_fire") ? "false" : "true";

	if (!config_write("network.coop_own_friendly_fire", choice))
		platform_log("menus: could not write network.coop_own_friendly_fire to config.toml");
	ui_play_audio_feedback_sound(SOUND_FORWARD);
	return TRUE;
}

/* "port coop friendly fire text": the button's text, ON or OFF */
static void coop_friendly_fire_text(struct widget_instance *button)
{
	button->parameters.text_box.string_list_index = config_boolean("network.coop_own_friendly_fire") ? 0 : 1;
}

/* ---- the lobby: the game's players (up to the port's 128), its map and
gametype, the countdown */

static struct network_player *lobby_players[HALO_PORT_MAXIMUM_NETWORK_PLAYERS];
static short lobby_player_count;

/* split screen: up to 4 players on this machine. In the lobby, a controller
not playing presses START to join ("port lobby join"), then chooses a
profile (its screen, "port lobby player choose"); ADD PLAYER ("port lobby
add player") gives one gamepad its own controller first (as it shares
player 1's: pc_menu_split_players). A player's B leaves the game alone ("port
lobby leave"; the machine's last leaves it). In game, a player's pause menu's
QUIT is theirs (the Xbox's "mp game player quit") */
static struct
{
	/* ADD PLAYER chosen: one gamepad is the new player's */
	boolean adding;
	/* the controller choosing its profile, NONE if none */
	short controller;
} lobby_join = { FALSE, NONE };

/* the client's player of the controller on this machine, NULL if none */
static struct network_player *lobby_local_player(short controller)
{
	void *client = global_network_game_client_get();
	struct network_game *game = client ? network_game_client_get_game(client) : NULL;
	short machine_index = network_game_client_get_local_machine_index();
	short index;

	for (index = 0; game && machine_index != NONE && index < HALO_PORT_MAXIMUM_NETWORK_PLAYERS; index++)
	{
		struct network_player *player = &game->players[index];

		if (network_player_is_valid(player) && (short)player->machine_index == machine_index &&
			(short)player->controller_index == controller)
		{
			return player;
		}
	}
	return NULL;
}

/* whether the controller plays (or is to: joined, not yet added) */
static boolean lobby_controller_playing(short controller)
{
	return player_ui_local_player_wants_to_play_multiplayer(controller) || lobby_local_player(controller);
}

/* this machine's players in the network game (or to be) */
static short lobby_local_player_count(void)
{
	short controller, count = 0;

	if (!global_network_game_client_get())
		return 0;
	for (controller = 0; controller < MAXIMUM_LOCAL_PLAYERS; controller++)
		count += lobby_controller_playing(controller) ? 1 : 0;
	return count;
}

/* (xinput_sdl.c) whether this machine has, or is adding, a second player: co-op,
or split screen in a network game (a player who quit keeps their part of the
screen until the game ends). Then one gamepad is its own controller, not
sharing player 1's with the keyboard */
unsigned char pc_menu_split_players(void)
{
	return player_spawn_count >= 2 || lobby_join.adding || lobby_join.controller != NONE ||
		lobby_local_player_count() >= 2 || players_port_local_player_count() >= 2;
}

/* the lobby's widget that has the focus (the one a press goes to) */
static struct widget_instance *focused_leaf(struct widget_instance *widget)
{
	while (widget->parent)
		widget = widget->parent;
	while (widget->focused_child)
		widget = widget->focused_child;
	return widget;
}

/* "port lobby open" (the lobby made, or come back to): no player being added */
static boolean lobby_join_reset(void)
{
	lobby_join.adding = FALSE;
	lobby_join.controller = NONE;
	return TRUE;
}

/* "port lobby add player" (ADD PLAYER, and player 1's Y): its 4-way screen
opens ("port join4 open"). That screen is player 1's, whose START ends it,
and a screen a press opens is the presser's: another controller's press asks
player 1's Y instead (FALSE: nothing opens for it) */
static boolean lobby_add_player(short controller)
{
	if (lobby_local_player_count() >= MAXIMUM_LOCAL_PLAYERS)
		return campaign_fail();
	if (controller > 0)
	{
		event_manager_post_button(0, BUTTON_Y);
		return FALSE;
	}
	lobby_join.adding = TRUE;
	return TRUE;
}

/* "port lobby join" (START): a controller not playing joins, choosing its
profile next (FALSE: no profile screen); a player's START is the focused
button's */
static boolean lobby_join_start(struct widget_instance *widget, short controller, boolean *widget_deleted)
{
	void *client = global_network_game_client_get();
	struct network_game *game = client ? network_game_client_get_game(client) : NULL;
	short state_data;

	if (lobby_controller_playing(controller))
	{
		ui_widget_port_dispatch_event(focused_leaf(widget), BUTTON_START, controller, widget_deleted);
		return FALSE;
	}
	if (!game || network_game_client_get_state(client, &state_data) != _client_state_pregame)
		return campaign_fail();
	if (lobby_player_count >= game->maximum_players)
	{
		display_error_text_deferred(L"The game is full.", NONE);
		return campaign_fail();
	}
	/* (the 4-way screen opens as player 1's, with this controller joining:
lobby_add_player) */
	lobby_join.controller = controller;
	event_manager_post_button(0, BUTTON_Y);
	return FALSE;
}

/* "port lobby leave" (B): a player leaves the game, the machine's last
leaving it (TRUE: back from the lobby); a controller not playing cancels
ADD PLAYER */
static boolean lobby_leave(struct widget_instance *widget, struct event_record *event, short controller,
	boolean *widget_deleted)
{
	if (!lobby_controller_playing(controller))
	{
		lobby_join_reset();
		return FALSE;
	}
	return ui_widget_port_unjoin_player(widget, event, widget_deleted);
}

/* "port lobby player list initialize": on the joining controller's profile,
else the first no other player of this machine has */
static boolean lobby_player_list_initialize(struct widget_instance *list)
{
	long mine = lobby_join.controller != NONE ? player_ui_get_active_player_profile_index(lobby_join.controller) : NONE;
	short index, controller;

	profile_list.step = PROFILE_STEP_SELECT;
	profile_list_read(TRUE);
	profile_list.chosen = 0;
	for (index = profile_list.count - 1; index >= 0; index--)
	{
		boolean taken = FALSE;

		for (controller = 0; controller < MAXIMUM_LOCAL_PLAYERS; controller++)
		{
			taken |= controller != lobby_join.controller && lobby_controller_playing(controller) &&
				player_ui_get_active_player_profile_index(controller) == profile_list.indices[index];
		}
		if (!taken)
			profile_list.chosen = index;
	}
	for (index = 0; index < profile_list.count && mine != NONE; index++)
	{
		if (profile_list.indices[index] == mine)
			profile_list.chosen = index;
	}
	profile_list.first = (short)PIN(profile_list.chosen - PROFILE_ROWS / 2, 0,
		MAX(0, profile_list.count + 1 - PROFILE_ROWS));
	focus_row(list, (short)(profile_list.chosen - profile_list.first));
	return TRUE;
}

/* "port lobby player choose": the joining controller's player on the profile
chosen (the lobby's "net splitscreen prejoin players" adds them) */
static boolean lobby_player_choose(void)
{
	short controller = lobby_join.controller;

	if (controller == NONE || profile_list.chosen >= profile_list.count ||
		!ui_widget_port_multiplayer_player(controller, profile_list.indices[profile_list.chosen]))
	{
		return campaign_fail();
	}
	return TRUE;
}

/* the lobby's line under its players: how another player joins */
static void lobby_join_help(struct widget_instance *list)
{
	struct widget_instance *help = named(screen_of(list), "lobby_join_help", 0);
	wchar_t const *text = L"";
	short controller;

	if (lobby_join.adding)
	{
		text = L"New player: press START.";
	}
	else if (lobby_local_player_count() < MAXIMUM_LOCAL_PLAYERS)
	{
		for (controller = 0; controller < MAXIMUM_LOCAL_PLAYERS; controller++)
		{
			if (input_has_gamepad(controller) && !lobby_controller_playing(controller))
				text = L"Another controller: START joins.";
		}
	}
	text_set(help, text);
}

static void lobby_row_text(short row, wchar_t *text)
{
	struct network_player *player = lobby_players[multiplayer.lobby_first + row];
	struct network_game *game = network_game_client_get_game(global_network_game_client_get());
	wchar_t name[NUMBEROF(player->name) + 1];

	ustrncpy(name, player->name, NUMBEROF(player->name));
	name[NUMBEROF(player->name)] = 0;
	if (game && game->variant.universal_variant.teams)
		usnprintf(text, ROW_TEXT_LENGTH - 1, L"%s  (%s)", name, player->team_index ? L"BLUE" : L"RED");
	else
		usnprintf(text, ROW_TEXT_LENGTH - 1, L"%s", name);
	/* (this machine's players, when it has more than one: their controllers) */
	if (lobby_local_player_count() >= 2 && (short)player->machine_index == network_game_client_get_local_machine_index())
	{
		size_t length = ustrlen(text);

		usnprintf(text + length, ROW_TEXT_LENGTH - 1 - length, L"  [P%d]", player->controller_index + 1);
	}
	text[ROW_TEXT_LENGTH - 1] = 0;
}

/* a missing Custom Edition or MCC map must not borrow the picture
of a stock map with the same scenario name */
short menu_map_display_index(char const *map_name)
{
	char const *const *names;
	short count, index;

	if (!map_name || !map_name[0])
		return NONE;
	if (mcc_level_name(map_name))
	{
		index = mcc_maps_find(map_name);
		return index == NONE ? NONE : (short)(MCC_MAPS_FIRST_DISPLAY_INDEX + index);
	}
	index = yelo_maps_find(map_name);
	if (index != NONE)
		return (short)(YELO_MAPS_FIRST_DISPLAY_INDEX + index);
	if (spv3_coop_is_spv3_map(map_name))
	{
		index = spv3_maps_find_display_index(map_name);
		if (index != NONE)
			return index;
	}
	index = custom_edition_maps_display_index(map_name);
	if (index != NONE || custom_edition_level_name(map_name) ||
		_strnicmp(map_name, CUSTOM_EDITION_LEVEL_NAME_PREFIX, csstrlen(CUSTOM_EDITION_LEVEL_NAME_PREFIX)) == 0)
		return index;
	count = ui_widget_port_xbox_multiplayer_maps(&names);
	for (index = 0; index < count; index++)
	{
		if (!_stricmp(scenario_name(names[index]), scenario_name(map_name)))
			return index;
	}
	return NONE;
}

/* the lobby's panel's map: its picture and name */
static void lobby_map_show(struct widget_instance *description, char const *map_name)
{
	char const *const *names;
	short count = ui_widget_port_xbox_multiplayer_maps(&names), map = 19, index;
	short level = campaign_level_of(map_name);
	struct widget_instance *widget;
	short mcc_index = mcc_maps_find(map_name);
	short yelo_index = yelo_maps_find(map_name);

	if (mcc_index != NONE || yelo_index != NONE)
	{
		short display = mcc_index != NONE ?
			(short)(MCC_MAPS_FIRST_DISPLAY_INDEX + mcc_index) :
			(short)(YELO_MAPS_FIRST_DISPLAY_INDEX + yelo_index);
		visible_set(named(description, "lobby_map_pic", 0), TRUE);
		visible_set(named(description, "lobby_map_name", 0), TRUE);
		visible_set(named(description, "replay_level_right_pic", 0), FALSE);
		visible_set(named(description, "replay_level_right_name", 0), FALSE);
		if ((widget = named(description, "lobby_map_pic", 0)) != NULL)
			widget->animation.current_frame_index = display;
		if ((widget = named(description, "lobby_map_name", 0)) != NULL)
			widget->parameters.text_box.string_list_index = display;
		return;
	}

	/* (by the scenario's own name: a map vote's choices name only that) */
	for (index = 0; index < count; index++)
	{
		if (!_stricmp(scenario_name(names[index]), scenario_name(map_name)))
			map = index;
	}
	if (spv3_coop_is_spv3_map(map_name))
	{
		short di = spv3_maps_find_display_index(map_name);
		if (di != NONE)
			map = di;
	}
	/* (a Custom Edition map's picture and name, multiplayer or campaign, by
	its display index, if this machine has it: custom_edition_maps.c) */
	else if (custom_edition_maps_display_index(map_name) != NONE &&
		(custom_edition_level_name(map_name) ||
		 (map_name && _strnicmp(map_name, CUSTOM_EDITION_LEVEL_NAME_PREFIX, csstrlen(CUSTOM_EDITION_LEVEL_NAME_PREFIX)) == 0)))
		map = custom_edition_maps_display_index(map_name);
	/* (a network co-op game's level: its picture and name, sp_levels' and
	map_list's, in the place of the map's) */
	visible_set(named(description, "lobby_map_pic", 0), level == NONE);
	visible_set(named(description, "lobby_map_name", 0), level == NONE);
	visible_set(named(description, "replay_level_right_pic", 0), level != NONE);
	visible_set(named(description, "replay_level_right_name", 0), level != NONE);
	if ((widget = named(description, "lobby_map_pic", 0)) != NULL)
		widget->animation.current_frame_index = map;
	if ((widget = named(description, "lobby_map_name", 0)) != NULL)
		widget->parameters.text_box.string_list_index = map;
	if (level == NONE)
		return;
	if ((widget = named(description, "replay_level_right_pic", 0)) != NULL)
		widget->animation.current_frame_index = level;
	if ((widget = named(description, "replay_level_right_name", 0)) != NULL)
		widget->parameters.text_box.string_list_index = level;
}

/* the lobby's rows' texts as last updated, and their players' machines,
for their speaker icons (menu_functions_text_box_drawn); and when */
static struct
{
	struct widget_instance *texts[CLASSIC_LOBBY_ROWS];
	long machines[CLASSIC_LOBBY_ROWS];
	short count;
	unsigned long updated_at;
} lobby_icons;

#ifdef LINK_PAGE
/* The QR codes (link_page.c's encoder): Direct Link's of the link page's
address, in the games' list while it has none, centred over it and drawn
from where the ticker line under the list is (UI units: the list's rows from
y 102 to 357, the ticker's text from x 100 at y 402); and Server Setup's of
the game's invite link, on its own screen (invite_copy), over its line of
text. The Switch's and the PS5's. Each picture is made again when its text changes: whole
texels a module (and the white margin a QR code wants, four modules), in a
256 by 256 texture */
enum
{
	LINK_QR_TEXTURE = 256,
	LINK_QR_MARGIN = 4,
	_link_qr_address = 0,
	_link_qr_invite,
	/* (the Theater's, of its replay page's address: network_replay_page.c) */
	_link_qr_replays,
	NUMBER_OF_LINK_QRS
};

static struct
{
	struct bitmap_data *bitmap;
	char text[128];
	/* the texels the code fills */
	short texels;
} link_qrs[NUMBER_OF_LINK_QRS];

static boolean link_qr_make(short which, char const *text)
{
	long modules = which == _link_qr_address ? link_page_qr_size() : link_page_text_qr(text);
	long side = modules + 2 * LINK_QR_MARGIN;
	long scale = modules ? LINK_QR_TEXTURE / side : 0;
	unsigned long *pixels;
	long x, y;

	if (scale < 1)
		return FALSE;
	if (!link_qrs[which].bitmap)
	{
		link_qrs[which].bitmap = bitmap_2d_new(LINK_QR_TEXTURE, LINK_QR_TEXTURE, 0, 11 /* a8r8g8b8 */);
		if (link_qrs[which].bitmap && !rasterizer_bitmap_new(link_qrs[which].bitmap))
		{
			bitmap_delete(link_qrs[which].bitmap);
			link_qrs[which].bitmap = NULL;
		}
		if (!link_qrs[which].bitmap)
			return FALSE;
	}
	pixels = (unsigned long *)link_qrs[which].bitmap->base_address;
	for (y = 0; y < LINK_QR_TEXTURE; y++)
	{
		for (x = 0; x < LINK_QR_TEXTURE; x++)
		{
			long module_x = x / scale - LINK_QR_MARGIN;
			long module_y = y / scale - LINK_QR_MARGIN;
			boolean inside = x < side * scale && y < side * scale;
			boolean dark = inside && module_x >= 0 && module_y >= 0 && module_x < modules && module_y < modules &&
				(which == _link_qr_address ? link_page_qr_dark((int)module_x, (int)module_y) :
					link_page_text_qr_dark((int)module_x, (int)module_y));

			pixels[y * LINK_QR_TEXTURE + x] = !inside ? 0 : dark ? 0xFF000000UL : 0xFFFFFFFFUL;
		}
	}
	rasterizer_bitmap_changed(link_qrs[which].bitmap);
	link_qrs[which].texels = (short)(side * scale);
	csstrncpy(link_qrs[which].text, text, sizeof(link_qrs[which].text) - 1);
	return TRUE;
}

/* the code of text, side UI units square, centred at (centre_x, centre_y) */
static void link_qr_draw_at(short which, char const *text, short centre_x, short centre_y, short side)
{
	rectangle2d square;
	rectangle2d source;

	if (!text[0])
		return;
	if ((!link_qrs[which].bitmap || strcmp(link_qrs[which].text, text)) && !link_qr_make(which, text))
		return;
	square.x0 = (short)(centre_x - side / 2);
	square.y0 = (short)(centre_y - side / 2);
	square.x1 = (short)(square.x0 + side);
	square.y1 = (short)(square.y0 + side);
	source.x0 = source.y0 = 0;
	source.x1 = source.y1 = link_qrs[which].texels;
	draw_bitmap_in_rect(link_qrs[which].bitmap, &square, &source, NULL, 0xFFFFFFFFUL, NULL, TRUE);
}

/* (Direct Link's) over the empty list, from the ticker line */
static void link_qr_draw(rectangle2d const *ticker)
{
	real scale = (real)(ticker->y1 - ticker->y0) / 18.0f;

	if (multiplayer.mode != _multiplayer_mode_direct_link || multiplayer.game_count)
		return;
	link_qr_draw_at(_link_qr_address, link_page_address(), (short)(ticker->x0 + (320 - 100) * scale),
		(short)(ticker->y0 - (402 - (102 + 357) / 2) * scale), (short)(200 * scale));
}

/* (the invite's screen) over its line of text (UI units: the text from x 40
at y 410, 560 wide; the code between the title, to y 60, and it) */
static void invite_qr_draw(rectangle2d const *line)
{
	real scale = (real)(line->x1 - line->x0) / 560.0f;
	char link[TEXT_FIELD_LENGTH];

	if (!p2p_invite_link(link, sizeof(link)))
		return;
	link_qr_draw_at(_link_qr_invite, link, (short)(line->x0 + (320 - 40) * scale),
		(short)(line->y0 - (410 - (60 + 400) / 2) * scale), (short)(320 * scale));
}
#endif

/* the lobby's game data box as last drawn (menu_functions_text_box_drawn): the font and width a line of it is
measured in (lobby_line_fits); NONE before it is drawn, when a line is counted against LOBBY_LINE_CHARACTERS */
static struct
{
	long font;
	short width;
} lobby_data_box = { NONE, 0 };

#define LOBBY_LINE_CHARACTERS 18

/* ---------- the Steam Workshop (Settings > Network Setup > STEAM WORKSHOP:
the host's port/android/host/steam_downloads.c through steam_screen.c,
tools/port_settings.py's _steam_workshop; from Halo Content Evolved's):
rows op_steam_<n> of a name and a state (steam_name, steam_state), the
chosen row's details (steam_details_name, steam_details_text, measured as
the Mods screen's are) and the chosen Workshop item's preview, over
steam_picture (a text box: drawn by
steam_picture_draw, from menu_functions_text_box_drawn) */

#define STEAM_ROWS 11
/* (as many as steam_details_text holds above the picture: more, and the last
is cut short with "..." rather than lost under the box's edge) */
#define STEAM_DETAILS_LINES 6
#define STEAM_TEXTURE 256

/* the text boxes measured, in the Mods screen's places (one screen is shown
at a time) */
static char const *const steam_text_box_names[NUMBER_OF_MOD_TEXT_BOXES] = { "steam_details_name",
	"steam_details_text", "steam_name" };

static struct
{
	short list_shown;
	char shown[MOD_DETAILS_LENGTH];
	char row_shown[STEAM_ROWS][2 * ROW_TEXT_LENGTH + 16];
	/* the picture's texture (a Workshop item's preview), and which */
	struct bitmap_data *picture;
	unsigned long long preview_key;
	/* the kind of text being typed (the host's; 0: none), in a text field
	on the row it was asked for on, and the field's caption */
	int typing;
	struct widget_instance *typing_row;
	char caption[64];
	/* the password's field opened as the account was passed on, before the
	host asked for it (steam_choose): its asking, when it comes, let go */
	boolean password_early;
	unsigned long password_early_at;
	/* the row chosen as last passed to the host: one the host chose since
	(a page's first item, as the page comes) is focused */
	short chosen_set;
} steam_screen;

static struct widget_instance *steam_row(struct widget_instance *widget)
{
	for (; widget; widget = widget->parent)
	{
		if (widget->name && !strncmp(widget->name, "op_steam_", 9))
			return widget;
	}
	return NULL;
}

static short steam_row_place(struct widget_instance *row)
{
	short place = row ? (short)(steam_screen_first() + atoi(row->name + 9) - 1) : NONE;

	return place >= 0 && place < steam_screen_count() ? place : NONE;
}

static void steam_text_cancel(void);

/* "port steam init" and "port steam close" */
static boolean steam_screen_reset(boolean opening)
{
	short index;

	steam_text_cancel();
	if (opening)
		steam_screen_open();
	else
		steam_screen_close();
	steam_screen.list_shown = NONE;
	steam_screen.shown[0] = 0;
	csmemset(steam_screen.row_shown, 0, sizeof(steam_screen.row_shown));
	for (index = 0; index < NUMBER_OF_MOD_TEXT_BOXES; index++)
	{
		mods_screen.fonts[index] = NONE;
		mods_screen.widths[index] = 0;
	}
	return TRUE;
}

/* a text the host asked for, typed in a text field on its row (the
system's keyboard on Android, text_field_open): A or Enter passes it on
(steam_text_done), B cancels (steam_text_cancel); a password's shown as
stars, and wiped once passed on */
static void steam_text_done(char const *text)
{
	int kind = steam_screen.typing;

	steam_screen.typing = 0;
	steam_screen.typing_row = NULL;
	(void)text;
	/* (text_field.text, which this wipes) */
	steam_screen_text_typed(kind, text_field.text, TRUE);
	csmemset(text_field.before, 0, sizeof(text_field.before));
}

static void steam_text_cancel(void)
{
	int kind = steam_screen.typing;

	if (!kind)
		return;
	steam_screen.typing = 0;
	steam_screen.typing_row = NULL;
	if (text_field_editing(NULL))
		text_field_end(FALSE);
	csmemset(text_field.text, 0, sizeof(text_field.text));
	csmemset(text_field.before, 0, sizeof(text_field.before));
	steam_screen_text_typed(kind, text_field.text, FALSE);
}

/* (a field let go of elsewhere: cancelled; else one opened, on the row
focused, if the host wants something typed) */
static void steam_text_update(struct widget_instance *focused)
{
	char initial[64];
	int secret = 0;
	int kind;

	if (steam_screen.typing && (!text_field_editing(steam_screen.typing_row) || !steam_screen.typing_row->visible))
		steam_text_cancel();
	kind = 0;
	/* (the host's asking comes a frame or more after the account, and is
	the first it asks for then; given up on after a few seconds) */
	if (steam_screen.password_early)
	{
		kind = steam_screen_text_wanted(initial, (int)sizeof(initial), &secret);
		csmemset(initial, 0, sizeof(initial));
		if (kind || system_milliseconds() - steam_screen.password_early_at > 5000)
			steam_screen.password_early = FALSE;
		if (kind == STEAM_TEXT_PASSWORD)
			kind = 0;
	}
	if (steam_screen.typing || text_field_editing(NULL) || !focused)
		return;
	if (!kind)
		kind = steam_screen_text_wanted(initial, (int)sizeof(initial), &secret);
	if (!kind)
		return;
	steam_screen_text_caption(kind, steam_screen.caption, (int)sizeof(steam_screen.caption));
	steam_screen.typing = kind;
	steam_screen.typing_row = focused;
	text_field_open(focused, initial, (short)(sizeof(initial) - 1), steam_text_done, secret ? TRUE : FALSE);
	csmemset(initial, 0, sizeof(initial));
}

/* "port steam update": the model's rows, as the Mods screen's; the MCC
catalog read again when the model put files in mcc_maps */
static void steam_update(struct widget_instance *list)
{
	struct widget_instance *row;
	struct widget_instance *focused;
	struct widget_instance *details = list->parameters.list.extended_description;
	short first;
	short chosen;
	short count;
	short focused_index;

	if (steam_screen_poll())
		mcc_maps_rescan();
	first = (short)steam_screen_first();
	chosen = (short)steam_screen_chosen();
	count = (short)steam_screen_count();
	/* (a list opened, or a row the host chose: that row focused) */
	if (steam_screen.list_shown != steam_screen_view() || chosen != steam_screen.chosen_set)
	{
		steam_screen.list_shown = (short)steam_screen_view();
		if (chosen < first || chosen >= first + STEAM_ROWS)
			first = (short)PIN(chosen - STEAM_ROWS / 2, 0, MAX(count - STEAM_ROWS, 0));
		focus_row(list, count ? (short)(chosen - first) : NONE);
		csmemset(steam_screen.row_shown, 0, sizeof(steam_screen.row_shown));
	}
	focused = steam_row(list->focused_child);
	focused_index = focused ? (short)(atoi(focused->name + 9) - 1) : NONE;
	if (focused_index == STEAM_ROWS - 1 && first + STEAM_ROWS < count && list_scrolls_at_end())
	{
		first++;
		focus_row(list, --focused_index);
	}
	else if (focused_index == 0 && first > 0 && list_scrolls_at_end())
	{
		first--;
		focus_row(list, ++focused_index);
	}
	if (first > 0 && first + STEAM_ROWS > count)
		first = (short)MAX(0, count - STEAM_ROWS);
	if (focused_index != NONE && first + focused_index < count)
		chosen = (short)(first + focused_index);
	steam_screen_set_first(first);
	steam_screen_set_chosen(chosen);
	steam_screen.chosen_set = chosen;
	steam_text_update(focused);
	for (row = list->child; row; row = row->next)
	{
		short place;
		short row_index;
		char name[ROW_TEXT_LENGTH];
		char state[ROW_TEXT_LENGTH];
		char shown[sizeof(steam_screen.row_shown[0])];

		if (!row->name || strncmp(row->name, "op_steam_", 9))
			continue;
		row->animation.current_frame_index = row == focused ? 1 : 0;
		place = steam_row_place(row);
		row->visible = place != NONE;
		if (place == NONE)
		{
			if (row == focused)
				focus_row(list, count ? (short)(count - 1 - first) : NONE);
			continue;
		}
		row_index = (short)PIN(atoi(row->name + 9) - 1, 0, STEAM_ROWS - 1);
		/* (the row being typed on: the text field, until it is done) */
		if (steam_screen.typing && row == steam_screen.typing_row)
		{
			wchar_t wide[ROW_TEXT_LENGTH];

			text_field_show(named(row, "steam_name", 0), "", TRUE);
			mods_wide_text("A: DONE", wide, ROW_TEXT_LENGTH);
			text_set(named(row, "steam_state", 0), wide);
			steam_screen.row_shown[row_index][0] = 0;
			continue;
		}
		steam_screen_row(place, name, sizeof(name), state, sizeof(state));
		snprintf(shown, sizeof(shown), "%s|%s|%ld", name, state, mods_screen.fonts[_mod_row_name]);
		if (strcmp(shown, steam_screen.row_shown[row_index]))
		{
			char shortened[MOD_DETAILS_LENGTH];
			wchar_t wide[ROW_TEXT_LENGTH];

			if (mods_text_fits(_mod_row_name, name, strlen(name)))
				snprintf(shortened, sizeof(shortened), "%s", name);
			else
				mods_text_shorten(_mod_row_name, name, strlen(name), shortened, sizeof(shortened));
			mods_wide_text(shortened, wide, ROW_TEXT_LENGTH);
			text_set(named(row, "steam_name", 0), wide);
			mods_wide_text(state, wide, ROW_TEXT_LENGTH);
			text_set(named(row, "steam_state", 0), wide);
			snprintf(steam_screen.row_shown[row_index], sizeof(steam_screen.row_shown[0]), "%s", shown);
		}
	}
	if (details)
	{
		char title[MOD_DETAILS_LENGTH];
		char text[MOD_DETAILS_LENGTH];
		char author[WORKSHOP_AUTHORS_NAME_SIZE];
		char wrapped[MOD_DETAILS_LENGTH];
		char shown[sizeof(steam_screen.shown)];
		wchar_t wide[MOD_DETAILS_LENGTH];

		steam_screen_details(count ? chosen : NONE, title, sizeof(title), text, sizeof(text), author, sizeof(author));
		if (steam_screen.typing)
		{
			snprintf(title, sizeof(title), "%s", steam_screen.caption);
			snprintf(text, sizeof(text), "Type it, then press A or Enter. B cancels.");
			author[0] = 0;
		}
		/* (made again only when what they show, or its fonts, change: the author before the texts, whose ends this
		may cut) */
		snprintf(shown, sizeof(shown), "%ld %d %ld %d|%s|%s|%s", mods_screen.fonts[_mod_details_name],
			mods_screen.widths[_mod_details_name], mods_screen.fonts[_mod_details_text],
			mods_screen.widths[_mod_details_text], author, title, text);
		if (strcmp(shown, steam_screen.shown))
		{
			snprintf(steam_screen.shown, sizeof(steam_screen.shown), "%s", shown);
			wrapped[0] = 0;
			mods_wrap(title, wrapped, sizeof(wrapped), _mod_details_name, 2, 0);
			mods_wide_text(wrapped, wide, NUMBEROF(wide));
			text_set_length(named(details, "steam_details_name", 0), wide, NUMBEROF(wide));
			wrapped[0] = 0;
			/* (an item's author, its publisher, under its description, which is cut short to leave its two lines) */
			if (author[0])
			{
				short lines = mods_wrap(text, wrapped, sizeof(wrapped), _mod_details_text, STEAM_DETAILS_LINES - 2, 0);
				char heading[sizeof(author) + 16];

				snprintf(heading, sizeof(heading), "Publisher\n%s", author);
				mods_wrap(heading, wrapped, sizeof(wrapped), _mod_details_text, lines + 2, lines);
			}
			else
				mods_wrap(text, wrapped, sizeof(wrapped), _mod_details_text, STEAM_DETAILS_LINES, 0);
			mods_wide_text(wrapped, wide, NUMBEROF(wide));
			text_set_length(named(details, "steam_details_text", 0), wide, NUMBEROF(wide));
		}
	}
}

/* "port steam choose" (A on a row) */
static boolean steam_choose(struct widget_instance *widget)
{
	short place = steam_row_place(steam_row(widget));

	if (steam_screen.typing)
	{
		struct widget_instance *row = steam_screen.typing_row;

		ui_play_audio_feedback_sound(SOUND_FORWARD);
		if (!text_field_editing(NULL))
			return TRUE;
		/* (an empty account, password or code: Android's keyboard brought
		back, which a tap on the row asks for once it has been closed;
		passed on, it would be ignored and the sign-in left) */
		if (!text_field.text[0] && steam_screen.typing != STEAM_TEXT_SEARCH)
		{
			platform_text_field(TRUE, text_field.masked);
			return TRUE;
		}
		/* (A on the field: what was typed passed on; after the account, the
		password's field opened in the same frame, which the host asks for
		next: a keyboard hidden and asked for again a frame or two later is
		not shown by Android) */
		if (steam_screen.typing == STEAM_TEXT_ACCOUNT)
		{
			text_field_end(TRUE);
			steam_screen_text_caption(STEAM_TEXT_PASSWORD, steam_screen.caption, (int)sizeof(steam_screen.caption));
			steam_screen.typing = STEAM_TEXT_PASSWORD;
			steam_screen.typing_row = row;
			steam_screen.password_early = TRUE;
			steam_screen.password_early_at = system_milliseconds();
			text_field_open(row, "", 63, steam_text_done, TRUE);
			return TRUE;
		}
		text_field_end(TRUE);
		return TRUE;
	}
	if (place == NONE)
		place = (short)steam_screen_chosen();
	steam_screen_set_chosen(place);
	steam_screen.chosen_set = place;
	ui_play_audio_feedback_sound(SOUND_FORWARD);
	steam_screen_choose(place);
	return TRUE;
}

/* "port steam back" (B, and BACK): a sign-in under way cancelled, a list
left for the hub, else away */
static boolean steam_back(struct widget_instance *widget, boolean *widget_deleted)
{
	ui_play_audio_feedback_sound(SOUND_BACK);
	if (steam_screen.typing)
	{
		steam_text_cancel();
		return TRUE;
	}
	if (steam_screen_back())
		return TRUE;
	ui_widget_port_go_back(widget);
	*widget_deleted = TRUE;
	return TRUE;
}

/* the texture of what steam_picture shows: the chosen Workshop item's
preview, copied in once for each item chosen; NULL for none */
static struct bitmap_data *steam_picture_texture(void)
{
	unsigned long long key = 0;

	if (!steam_screen_picture(&key, NULL))
		return NULL;
	if (!steam_screen.picture)
	{
		steam_screen.picture = bitmap_2d_new(STEAM_TEXTURE, STEAM_TEXTURE, 0, 11 /* a8r8g8b8 */);
		if (steam_screen.picture && !rasterizer_bitmap_new(steam_screen.picture))
		{
			bitmap_delete(steam_screen.picture);
			steam_screen.picture = NULL;
		}
		if (!steam_screen.picture)
			return NULL;
		steam_screen.preview_key = 0;
	}
	if (steam_screen.preview_key != key)
	{
		if (steam_screen_picture(&key, (unsigned int *)steam_screen.picture->base_address) != STEAM_PICTURE_SIDE)
			return NULL;
		rasterizer_bitmap_changed(steam_screen.picture);
		steam_screen.preview_key = key;
	}
	return steam_screen.picture;
}

/* (steam_picture's text box drawn: the picture over its bounds) */
static void steam_picture_draw(rectangle2d const *bounds)
{
	struct bitmap_data *picture = steam_picture_texture();
	rectangle2d dst;
	rectangle2d source;

	if (!picture || !bounds)
		return;
	dst = *bounds;
	source.x0 = source.y0 = 0;
	source.x1 = source.y1 = STEAM_TEXTURE;
	draw_bitmap_in_rect(picture, &dst, &source, NULL, 0xFFFFFFFFUL, NULL, TRUE);
}

/* ui_widget.c's: a text box drawn, at the bounds its text was drawn in
(its font and justification still set): a lobby row's player talking in
voice chat (or muted) has a speaker just left of their name
(port/linux/game/network_voice.c) */
/* Only the PC join screen reuses this Xbox-authored label in a wider panel.
 * Supply its parent's horizontal bounds; the feature owns mixed-run layout. */
void pc_menu_widget_text_bounds(long tag, rectangle2d *bounds, short *text_offset);

/* The compact pause footer has room after SELECT, but little before CANCEL.
 * Recover its spare gap and balance the added width around its center. Full-size
 * legends instead have spare space on their left. Shift the whole widget so
 * its text and mouse target follow the keycap. */
short menu_functions_glyph_offset(struct widget_instance *widget)
{
    struct widget_instance *sibling;
    char const *name, *leaf;
    rectangle2d bounds;
    short text_offset, extra = 0, balance = 0, width, button, accept_x = 0, label_end = 0, gap = 0;
    boolean compact;
    if (!widget->parent || !menu_button_glyph_keyboard_active(controller_of(widget))) return 0;
    if (menu_button_glyph_key_width(0) <= 0) return 0;
    if (mcc_pause_owns(widget->parent->definition_tag_index))
        return mcc_pause_key_offset(widget->parent->definition_tag_index,
            widget->definition_tag_index, menu_button_glyph_compact_key_width(0), menu_button_glyph_compact_key_width(1));
    name = tag_get_name(widget->parent->definition_tag_index);
    leaf = name ? strrchr(name, '\\') : NULL;
    if (!leaf || (strcmp(leaf, "\\button_key") && strcmp(leaf, "\\button_key_options") &&
        strcmp(leaf, "\\mp_button_key") && strcmp(leaf, "\\button_key_sm") &&
        strcmp(leaf, "\\confirm_buttons"))) return 0;
    compact = !strcmp(leaf, "\\button_key_sm");
    /* Confirmation legends use confirm_buttons while containing the same
     * small face-button slots as the pause footer. Match their authored slots. */
    for (sibling = widget->parent->child; sibling; sibling = sibling->next)
    {
        name = tag_get_name(sibling->definition_tag_index);
        leaf = name ? strrchr(name, '\\') : NULL;
        if (leaf && !strcmp(leaf, "\\a_butn_sm")) compact = TRUE;
    }
    if (compact)
    {
        /* These groups have varying authored gaps. Recover spare
         * space or add missing space, keeping eight units after CANCEL. */
        for (sibling = widget->parent->child; sibling; sibling = sibling->next)
        {
            name = tag_get_name(sibling->definition_tag_index);
            leaf = name ? strrchr(name, '\\') : NULL;
            if (leaf && !strcmp(leaf, "\\a_butn_sm")) accept_x = sibling->horizontal_offset;
        }
        for (sibling = widget->parent->child; sibling; sibling = sibling->next)
        {
            name = tag_get_name(sibling->definition_tag_index);
            leaf = name ? strrchr(name, '\\') : NULL;
            if (!leaf || leaf[1] != '=' || sibling->horizontal_offset >= accept_x) continue;
            pc_menu_widget_text_bounds(sibling->definition_tag_index, &bounds, &text_offset);
            label_end = MAX(label_end, sibling->horizontal_offset + bounds.x1);
        }
        if (label_end) gap = accept_x - label_end - 8;
    }
    for (sibling = widget->parent->child; sibling; sibling = sibling->next)
    {
        name = tag_get_name(sibling->definition_tag_index);
        leaf = name ? strrchr(name, '\\') : NULL;
        if (!leaf) continue;
        button = (!strcmp(leaf, "\\a_butn") || !strcmp(leaf, "\\a_butn_sm")) ? 0 :
            (!strcmp(leaf, "\\b_butn") || !strcmp(leaf, "\\b_butn_sm")) ? 1 :
            (!strcmp(leaf, "\\x_butn") || !strcmp(leaf, "\\x_butn_sm")) ? 2 :
            (!strcmp(leaf, "\\y_butn") || !strcmp(leaf, "\\y_butn_sm")) ? 3 : NONE;
        if (button == NONE) continue;
        width = compact ? menu_button_glyph_compact_key_width(button) : menu_button_glyph_key_width(button);
        pc_menu_widget_text_bounds(sibling->definition_tag_index, &bounds, &text_offset);
        width = MAX(0, width - (bounds.x1 - bounds.x0));
        /* Compact footers are B/CANCEL followed by A/SELECT (or A/OK).
         * Balance the extra width on both ends around the authored center. */
        if (compact && button == 0) width -= gap;
        if (compact) balance += button == 0 ? width : button == 1 ? -width : 0;
        if (compact ? button != 0 || sibling->horizontal_offset > widget->horizontal_offset :
            sibling->horizontal_offset <= widget->horizontal_offset) continue;
        extra += width;
    }
    return compact ? extra - balance / 2 : -extra;
}

/* MCC's generated footer icons carry their button identity in the parent. */
short menu_functions_glyph_button(struct widget_instance *widget, short native)
{
    if (native == NONE && widget->parent)
        return mcc_pause_key_button(widget->parent->definition_tag_index, widget->definition_tag_index);
    return native;
}

boolean menu_functions_glyph_text(struct widget_instance *widget, rectangle2d const *bounds)
{
    rectangle2d definition, parent;
    short text_offset, ignored;
    rectangle2d panel = *bounds;
    char const *name, *parent_name;
    if (!widget->parent) return FALSE;
    name = tag_get_name(widget->definition_tag_index);
    parent_name = tag_get_name(widget->parent->definition_tag_index);
    if (!name || !parent_name ||
        !strstr(name, "\\press_start_to_join") ||
        !strstr(parent_name, "\\lobby\\join4_qtr_join")) return FALSE;
    pc_menu_widget_text_bounds(widget->definition_tag_index, &definition, &text_offset);
    pc_menu_widget_text_bounds(widget->parent->definition_tag_index, &parent, &ignored);
    panel.x0 = bounds->x0 - definition.x0 - text_offset -
        widget->horizontal_offset + parent.x0;
    panel.x1 = panel.x0 + parent.x1 - parent.x0;
    return menu_button_glyph_join_draw(widget->parameters.text_box.text, controller_of(widget), &panel);
}

static boolean map_vote_draw(struct widget_instance *widget, rectangle2d const *bounds);
static void lobby_draw(struct widget_instance *surface, rectangle2d const *bounds);

void menu_functions_text_box_drawn(struct widget_instance *widget, rectangle2d const *bounds)
{
	short row;

	/* (a map can supply widgets with the same names as the port's menus) */
	if (pc_menu_tag(widget->definition_tag_index) && screen_is_modern(screen_of(widget)))
	{
		if (widget->name && !strcmp(widget->name, "browser_surface"))
		{
			menu_browser_draw(bounds, &lobby_browser.view);
			return;
		}
		if (widget->name && (!strcmp(widget->name, "lobby_surface") || !strcmp(widget->name, "preview_surface")))
		{
			lobby_draw(widget, bounds);
			return;
		}
		if (map_vote_draw(widget, bounds))
			return;
	}

#ifdef LINK_PAGE
	if (widget->name && !strcmp(widget->name, "ticker_player_info"))
		link_qr_draw(bounds);
	if (widget->name && !strcmp(widget->name, "invite_qr_text"))
		invite_qr_draw(bounds);
	/* (the Theater's replay page, over its line: UI units, the line from x
	20 at y 392, 390 wide; the code between the Switch's and the PS5's six
	rows, to y 251, and it) */
	if (widget->name && !strcmp(widget->name, "theater_qr_text"))
	{
		real scale = (real)(bounds->x1 - bounds->x0) / 390.0f;

		link_qr_draw_at(_link_qr_replays, network_replay_page_address(), (short)(bounds->x0 + 195 * scale),
			(short)(bounds->y0 - (392 - (258 + 388) / 2) * scale), (short)(126 * scale));
	}
#endif
	/* (the Steam Workshop's picture) */
	if (widget->name && !strcmp(widget->name, "steam_picture"))
	{
		steam_picture_draw(bounds);
		return;
	}
	/* (the Mods screen's texts, and the Steam Workshop's in their places:
	the fonts and widths their lines are measured in, mods_text_fits) */
	for (row = 0; widget->name && row < NUMBER_OF_MOD_TEXT_BOXES; row++)
	{
		if (!strcmp(widget->name, mod_text_box_names[row]) || !strcmp(widget->name, steam_text_box_names[row]))
		{
			mods_screen.fonts[row] = draw_string_get_font();
			mods_screen.widths[row] = (short)(bounds->x1 - bounds->x0);
			return;
		}
	}
	for (row = 0; widget->name && row < NUMBER_OF_THEATER_TEXT_BOXES; row++)
	{
		if (!strcmp(widget->name, theater_text_box_names[row]))
		{
			theater.fonts[row] = draw_string_get_font();
			theater.widths[row] = (short)(bounds->x1 - bounds->x0);
			return;
		}
	}

	/* (the lobby's game data: the font and width its author's line is measured in, lobby_line_fits) */
	if (widget->name && !strcmp(widget->name, "lobby_game_data"))
	{
		lobby_data_box.font = draw_string_get_font();
		lobby_data_box.width = (short)(bounds->x1 - bounds->x0);
		return;
	}
	/* (as the lobby last updated them: the rows' widgets go with it) */
	if (!lobby_icons.count || system_milliseconds() - lobby_icons.updated_at > 250)
		return;
	for (row = 0; row < lobby_icons.count; row++)
	{
		long machine_index = lobby_icons.machines[row];
		rectangle2d icon;
		short size;

		if (lobby_icons.texts[row] != widget)
			continue;
		if (!network_voice_machine_speaking(machine_index) && !network_voice_machine_muted(machine_index))
			return;
		size = (short)MIN(14, bounds->y1 - bounds->y0);
		icon.x1 = (short)(bounds->x1 - 4);
		icon.y0 = (short)((bounds->y0 + bounds->y1 - size) / 2);
		/* (the name's ink: the icon just left of it, centred on its
		capitals) */
		if (widget->parameters.text_box.text && widget->parameters.text_box.text[0])
		{
			rectangle2d text;
			rectangle2d cursor;

			draw_unicode_string_compute_bounds(bounds, widget->parameters.text_box.text, &text, &cursor);
			if (text.x0 - size - 6 >= bounds->x0)
				icon.x1 = (short)(text.x0 - 6);
			icon.y0 = (short)(draw_unicode_string_capital_middle(bounds, widget->parameters.text_box.text) - size / 2);
		}
		icon.x0 = (short)(icon.x1 - size);
		icon.y1 = (short)(icon.y0 + size);
		network_voice_draw_icon(&icon, network_voice_machine_muted(machine_index), 1.0f);
		return;
	}
}

/* the lobby's words (tools/port_settings.py's lobby_words) */
#define LOBBY_WORDS "pc\\main_menu\\multiplayer_type_select\\lobby\\lobby_words"
enum
{
	_lobby_word_dedicated,
};

static boolean map_vote_lobby_check(void);
static boolean map_vote_open(void);

/* whether a line fits across the lobby's game data box, measured in its font as mods_text_fits measures (counted
before the box is first drawn) */
static boolean lobby_line_fits(wchar_t const *line)
{
	static real_argb_color const white = { 1.0f, 1.0f, 1.0f, 1.0f };
	rectangle2d bounds;
	rectangle2d text_bounds;
	rectangle2d cursor;

	if (lobby_data_box.font == NONE)
		return ustrlen(line) <= LOBBY_LINE_CHARACTERS;
	bounds.x0 = 0;
	bounds.y0 = 0;
	bounds.x1 = 0x3FFF;
	bounds.y1 = 480;
	draw_string_set_draw_mode(lobby_data_box.font, NONE, 0, 0, &white);
	draw_unicode_string_compute_bounds(&bounds, line, &text_bounds, &cursor);
	return MAX(text_bounds.x1, cursor.x0) - bounds.x0 <= lobby_data_box.width - MOD_TEXT_MARGIN;
}

/* the lobby panel's first line for an MCC map from the Steam Workshop, under the map's name: its author's name,
once Steam has said (workshop_authors.c), cut short with "..." to stay one line (the box holds 7 lines, which a
dedicated server's game already fills). The item is the one the host's game names (mcc_workshop.h), which a joiner
still downloading the map has too; or this machine's copy's. FALSE for none */
static boolean lobby_author_line(char const map_name[128], wchar_t *line, short size)
{
	struct mcc_workshop_item item;
	char const *item_id = item.id;
	char author[WORKSHOP_AUTHORS_NAME_SIZE];
	wchar_t wide[WORKSHOP_AUTHORS_NAME_SIZE + 1];
	short length, kept;

	if (!mcc_level_name(map_name))
		return FALSE;
	if (!mcc_workshop_wire_unpack(map_name, &item))
	{
		short index = mcc_maps_find(map_name);

		if (index == NONE)
			return FALSE;
		item_id = mcc_maps_item_id(index);
	}
	if (!workshop_authors_get(item_id, author, sizeof(author)))
		return FALSE;
	mods_wide_text(author, wide, NUMBEROF(wide));
	length = (short)ustrlen(wide);
	for (kept = length; ; kept--)
	{
		wide[kept] = 0;
		line[0] = 0;
		text_append(line, size, L"Publisher: ");
		text_append(line, size, wide);
		if (kept < length)
			text_append(line, size, L"...");
		if (!kept || lobby_line_fits(line))
			return TRUE;
	}
}

static struct network_game *lobby_game(void)
{
	void *client = global_network_game_client_get();
	short state_data;

	return client && network_game_client_get_state(client, &state_data) >= _client_state_pregame ?
		network_game_client_get_game(client) : NULL;
}

static short lobby_focused_row(struct widget_instance *list)
{
	short row = list->focused_child ? sibling_index(list->focused_child) : NONE;

	return row < 2 * LOBBY_ROWS ? row : NONE;
}

static void lobby_page_counts(struct lobby_pages *pages, boolean teams, short red, short total)
{
	short column;

	if (pages->teams != teams)
		pages->first[0] = pages->first[1] = 0;
	pages->teams = teams;
	pages->count[0] = teams ? red : total;
	pages->count[1] = total - pages->count[0];
	for (column = 0; column < 2; column++)
	{
		if (pages->first[column] >= pages->count[column])
			pages->first[column] = (short)((pages->count[column] - 1) / LOBBY_ROWS * LOBBY_ROWS);
	}
}

static void lobby_scroll(struct lobby_pages *pages, short column, short direction)
{
	short last = (short)((pages->count[column] - 1) / LOBBY_ROWS * LOBBY_ROWS);

	if (!pages->teams && pages == &multiplayer.lobby_pages)
		last = (short)MAX(0, pages->count[0] - LOBBY_ROWS);
	pages->first[column] = (short)PIN(pages->first[column] + direction * LOBBY_ROWS, 0, last);
}

static boolean lobby_page(struct widget_instance *button)
{
	boolean preview = !strcmp(screen_of(button)->name, "preview_screen");
	short column = sibling_index(button) / 2;

	lobby_scroll(preview ? &multiplayer.preview_pages : &multiplayer.lobby_pages,
		column, !strcmp(button->name, "lobby_previous") ? -1 : 1);
	return TRUE;
}

/* the usual wheel moves focus onto the buttons after the last
visible player, leaving the rest of the roster out of reach */
boolean pc_menu_lobby_scroll(struct widget_instance *screen, short x, short y, short steps)
{
	struct lobby_pages *pages;

	if (!screen || !screen->name || !pc_menu_tag(screen->definition_tag_index) || !screen_is_modern(screen))
		return FALSE;
	if ((!strcmp(screen->name, "server_browser_screen") || !strcmp(screen->name, "join_game_screen")) &&
		y >= 65 && y < 371 && x >= lobby_browser.view.margin && x < 640 - lobby_browser.view.margin)
	{
		struct widget_instance *list = named(screen, "join_game_items_list", 0);

		if (list && list->visible && lobby_browser.count)
		{
			browser_choose(list, (short)PIN(lobby_browser.chosen - steps, 0, lobby_browser.count - 1), TRUE);
			return TRUE;
		}
		return FALSE;
	}
	if (x < 20 || x >= 387 || y < 83 || y >= 396)
		return FALSE;
	if (!strcmp(screen->name, "preview_screen"))
		pages = &multiplayer.preview_pages;
	else if (!strcmp(screen->name, "lobby_screen"))
	{
		pages = &multiplayer.lobby_pages;
		if (!pages->teams)
		{
			if (pages->count[0] <= LOBBY_ROWS)
				return FALSE;
			pages->first[0] = (short)PIN(pages->first[0] - steps, 0, pages->count[0] - LOBBY_ROWS);
			return TRUE;
		}
	}
	else
		return FALSE;
	lobby_scroll(pages, pages->teams && x >= 204, steps > 0 ? -1 : 1);
	return TRUE;
}

static void lobby_page_buttons(struct widget_instance *list, struct lobby_pages const *pages)
{
	struct widget_instance *bar = named(list, "lobby_pages", 0);
	struct widget_instance *button;
	short i = 0;

	if (!bar)
		return;
	for (button = bar->child; button && i < 4; button = button->next, i++)
	{
		static short const positions[] = { 6, 127, 188, 309 };

		button->visible = pages->count[i / 2] > LOBBY_ROWS;
		button->horizontal_offset = pages->teams ? positions[i] : i ? 242 : 77;
	}
	bar->visible = pages->count[0] > LOBBY_ROWS || pages->count[1] > LOBBY_ROWS;
	if (bar->visible && list->focused_child == bar && !bar->focused_child)
		focus_row(bar, pages->first[0] ? 0 : 1);
	focus_off_hidden(bar);
}

static boolean lobby_column(struct widget_instance *row)
{
	struct lobby_pages const *pages = &multiplayer.lobby_pages;
	short index = sibling_index(row);
	short column = index < LOBBY_ROWS ? 1 : 0;
	short shown = pages->count[column] - pages->first[column];

	if (pages->teams && shown > 0)
	{
		focus_row(row->parent, column * LOBBY_ROWS + MIN(index % LOBBY_ROWS, shown - 1));
		ui_play_audio_feedback_sound(SOUND_CURSOR);
	}
	return TRUE;
}

/* group the display by team without reordering the network slots.
The selected slot can move to another page when a player changes sides */
static void lobby_refresh_players(struct widget_instance *list, struct network_game *game, boolean teams)
{
	static short slots[HALO_PORT_MAXIMUM_NETWORK_PLAYERS];
	struct lobby_pages *pages = &multiplayer.lobby_pages;
	short selected = NONE;
	short row = lobby_focused_row(list);
	short team, index, red = 0;
	short local = network_game_client_get_local_machine_index();

	if (teams && pages->teams && row != NONE)
	{
		short column = row / LOBBY_ROWS;
		short old = pages->first[column] + row % LOBBY_ROWS;

		if (old < pages->count[column])
			selected = slots[old + (column ? pages->count[0] : 0)];
	}
	/* (Switch Team can have focus instead of the player's old row) */
	if (game && teams && pages->teams && local != NONE)
	{
		for (index = 0; index < lobby_player_count; index++)
		{
			struct network_player *player = &game->players[slots[index]];

			if (network_player_is_valid(player) && player->machine_index == local &&
				(player->team_index != 0) != (index >= pages->count[0]))
			{
				selected = slots[index];
				break;
			}
		}
	}
	lobby_player_count = 0;
	for (team = 0; game && team < (teams ? 2 : 1); team++)
	{
		for (index = 0; index < HALO_PORT_MAXIMUM_NETWORK_PLAYERS; index++)
		{
			struct network_player *player = &game->players[index];

			if (!network_player_is_valid(player) || (teams && (player->team_index != 0) != team))
				continue;
			slots[lobby_player_count] = index;
			lobby_players[lobby_player_count++] = player;
		}
		if (!team)
			red = lobby_player_count;
	}
	lobby_page_counts(pages, teams, red, lobby_player_count);
	if (selected != NONE)
	{
		for (index = 0; index < lobby_player_count; index++)
		{
			short column = index >= red;
			short offset = column ? index - red : index;

			if (slots[index] != selected)
				continue;
			pages->first[column] = (short)(offset / LOBBY_ROWS * LOBBY_ROWS);
			focus_row(list, column * LOBBY_ROWS + offset % LOBBY_ROWS);
			break;
		}
	}
}

static void lobby_modern_update(struct widget_instance *surface)
{
	struct network_game *game = lobby_game();
	struct widget_instance *screen = screen_of(surface);
	struct widget_instance *list = named(screen, "lobby_list", 0);
	struct lobby_pages *pages = &multiplayer.lobby_pages;
	struct widget_instance *team_button = named(list, "lobby_button_team", 0);
	struct widget_instance *vote_button = named(list, "lobby_button_vote", 0);
	boolean empty = !lobby_player_count;
	boolean host = global_network_game_server_get() != NULL;
	struct widget_instance *row;
	boolean campaign = game_cooperative(game);
	boolean vote;
	short index;

	if (!list)
		return;
	vote = map_vote_lobby_check();
	lobby_refresh_players(list, game, game && !campaign && game->variant.universal_variant.teams);
	if (!pages->teams)
	{
		list_scroll(list, &pages->first[0], lobby_player_count, LOBBY_ROWS);
		pages->first[0] = (short)MIN(pages->first[0], MAX(0, lobby_player_count - LOBBY_ROWS));
	}
	for (index = 0, row = list->child; row && index < 2 * LOBBY_ROWS; index++, row = row->next)
	{
		short column = index / LOBBY_ROWS;

		row->visible = pages->first[column] + index % LOBBY_ROWS < pages->count[column];
		if (row->visible && !column)
			pc_menu_widget_set_size(row->definition_tag_index, pages->teams ? 181 : 363, 31 - index % 2);
	}
	lobby_page_buttons(list, pages);
	visible_set(team_button, game && !campaign && !vote && game->variant.universal_variant.teams);
	if (game && team_button && vote_button)
	{
		short top = menu_lobby_action_y(mcc_level_name(game->map.name), campaign) - 17;

		team_button->vertical_offset = vote_button->vertical_offset = top;
	}
	visible_set(vote_button, vote);
	visible_set(named(list, "lobby_client_bar", 0), !host);
	visible_set(named(list, "lobby_button_bar", 0), host);
	visible_set(named(list, "lobby_host_bar", 0), host);
	lobby_join_help(list);
	if (empty && lobby_player_count)
		focus_row(list, 0);
	focus_off_hidden(list);
}

static struct advertised_game *preview_game(void);
static void preview_profiles(wchar_t *text, short size);
static boolean preview_has_room(struct advertised_game const *game, short players);

static void lobby_draw(struct widget_instance *surface, rectangle2d const *bounds)
{
	boolean prejoin = !strcmp(surface->name, "preview_surface");
	struct widget_instance *list = named(screen_of(surface), prejoin ? "preview_list" : "lobby_list", 0);
	struct widget_instance *focus;
	struct network_game const *game = NULL;
	struct lobby_view view = { 0 };
	struct lobby_summary summary;
	wchar_t profiles[ROW_TEXT_LENGTH];
	wchar_t map[ROW_TEXT_LENGTH], difficulty[ROW_TEXT_LENGTH], publisher[ROW_TEXT_LENGTH * 2];

	if (!list)
		return;
	view.elapsed = system_milliseconds() - surface->creation_time;
	if (prejoin)
	{
		struct advertised_game *advertisement = preview_game();

		if (!advertisement)
			return;
		preview_profiles(profiles, NUMBEROF(profiles));
		view.profiles = profiles;
		view.dedicated = lobby_joined_dedicated;
		view.open = preview_has_room(advertisement, lobby_local_player_count());
		view.preview = multiplayer.preview;
		if (!view.preview)
		{
			byte kind = advertised_game_kind(advertisement);

			summary.server = advertisement->game_name;
			summary.map = advertisement->map_name;
			view.cooperative = advertisement->engine_type == game_engine_none;
			summary.mode = view.cooperative ? L"CO-OP CAMPAIGN" :
				!kind && advertisement->has_teams && advertisement->engine_type == game_engine_slayer ?
				L"TEAM SLAYER" : game_kind_name(advertisement->engine_type, kind, FALSE);
			summary.maximum = advertisement->maximum_player_count;
			summary.machines = advertisement->machine_count;
			view.summary = &summary;
			view.count = advertisement->player_count;
		}
		else
		{
			game = &view.preview->game;
			view.count = game->player_count;
			view.pages = multiplayer.preview_pages;
			view.focused = view.local_machine = NONE;
			view.host_machine = view.preview->host;
		}
	}
	else if ((game = lobby_game()) != NULL)
	{
		view.host = global_network_game_server_get() != NULL;
		view.dedicated = !view.host && (lobby_joined_dedicated || network_game_client_joined_dedicated());
		view.players = lobby_players;
		view.count = lobby_player_count;
		view.pages = multiplayer.lobby_pages;
		view.focused = lobby_focused_row(list);
		view.local_machine = network_game_client_get_local_machine_index();
		view.host_machine = view.host ? view.local_machine :
			view.dedicated ? NONE : network_chat_lobby_host_machine();
		view.local_players = lobby_local_player_count();
		view.seconds = network_game_client_get_seconds_to_game_start(global_network_game_client_get());
	}
	view.game = game;
	if (game)
	{
		struct widget_instance *vote = named(list, "lobby_button_vote", 0);

		view.voting = !prejoin && vote && vote->visible;
		view.cooperative = prejoin ? game->variant.game_engine_index == game_engine_none : game_cooperative(game);
		focus = focused_leaf(list);
		view.action_focused = focus == (view.voting ? vote : named(list, "lobby_button_team", 0));
		view.page_focus = focus && focus->parent && focus->parent == named(list, "lobby_pages", 0) ?
			sibling_index(focus) : NONE;
		if (view.cooperative)
		{
			map_difficulty_text((short)PIN(game->difficulty, 0, 3), difficulty);
			view.difficulty = difficulty;
		}
	}
	if (game || view.summary)
	{
		char const *path = game ? game->map.name : summary.map;

		map_display_name(path, map);
		view.map_name = map;
		view.mcc = mcc_level_name(path);
		if (view.mcc)
		{
			short i;

			lobby_data_box.font = draw_string_get_font();
			lobby_data_box.width = 212;
			for (i = 0; map[i]; i++)
				if (map[i] >= L'a' && map[i] <= L'z')
					map[i] -= L'a' - L'A';
			if (lobby_author_line(path, publisher, NUMBEROF(publisher)))
				view.publisher = publisher + ustrlen(L"Publisher: ");
		}
	}
	menu_lobby_draw(bounds, &view);
}

/* "port lobby update" */
static void lobby_update(struct widget_instance *list)
{
	struct widget_instance *description;
	void *client;
	struct network_game *game;
	short state_data, state;
	wchar_t text[LOBBY_TEXT_LENGTH];
	short index;

	if (screen_is_modern(screen_of(list)))
	{
		lobby_modern_update(list);
		return;
	}
	description = list->parameters.list.extended_description;
	client = global_network_game_client_get();
	game = client ? network_game_client_get_game(client) : NULL;
	state = client ? network_game_client_get_state(client, &state_data) : NONE;

	lobby_player_count = 0;
	for (index = 0; game && state >= _client_state_pregame && index < HALO_PORT_MAXIMUM_NETWORK_PLAYERS; index++)
	{
		if (network_player_is_valid(&game->players[index]))
			lobby_players[lobby_player_count++] = &game->players[index];
	}
	list_scroll(list, &multiplayer.lobby_first, lobby_player_count, CLASSIC_LOBBY_ROWS);
	if (multiplayer.lobby_first > MAX(0, lobby_player_count - CLASSIC_LOBBY_ROWS))
		multiplayer.lobby_first = (short)MAX(0, lobby_player_count - CLASSIC_LOBBY_ROWS);
	rows_update(list, (short)MIN(lobby_player_count, CLASSIC_LOBBY_ROWS), lobby_row_text);
	/* (the rows' players, for their speaker icons) */
	{
		struct widget_instance *row = list->child;

		lobby_icons.count = 0;
		for (index = 0; row && index < MIN(lobby_player_count, CLASSIC_LOBBY_ROWS); row = row->next, index++)
		{
			if (strncmp(row->name, "list_item_", 10))
				break;
			lobby_icons.texts[index] = named(row, "list_item_text", 0);
			lobby_icons.machines[index] = lobby_players[multiplayer.lobby_first + index]->machine_index;
			lobby_icons.count = (short)(index + 1);
		}
		lobby_icons.updated_at = system_milliseconds();
	}
	lobby_join_help(list);
	map_vote_lobby_check();
	visible_set(named(list, "lobby_button_team", 0), game && game->variant.universal_variant.teams);
	/* (the buttons' focus, off Switch Team when it is hidden) */
	focus_off_hidden(named(list, "lobby_button_bar", 0));
	visible_set(named(description, "lobby_right_item", 0), game != NULL && state >= _client_state_pregame);
	if (!game || state < _client_state_pregame)
	{
		profile_name_show(description);
		return;
	}
	lobby_map_show(description, game->map.name);
	{
		short seconds = network_game_client_get_seconds_to_game_start(client);
		char link[TEXT_FIELD_LENGTH];
		wchar_t gametype[NUMBEROF(game->variant.human_readable_game_description) + 1];
		/* (an OpenCE gametype's kind: game_modes.c) */
		wchar_t const *kind = game_modes_variant_kind_name(&game->variant, &game->variant_options);
		/* (a dedicated server's game: its name first, and it waits for
		players while its director holds the countdown) */
		boolean dedicated = lobby_joined_dedicated && !global_network_game_server_get();
		wchar_t name[NUMBEROF(game->name) + ROW_TEXT_LENGTH];
		/* (a Workshop map's author first, under the map's name, in the place of the empty line above the
		countdown) */
		wchar_t author[ROW_TEXT_LENGTH * 2];
		boolean authored = lobby_author_line(game->map.name, author, NUMBEROF(author));
		wchar_t const *mode_line = kind ? kind : engine_names[PIN(game->variant.game_engine_index, 0, 6)];

		name[0] = 0;
		if (dedicated)
		{
			wchar_t word[ROW_TEXT_LENGTH];

			ustrncpy(name, game->name, NUMBEROF(game->name));
			name[NUMBEROF(game->name)] = 0;
			words_get(LOBBY_WORDS, _lobby_word_dedicated, word, NUMBEROF(word));
			text_append(name, NUMBEROF(name), TICKER_SEPARATOR);
			text_append(name, NUMBEROF(name), word);
			text_append(name, NUMBEROF(name), L"\r\n");
		}
		if (!game->variant.game_engine_index && spv3_coop_is_spv3_map(game->map.name) &&
			game->difficulty >= 0 && game->difficulty < 4)
		{
			mode_line = spv3_engine_difficulty_label(game->difficulty);
		}
		ustrncpy(gametype, game->variant.human_readable_game_description, NUMBEROF(gametype) - 1);
		gametype[NUMBEROF(gametype) - 1] = 0;
		usnprintf(text, NUMBEROF(text) - 1, L"%s%s%s%s\r\n%s\r\n%d of %d players\r\n%s%s", authored ? author : L"",
			authored ? L"\r\n" : L"", name, gametype,
			mode_line, lobby_player_count,
			game->maximum_players, authored ? L"" : L"\r\n",
			seconds > 0 ? L"Starting in:" : (game->machine_count < 2 && lobby_player_count < 2) || dedicated ?
				L"Waiting for players" : L"");
		text[NUMBEROF(text) - 1] = 0;
		if (seconds > 0)
		{
			size_t length = ustrlen(text);

			usnprintf(text + length, NUMBEROF(text) - 1 - length, L" %d", seconds);
		}
		if (game->variant.game_engine_index == game_engine_firefight)
		{
			static wchar_t const *const ff_sub_names[NUMBER_OF_FIREFIGHT_SUBMODES] = {
				L"Classic", L"KOTH", L"REQ", L"Escalation", L"Versus", L"AI Director"
			};
			static wchar_t const *const ff_fac_names[NUMBER_OF_FIREFIGHT_FACTIONS] = {
				L"Covenant", L"Mixed", L"Flood", L"Grunts", L"Elites",
				L"Sentinels", L"Cov+Flood", L"Cov+Sent", L"Flood+Sent", L"UNSC"
			};
			static wchar_t const *const ff_diff_names[NUMBER_OF_FIREFIGHT_DIFFICULTIES] = {
				L"Easy", L"Normal", L"Heroic", L"Legendary"
			};
			struct game_engine_firefight_variant const *ffv = &game->variant.game_engine_variant.firefight;
			struct game_variant_options const *ffo = &game->variant_options;
			wchar_t const *sub_lbl = ff_sub_names[PIN(ffo->firefight_submode, 0, NUMBER_OF_FIREFIGHT_SUBMODES - 1)];
			wchar_t const *fac_lbl = ff_fac_names[PIN(ffv->wave_faction, 0, NUMBER_OF_FIREFIGHT_FACTIONS - 1)];
			wchar_t const *dif_lbl = ff_diff_names[PIN(ffv->difficulty, 0, NUMBER_OF_FIREFIGHT_DIFFICULTIES - 1)];
			struct firefight_map_record rec;
			size_t length = ustrlen(text);

			if (ffv->starting_lives < 0)
			{
				usnprintf(text + length, NUMBEROF(text) - 1 - length,
					L"\r\n%s | %s | %s | INF lives", sub_lbl, fac_lbl, dif_lbl);
			}
			else if (ffv->starting_lives == 0)
			{
				usnprintf(text + length, NUMBEROF(text) - 1 - length,
					L"\r\n%s | %s | %s | 0 lives (LMS)", sub_lbl, fac_lbl, dif_lbl);
			}
			else
			{
				usnprintf(text + length, NUMBEROF(text) - 1 - length,
					L"\r\n%s | %s | %s | %d lives", sub_lbl, fac_lbl, dif_lbl,
					(int)ffv->starting_lives);
			}
			length = ustrlen(text);
			if (ffv->set_limit > 0)
				usnprintf(text + length, NUMBEROF(text) - 1 - length, L" | %d sets", (int)ffv->set_limit);
			else
				usnprintf(text + length, NUMBEROF(text) - 1 - length, L" | Endless");
			if (ffo->firefight_wave_twists != _ff_twists_off)
			{
				length = ustrlen(text);
				usnprintf(text + length, NUMBEROF(text) - 1 - length, L" | Twists");
			}
			if (ffo->firefight_revive_enabled)
			{
				length = ustrlen(text);
				usnprintf(text + length, NUMBEROF(text) - 1 - length, L" | Revive");
			}
			if (firefight_stats_get_map_record(game->map.name, NONE, &rec) &&
				(rec.best_score > 0 || rec.best_set > 0))
			{
				length = ustrlen(text);
				usnprintf(text + length, NUMBEROF(text) - 1 - length,
					L"\r\nBest: %ld pts (S%d R%d W%d)",
					rec.best_score, (int)rec.best_set, (int)rec.best_round, (int)rec.best_wave);
			}
		}
		if (global_network_game_server_get() && p2p_invite_link(link, sizeof(link)))
		{
			size_t length = ustrlen(text);

			usnprintf(text + length, NUMBEROF(text) - 1 - length, L"\r\n\r\nInvite link copied:\r\npaste it to friends");
		}
		text_set_length(named(description, "lobby_game_data", 0), text, LOBBY_TEXT_LENGTH);
	}
	profile_name_show(description);
}

/* ---- a dedicated server's map vote (network_map_vote.c): the lobby opens
its screen as a vote begins (a posted X: the lobby's X opens it again, while
the vote runs; Y is the 4-way join screen's), the choices a row each with their votes, the focused one's
map and the time left at the right; A votes (again, for another). Once the
vote is over it shows the winner a moment, and goes back to the lobby */

#define MAP_VOTE_ROWS NETWORK_MAP_VOTE_MAXIMUM_CHOICES
/* the winner shown this long before the screen goes back */
#define MAP_VOTE_WINNER_MILLISECONDS 3000

static struct
{
	short opened_round;
	unsigned long session;
	unsigned long winner_at;
	boolean showing_winner;
	boolean closing;
	short column;
	boolean choice_focused;
	short preview;
	unsigned long preview_since;
	struct network_map_vote_status status;
} map_vote_screen = { NONE };

static void map_vote_begin(struct network_map_vote_status const *status)
{
	map_vote_screen.opened_round = status->round;
	map_vote_screen.session = status->session;
	map_vote_screen.showing_winner = FALSE;
	map_vote_screen.closing = FALSE;
	map_vote_screen.column = 0;
	map_vote_screen.preview = NONE;
}

/* (the round on the wire is a byte, local to one server) */
static boolean map_vote_new(struct network_map_vote_status const *status)
{
	return status->session != map_vote_screen.session || status->round != map_vote_screen.opened_round;
}

/* (the lobby's update) a vote begun since: its screen opened */
static boolean map_vote_lobby_check(void)
{
	struct network_map_vote_status status;

	if (!network_map_vote_status_get(&status) || status.winner != NONE)
		return FALSE;
	if (map_vote_new(&status))
	{
		map_vote_begin(&status);
		ui_widget_port_post_button(0, BUTTON_X);
	}
	return TRUE;
}

/* "port map vote open" (the lobby's X): only while a vote runs */
static boolean map_vote_open(void)
{
	struct network_map_vote_status status;

	return network_map_vote_status_get(&status) && status.winner == NONE;
}

/* "port map vote choose" (a row's A) */
static boolean map_vote_choose(struct widget_instance *widget)
{
	struct network_map_vote_status status;

	if (!network_map_vote_status_get(&status) || map_vote_new(&status) ||
		!network_map_vote_choose(sibling_index(widget)))
		return campaign_fail();
	ui_play_audio_feedback_sound(SOUND_FORWARD);
	return TRUE;
}

static void map_vote_focus(struct widget_instance *list, short choice)
{
	if (choice != focused_row(list))
	{
		focus_row(list, choice);
		ui_play_audio_feedback_sound(SOUND_CURSOR);
	}
}

static boolean map_vote_move(struct widget_instance *list, struct event_record *event)
{
	struct network_map_vote_status const *status = &map_vote_screen.status;
	short row = focused_row(list);
	short dx = 0, dy = 0;

	if (status->winner != NONE || !status->count)
		return TRUE;
	/* (event_manager.c's first event after null is left stick) */
	if (event->type == 1)
	{
		if (event->data.stick.y == SHORT_MIN || event->data.stick.y == SHORT_MAX)
			dy = event->data.stick.y < 0 ? 1 : -1;
		else
			dx = event->data.stick.x < 0 ? -1 : 1;
	}
	else
	{
		switch (event->data.button.index)
		{
		case _gamepad_binary_button_dpad_up: dy = -1; break;
		case _gamepad_binary_button_dpad_down: dy = 1; break;
		case _gamepad_binary_button_dpad_left: dx = -1; break;
		case _gamepad_binary_button_dpad_right: dx = 1; break;
		default: return FALSE;
		}
	}
	if (row != NONE)
		map_vote_screen.column = menu_map_vote_column(status->count, row);
	map_vote_focus(list, menu_map_vote_move(status->count, row, map_vote_screen.column, dx, dy));
	return TRUE;
}

/* (the wheel follows server order even in the grid, stopping at the ends) */
boolean pc_menu_map_vote_scroll(struct widget_instance *widget, long steps)
{
	struct widget_instance *list;
	struct network_map_vote_status const *status = &map_vote_screen.status;
	short row;

	if (!widget->name || strcmp(widget->name, "map_vote_screen") ||
		!pc_menu_tag(widget->definition_tag_index) || !screen_is_modern(widget))
		return FALSE;
	list = named(widget, "map_vote_list", 0);
	if (list && status->count && status->winner == NONE)
	{
		row = focused_row(list);
		if (row != NONE)
			map_vote_focus(list, (short)PIN(row - PIN(steps, -4, 4), 0, status->count - 1));
	}
	return TRUE;
}

static void map_vote_row_text(short row, wchar_t *text)
{
	struct network_map_vote_status const *status = &map_vote_screen.status;
	wchar_t map[ROW_TEXT_LENGTH];
	wchar_t gametype[NETWORK_MAP_VOTE_GAMETYPE_SIZE];
	short index;

	map_display_name(status->map_names[row], map);
	for (index = 0; status->gametypes[row][index] && index < NETWORK_MAP_VOTE_GAMETYPE_SIZE - 1; index++)
	{
		char character = status->gametypes[row][index];

		gametype[index] = (wchar_t)(unsigned char)(character >= 'a' && character <= 'z' ? character - 'a' + 'A' : character);
	}
	gametype[index] = 0;
	usnprintf(text, ROW_TEXT_LENGTH - 1, L"%s%s  %s  (%d)", row == status->chosen ? L"* " : L"", map, gametype,
		status->votes[row]);
	text[ROW_TEXT_LENGTH - 1] = 0;
}

static void map_vote_modern_update(struct widget_instance *list)
{
	struct network_map_vote_status *status = &map_vote_screen.status;
	struct widget_instance *item = list->child;
	boolean heard = network_map_vote_status_get(status);
	unsigned long now = system_milliseconds();
	short row;

	if (heard && map_vote_new(status))
		map_vote_begin(status);
	if (heard && status->winner != NONE && !map_vote_screen.showing_winner)
	{
		map_vote_screen.showing_winner = TRUE;
		map_vote_screen.winner_at = now;
	}
	if ((!heard || (status->winner != NONE && now - map_vote_screen.winner_at >= MAP_VOTE_WINNER_MILLISECONDS)) &&
		!map_vote_screen.closing)
	{
		map_vote_screen.closing = TRUE;
		ui_widget_port_post_button(0, BUTTON_B);
	}
	for (row = 0; item && row < NETWORK_MAP_VOTE_MAXIMUM_CHOICES; row++, item = item->next)
	{
		rectangle2d bounds;

		item->visible = row < status->count;
		if (!item->visible)
			continue;
		menu_map_vote_bounds(status->count, row, &bounds);
		item->horizontal_offset = bounds.x0;
		item->vertical_offset = bounds.y0;
		pc_menu_widget_set_size(item->definition_tag_index, bounds.x1 - bounds.x0, bounds.y1 - bounds.y0);
	}
	row = focused_row(list);
	if (heard && (row >= status->count || status->winner != NONE))
	{
		row = status->winner != NONE ? status->winner : 0;
		focus_row(list, row);
	}
	/* (LOBBY can keep the same map on display without restarting the fade) */
	map_vote_screen.choice_focused = row != NONE;
	if (row == NONE)
		row = status->chosen != NONE ? status->chosen : 0;
	if (row != map_vote_screen.preview)
	{
		map_vote_screen.preview = row;
		map_vote_screen.preview_since = now;
	}
}

static boolean map_vote_draw(struct widget_instance *widget, rectangle2d const *bounds)
{
	struct network_map_vote_status const *status = &map_vote_screen.status;

	if (!screen_is_modern(screen_of(widget)))
		return FALSE;
	if (widget->name && !strcmp(widget->name, "map_vote_right_item"))
	{
		if (map_vote_screen.preview >= 0 && map_vote_screen.preview < status->count)
			menu_map_vote_details(bounds, status, map_vote_screen.preview, map_vote_screen.choice_focused,
				controller_of(widget), system_milliseconds() - map_vote_screen.preview_since);
		return TRUE;
	}
	if (widget->parent && widget->parent->name && !strcmp(widget->parent->name, "map_vote_list"))
	{
		short row = sibling_index(widget);

		if (row < status->count)
			menu_map_vote_choice(bounds, status, row, widget == widget->parent->focused_child);
		return TRUE;
	}
	return FALSE;
}

/* "port map vote update" */
static void map_vote_update(struct widget_instance *list)
{
	struct widget_instance *description;
	struct network_map_vote_status *status = &map_vote_screen.status;
	wchar_t text[LOBBY_TEXT_LENGTH];
	wchar_t name[ROW_TEXT_LENGTH];
	short row;
	boolean heard;
	unsigned long now;

	if (screen_is_modern(screen_of(list)))
	{
		map_vote_modern_update(list);
		return;
	}
	description = list->parameters.list.extended_description;
	heard = network_map_vote_status_get(status);
	now = system_milliseconds();

	if (heard && map_vote_new(status))
		map_vote_begin(status);
	/* (no vote, or its winner shown long enough: back to the lobby, once) */
	if (heard && status->winner != NONE && !map_vote_screen.showing_winner)
	{
		map_vote_screen.showing_winner = TRUE;
		map_vote_screen.winner_at = now;
	}
	if ((!heard || (status->winner != NONE && now - map_vote_screen.winner_at >= MAP_VOTE_WINNER_MILLISECONDS)) &&
		!map_vote_screen.closing)
	{
		map_vote_screen.closing = TRUE;
		ui_widget_port_post_button(0, BUTTON_B);
	}
	if (!heard)
	{
		rows_update(list, 0, map_vote_row_text);
		visible_set(named(description, "lobby_right_item", 0), FALSE);
		return;
	}
	rows_update(list, status->count, map_vote_row_text);
	row = focused_row(list);
	if (status->winner != NONE)
		row = status->winner;
	else if (row == NONE || row >= status->count)
		row = status->chosen != NONE ? status->chosen : 0;
	visible_set(named(description, "lobby_right_item", 0), TRUE);
	lobby_map_show(description, status->map_names[row]);
	if (status->winner != NONE)
	{
		map_display_name(status->map_names[status->winner], name);
		usnprintf(text, NUMBEROF(text) - 1, L"Next game:\r\n%s\r\n%d vote%s", name, status->votes[status->winner],
			status->votes[status->winner] == 1 ? L"" : L"s");
	}
	else
	{
		wchar_t gametype[NETWORK_MAP_VOTE_GAMETYPE_SIZE];
		short index;

		for (index = 0; status->gametypes[row][index] && index < NETWORK_MAP_VOTE_GAMETYPE_SIZE - 1; index++)
		{
			char character = status->gametypes[row][index];

			gametype[index] = (wchar_t)(unsigned char)(character >= 'a' && character <= 'z' ? character - 'a' + 'A' :
				character);
		}
		gametype[index] = 0;
		usnprintf(text, NUMBEROF(text) - 1, L"%s\r\n%d vote%s\r\n\r\n%d s left\r\n\r\n%s", gametype,
			status->votes[row], status->votes[row] == 1 ? L"" : L"s", status->seconds_left,
			status->chosen == NONE ? L"A: vote" : row == status->chosen ? L"Your vote" : L"A: change vote");
	}
	text[NUMBEROF(text) - 1] = 0;
	text_set_length(named(description, "lobby_game_data", 0), text, LOBBY_TEXT_LENGTH);
	profile_name_show(description);
}

/* ---- an in-progress game's lobby, before joining it (Direct Link and
LAN's rows of games under way): what its advertisement tells (no players'
names: they come with joining), JOIN GAME. Split screen players join here
as in the lobby (lobby_join), for the game starts at once for a machine
that joins it: player 1 as it opens, the others with START */

/* (without broadcast replies, the entry expires unless we keep probing
while the preview and ADD PLAYER are open) */
static void preview_direct_update(void)
{
	if (multiplayer.preview_address)
		network_game_client_direct_poll(global_network_game_client_get());
}

static void preview_direct_stop(void)
{
	preview_reset();
	if (multiplayer.preview_address)
	{
		network_game_client_direct_stop();
		multiplayer.preview_address = 0;
	}
}

/* the previewed game, found again among the client's (NULL: gone) */
static struct advertised_game *preview_game(void)
{
	void *client = global_network_game_client_get();
	struct advertised_game *games = client ? network_game_client_get_available_games(client) : NULL;
	short index;

	for (index = 0; games && index < MAXIMUM_ADVERTISED_GAMES; index++)
	{
		if (network_game_client_advertised_game_is_valid(&games[index]) &&
			!csmemcmp(games[index].key_id, multiplayer.preview_key_id, sizeof(multiplayer.preview_key_id)) &&
			!csmemcmp(games[index].xnaddr, multiplayer.preview_xnaddr, sizeof(multiplayer.preview_xnaddr)))
		{
			return &games[index];
		}
	}
	return NULL;
}

/* the preview's status's end: the players joining from here, when there
are more than one (split screen) */
static void preview_players_text(wchar_t *text, short size)
{
	short controller;
	size_t length;

	if (lobby_local_player_count() < 2)
		return;
	length = ustrlen(text);
	usnprintf(text + length, size - 1 - length, L"\r\n\r\nJoining from here:");
	for (controller = 0; controller < MAXIMUM_LOCAL_PLAYERS; controller++)
	{
		struct player_profile profile;
		wchar_t name[NUMBEROF(profile.player_name) + 1];

		if (!player_ui_local_player_wants_to_play_multiplayer(controller))
			continue;
		player_ui_get_active_player_profile(controller, &profile);
		ustrncpy(name, profile.player_name, NUMBEROF(profile.player_name));
		name[NUMBEROF(profile.player_name)] = 0;
		text[size - 1] = 0;
		length = ustrlen(text);
		usnprintf(text + length, size - 1 - length, L"\r\n%s  [P%d]", name, controller + 1);
	}
	text[size - 1] = 0;
}

static boolean preview_has_room(struct advertised_game const *game, short players)
{
	return game && game->open && players <= MAXIMUM_LOCAL_PLAYERS &&
		game->player_count + MAX(1, players) <= game->maximum_player_count;
}

static void preview_profiles(wchar_t *text, short size)
{
	short controller;

	text[0] = 0;
	for (controller = 0; controller < MAXIMUM_LOCAL_PLAYERS; controller++)
	{
		struct player_profile profile;
		wchar_t name[NUMBEROF(profile.player_name) + 1];

		if (!player_ui_local_player_wants_to_play_multiplayer(controller))
			continue;
		player_ui_get_active_player_profile(controller, &profile);
		ustrncpy(name, profile.player_name, NUMBEROF(profile.player_name));
		name[NUMBEROF(profile.player_name)] = 0;
		if (text[0])
			text_append(text, size, L"   /   ");
		text_append(text, size, name);
	}
}

static void preview_modern_update(struct widget_instance *surface)
{
	struct widget_instance *list = named(screen_of(surface), "preview_list", 0);
	struct lobby_pages *pages = &multiplayer.preview_pages;
	struct widget_instance *bar = named(list, "preview_button_bar", 0);
	struct widget_instance *join = named(bar, "preview_button_join", 0);
	struct widget_instance *add = named(bar, "preview_button_add", 0);
	struct advertised_game *game;
	struct network_preview const *preview;
	short players = lobby_local_player_count();

	if (!list)
		return;
	preview_direct_update();
	game = preview_game();
	preview = network_preview_update(game, pages->first[0], pages->first[1]);
	multiplayer.preview = preview;
	if (preview)
		lobby_page_counts(pages, preview->game.variant.game_engine_index && preview->game.variant.universal_variant.teams,
			preview->red, preview->game.player_count);
	else
		lobby_page_counts(pages, FALSE, 0, 0);
	if (join && add)
	{
		join->disabled = !preview_has_room(game, players);
		add->disabled = !preview_has_room(game, players + 1);
		if (bar->focused_child && bar->focused_child->disabled)
			focus_row(bar, join->disabled ? NONE : 0);
	}
	visible_set(named(list, "preview_status", 0), !game);
	lobby_page_buttons(list, pages);
	focus_off_hidden(list);
	lobby_join_help(list);
}

/* "port lobby preview update" */
static void preview_update(struct widget_instance *list)
{
	struct widget_instance *description;
	struct advertised_game *game;
	boolean valid;
	wchar_t text[LOBBY_TEXT_LENGTH], name[NUMBEROF(game->game_name) + 1];

	if (screen_is_modern(screen_of(list)))
	{
		preview_modern_update(list);
		return;
	}
	description = list->parameters.list.extended_description;
	game = preview_game();
	valid = game != NULL;

	visible_set(named(description, "lobby_right_item", 0), valid);
	if (valid)
	{
		/* (a Workshop map's author first, as in the lobby: the advertisement names no item, so this machine's
		copy's) */
		wchar_t author[ROW_TEXT_LENGTH * 2];
		boolean authored = lobby_author_line(game->map_name, author, NUMBEROF(author));

		lobby_map_show(description, game->map_name);
		usnprintf(text, NUMBEROF(text) - 1, L"%s%s%s\r\n%d of %d players\r\non %d machines", authored ? author : L"",
			authored ? L"\r\n" : L"", game_kind_name(game->engine_type, advertised_game_kind(game), FALSE),
			game->player_count, game->maximum_player_count, game->machine_count);
		text[NUMBEROF(text) - 1] = 0;
		text_set_length(named(description, "lobby_game_data", 0), text, LOBBY_TEXT_LENGTH);
		ustrncpy(name, game->game_name, NUMBEROF(game->game_name));
		name[NUMBEROF(game->game_name)] = 0;
		/* (the text box does not wrap: lines of up to 28 characters) */
		usnprintf(text, NUMBEROF(text) - 1, L"%s\r\n\r\nThis game is under way.\r\n\r\n%s", name,
			game->open ? L"JOIN GAME joins it now;\r\nits players show then." :
			L"It cannot be joined now:\r\nit is loading, over or full.");
		text[NUMBEROF(text) - 1] = 0;
		preview_players_text(text, NUMBEROF(text));
	}
	else
		usnprintf(text, NUMBEROF(text) - 1, L"The game is gone.");
	text[NUMBEROF(text) - 1] = 0;
	text_set_length(named(list, "preview_status", 0), text, LOBBY_TEXT_LENGTH);
	lobby_join_help(list);
	profile_name_show(description);
}

/* "port lobby preview add" (START): as the lobby's ("port lobby join"), a
controller not joining chooses its profile, to join with the others; a
joining player's START is the focused button's */
static boolean preview_add(struct widget_instance *widget, short controller, boolean *widget_deleted)
{
	struct advertised_game *game = preview_game();
	short count = lobby_local_player_count();

	if (lobby_controller_playing(controller))
	{
		ui_widget_port_dispatch_event(focused_leaf(widget), BUTTON_START, controller, widget_deleted);
		return FALSE;
	}
	if (!game || !game->open || count >= MAXIMUM_LOCAL_PLAYERS)
		return campaign_fail();
	if (game->player_count + count >= game->maximum_player_count)
	{
		display_error_text_deferred(L"The game is full.", NONE);
		return campaign_fail();
	}
	lobby_join.controller = controller;
	event_manager_post_button(0, BUTTON_Y);
	return FALSE;
}

/* "port lobby preview leave" (B): a joining player stays out, the last of
them backing out (TRUE); a controller not joining cancels ADD PLAYER, else
backs out for them all (the game is not joined yet: none is kept here) */
static boolean preview_leave(short controller)
{
	short index;

	if (!lobby_controller_playing(controller))
	{
		if (lobby_join.adding)
		{
			lobby_join_reset();
			return FALSE;
		}
		for (index = 0; index < MAXIMUM_LOCAL_PLAYERS; index++)
			player_ui_local_player_left_multiplayer_game(index);
	}
	else
		player_ui_local_player_left_multiplayer_game(controller);
	if (lobby_local_player_count())
		return FALSE;
	preview_direct_stop();
	return TRUE;
}

/* "port lobby preview join": with the players joining from here (player 1,
as the preview opened, and those added), whom the lobby asks the host for
all at once ("net splitscreen prejoin players"): it starts the machine in
the game once it has them all */
static boolean preview_join(struct widget_instance *widget, short controller, boolean *widget_deleted)
{
	struct advertised_game *game = preview_game();

	if (!preview_has_room(game, lobby_local_player_count()))
		return campaign_fail();
	if (!lobby_local_player_count() && !multiplayer_player(controller))
		return FALSE;
	lobby_dedicated_set(game, lobby_joined_dedicated && p2p_joined_listed_host());
	if (!ui_widget_port_join(widget, game, LOBBY_NAME, multiplayer.preview_address, widget_deleted))
		return FALSE;
	preview_direct_stop();
	return TRUE;
}

/* ---- ADD PLAYER's screen: the Xbox's split screen profile select
(tools/port_settings.py's _join4: its widgets and bitmaps), a quarter for
each controller. A controller not playing presses A in its quarter to join,
chooses a profile on the Xbox's spinner, and presses A to select it ("1wide
plyr prof set for game": the controller's active profile); B goes back a
step. A selected or playing quarter's A (or Enter) brings the players who
selected theirs into the lobby; player 1's B goes back without them. The
keyboard's SPACE makes the keyboard player 1 alone, when it shares player
1 with a gamepad and a port is free (xinput_sdl.c's halo_keyboard_alone_set):
that gamepad then joins in a quarter of its own. Each quarter takes its own
controller's presses (pc_menu_screen_routes_by_controller) */

#define JOIN4_NAME "pc\\main_menu\\multiplayer_type_select\\lobby\\join4_screen"

/* (xinput_sdl.c) the keyboard's SPACE held; the keyboard plays player 1
alone; whether it shares port 0 with a gamepad; how many gamepads there
are */
extern unsigned char halo_keyboard_join_held(void);
extern void halo_keyboard_alone_set(unsigned char alone);
extern unsigned char halo_keyboard_shares_gamepad(void);
extern int halo_gamepad_count(void);

enum
{
	_join4_away,
	_join4_choosing,
	_join4_selected,
};

static struct
{
	unsigned char state[MAXIMUM_LOCAL_PLAYERS];
	/* the profile each choosing player's spinner started on (two joining
	at once start on different ones) */
	long starting[MAXIMUM_LOCAL_PLAYERS];
	/* the controller whose START opened the screen (it joins at once) */
	short opener;
	boolean keyboard_held;
	/* "All four controllers are in use." and the like, for a while */
	wchar_t notice[64];
	unsigned long notice_until;
} join4;

static void join4_notice(wchar_t const *text)
{
	ustrncpy(join4.notice, text, NUMBEROF(join4.notice) - 1);
	join4.notice[NUMBEROF(join4.notice) - 1] = 0;
	join4.notice_until = system_milliseconds() + 3000;
}

/* the quarters' events that set them at first (no button the PC's
controllers have): a player's shows their profile, the opener's its
spinner */
#define JOIN4_EVENT_PLAYING 4
#define JOIN4_EVENT_OPENER 5

/* "port join4 open" (the screen made, its quarters with it): nobody joining
yet, but the players in the game and the controller whose START opened it;
the host's countdown waits (as for the profile screen) */
static boolean join4_open(struct widget_instance *screen)
{
	struct widget_instance *quarters[8];
	struct widget_instance *child;
	long quarter = tag_loaded('DeLa', "pc\\main_menu\\multiplayer_type_select\\lobby\\join4_qtr_join");
	short controller, count = 0, index;

	for (controller = 0; controller < MAXIMUM_LOCAL_PLAYERS; controller++)
		join4.state[controller] = _join4_away;
	join4.opener = lobby_join.controller;
	join4.keyboard_held = TRUE;
	/* (player 1's quarter shows their profile: the one used last, when the
	main menu cleared the active one) */
	if (player_ui_get_active_player_profile_index(0) == NONE)
	{
		struct player_profile profile;
		long last = player_ui_get_player1_last_used_profile_index();

		if (last != NONE && player_profile_get(last, &profile))
			player_ui_set_active_player_profile(0, last, &profile);
	}
	join4.notice[0] = 0;
	lobby_join.controller = NONE;
	lobby_join.adding = TRUE;
	/* (a quarter's event replaces it: the list is taken first) */
	for (child = screen->child; child && count < (short)NUMBEROF(quarters); child = child->next)
	{
		if (child->definition_tag_index == quarter)
			quarters[count++] = child;
	}
	for (index = 0; index < count; index++)
	{
		boolean deleted = FALSE;

		controller = quarters[index]->local_player_index;
		if (controller < 0 || controller >= MAXIMUM_LOCAL_PLAYERS)
			continue;
		if (lobby_controller_playing(controller))
			ui_widget_port_dispatch_event(quarters[index], JOIN4_EVENT_PLAYING, controller, &deleted);
		else if (controller == join4.opener && input_has_gamepad(controller))
			ui_widget_port_dispatch_event(quarters[index], JOIN4_EVENT_OPENER, controller, &deleted);
	}
	join4.opener = NONE;
	return TRUE;
}

/* "port join4 join" (A, START): a controller not playing joins (FALSE:
its quarter stays), port 0 included, whichever controller opened the menu */
static boolean join4_join(short controller)
{
	return controller >= 0 && controller < MAXIMUM_LOCAL_PLAYERS && input_has_gamepad(controller) &&
		!lobby_controller_playing(controller);
}

/* whether another player of this machine plays, or has selected, the
profile; with choosing, or has a spinner started on it */
static boolean join4_profile_has(short controller, long profile, boolean choosing)
{
	short other;

	for (other = 0; other < MAXIMUM_LOCAL_PLAYERS; other++)
	{
		if (other == controller)
			continue;
		if ((lobby_controller_playing(other) || join4.state[other] == _join4_selected) &&
			player_ui_get_active_player_profile_index(other) == profile)
		{
			return TRUE;
		}
		if (choosing && join4.state[other] == _join4_choosing && join4.starting[other] == profile)
			return TRUE;
	}
	return FALSE;
}

static boolean join4_profile_taken(short controller, long profile)
{
	return join4_profile_has(controller, profile, FALSE);
}

static boolean join4_profile_free(short controller, long profile)
{
	return !join4_profile_has(controller, profile, TRUE);
}

/* "port join4 select" (A, START on the spinner): the profile is the
controller's ("1wide plyr prof set for game"), unless another player has it
(FALSE: the spinner stays) */
static boolean join4_select(struct widget_instance *widget, struct event_record *event, boolean *widget_deleted)
{
	short controller = controller_of(widget);

	if (!game_function("1wide plyr prof set for game", widget, event, widget_deleted))
		return FALSE;
	if (join4_profile_taken(controller, player_ui_get_active_player_profile_index(controller)))
	{
		join4_notice(L"Another player has that profile.");
		ui_play_audio_feedback_sound(SOUND_ERROR);
		return FALSE;
	}
	return TRUE;
}

/* "port join4 choosing", "port join4 leave", "port join4 ready", "port
join4 unready": the controller's quarter */
static boolean join4_set(short controller, unsigned char state)
{
	if (controller >= 0 && controller < MAXIMUM_LOCAL_PLAYERS)
		join4.state[controller] = state;
	return TRUE;
}

/* The screen handles B before the quarters. Let a joining pad's quarter
handle it, even when that pad is port 0. */
static boolean join4_back(short controller)
{
	short other;

	if (controller < 0 || controller >= MAXIMUM_LOCAL_PLAYERS || join4.state[controller] != _join4_away)
		return FALSE;
	if (controller == 0 && !lobby_controller_playing(0))
	{
		/* The keyboard can still close an empty screen. */
		for (other = 1; other < MAXIMUM_LOCAL_PLAYERS; other++)
			if (lobby_controller_playing(other))
				return FALSE;
	}
	else if (controller != 0 && (lobby_controller_playing(0) || !lobby_controller_playing(controller)))
		return FALSE;
	lobby_join_reset();
	return TRUE;
}

/* "port join4 done" (a selected or playing quarter's A): those who
selected their profile join, back to the lobby (whose "net splitscreen
prejoin players" adds them); FALSE while a player is still choosing, and
for the keyboard's SPACE (join4_keyboard's) */
static boolean join4_done(short pressed_by)
{
	short controller;

	if (pressed_by == 0 && halo_keyboard_join_held())
		return FALSE;
	for (controller = 0; controller < MAXIMUM_LOCAL_PLAYERS; controller++)
	{
		if (join4.state[controller] == _join4_choosing)
		{
			join4_notice(L"Waiting for every player to select a profile.");
			return FALSE;
		}
	}
	for (controller = 0; controller < MAXIMUM_LOCAL_PLAYERS; controller++)
	{
		long profile = player_ui_get_active_player_profile_index(controller);

		if (join4.state[controller] == _join4_selected && profile != NONE &&
			!lobby_controller_playing(controller) && !ui_widget_port_multiplayer_player(controller, profile))
		{
			platform_log("menus: player %d could not join", controller + 1);
		}
	}
	lobby_join_reset();
	return TRUE;
}

/* the keyboard's SPACE: player 1 alone, freeing the gamepad it shared */
static void join4_keyboard(void)
{
	boolean down = halo_keyboard_join_held() != 0;
	boolean pressed = down && !join4.keyboard_held;

	join4.keyboard_held = down;
	if (!pressed || !halo_keyboard_shares_gamepad())
		return;
	if (halo_gamepad_count() >= MAXIMUM_LOCAL_PLAYERS)
	{
		join4_notice(L"All four controllers are in use.");
		return;
	}
	halo_keyboard_alone_set(TRUE);
	join4_notice(L"The keyboard plays alone: controller 1 can join.");
}

/* "port join4 update" (each frame): SPACE, and the keyboard's keys (the
controller's are the Xbox's, at the bottom right) */
static void join4_update(struct widget_instance *widget)
{
	struct widget_instance *screen = screen_of(widget);

	preview_direct_update();
	join4_keyboard();
	text_set(named(screen, "join4_hint", 0),
		system_milliseconds() < join4.notice_until ? join4.notice :
		menu_button_glyph_join_hint(halo_keyboard_shares_gamepad() &&
			halo_gamepad_count() < MAXIMUM_LOCAL_PLAYERS, controller_of(screen)));
}

static long join4_tag(void)
{
	return tag_loaded('DeLa', JOIN4_NAME);
}

/* (ui_widget.c) whether the screen reads every controller's events, not
only its player's: the lobby, where another controller's START joins and
a player's B leaves (lobby_join_start, lobby_leave: each knows its
controller), however many players there are, and ADD PLAYER's quarters */
unsigned char pc_menu_screen_reads_every_controller(struct widget_instance const *widget)
{
	long tag;

	while (widget && widget->parent)
		widget = widget->parent;
	if (!widget || (tag = widget->definition_tag_index) == NONE)
		return FALSE;
	/* (looked up each time: the menus' tags are made again with each map) */
	return tag == tag_loaded('DeLa', LOBBY_NAME) ||
		tag == tag_loaded('DeLa', "pc\\main_menu\\multiplayer_type_select\\lobby\\preview_screen") ||
		tag == join4_tag();
}

/* (ui_widget.c) whether the widgets of the screen take a controller's
events by their own controller alone: ADD PLAYER's quarters, each a
controller's (the screen itself takes them all, to pass to its quarters) */
unsigned char pc_menu_screen_routes_by_controller(struct widget_instance const *widget)
{
	struct widget_instance const *screen = widget;

	while (screen && screen->parent)
		screen = screen->parent;
	return screen && screen->definition_tag_index != NONE && screen->definition_tag_index == join4_tag();
}

/* ---- the gametype editor: Edit Gametypes' list (the built-in gametypes
and those saved), the gametype being edited (player_ui's) or Server Setup's
(a copy of the game's gametype), its options' screens: each option a
spinner, found by its name (the PC version's screens put them in another
order than the Xbox's, whose functions of the same names walk them by
place) */

boolean ui_widget_port_gametype_edit_begin(long profile_index);
boolean ui_widget_port_gametype_save(struct widget_instance *widget, boolean *widget_deleted);
boolean ui_widget_port_game_variant_set(struct game_variant *variant, struct game_variant_options const *options);
boolean ui_widget_port_gametype_delete(long profile_index);

#define GAMETYPE_EDIT_ROWS 11

static struct
{
	/* the list's */
	long gametypes[MAXIMUM_GAMETYPES];
	short count, first, chosen;
	boolean stale;
	long deleting;
	/* Server Setup's copy of the game's gametype, edited in place of
	player_ui's (setup) */
	boolean setup;
	struct game_variant setup_variant;
	struct game_variant_options setup_options;
	/* the vehicle screen's side shown */
	short vehicle_side;
	/* Modern filmstrip/card gametype editor state */
	long page;
	short modern_first, modern_selected;
} gametype_edit = { { 0 }, 0, 0, 0, TRUE, NONE, FALSE, { 0 }, { 0 }, 0, 0, 0, 0 };

static struct game_variant *edit_variant(void)
{
	return gametype_edit.setup ? &gametype_edit.setup_variant : player_ui_get_edit_playlist_profile();
}

static struct game_variant_options *edit_options(void)
{
	return gametype_edit.setup ? &gametype_edit.setup_options : player_ui_get_edit_playlist_options();
}

enum
{
	_option_long,		/* a long of the variant */
	_option_byte,		/* a byte of the variant */
	_option_flag,		/* a bit of the variant's flags (argument), set by value 1 */
	_option_health,		/* the variant's health, tenths */
	_option_short,		/* a short of the options */
	_option_option_byte,	/* a byte of the options */
	_option_radar,		/* the options' radar players, and the variant's flag */
	_option_setting,	/* the host's own (config.toml): Server Setup's copy only */
	_option_variant_short,	/* a short of the variant */
	_option_variant_u8,	/* an unsigned byte value of the variant */
	_option_unit_mask,	/* bit(s) in options->firefight_unit_toggles (1 = enabled, 0 = disabled) */
	_option_option_ulong,	/* an unsigned long of the options */
	_option_byte_value,	/* a byte of the variant, its number (not on or off) */
	_option_ff_prog_skulls	/* synced options->firefight_skull_progression_mode & variant->progression_skulls */
};

struct gametype_option
{
	char const *spinner;
	short kind;
	short offset;
	unsigned long argument;
	short count;
	long values[16];
	/* (_option_setting: the setting, and its values' text) */
	char const *setting;
	char const *setting_values[16];
};

#define VARIANT_FIELD(field) (short)offsetof(struct game_variant, field)
#define OPTIONS_FIELD(field) (short)offsetof(struct game_variant_options, field)
#define TIME_LIMITS { 0, 10, 15, 20, 25, 30, 45 }

static struct gametype_option const gametype_options[] =
{
	/* OPENCE OPTIONS (OpenCE's gametypes: game_modes.c) */
	{ "oce_mode_spinner", _option_option_byte, OPTIONS_FIELD(mode), 0, 5,
		{ _game_mode_none, _game_mode_swat, _game_mode_infection, _game_mode_gun_game, _game_mode_headhunter } },
	{ "oce_hardcore_spinner", _option_option_byte, OPTIONS_FIELD(hardcore), 0, 2, { FALSE, TRUE } },
	{ "inf_zombies_spinner", _option_option_byte, OPTIONS_FIELD(infection_initial_zombies), 0, 6, { 1, 2, 3, 4, 8, 16 } },
	{ "inf_speed_spinner", _option_option_byte, OPTIONS_FIELD(infection_zombie_speed), 0, 6,
		{ 100, 110, 125, 150, 175, 200 } },
	{ "inf_damage_spinner", _option_option_byte, OPTIONS_FIELD(infection_skull_damage), 0, 4, { 100, 150, 200, 250 } },
	{ "inf_respawn_spinner", _option_option_byte, OPTIONS_FIELD(infection_respawn_time), 0, 6, { 1, 3, 5, 10, 15, 30 } },
	{ "inf_countdown_spinner", _option_option_byte, OPTIONS_FIELD(infection_countdown), 0, 5, { 0, 5, 10, 15, 30 } },
	{ "inf_shields_spinner", _option_option_byte, OPTIONS_FIELD(infection_zombie_shields), 0, 2, { FALSE, TRUE } },
	{ "gg_order_spinner", _option_option_byte, OPTIONS_FIELD(gun_game_order), 0, 3,
		{ _gun_game_order_strongest_first, _gun_game_order_weakest_first, _gun_game_order_random } },
	{ "gg_melee_spinner", _option_option_byte, OPTIONS_FIELD(gun_game_melee_demotes), 0, 2, { FALSE, TRUE } },
	/* player options */
	{ "number_of_lives_spinner", _option_long, VARIANT_FIELD(universal_variant.lives), 0, 4, { 0, 1, 3, 5 } },
	{ "maximum_health_spinner", _option_health, 0, 0, 6, { 5, 10, 15, 20, 30, 40 } },
	{ "shields_spinner", _option_flag, 0, FLAG(_game_variant_no_shields_bit), 2, { 0, 1 } },
	{ "respawn_time_spinner", _option_long, VARIANT_FIELD(universal_variant.respawn_time), 0, 4, { 0, 150, 300, 450 } },
	{ "respawn_time_growth_spinner", _option_long, VARIANT_FIELD(universal_variant.respawn_time_growth), 0, 4,
		{ 0, 150, 300, 450 } },
	{ "odd_man_out_spinner", _option_byte, VARIANT_FIELD(universal_variant.odd_man_out), 0, 2, { 1, 0 } },
	{ "invisible_players_spinner", _option_flag, 0, FLAG(_game_variant_always_invisible_bit), 2, { 1, 0 } },
	{ "suicide_penalty_spinner", _option_long, VARIANT_FIELD(universal_variant.suicide_penalty), 0, 4,
		{ 0, 150, 300, 450 } },
	/* item options (weapon sets: the PC's list, then the Xbox's NO GRENADES) */
	{ "item_options_infinite_grenades_spinner", _option_flag, 0, FLAG(_game_variant_infinite_grenades_bit), 2,
		{ 1, 0 } },
	{ "item_options_weapon_set_spinner", _option_long, VARIANT_FIELD(universal_variant.weapon_set), 0, 14,
		{ 0, 1, 2, 3, 4, 5, 6, 7, 8, 9, 11, 12, 13, 10 } },
	{ "item_options_starting_equipment_spinner", _option_flag, 0, FLAG(_game_variant_generic_starting_equipment_bit),
		2, { 0, 1 } },
	{ "map_weapons_spinner", _option_option_byte, OPTIONS_FIELD(no_map_weapons), 0, 2, { 0, 1 } },
	/* (the loadout: the weapon set's, or each player's two weapons) */
	{ "loadout_spinner", _option_option_byte, OPTIONS_FIELD(loadout), 0, 2, { _loadout_category, _loadout_custom } },
	{ "primary_weapon_spinner", _option_option_byte, OPTIONS_FIELD(primary_weapon), 0, NUMBER_OF_LOADOUT_WEAPONS,
		{ 0, 1, 2, 3, 4, 5, 6, 7, 8, 9 } },
	{ "secondary_weapon_spinner", _option_option_byte, OPTIONS_FIELD(secondary_weapon), 0, NUMBER_OF_LOADOUT_WEAPONS,
		{ 0, 1, 2, 3, 4, 5, 6, 7, 8, 9 } },
	/* (the grenades each player spawns with: the game's, or none to four;
	game_engine.c's game_engine_starting_grenade_count) */
	{ "frag_grenades_spinner", _option_option_byte, OPTIONS_FIELD(starting_fragmentation_grenades), 0,
		NUMBER_OF_STARTING_GRENADES_VALUES, { 0, 1, 2, 3, 4, 5 } },
	{ "plasma_grenades_spinner", _option_option_byte, OPTIONS_FIELD(starting_plasma_grenades), 0,
		NUMBER_OF_STARTING_GRENADES_VALUES, { 0, 1, 2, 3, 4, 5 } },
	/* indicator options */
	{ "indicator_options_radar display_spinner", _option_long, VARIANT_FIELD(universal_variant.goal_radar), 0, 4,
		{ 0, 1, 2, 3 } },
	{ "indicator_options_players_on_radar_spinner", _option_radar, OPTIONS_FIELD(radar_players), 0, 3,
		{ _radar_players_all, _radar_players_friends, _radar_players_none } },
	{ "indicator_options_friends_on_screen_spinner", _option_flag, 0, FLAG(_game_variant_allow_friendly_navpoints_bit),
		2, { 1, 0 } },
	/* capture the flag */
	{ "assault_spinner", _option_byte, VARIANT_FIELD(game_engine_variant.ctf.assault), 0, 2, { 1, 0 } },
	{ "single_flag_spinner", _option_long, VARIANT_FIELD(game_engine_variant.ctf.single_flag_time), 0, 6,
		{ 0, 1800, 3600, 5400, 9000, 18000 } },
	{ "flag_must_reset_spinner", _option_byte, VARIANT_FIELD(game_engine_variant.ctf.flag_must_reset), 0, 2,
		{ 1, 0 } },
	{ "flag_at_home_spinner", _option_byte, VARIANT_FIELD(game_engine_variant.ctf.flag_at_home_to_score), 0, 2,
		{ 1, 0 } },
	{ "captures_to_win_spinner", _option_long, VARIANT_FIELD(universal_variant.score_to_win), 0, 5,
		{ 1, 3, 5, 10, 15 } },
	/* (port: kills score too, and a capture is worth its points: game_engine_ctf.c) */
	{ "kills_score_spinner", _option_long, VARIANT_FIELD(game_engine_variant.ctf.kills_score), 0, 2, { 1, 0 } },
	{ "kills_per_capture_spinner", _option_long, VARIANT_FIELD(game_engine_variant.ctf.points_per_capture), 0, 10,
		{ 5, 10, 15, 20, 25, 30, 40, 50, 75, 100 } },
	{ "time_limit_spinner", _option_short, OPTIONS_FIELD(time_limit), 0, 7, TIME_LIMITS },
	/* king of the hill */
	{ "koth_moving_hill_spinner", _option_byte, VARIANT_FIELD(game_engine_variant.king.moving_hill), 0, 2, { 1, 0 } },
	/* (port: Multi-Hill's hills at once, game_engine_king.c) */
	{ "koth_multi_hill_spinner", _option_byte_value, VARIANT_FIELD(game_engine_variant.king.multi_hill), 0, 5,
		{ 0, 2, 3, 4, 5 } },
	{ "koth_score_to_win_spinner", _option_long, VARIANT_FIELD(universal_variant.score_to_win), 0, 5,
		{ 1, 2, 5, 10, 15 } },
	{ "skulls_to_win_spinner", _option_long, VARIANT_FIELD(universal_variant.score_to_win), 0, 14,
		{ 0, 1, 2, 5, 10, 15, 20, 25, 30, 40, 50, 75, 100, NONE } },
	{ "koth_team_play_spinner", _option_byte, VARIANT_FIELD(universal_variant.teams), 0, 2, { 1, 0 } },
	/* oddball */
	{ "trait_with_ball_spinner", _option_long, VARIANT_FIELD(game_engine_variant.oddball.trait_with_ball), 0, 4,
		{ 0, 1, 2, 3 } },
	{ "trait_without_ball_spinner", _option_long, VARIANT_FIELD(game_engine_variant.oddball.trait_without_ball), 0, 4,
		{ 0, 1, 2, 3 } },
	{ "speed_with_ball_spinner", _option_long, VARIANT_FIELD(game_engine_variant.oddball.speed_with_ball), 0, 3,
		{ 1, 0, 2 } },
	{ "ball_type_spinner", _option_long, VARIANT_FIELD(game_engine_variant.oddball.oddball_ball_type), 0, 3,
		{ 0, 1, 2 } },
	{ "random_start_spinner", _option_byte, VARIANT_FIELD(game_engine_variant.oddball.random_start), 0, 2, { 1, 0 } },
	{ "ball_spawn_count_spinner", _option_long, VARIANT_FIELD(game_engine_variant.oddball.ball_spawn_count), 0, 16,
		{ 1, 2, 3, 4, 5, 6, 7, 8, 9, 10, 11, 12, 13, 14, 15, 16 } },
	{ "score_to_win_spinner", _option_long, VARIANT_FIELD(universal_variant.score_to_win), 0, 5, { 1, 2, 5, 10, 15 } },
	/* (Slayer's, Oddball's and Race's) */
	{ "team_play_spinner", _option_byte, VARIANT_FIELD(universal_variant.teams), 0, 2, { 1, 0 } },
	/* race */
	{ "team_scoring_spinner", _option_long, VARIANT_FIELD(game_engine_variant.race.team_scoring), 0, 3, { 0, 1, 2 } },
	{ "race_type_spinner", _option_long, VARIANT_FIELD(game_engine_variant.race.race_type), 0, 3, { 0, 1, 2 } },
	{ "laps_to_win_spinner", _option_long, VARIANT_FIELD(universal_variant.score_to_win), 0, 6,
		{ 1, 3, 5, 10, 15, 25 } },
	/* slayer (the PC's rows' names and labels are crossed: kill_penalty's
	row is labelled KILL IN ORDER, kill_in_order's KILL PENALTY; each sets
	what its label says) */
	{ "death_bonus_spinner", _option_byte, VARIANT_FIELD(game_engine_variant.slayer.no_death_bonus), 0, 2, { 0, 1 } },
	{ "kill_penalty_spinner", _option_byte, VARIANT_FIELD(game_engine_variant.slayer.kill_in_order), 0, 2, { 1, 0 } },
	{ "kill_in_order_spinner", _option_byte, VARIANT_FIELD(game_engine_variant.slayer.no_kill_penalty), 0, 2,
		{ 0, 1 } },
	/* (up to 500, for big games: tools/port_settings.py's STRING_INSERTS) */
	{ "kills_to_win_spinner", _option_long, VARIANT_FIELD(universal_variant.score_to_win), 0, 11,
		{ 5, 10, 15, 25, 50, 75, 100, 150, 200, 250, 500 } },
	/* team options */
	{ "friendly_fire_spinner", _option_short, OPTIONS_FIELD(friendly_fire), 0, 4,
		{ _friendly_fire_off, _friendly_fire_on, _friendly_fire_shields_only, _friendly_fire_explosives_only } },
	{ "friendly_fire_penalty_spinner", _option_short, OPTIONS_FIELD(friendly_fire_penalty), 0, 4, { 0, 5, 10, 15 } },
	{ "autobalance_spinner", _option_option_byte, OPTIONS_FIELD(auto_team_balance), 0, 2, { 0, 1 } },
	/* (port: spawns as CTF's, game_engine.c; the first of
	tools/port_settings.py's TEAMPLAY_ROWS, the gametype's own) */
	{ "force_team_spawns_spinner", _option_option_byte, OPTIONS_FIELD(force_team_spawns), 0, 2, { 0, 1 } },
	/* (the host's voice chat, below them: port/linux/game/network_voice.c;
	tools/port_settings.py's TEAMPLAY_ROWS) */
	{ "voice_mode_spinner", _option_setting, 0, 0, 5, { 0 }, "network.voice_mode",
		{ "off", "team_proximity", "team_enemy_proximity", "team_global", "team_global_enemy_proximity" } },
	{ "voice_lobby_spinner", _option_setting, 0, 0, 2, { 0 }, "network.voice_lobby", { "true", "false" } },
	{ "voice_kbps_spinner", _option_setting, 0, 0, 7, { 0 }, "network.voice_kbps",
		{ "8", "12", "16", "24", "32", "48", "64" } },
	{ "voice_proximity_spinner", _option_setting, 0, 0, 6, { 0 }, "network.voice_proximity",
		{ "5", "10", "15", "20", "30", "50" } },
	/* (and the players' votes to kick: port/linux/game/network_votekick.c) */
	{ "votekick_spinner", _option_setting, 0, 0, 2, { 0 }, "network.votekick", { "true", "false" } },
	/* (and the text chat: port/linux/game/network_chat.c) */
	{ "text_chat_spinner", _option_setting, 0, 0, 3, { 0 }, "network.text_chat", { "on", "links", "off" } },
	{ "aim_assist_spinner", _option_setting, 0, 0, 2, { 0 }, "network.block_mouse_aim_assist", { "false", "true" } },
	/* (the shield effects every machine draws: network_host_policy.c) */
	{ "shield_effects_spinner", _option_setting, 0, 0, 7, { 0 }, "network.shield_effects",
		{ "stock", "glow", "light_show", "overshield", "glow_overshield", "light_show_overshield", "players" } },
	/* co-op's options (Server Setup's CO-OP OPTIONS: tools/port_settings.py's
	COOP_SETUP_SCREENS; coop_enemies.c) */
	{ "coop_friendly_fire_spinner", _option_setting, 0, 0, 4, { 0 }, "network.coop_friendly_fire",
		{ "off", "on", "shields_only", "explosives_only" } },
	{ "coop_team_wipe_spinner", _option_setting, 0, 0, 3, { 0 }, "network.coop_team_wipe",
		{ "auto", "revert", "respawn" } },
	{ "coop_extra_enemies_spinner", _option_setting, 0, 0, 3, { 0 }, "network.coop_enemies_mode",
		{ "per_player", "multiplier", "none" } },
	{ "coop_extra_pickups_spinner", _option_setting, 0, 0, 3, { 0 }, "network.coop_pickups",
		{ "per_player", "multiplier", "none" } },
	{ "coop_extra_vehicles_spinner", _option_setting, 0, 0, 3, { 0 }, "network.coop_vehicles",
		{ "per_player", "multiplier", "none" } },
	{ "coop_enemies_per_player_spinner", _option_setting, 0, 0, 5, { 0 }, "network.coop_enemies",
		{ "25", "50", "100", "150", "200" } },
	{ "coop_enemies_multiplier_spinner", _option_setting, 0, 0, 5, { 0 }, "network.coop_enemies_multiplier",
		{ "2", "4", "8", "16", "32" } },
	{ "coop_player_collisions_spinner", _option_setting, 0, 0, 2, { 0 }, "network.coop_player_collisions",
		{ "true", "false" } },
	{ "coop_ally_friendly_fire_spinner", _option_setting, 0, 0, 2, { 0 }, "network.coop_ally_friendly_fire",
		{ "true", "false" } },
	{ "coop_vehicle_riding_spinner", _option_setting, 0, 0, 2, { 0 }, "network.vehicle_riding", { "true", "false" } },
	/* map sharing's (Server Setup's MAP SHARING: tools/port_settings.py's
	MAP_SHARE_SETUP; map_share.c) */
	{ "map_share_spinner", _option_setting, 0, 0, 2, { 0 }, "network.map_share", { "true", "false" } },
	{ "map_share_upload_spinner", _option_setting, 0, 0, 11, { 0 }, "network.map_share_upload",
		{ "256", "512", "1024", "2048", "4096", "8192", "16384", "20480", "51200", "102400", "256000" } },
	/* the bots' (Server Setup's BOTS & Campaign Bot Options: tools/port_settings.py's
	BOTS_SETUP; bots.c) */
	{ "bots_count_spinner", _option_setting, 0, 0, 14, { 0 }, "bots.count",
		{ "0", "1", "2", "3", "4", "5", "6", "7", "8", "9", "10", "11", "12", "15" } },
	{ "bots_skill_spinner", _option_setting, 0, 0, 4, { 0 }, "bots.skill",
		{ "easy", "normal", "heroic", "legendary" } },
	{ "bots_replace_spinner", _option_setting, 0, 0, 2, { 0 }, "bots.replace_on_join", { "true", "false" } },
	{ "bots_teams_spinner", _option_setting, 0, 0, 2, { 0 }, "bots.teams", { "even", "against" } },
	{ "bots_scoring_spinner", _option_setting, 0, 0, 2, { 0 }, "game.campaign_score", { "true", "false" } },
	/* the vehicle options' VEHICLE RIDING, the gametype's (vehicle_riding.c) */
	{ "vehicle_riding_spinner", _option_flag, 0, FLAG(_game_variant_vehicle_riding_bit), 2, { 1, 0 } },
	{ "enemy_vehicle_entry_spinner", _option_flag, 0, FLAG(_game_variant_enemy_vehicle_entry_bit), 2, { 1, 0 } },
	/* vehicle options (the side's set and counts: vehicles_update) */
	{ "vehicles_respawn_spinner", _option_short, OPTIONS_FIELD(vehicle_respawn_time), 0, 7,
		{ 0, 30, 60, 90, 120, 180, 300 } },
	/* firefight options: Page 0 (Wave & Lives) */
	{ "ff_set_limit_spinner", _option_variant_short, VARIANT_FIELD(game_engine_variant.firefight.set_limit), 0, 6,
		{ 0, 1, 2, 3, 5, 10 } },
	{ "ff_starting_lives_spinner", _option_variant_short, VARIANT_FIELD(game_engine_variant.firefight.starting_lives), 0, 8,
		{ -1, 0, 3, 5, 7, 10, 15, 20 } },
	{ "ff_round_lives_spinner", _option_variant_short, VARIANT_FIELD(game_engine_variant.firefight.bonus_lives_per_round), 0, 5,
		{ 0, 1, 2, 3, 5 } },
	{ "ff_bonus_lives_spinner", _option_variant_short, VARIANT_FIELD(game_engine_variant.firefight.bonus_lives_per_set), 0, 5,
		{ 0, 1, 3, 5, 10 } },
	{ "ff_max_lives_spinner", _option_variant_short, VARIANT_FIELD(game_engine_variant.firefight.max_lives_cap), 0, 7,
		{ 0, 5, 10, 15, 20, 30, 50 } },
	{ "ff_prep_time_spinner", _option_option_byte, OPTIONS_FIELD(firefight_prep_countdown), 0, 5,
		{ 0, 1, 2, 3, 4 } },
	{ "ff_wave_limit_spinner", _option_option_byte, OPTIONS_FIELD(firefight_next_wave_mode), 0, 5,
		{ _firefight_next_wave_reach_default, _firefight_next_wave_clear_all,
		  _firefight_next_wave_timer_60s, _firefight_next_wave_timer_90s, _firefight_next_wave_timer_120s } },
	{ "ff_bonus_round_spinner", _option_variant_u8, VARIANT_FIELD(game_engine_variant.firefight.bonus_round_enabled), 0, 2,
		{ 1, 0 } },
	{ "ff_bonus_dur_spinner", _option_option_byte, OPTIONS_FIELD(firefight_bonus_duration_sec), 0, 5,
		{ 30, 45, 60, 90, 120 } },
	/* firefight options: Page 1 (Factions & AI) */
	{ "ff_faction_spinner", _option_variant_u8, VARIANT_FIELD(game_engine_variant.firefight.wave_faction), 0, 10,
		{ _firefight_faction_covenant, _firefight_faction_mixed, _firefight_faction_flood,
		  _firefight_faction_sentinels, _firefight_faction_covenant_flood,
		  _firefight_faction_covenant_sentinels, _firefight_faction_flood_sentinels,
		  _firefight_faction_unsc_humans, _firefight_faction_grunts, _firefight_faction_elites_heavies } },
	{ "ff_allegiance_spinner", _option_option_byte, OPTIONS_FIELD(firefight_faction_diplomacy), 0, 2,
		{ _firefight_diplomacy_allied_against_players, _firefight_diplomacy_classic_infighting } },
	{ "ff_difficulty_spinner", _option_variant_u8, VARIANT_FIELD(game_engine_variant.firefight.difficulty), 0, 4,
		{ 0, 1, 2, 3 } },
	{ "ff_escalation_spinner", _option_option_byte, OPTIONS_FIELD(firefight_set_escalation), 0, 5,
		{ 0, 1, 2, 3, 4 } },
	{ "ff_enemy_hp_spinner", _option_option_byte, OPTIONS_FIELD(firefight_enemy_hp_mult), 0, 5,
		{ 0, 1, 2, 3, 4 } },
	{ "ff_enemy_shd_spinner", _option_option_byte, OPTIONS_FIELD(firefight_enemy_shield_mult), 0, 5,
		{ 0, 1, 2, 3, 4 } },
	{ "ff_wave_size_spinner", _option_option_byte, OPTIONS_FIELD(firefight_wave_size_scale), 0, 4,
		{ 0, 1, 2, 3 } },
	{ "ff_boss_freq_spinner", _option_option_byte, OPTIONS_FIELD(firefight_boss_wave_mode), 0, 3,
		{ 0, 1, 2 } },
	{ "ff_ai_weapons_spinner", _option_option_byte, OPTIONS_FIELD(firefight_ai_weapon_sandbox), 0, 3,
		{ 0, 1, 2 } },
	/* firefight options: Page 2 (Enemy Units) */
	{ "ff_u_grunts_spinner", _option_unit_mask, 0, (1u << _ff_unit_covenant_grunts_bit), 2, { 1, 0 } },
	{ "ff_u_jackals_spinner", _option_unit_mask, 0, (1u << _ff_unit_covenant_jackals_bit), 2, { 1, 0 } },
	{ "ff_u_elites_spinner", _option_unit_mask, 0, (1u << _ff_unit_covenant_elites_bit), 2, { 1, 0 } },
	{ "ff_u_specops_spinner", _option_unit_mask, 0, (1u << _ff_unit_covenant_specops_stealth_bit), 2, { 1, 0 } },
	{ "ff_u_zealots_spinner", _option_unit_mask, 0, (1u << _ff_unit_covenant_zealots_bit), 2, { 1, 0 } },
	{ "ff_u_hunters_spinner", _option_unit_mask, 0, (1u << _ff_unit_covenant_hunters_bit), 2, { 1, 0 } },
	{ "ff_u_flood_c_spinner", _option_unit_mask, 0, (1u << _ff_unit_flood_combat_bit), 2, { 1, 0 } },
	{ "ff_u_flood_k_spinner", _option_unit_mask, 0,
		(1u << _ff_unit_flood_infection_bit) | (1u << _ff_unit_flood_carrier_bit), 2, { 1, 0 } },
	{ "ff_u_sents_spinner", _option_unit_mask, 0,
		(1u << _ff_unit_sentinels_bit) | (1u << _ff_unit_human_marines_bit) |
		(1u << _ff_unit_human_odst_heavies_bit), 2, { 1, 0 } },
	/* firefight options: Page 3 (Vehicles & Drops) */
	{ "ff_dropships_spinner", _option_option_byte, OPTIONS_FIELD(firefight_dropship_mode), 0, 4,
		{ 0, 1, 2, 3 } },
	{ "ff_boss_veh_spinner", _option_variant_u8, VARIANT_FIELD(game_engine_variant.firefight.vehicle_drops_enabled), 0, 5,
		{ 1, 0, 2, 3, 4 } },
	{ "ff_ordnance_spinner", _option_variant_u8, VARIANT_FIELD(game_engine_variant.firefight.ordnance_drops), 0, 4,
		{ 0, 1, 2, 3 } },
	{ "ff_r1_veh_spinner", _option_option_byte, OPTIONS_FIELD(firefight_round_1_vehicle), 0, 7,
		{ 0, 1, 2, 3, 4, 5, 6 } },
	{ "ff_r2_veh_spinner", _option_option_byte, OPTIONS_FIELD(firefight_round_2_vehicle), 0, 7,
		{ 0, 1, 2, 3, 4, 5, 6 } },
	{ "ff_r3_veh_spinner", _option_option_byte, OPTIONS_FIELD(firefight_late_vehicle), 0, 7,
		{ 0, 1, 2, 3, 4, 5, 6 } },
	{ "ff_allies_spinner", _option_option_byte, OPTIONS_FIELD(firefight_friendly_ai), 0, 5,
		{ 0, 1, 2, 3, 4 } },
	{ "ff_generators_spinner", _option_variant_short, VARIANT_FIELD(game_engine_variant.firefight.generator_count), 0, 4,
		{ 0, 1, 2, 3 } },
	{ "ff_gen_fail_spinner", _option_variant_u8, VARIANT_FIELD(game_engine_variant.firefight.generator_fail_mode), 0, 2,
		{ 0, 1 } },
	/* firefight options: Page 4 (Skulls & Traits) */
	{ "ff_prog_skulls_spinner", _option_ff_prog_skulls, OPTIONS_FIELD(firefight_skull_progression_mode), 0, 4,
		{ _firefight_skull_prog_standard, _firefight_skull_prog_random_round,
		  _firefight_skull_prog_custom_pool, _firefight_skull_prog_off } },
	{ "ff_start_skulls_spinner", _option_option_ulong, OPTIONS_FIELD(firefight_custom_skulls), 0, 6,
		{ 0, (1L << _firefight_skull_grunt_birthday_party_bit),
		  (1L << _firefight_skull_tough_luck_bit) | (1L << _firefight_skull_catch_bit),
		  (1L << _firefight_skull_mythic_bit) | (1L << _firefight_skull_tilt_bit),
		  (1L << _firefight_skull_famine_bit) | (1L << _firefight_skull_black_eye_bit),
		  0x1FFFL } },
	{ "ff_shields_spinner", _option_option_byte, OPTIONS_FIELD(firefight_player_shields), 0, 6,
		{ _firefight_shields_normal, _firefight_shields_none, _firefight_shields_half,
		  _firefight_shields_150, _firefight_shields_overshield, _firefight_shields_super } },
	{ "ff_speed_spinner", _option_option_byte, OPTIONS_FIELD(firefight_player_speed), 0, 4,
		{ 0, 1, 2, 3 } },
	{ "ff_gravity_spinner", _option_option_byte, OPTIONS_FIELD(firefight_player_gravity), 0, 4,
		{ 0, 1, 2, 3 } },
	{ "ff_ammo_spinner", _option_option_byte, OPTIONS_FIELD(firefight_infinite_ammo), 0, 3,
		{ 0, 1, 2 } },
	{ "ff_gen_hp_spinner", _option_short, OPTIONS_FIELD(firefight_generator_health), 0, 4,
		{ 2500, 1250, 5000, 10000 } },
	{ "ff_custom_skulls_spinner", _option_option_ulong, OPTIONS_FIELD(firefight_starting_skulls[0]), 0, 5,
		{ 0,
		  (1L << _skull_bandanna) | (1L << _skull_boom),
		  (1L << 1) | (1L << 2), /* Scarab + Sputnik (mapped in firefight_40_skull_active) */
		  (1L << _skull_outbreak) | (1L << 9), /* Outbreak + Swarm */
		  (1L << _skull_bandanna) | (1L << _skull_boom) | (1L << 2) | (1L << _skull_pinata) |
		  (1L << _skull_grunt_funeral) | (1L << _skull_recession) | (1L << _skull_malfunction) | (1L << 8) } },
	{ "ff_loadout_spinner", _option_option_byte, OPTIONS_FIELD(firefight_player_faction_mode), 0, 6,
		{ 0, 1, 2, 3, 4, 5 } },
	/* firefight options: Page 5 (Modes & Events) */
	{ "ff_submode_spinner", _option_option_byte, OPTIONS_FIELD(firefight_submode), 0, 6,
		{ 0, 1, 2, 3, 4, 5 } },
	{ "ff_twists_spinner", _option_option_byte, OPTIONS_FIELD(firefight_wave_twists), 0, 4,
		{ 0, 1, 2, 3 } },
	{ "ff_bonus_style_spinner", _option_option_byte, OPTIONS_FIELD(firefight_bonus_round_style), 0, 7,
		{ 0, 1, 2, 3, 4, 5, 6 } },
	{ "ff_hvt_spinner", _option_option_byte, OPTIONS_FIELD(firefight_hvt_bosses), 0, 3,
		{ 0, 1, 2 } },
	{ "ff_combo_spinner", _option_option_byte, OPTIONS_FIELD(firefight_combo_scoring), 0, 2,
		{ 0, 1 } },
	{ "ff_koth_time_spinner", _option_option_byte, OPTIONS_FIELD(firefight_koth_hill_time), 0, 3,
		{ 0, 1, 2 } },
	{ "ff_veh_salvage_spinner", _option_option_byte, OPTIONS_FIELD(firefight_enemy_vehicle_salvage), 0, 2,
		{ 0, 1 } },
	{ "ff_custom_tags_spinner", _option_option_byte, OPTIONS_FIELD(firefight_custom_tags_pool), 0, 2,
		{ 0, 1 } },
	{ "ff_audio_cues_spinner", _option_option_byte, OPTIONS_FIELD(firefight_audio_cues), 0, 2,
		{ 0, 1 } },
	/* firefight options: Page 6 (Sub-Modes & Map) */
	{ "ff_req_start_spinner", _option_option_byte, OPTIONS_FIELD(firefight_req_start_credits), 0, 4,
		{ 0, 1, 2, 3 } },
	{ "ff_req_rate_spinner", _option_option_byte, OPTIONS_FIELD(firefight_req_earn_rate), 0, 4,
		{ 0, 1, 2, 3 } },
	{ "ff_esc_kills_spinner", _option_option_byte, OPTIONS_FIELD(firefight_escalation_kills), 0, 4,
		{ 0, 1, 2, 3 } },
	{ "ff_esc_ladder_spinner", _option_option_byte, OPTIONS_FIELD(firefight_escalation_ladder), 0, 4,
		{ 0, 1, 2, 3 } },
	{ "ff_vs_lives_spinner", _option_option_byte, OPTIONS_FIELD(firefight_versus_raider_lives), 0, 4,
		{ 0, 1, 2, 3 } },
	{ "ff_dir_rate_spinner", _option_option_byte, OPTIONS_FIELD(firefight_director_budget_rate), 0, 4,
		{ 0, 1, 2, 3 } },
	{ "ff_straggler_spinner", _option_option_byte, OPTIONS_FIELD(firefight_straggler_rescue), 0, 2,
		{ 0, 1 } },
	{ "ff_map_ovr_spinner", _option_option_byte, OPTIONS_FIELD(firefight_map_overrides_mode), 0, 2,
		{ 0, 1 } },
	{ "ff_revive_spinner", _option_option_byte, OPTIONS_FIELD(firefight_revive_enabled), 0, 2,
		{ 0, 1 } },
};

/* an option of the host's own setting: the value shown for it (the one
set, else the nearest) */
static short gametype_option_setting_index(struct gametype_option const *option)
{
	struct pc_menu_setting setting;
	char text[64];
	short index;

	csmemset(&setting, 0, sizeof(setting));
	setting.setting = option->setting;
	setting.value_count = option->count;
	for (index = 0; index < option->count; index++)
		setting.values[index] = option->setting_values[index];
	if (!setting_text(option->setting, text, sizeof(text), FALSE))
		return 0;
	return setting_value_index(&setting, text);
}

/* (an instance's name is its definition's cut to 31 characters:
"item_options_infinite_grenades_") */
#define WIDGET_NAME_LENGTH 31

static struct gametype_option const *gametype_option_named(char const *spinner)
{
	short index;

	for (index = 0; index < NUMBEROF(gametype_options); index++)
	{
		if (!strncmp(gametype_options[index].spinner, spinner, WIDGET_NAME_LENGTH))
			return &gametype_options[index];
	}
	return NULL;
}

static long gametype_option_value(struct gametype_option const *option, struct game_variant *variant,
	struct game_variant_options *options)
{
	byte *v = (byte *)variant;
	byte *o = (byte *)options;

	switch (option->kind)
	{
	case _option_long: return *(long *)(v + option->offset);
	case _option_byte: return v[option->offset] != 0;
	case _option_flag: return (variant->universal_variant.flags & option->argument) != 0;
	case _option_health: return (long)(variant->universal_variant.health * 10.0f + 0.5f);
	case _option_short: return *(short *)(o + option->offset);
	case _option_option_byte: return o[option->offset];
	case _option_byte_value: return v[option->offset];
	case _option_radar: return options->radar_players;
	case _option_variant_short: return *(short *)(v + option->offset);
	case _option_variant_u8: return v[option->offset];
	case _option_unit_mask:
	{
		unsigned short mask = options->firefight_unit_toggles != 0 ?
			options->firefight_unit_toggles : FIREFIGHT_UNIT_MASK_ALL;
		return (mask & (unsigned short)option->argument) != 0 ? 1 : 0;
	}
	case _option_option_ulong: return (long)(*(unsigned long *)(o + option->offset));
	case _option_ff_prog_skulls:
		if (!variant->game_engine_variant.firefight.progression_skulls)
			return _firefight_skull_prog_off;
		return o[option->offset];
	}
	return 0;
}

static void gametype_option_value_set(struct gametype_option const *option, long value, struct game_variant *variant,
	struct game_variant_options *options)
{
	byte *v = (byte *)variant;
	byte *o = (byte *)options;

	switch (option->kind)
	{
	case _option_long: *(long *)(v + option->offset) = value; break;
	case _option_byte: v[option->offset] = (byte)value; break;
	case _option_flag:
		if (value)
			variant->universal_variant.flags |= option->argument;
		else
			variant->universal_variant.flags &= ~option->argument;
		break;
	case _option_health: variant->universal_variant.health = (real)value / 10.0f; break;
	case _option_short: *(short *)(o + option->offset) = (short)value; break;
	case _option_option_byte: o[option->offset] = (byte)value; break;
	case _option_variant_short: *(short *)(v + option->offset) = (short)value; break;
	case _option_variant_u8: v[option->offset] = (byte)value; break;
	case _option_unit_mask:
		if (options->firefight_unit_toggles == 0)
			options->firefight_unit_toggles = FIREFIGHT_UNIT_MASK_ALL;
		if (value)
			options->firefight_unit_toggles |= (unsigned short)option->argument;
		else
			options->firefight_unit_toggles &= ~(unsigned short)option->argument;
		break;
	case _option_option_ulong:
		*(unsigned long *)(o + option->offset) = (unsigned long)value;
		break;
	case _option_ff_prog_skulls:
		options->firefight_skull_progression_mode = (byte)value;
		variant->game_engine_variant.firefight.progression_skulls =
			(value != _firefight_skull_prog_off) ? 1 : 0;
		break;
	case _option_byte_value: v[option->offset] = (byte)value; break;
	case _option_radar:
		/* (and the Xbox's flag: other players on the tracker or not) */
		options->radar_players = (byte)value;
		if (value == _radar_players_none)
			variant->universal_variant.flags &= ~FLAG(_game_variant_draw_object_in_motion_sensor_bit);
		else
			variant->universal_variant.flags |= FLAG(_game_variant_draw_object_in_motion_sensor_bit);
		break;
	}
}

/* the value's place in the option's list: its own, else the nearest */
static short gametype_option_index(struct gametype_option const *option, long value)
{
	short index, best = 0;
	long best_distance = 0x7FFFFFFF;

	for (index = 0; index < option->count; index++)
	{
		long distance = option->values[index] > value ? option->values[index] - value : value - option->values[index];

		if (distance < best_distance)
		{
			best_distance = distance;
			best = index;
		}
	}
	return best;
}

/* each of the screen's option rows' spinner, with the option */
static void gametype_options_each(struct widget_instance *list, boolean save)
{
	struct game_variant *variant = edit_variant();
	struct game_variant_options *options = edit_options();
	struct widget_instance *row;

	if (!variant || !options)
		return;
	for (row = list->child; row; row = row->next)
	{
		struct widget_instance *spinner;

		for (spinner = row->child; spinner; spinner = spinner->next)
		{
			/* (a spinner: its label's name, cut to 31 characters, can be
			the same as its own) */
			struct gametype_option const *option = spinner->type == 2 ? gametype_option_named(spinner->name) : NULL;
			boolean skulls;

			if (!option)
				continue;
			/* King's score is in minutes, Headhunter's in skulls. Only the
			row shown may write the shared score to win. */
			skulls = !strcmp(option->spinner, "skulls_to_win_spinner");
			if (skulls || !strcmp(option->spinner, "koth_score_to_win_spinner"))
			{
				boolean show = skulls == (game_modes_variant_mode(variant, options) == _game_mode_headhunter);

				visible_set(row, show);
				if (!show)
					continue;
			}
			/* (the host's own settings: Server Setup's alone, their rows
			hidden in Edit Gametypes', which edits a gametype for any game;
			written on OK, as the gametype's are kept) */
			if (option->kind == _option_setting)
			{
				short index = (short)PIN(spinner->parameters.list.selected_index, 0, option->count - 1);

				visible_set(row, gametype_edit.setup);
				if (!gametype_edit.setup)
					continue;
				if (!save)
				{
					spinner->parameters.list.selected_index = gametype_option_setting_index(option);
				}
				else if (index != gametype_option_setting_index(option) &&
					!setting_write(option->setting, option->setting_values[index]))
				{
					platform_log("menus: could not set %s", option->setting);
				}
				continue;
			}
			if (save)
			{
				short index = (short)PIN(spinner->parameters.list.selected_index, 0, option->count - 1);

				if (!skulls || option->values[index] != NONE)
					gametype_option_value_set(option, option->values[index], variant, options);
			}
			else
			{
				long value = gametype_option_value(option, variant, options);
				short index;

				if (skulls)
				{
					/* the last choice keeps a custom skull count unchanged */
					for (index = 0; index < option->count - 1 && option->values[index] != value; index++)
						;
				}
				else
					index = gametype_option_index(option, value);
				spinner->parameters.list.selected_index = index;
			}
		}
	}
}

/* each of a screen's rows of the host's own settings (_option_setting:
co-op's options' screens, tools/port_settings.py's _setup_option_screen),
shown, or (save) set */
static void setting_options_each(struct widget_instance *list, boolean save)
{
	struct widget_instance *row;

	for (row = list->child; row; row = row->next)
	{
		struct widget_instance *spinner;

		for (spinner = row->child; spinner; spinner = spinner->next)
		{
			struct gametype_option const *option = spinner->type == 2 ? gametype_option_named(spinner->name) : NULL;
			short index;

			if (!option || option->kind != _option_setting)
				continue;
			index = (short)PIN(spinner->parameters.list.selected_index, 0, option->count - 1);
			if (!save)
			{
				spinner->parameters.list.selected_index = gametype_option_setting_index(option);
			}
			else if (index != gametype_option_setting_index(option) &&
				!setting_write(option->setting, option->setting_values[index]))
			{
				platform_log("menus: could not set %s", option->setting);
			}
		}
	}
}

/* the options' list of a button of its bar (OK's): the one above it whose
rows are its options */
static struct widget_instance *gametype_options_list(struct widget_instance *widget)
{
	struct widget_instance *list;

	for (list = widget; list; list = list->parent)
	{
		struct widget_instance *child;

		for (child = list->child; child; child = child->next)
		{
			if (!strncmp(child->name, "op_", 3))
				return list;
		}
	}
	return NULL;
}

/* ---- the vehicle options: a side's (red's, blue's) set and counts, on
the spinners while its side is shown */

static char const *const vehicle_spinners[NUMBER_OF_VARIANT_VEHICLES] =
{
	"warthog_spinner", "ghost_spinner", "scorpion_spinner", "rwarthog_spinner", "banshee_spinner", "cgturret_spinner"
};
/* (the presets' spinner: the vehicle sets 0 to 7, then PC and CUSTOM) */
#define VEHICLE_PRESET_PC 8
#define VEHICLE_PRESET_CUSTOM 9

static struct widget_instance *vehicle_spinner(struct widget_instance *list, char const *name)
{
	struct widget_instance *row;

	for (row = list->child; row; row = row->next)
	{
		struct widget_instance *spinner = named(row, name, 0);

		if (spinner)
			return spinner;
	}
	return NULL;
}

static void vehicles_show(struct widget_instance *list)
{
	struct game_variant_options *options = edit_options();
	struct widget_instance *spinner;
	short side = gametype_edit.vehicle_side, index;

	if (!options)
		return;
	if ((spinner = vehicle_spinner(list, "team_spinner")) != NULL)
		spinner->parameters.list.selected_index = side;
	if ((spinner = vehicle_spinner(list, "vehicle_presets_spinner")) != NULL)
		spinner->parameters.list.selected_index = options->vehicle_set[side] == VARIANT_VEHICLE_SET_CUSTOM ?
			VEHICLE_PRESET_CUSTOM : options->vehicle_set[side] == VARIANT_VEHICLE_SET_PC ?
			VEHICLE_PRESET_PC : (short)MIN(options->vehicle_set[side], VEHICLE_PRESET_PC - 1);
	for (index = 0; index < NUMBER_OF_VARIANT_VEHICLES; index++)
	{
		if ((spinner = vehicle_spinner(list, vehicle_spinners[index])) != NULL)
			spinner->parameters.list.selected_index =
				(short)MIN(options->vehicle_counts[side][index], MAXIMUM_VARIANT_VEHICLE_COUNT);
	}
}

/* the side shown's spinners kept (and the Xbox's vehicle set: red's, if it
is one of the Xbox's) */
static void vehicles_keep(struct widget_instance *list)
{
	struct game_variant *variant = edit_variant();
	struct game_variant_options *options = edit_options();
	struct widget_instance *spinner;
	short side = gametype_edit.vehicle_side, index;

	if (!options || !variant)
		return;
	if ((spinner = vehicle_spinner(list, "vehicle_presets_spinner")) != NULL)
		options->vehicle_set[side] = spinner->parameters.list.selected_index >= VEHICLE_PRESET_CUSTOM ?
			VARIANT_VEHICLE_SET_CUSTOM : spinner->parameters.list.selected_index == VEHICLE_PRESET_PC ?
			VARIANT_VEHICLE_SET_PC : (byte)spinner->parameters.list.selected_index;
	for (index = 0; index < NUMBER_OF_VARIANT_VEHICLES; index++)
	{
		if ((spinner = vehicle_spinner(list, vehicle_spinners[index])) != NULL)
			options->vehicle_counts[side][index] =
				(byte)PIN(spinner->parameters.list.selected_index, 0, MAXIMUM_VARIANT_VEHICLE_COUNT);
	}
	variant->universal_variant.vehicle_set = options->vehicle_set[0] <= 4 ? options->vehicle_set[0] : 0;
}

/* "mp prof vehicles update": the side changed (the one left kept, the other
shown); a count changed makes the side's set CUSTOM */
static void vehicles_update(struct widget_instance *list)
{
	struct game_variant_options *options = edit_options();
	struct widget_instance *team = vehicle_spinner(list, "team_spinner");
	struct widget_instance *preset = vehicle_spinner(list, "vehicle_presets_spinner");
	short index;

	if (!options)
		return;
	if (team && team->parameters.list.selected_index != gametype_edit.vehicle_side)
	{
		vehicles_keep(list);
		gametype_edit.vehicle_side = (short)PIN(team->parameters.list.selected_index, 0, 1);
		vehicles_show(list);
		return;
	}
	for (index = 0; preset && index < NUMBER_OF_VARIANT_VEHICLES; index++)
	{
		struct widget_instance *spinner = vehicle_spinner(list, vehicle_spinners[index]);

		if (spinner && spinner->parameters.list.selected_index !=
			options->vehicle_counts[gametype_edit.vehicle_side][index])
		{
			options->vehicle_counts[gametype_edit.vehicle_side][index] = (byte)spinner->parameters.list.selected_index;
			preset->parameters.list.selected_index = VEHICLE_PRESET_CUSTOM;
		}
	}
}

/* "mp profile init X" (the list's creation): its spinners from the gametype */
static boolean gametype_options_init(struct widget_instance *list)
{
	if (!edit_variant())
		return campaign_fail();
	if (named(list, "ff_page_spinner", 0))
		named(list, "ff_page_spinner", 0)->parameters.list.selected_index = 0;
	gametype_options_each(list, FALSE);
	if (named(list, "op_team", 0))
		vehicles_show(list);
	return TRUE;
}

/* "mp profile set X" (OK): the gametype from its spinners */
static boolean gametype_options_save(struct widget_instance *widget)
{
	struct widget_instance *list = gametype_options_list(widget);

	if (!list || !edit_variant())
		return campaign_fail();
	if (named(list, "op_team", 0))
		vehicles_keep(list);
	gametype_options_each(list, TRUE);
	/* (OPENCE OPTIONS: Infection is played on teams, Gun Game free for all:
	game_modes_variant_mode) */
	if (named(list, "oce_mode_spinner", 0) && edit_variant()->game_engine_index == game_engine_slayer)
	{
		if (edit_options()->mode == _game_mode_infection)
			edit_variant()->universal_variant.teams = TRUE;
		else if (edit_options()->mode == _game_mode_gun_game)
			edit_variant()->universal_variant.teams = FALSE;
	}
	return TRUE;
}

/* ---- Server Setup's options: a copy of the game's gametype (the one chosen
before), edited by the editor's screens, the game's on START GAME */

static void gametype_setup_begin(void)
{
	if (gametype_edit.setup)
		return;
	if (!player_ui_game_variant_specified(&gametype_edit.setup_variant))
		return;
	gametype_edit.setup_options = *player_ui_get_game_variant_options();
	gametype_edit.setup = TRUE;
	gametype_edit.vehicle_side = 0;
}

static void gametype_setup_end(void)
{
	gametype_edit.setup = FALSE;
}

static boolean gametype_setup_apply(void)
{
	boolean applied = !gametype_edit.setup ||
		ui_widget_port_game_variant_set(&gametype_edit.setup_variant, &gametype_edit.setup_options);

	gametype_edit.setup = FALSE;
	return applied;
}

/* the game type row's: the gametype's name and type */
static void gametype_setup_type(wchar_t *text)
{
	wchar_t name[NUMBEROF(gametype_edit.setup_variant.human_readable_game_description) + 1];
	wchar_t const *kind;

	text[0] = 0;
	if (!gametype_edit.setup)
		return;
	ustrncpy(name, gametype_edit.setup_variant.human_readable_game_description, NUMBEROF(name) - 1);
	name[NUMBEROF(name) - 1] = 0;
	kind = game_modes_variant_kind_name(&gametype_edit.setup_variant, &gametype_edit.setup_options);
	usnprintf(text, ROW_TEXT_LENGTH - 1, L"%s (%s%s)", name,
		kind ? kind : engine_names[PIN(gametype_edit.setup_variant.game_engine_index, 0, 6)],
		gametype_edit.setup_variant.universal_variant.teams ? L", TEAMS" : L"");
	text[ROW_TEXT_LENGTH - 1] = 0;
}

/* "port setup edit" (a Server Setup option's row): its screen edits the copy */
static boolean gametype_setup_edit(void)
{
	gametype_setup_begin();
	return gametype_edit.setup || campaign_fail();
}

/* ---- Edit Gametypes' list */

static void gametype_edit_read(void)
{
	long all[MAXIMUM_GAMETYPES];
	short last;
	short count;
	short out = 0;
	short i;

	count = ui_widget_port_gametypes(all, MAXIMUM_GAMETYPES, &last);
	for (i = 0; i < count; i++)
	{
		if (gametype_profile_matches_gamemode(all[i]) && spv3_gametype_allowed_for_active_mode(all[i]))
			gametype_edit.gametypes[out++] = all[i];
	}
	gametype_edit.count = out;
	gametype_edit.chosen = (short)MIN(gametype_edit.chosen, MAX(0, gametype_edit.count - 1));
	gametype_edit.stale = FALSE;
	gametype_shown_forget();
}

/* "mp profiles list initialize" (Edit Gametypes'): on the gametype used last */
static boolean gametype_edit_list_initialize(struct widget_instance *list)
{
	long all[MAXIMUM_GAMETYPES];
	short last;
	short count;
	short out = 0;
	short chosen = 0;
	short i;

	if (gametype_selection_list(list))
	{
		gametype_edit.setup = FALSE;
		gametype_edit.stale = FALSE;
		return gametype_list_initialize(list);
	}
	gametype_edit.setup = FALSE;
	count = ui_widget_port_gametypes(all, MAXIMUM_GAMETYPES, &last);
	for (i = 0; i < count; i++)
	{
		if (gametype_profile_matches_gamemode(all[i]) && spv3_gametype_allowed_for_active_mode(all[i]))
		{
			if (i == last)
				chosen = out;
			gametype_edit.gametypes[out++] = all[i];
		}
	}
	gametype_edit.count = out;
	gametype_edit.chosen = chosen;
	gametype_edit.first = (short)MAX(0, MIN(chosen - GAMETYPE_EDIT_ROWS / 2, gametype_edit.count - GAMETYPE_EDIT_ROWS));
	gametype_edit.stale = FALSE;
	gametype_shown_forget();
	focus_row(list, (short)(gametype_edit.chosen - gametype_edit.first));
	return TRUE;
}

static void gametype_edit_row_text(short row, wchar_t *text)
{
	gametype_display_name(gametype_edit.gametypes[gametype_edit.first + row], text);
}

/* "gt edit list update": the rows (scrolled), the gametype chosen's
picture, name and rules */
static void gametype_edit_list_update(struct widget_instance *list)
{
	struct widget_instance *description = list->parameters.list.extended_description;
	struct widget_instance *widget;
	short focused;

	if (gametype_selection_list(list))
	{
		if (gametype_edit.stale)
		{
			short last, chosen = multiplayer.gametype_chosen;

			multiplayer.gametype_count = ui_widget_port_gametypes(multiplayer.gametypes, MAXIMUM_GAMETYPES, &last);
			memset(multiplayer.gametype_frames, 0xFF, sizeof(multiplayer.gametype_frames));
			gametype_bank_read(GAMETYPE_BANK_CUSTOM);
			if (multiplayer.bank_count)
			{
				multiplayer.gametype_chosen = (short)MIN(chosen, multiplayer.bank_count - 1);
				multiplayer.gametype_first = map_kind_first(multiplayer.gametype_chosen,
					multiplayer.bank_count);
				map_kind_focus(list, multiplayer.gametype_first, multiplayer.gametype_chosen);
			}
			gametype_edit.stale = FALSE;
		}
		gametype_list_update(list);
		return;
	}
	if (gametype_edit.stale)
		gametype_edit_read();
	focused = list_scroll(list, &gametype_edit.first, gametype_edit.count, GAMETYPE_EDIT_ROWS);
	if (focused != NONE)
		gametype_edit.chosen = (short)MAX(0, MIN(focused, gametype_edit.count - 1));
	rows_update(list, (short)MIN(gametype_edit.count, GAMETYPE_EDIT_ROWS), gametype_edit_row_text);
	visible_set(named(description, "gametype_right_item", 0), gametype_edit.count > 0);
	if (gametype_edit.chosen < gametype_edit.count)
	{
		long profile_index = gametype_edit.gametypes[gametype_edit.chosen];
		struct game_variant const *variant = gametype_shown_get(profile_index);
		wchar_t text[GAMETYPE_DESCRIPTION_LENGTH];

		visible_set(named(description, "locked_gametype_icon", 0),
			((unsigned long)profile_index & PLAYLIST_READ_ONLY_BIT) != 0);
		gametype_display_name(profile_index, text);
		text_set(named(description, "gametype_right_name", 0), text);
		if (variant)
		{
			long engine = PIN(variant->game_engine_index, 0, 6);

			if ((widget = named(description, "gametype_right_pic", 0)) != NULL)
				widget->animation.current_frame_index = gametype_picture_frame(engine);
			gametype_rules_text(profile_index, text, NUMBEROF(text));
			text_set_length(named(description, "gametype_right_data", 0), text, GAMETYPE_DESCRIPTION_LENGTH);
		}
	}
	profile_name_show(description);
}

static long gametype_edit_profile(struct widget_instance *list)
{
	short row;
	short chosen;

	if (!gametype_selection_list(list))
		return gametype_edit.chosen < gametype_edit.count ? gametype_edit.gametypes[gametype_edit.chosen] : NONE;
	row = focused_row(list);
	chosen = row > 0 ? (short)(multiplayer.gametype_first + row - 1) : multiplayer.gametype_chosen;
	if (chosen < 0 || chosen >= multiplayer.bank_count)
		return NONE;
	multiplayer.gametype_chosen = chosen;
	return multiplayer.gametypes[multiplayer.bank[chosen]];
}

/* "port playlist edit desc" (after the PC version's "playlist settings menu
update desc"): the gametype editor's OPENCE OPTIONS, its eighth row, has its
own words (the list's ninth) over GAME OPTIONS' picture, and the buttons
after it SAVE CHANGES' */
#define PLAYLIST_EDIT_OPENCE_ROW 7
#define PLAYLIST_EDIT_OPENCE_WORDS 8
#define PLAYLIST_EDIT_GAME_OPTIONS_PICTURE 1

static void playlist_edit_description(struct widget_instance *list)
{
	struct widget_instance *description = list->parameters.list.extended_description;
	short index = list->focused_child ? ui_widget_port_list_index(list) : NONE;

	if (!description || !description->child || !description->child->next || index < PLAYLIST_EDIT_OPENCE_ROW)
		return;
	description->child->parameters.text_box.string_list_index =
		index == PLAYLIST_EDIT_OPENCE_ROW ? PLAYLIST_EDIT_OPENCE_WORDS : (short)(index - 1);
	description->child->next->animation.current_frame_index =
		index == PLAYLIST_EDIT_OPENCE_ROW ? PLAYLIST_EDIT_GAME_OPTIONS_PICTURE : (short)(index - 1);
}

/* "mp profile begin editing" (the list's custom activation: OK, a row's A) */
static boolean gametype_edit_begin(struct widget_instance *list)
{
	long profile = gametype_edit_profile(list);

	if (profile == NONE)
		return campaign_fail();
	gametype_edit.setup = FALSE;
	gametype_edit.vehicle_side = 0;
	return ui_widget_port_gametype_edit_begin(profile);
}

/* "request del playlist profile" (X, DELETE): not a built-in one */
static boolean gametype_delete_request(struct widget_instance *list)
{
	long profile_index = gametype_edit_profile(list);

	if (profile_index == NONE || ((unsigned long)profile_index & PLAYLIST_READ_ONLY_BIT))
		return campaign_fail();
	gametype_edit.deleting = profile_index;
	return TRUE;
}

/* "final del playlist profile" */
static boolean gametype_delete_final(void)
{
	boolean deleted = gametype_edit.deleting != NONE && ui_widget_port_gametype_delete(gametype_edit.deleting);

	gametype_edit.deleting = NONE;
	gametype_edit.stale = TRUE;
	return deleted;
}

/* ---- the gametype's screen and the gametype type's */

/* "get edit game settings name": the gametype's name */
static void gametype_edit_name(struct widget_instance *text_box)
{
	struct game_variant *variant = edit_variant();
	wchar_t name[NUMBEROF(variant->human_readable_game_description) + 1];

	if (!variant)
		return;
	ustrncpy(name, variant->human_readable_game_description, NUMBEROF(name) - 1);
	name[NUMBEROF(name) - 1] = 0;
	text_set(text_box, name);
	if (text_box && text_box->parent)
	{
		boolean is_ff = variant->game_engine_index == game_engine_firefight;
		struct widget_instance *veh_row = named(text_box->parent, "playlist_edit_vehicles_list_ite", 0);

		if (!veh_row)
			veh_row = named(text_box->parent, "playlist_edit_vehicles_list_item", 0);
		visible_set(veh_row, !is_ff);
	}
}

#define FF_SETTINGS_PAGE_COUNT 7
#define FF_UNIT_GUARD_HELP_STRING_INDEX 262
static unsigned long ff_unit_guard_warning_time = 0;
static unsigned long ff_stats_sync_time = 0;
static wchar_t ff_stats_sync_status[64] = L"";
static short sr_selected_tab = 0;
static short sr_medal_page = 0;
static short sr_dossier_tab = 0;
static short sr_dossier_scroll = 0;
static boolean sr_mp_medals = FALSE;
static short sr_selected_ach = 0;
static short s_sr_hover_x = -32000;
static short s_sr_hover_y = -32000;
static short s_rp_hover_x = -32000;
static short s_rp_hover_y = -32000;

/* ---- Gamemode Select Screen ("Standard", "Ranked", "Firefight", "Forge") */

static void gamemode_apply_disabled_rows(struct widget_instance *list)
{
	struct widget_instance *ranked = named(list, "gm_ranked_item", 0);

	if (ranked)
	{
		ranked->disabled = TRUE;
		ranked->alpha_modifier = 0.45f;
	}
}

static boolean gamemode_menu_init(struct widget_instance *list)
{
	if (!list)
		return FALSE;

	if (list->name && !strcmp(list->name, "forge_menu_select_list"))
	{
		if (named(list, "forge_item_single_player", 0))
			list->focused_child = named(list, "forge_item_single_player", 0);
		return TRUE;
	}
	if (list->name && !strcmp(list->name, "forge_tag_options_select_list"))
	{
		if (named(list, "forge_item_add_tags", 0))
			list->focused_child = named(list, "forge_item_add_tags", 0);
		else if (named(list, "forge_item_inject_tags", 0))
			list->focused_child = named(list, "forge_item_inject_tags", 0);
		return TRUE;
	}

	gamemode_apply_disabled_rows(list);
	if (multiplayer.gamemode == _gamemode_firefight && named(list, "gm_firefight_item", 0))
		list->focused_child = named(list, "gm_firefight_item", 0);
	else if (multiplayer.gamemode == _gamemode_forge && named(list, "gm_forge_item", 0))
		list->focused_child = named(list, "gm_forge_item", 0);
	else if (multiplayer.gamemode == _gamemode_theater && named(list, "gm_theater_item", 0))
		list->focused_child = named(list, "gm_theater_item", 0);
	else if (named(list, "gm_standard_item", 0))
		list->focused_child = named(list, "gm_standard_item", 0);
	return TRUE;
}

static boolean gamemode_select_standard(void)
{
	multiplayer.gamemode = _gamemode_standard;
	multiplayer.firefight_mode = FALSE;
	gametype_edit.stale = TRUE;
	return TRUE;
}

static boolean gamemode_select_ranked(void)
{
	multiplayer.gamemode = _gamemode_ranked;
	multiplayer.firefight_mode = FALSE;
	gametype_edit.stale = TRUE;
	return TRUE;
}

static boolean gamemode_select_firefight(void)
{
	multiplayer.gamemode = _gamemode_firefight;
	multiplayer.firefight_mode = TRUE;
	gametype_edit.stale = TRUE;
	return TRUE;
}

static boolean gamemode_select_forge(void)
{
	multiplayer.gamemode = _gamemode_forge;
	multiplayer.firefight_mode = FALSE;
	gametype_edit.stale = TRUE;
	return TRUE;
}

static boolean gamemode_select_theater(void)
{
	multiplayer.gamemode = _gamemode_theater;
	multiplayer.firefight_mode = FALSE;
	gametype_edit.stale = TRUE;
	return TRUE;
}

static void gamemode_menu_update(struct widget_instance *list)
{
	struct widget_instance *desc = list ? list->parameters.list.extended_description : NULL;
	short focused_mode = _gamemode_standard;

	if (!list)
		return;

	if (list->name &&
		(!strcmp(list->name, "forge_menu_select_list") ||
		 !strcmp(list->name, "forge_tag_options_select_list")))
	{
		if (desc)
		{
			struct widget_instance *pic = named(desc, "gamemode_options_pic", 0);
			struct widget_instance *txt = named(desc, "gamemode_options_txt", 0);
			char const *fc = (list->focused_child && list->focused_child->name) ? list->focused_child->name : "";

			if (pic)
				pic->animation.current_frame_index = _gamemode_forge;
			if (txt)
			{
				text_set_length(
					txt,
					!strcmp(fc, "forge_item_multiplayer") ?
						L"MULTIPLAYER FORGE\r\nHOST OR JOIN LIVE\r\nCO-OP MAP EDITING\r\nSESSIONS" :
					!strcmp(fc, "forge_item_edit_maps") ?
						L"SAVED FORGE MAPS\r\nBROWSE & LOAD SAVED\r\nFORGE & CUSTOM MAPS" :
					!strcmp(fc, "forge_item_tag_options") ?
						L"TAG OPTIONS\r\nADD TAGS FROM MAPS,\r\nMANAGE & RESET\r\nTAG CACHES" :
					!strcmp(fc, "forge_item_settings") ?
						L"FORGE SETTINGS\r\nCONFIGURE FORGE UI\r\nCORNER PLACEMENT &\r\nRADIAL WHEEL" :
					!strcmp(fc, "forge_item_add_tags") ?
						L"ADD TAGS\r\nBROWSE CUSTOM MAPS\r\nWITH 3D PREVIEW &\r\nEXTRACT TAGS" :
					!strcmp(fc, "forge_item_installed_tags") ?
						L"INSTALLED TAGS\r\nVIEW 3D PREVIEWS &\r\nMANAGE INSTALLED\r\nCACHE TAGS" :
					!strcmp(fc, "forge_item_sync_loose_tags") ?
						L"SYNC LOOSE TAGS\r\nIMPORT LOOSE BLAM &\r\n.OCETAGS FROM\r\nFABER_DATA" :
					!strcmp(fc, "forge_item_reset_loose_tags") ?
						L"RESET LOOSE TAGS\r\nCLEAR SYNCED LOOSE &\r\nSHARED [C] CACHE\r\nKEEP STOCK" :
					!strcmp(fc, "forge_item_reset_stock_tags") ?
						L"RESET STOCK TAGS\r\nCLEAR STOCK TAG CACHE\r\nWHILE KEEPING\r\nCUSTOM TAGS" :
					!strcmp(fc, "forge_item_reset_custom_tags") ?
						L"RESET CUSTOM TAGS\r\nREMOVE ALL EXTRACTED\r\nCUSTOM [C] TAG\r\nPACKAGES" :
					!strcmp(fc, "forge_item_inject_tags") ?
						L"SYNC CUSTOM TAGS\r\nIMPORT .OCETAGS\r\nPACKAGES FROM\r\nFABER_DATA" :
					!strcmp(fc, "clear_custom_cache_profile_item") ?
						L"CLEAR CUSTOM TAGS\r\nREMOVE IMPORTED\r\nCUSTOM .OCETAGS\r\nPACKAGES" :
					!strcmp(fc, "reset_tag_cache_profile_item") ?
						L"RESET TAG CACHE\r\nREBUILD ALL EXTRACTED\r\nFORGE TAG CACHES" :
					!strcmp(fc, "forge_item_snap_points") ?
						L"SNAP POINTS\r\nASSIGN 3D SNAP FACES\r\n& ALIGNMENT EDGES\r\nTO TAGS" :
						L"SINGLE PLAYER SANDBOX\r\nEDIT ANY STOCK,\r\nCUSTOM OR FORGE\r\nMAP SOLO",
					160);
			}
			profile_name_show(desc);
		}
		return;
	}

	gamemode_apply_disabled_rows(list);
	if (list->focused_child && list->focused_child->disabled)
	{
		list->focused_child = (multiplayer.gamemode == _gamemode_firefight && named(list, "gm_firefight_item", 0)) ?
			named(list, "gm_firefight_item", 0) :
			(multiplayer.gamemode == _gamemode_forge && named(list, "gm_forge_item", 0)) ?
			named(list, "gm_forge_item", 0) :
			named(list, "gm_standard_item", 0);
	}

	if (list->focused_child && list->focused_child->name)
	{
		if (!strcmp(list->focused_child->name, "gm_ranked_item"))
			focused_mode = _gamemode_ranked;
		else if (!strcmp(list->focused_child->name, "gm_firefight_item"))
			focused_mode = _gamemode_firefight;
		else if (!strcmp(list->focused_child->name, "gm_forge_item"))
			focused_mode = _gamemode_forge;
		else if (!strcmp(list->focused_child->name, "gm_theater_item"))
			focused_mode = _gamemode_theater;
	}

	if (desc)
	{
		struct widget_instance *pic = named(desc, "gamemode_options_pic", 0);
		struct widget_instance *txt = named(desc, "gamemode_options_txt", 0);

		if (pic)
			pic->animation.current_frame_index = focused_mode;
		if (txt)
		{
			text_set_length(
				txt,
				focused_mode == _gamemode_firefight ?
					L"CO-OP WAVE SURVIVAL\r\nHOLD OUT AGAINST\r\nCOVENANT DROPSHIPS" :
				focused_mode == _gamemode_ranked ?
					L"COMPETITIVE RANKED\r\nPLAY COMING SOON" :
				focused_mode == _gamemode_forge ?
					L"MAP & SANDBOX EDITOR\r\nBUILD, SPAWN TAGS &\r\nEDIT MAPS SOLO OR\r\nTOGETHER" :
				focused_mode == _gamemode_theater ?
					L"THEATER REPLAY STUDIO\r\nWATCH SAVED FILMS\r\nWITH FREE-CAM &\r\nSPEED CONTROLS" :
					L"STANDARD MULTIPLAYER\r\nSLAYER, CTF, KING,\r\nODDBALL & RACE",
				160);
		}
		profile_name_show(desc);
	}
}

static void mp_type_screen_update(struct widget_instance *list)
{
	struct widget_instance *screen = list ? screen_of(list) : NULL;
	struct widget_instance *coop_item = list ? named(list, "multiplayer_type_coop_item", 0) : NULL;
	struct widget_instance *gametypes_item = list ? named(list, "multiplayer_type_gametypes_item", 0) : NULL;
	struct widget_instance *desc = list ? list->parameters.list.extended_description : NULL;
	boolean is_standard = multiplayer.gamemode == _gamemode_standard;
	boolean can_edit_gametypes = multiplayer.gamemode == _gamemode_standard ||
		multiplayer.gamemode == _gamemode_firefight;

	if (screen)
	{
		visible_set(named(screen, "header_multiplayer", 0), FALSE);
		visible_set(named(screen, "header_standard", 0), multiplayer.gamemode == _gamemode_standard);
		visible_set(named(screen, "header_ranked", 0), multiplayer.gamemode == _gamemode_ranked);
		visible_set(named(screen, "header_firefight", 0), multiplayer.gamemode == _gamemode_firefight);
		visible_set(named(screen, "header_forge", 0), multiplayer.gamemode == _gamemode_forge);
	}
	if (coop_item)
	{
		coop_item->visible = is_standard;
		coop_item->disabled = !is_standard;
	}
	if (gametypes_item)
	{
		gametypes_item->visible = can_edit_gametypes;
		gametypes_item->disabled = !can_edit_gametypes;
	}
	if (list && list->focused_child && (!list->focused_child->visible || list->focused_child->disabled))
	{
		if (named(list, "multiplayer_type_join_internet_item", 0))
			list->focused_child = named(list, "multiplayer_type_join_internet_item", 0);
	}
	if (desc && list && list->focused_child && list->focused_child->name &&
		!strcmp(list->focused_child->name, "forge_type_edit_maps_item"))
	{
		struct widget_instance *txt = desc->child;
		if (txt)
			txt->parameters.text_box.string_list_index = 7;
	}
}

/* ---- Dedicated Service Record Menu Screen */

static void service_record_set_row(
	struct widget_instance *desc,
	short row_num,
	wchar_t const *label_text,
	wchar_t const *val_text)
{
	char label_name[32];
	char val_name[32];

	if (!desc)
		return;
	snprintf(label_name, sizeof(label_name), "sr_r%d_label", (int)row_num);
	snprintf(val_name, sizeof(val_name), "sr_r%d_val", (int)row_num);
	text_set(named(desc, label_name, 0), label_text ? label_text : L"");
	text_set(named(desc, val_name, 0), val_text ? val_text : L"");
}

static void service_record_set_status(char const *status_ascii)
{
	short i;

	for (i = 0; status_ascii && status_ascii[i] && i + 1 < (short)NUMBEROF(ff_stats_sync_status); i++)
		ff_stats_sync_status[i] = (wchar_t)(unsigned char)status_ascii[i];
	ff_stats_sync_status[i] = 0;
	ff_stats_sync_time = system_milliseconds();
}

static boolean service_record_init(struct widget_instance *list)
{
	sr_pending_hub_redirect = FALSE;
	if (faber_guide_open_service_record())
	{
		sr_pending_hub_redirect = TRUE;
		if (list)
			visible_set(list, FALSE);
		return TRUE;
	}
	sr_selected_tab = 0;
	sr_medal_page = 0;
	sr_dossier_tab = 0;
	sr_dossier_scroll = 0;
	sr_mp_medals = FALSE;
	sr_selected_ach = 0;
	ff_stats_sync_time = 0;
	ff_stats_sync_status[0] = 0;
	if (list && named(list, "sr_tab_0", 0))
		list->focused_child = named(list, "sr_tab_0", 0);
	return TRUE;
}

static boolean service_record_select_tab(struct widget_instance *widget)
{
	if (widget && widget->name && !strncmp(widget->name, "sr_tab_", 7) &&
		widget->name[7] >= '0' && widget->name[7] <= '7')
	{
		short tab = (short)(widget->name[7] - '0');
		if (tab == 5 && sr_selected_tab == 5)
			sr_medal_page = (short)((sr_medal_page < 5) ? (sr_medal_page + 5) : (sr_medal_page - 5));
		else if ((tab == 6 && sr_selected_tab == 6) || (tab == 7 && sr_selected_tab == 7))
			sr_medal_page = (short)((sr_medal_page + 1) % 6);
		else if (tab != sr_selected_tab)
			sr_medal_page = 0;
		sr_selected_tab = tab;
		ui_play_audio_feedback_sound(SOUND_FORWARD);
	}
	return TRUE;
}

static boolean service_record_medals_prev(struct widget_instance *widget)
{
	(void)widget;
	if (sr_selected_tab == 5)
	{
		sr_medal_page = (short)((sr_medal_page + 9) % 10);
		ui_play_audio_feedback_sound(SOUND_CURSOR);
	}
	else if (sr_selected_tab == 6 || sr_selected_tab == 7)
	{
		sr_medal_page = (short)((sr_medal_page + 5) % 6);
		ui_play_audio_feedback_sound(SOUND_CURSOR);
	}
	return TRUE;
}

static boolean service_record_medals_next(struct widget_instance *widget)
{
	(void)widget;
	if (sr_selected_tab == 5)
	{
		sr_medal_page = (short)((sr_medal_page + 1) % 10);
		ui_play_audio_feedback_sound(SOUND_CURSOR);
	}
	else if (sr_selected_tab == 6 || sr_selected_tab == 7)
	{
		sr_medal_page = (short)((sr_medal_page + 1) % 6);
		ui_play_audio_feedback_sound(SOUND_CURSOR);
	}
	return TRUE;
}

static boolean service_record_check_leaderboards(struct widget_instance *widget)
{
	char status_ascii[64];

	(void)widget;
	status_ascii[0] = '\0';
	firefight_stats_open_web_profile(NONE, status_ascii, sizeof(status_ascii));
	service_record_set_status(status_ascii);
	ui_play_audio_feedback_sound(SOUND_FORWARD);
	return TRUE;
}

static boolean service_record_export_json(struct widget_instance *widget)
{
	char status_ascii[64];
	char json_path[300];

	(void)widget;
	if (firefight_stats_export_json(NONE, json_path, sizeof(json_path)))
		snprintf(status_ascii, sizeof(status_ascii), "EXPORTED JSON TO SAVE DIR");
	else
		snprintf(status_ascii, sizeof(status_ascii), "JSON EXPORT FAILED");
	service_record_set_status(status_ascii);
	ui_play_audio_feedback_sound(SOUND_FORWARD);
	return TRUE;
}

static boolean service_record_copy_id(struct widget_instance *widget)
{
	char status_ascii[64];

	(void)widget;
	status_ascii[0] = '\0';
	firefight_stats_copy_player_id(NONE, status_ascii, sizeof(status_ascii));
	service_record_set_status(status_ascii);
	ui_play_audio_feedback_sound(SOUND_FORWARD);
	return TRUE;
}

static boolean service_record_link_account(struct widget_instance *widget)
{
	char code_ascii[16];
	char status_ascii[64];
	char player_id[24];
	char text[256];
	static wchar_t msg[256];
	size_t c;

	(void)widget;
	code_ascii[0] = '\0';
	status_ascii[0] = '\0';
	player_id[0] = '\0';
	firefight_stats_get_player_id(NONE, player_id, sizeof(player_id));
	firefight_stats_generate_link_code(NONE, code_ascii, sizeof(code_ascii), status_ascii, sizeof(status_ascii));
	service_record_set_status(status_ascii);
	ui_play_audio_feedback_sound(SOUND_FORWARD);

	snprintf(
		text,
		sizeof(text),
		"\rEnter Code on Halostats\r%s",
		code_ascii);
	for (c = 0; text[c] != '\0' && c + 1 < NUMBEROF(msg); c++)
		msg[c] = (wchar_t)(unsigned char)text[c];
	msg[c] = 0;
	display_error_text_deferred(msg, 0);
	return TRUE;
}

static boolean is_campaign_map_key(char const *map_key)
{
	static char const *const camp_keys[10] =
	{
		"a10", "a30", "a50", "b30", "b40",
		"c10", "c20", "c40", "d20", "d40"
	};
	short i;

	if (!map_key || !map_key[0])
		return FALSE;
	for (i = 0; i < 10; i++)
	{
		if (strcmp(map_key, camp_keys[i]) == 0)
			return TRUE;
	}
	return FALSE;
}

static void service_record_update(struct widget_instance *list)
{
	struct widget_instance *desc = list ? list->parameters.list.extended_description : NULL;
	static wchar_t const *const tab_titles[8] =
	{
		L"CAREER SERVICE RECORD",
		L"FIREFIGHT COMBAT RECORD",
		L"CAMPAIGN SERVICE RECORD",
		L"MP STANDARD STATS",
		L"MP RANKED STATS",
		L"MEDALS CHEST",
		L"CAREER ACHIEVEMENTS",
		L"MCC CHALLENGES"
	};
	static wchar_t const *const medal_page_titles[10] =
	{
		L"CAMP/FF: MULTIKILLS (1/5)",
		L"CAMP/FF: SPREES (2/5)",
		L"CAMP/FF: WEAPON SPREES (3/5)",
		L"CAMP/FF: STYLE I (4/5)",
		L"CAMP/FF: STYLE II (5/5)",
		L"MP MEDALS: MULTIKILLS (1/5)",
		L"MP MEDALS: SPREES (2/5)",
		L"MP MEDALS: WEAPON SPREES (3/5)",
		L"MP MEDALS: STYLE I (4/5)",
		L"MP MEDALS: STYLE II (5/5)"
	};
	static wchar_t const *const ach_page_titles[6] =
	{
		L"ACHIEVEMENTS: CAMPAIGN I (1/6)",
		L"ACHIEVEMENTS: CAMPAIGN II (2/6)",
		L"ACHIEVEMENTS: DIFFICULTY (3/6)",
		L"ACHIEVEMENTS: FIREFIGHT I (4/6)",
		L"ACHIEVEMENTS: FIREFIGHT II (5/6)",
		L"ACHIEVEMENTS: SKULLS (6/6)"
	};
	static wchar_t const *const chal_page_titles[6] =
	{
		L"DAILY: CAMPAIGN (1/6)",
		L"DAILY: FIREFIGHT (2/6)",
		L"DAILY: MULTIPLAYER (3/6)",
		L"WEEKLY: CAMPAIGN (4/6)",
		L"WEEKLY: FIREFIGHT (5/6)",
		L"WEEKLY: MULTIPLAYER (6/6)"
	};
	struct firefight_career_stats career;
	struct widget_instance *arrow_left;
	struct widget_instance *arrow_right;
	char player_id[24];
	wchar_t val[64];
	wchar_t lbl[64];
	long total_medals = 0;
	long mp_total_medals = 0;
	short unlocked_ach = 0;
	short ach_score = 0;
	short ach_max_score = 1000;
	short view;
	short i;

	if (!list || !desc)
		return;

	if (sr_pending_hub_redirect)
		return;

	/* Hide legacy XML controls & right-hand box so background fonts never bleed behind the Dossier */
	visible_set(desc, FALSE);
	visible_set(named(list, "sr_tab_0", 0), FALSE);
	visible_set(named(list, "sr_tab_1", 0), FALSE);
	visible_set(named(list, "sr_tab_2", 0), FALSE);
	visible_set(named(list, "sr_tab_3", 0), FALSE);
	visible_set(named(list, "sr_tab_4", 0), FALSE);
	visible_set(named(list, "sr_tab_5", 0), FALSE);
	visible_set(named(list, "sr_tab_6", 0), FALSE);
	visible_set(named(list, "sr_check_leaderboards", 0), FALSE);
	visible_set(named(list, "service_record_button_bar", 0), FALSE);
	{
		struct widget_instance *sr_scr = screen_of(list);
		visible_set(named(sr_scr, "header_service_record", 0), FALSE);
		visible_set(named(sr_scr, "blueline", 0), FALSE);
	}

	if (list->focused_child && list->focused_child->name &&
		!strncmp(list->focused_child->name, "sr_tab_", 7) &&
		list->focused_child->name[7] >= '0' && list->focused_child->name[7] <= '7')
	{
		short focused_tab = (short)(list->focused_child->name[7] - '0');
		if (focused_tab != sr_selected_tab)
		{
			sr_selected_tab = focused_tab;
			sr_medal_page = 0;
		}
	}
	view = (short)PIN(sr_selected_tab, 0, 7);
	if (view == 5)
		text_set(named(desc, "sr_box_title", 0), medal_page_titles[PIN(sr_medal_page, 0, 9)]);
	else if (view == 6)
		text_set(named(desc, "sr_box_title", 0), ach_page_titles[PIN(sr_medal_page, 0, 5)]);
	else if (view == 7)
		text_set(named(desc, "sr_box_title", 0), chal_page_titles[PIN(sr_medal_page, 0, 5)]);
	else
		text_set(named(desc, "sr_box_title", 0), tab_titles[view]);

	firefight_stats_get_career(NONE, &career);
	firefight_stats_get_player_id(NONE, player_id, sizeof(player_id));
	firefight_stats_get_achievement_count(NONE, &unlocked_ach, NULL);
	firefight_stats_get_achievement_score(NONE, &ach_score, &ach_max_score);
	for (i = 0; i < 38; i++)
	{
		total_medals += career.medal_counts[i];
		mp_total_medals += career.mp_medal_counts[i];
	}

	if (view == 0)
	{
		/* Tab 0: OVERVIEW */
		struct firefight_mcc_rank_info rk;
		char rank_buf[64];

		firefight_stats_get_mcc_rank(NONE, &rk);
		snprintf(rank_buf, sizeof(rank_buf), "R%d: %s (T%d)",
			(int)rk.rank_in_tour, rk.rank_name ? rk.rank_name : "Recruit", (int)rk.tour_number);
		text_widen(val, NUMBEROF(val), rank_buf);
		service_record_set_row(desc, 1, L"MCC RANK:", val);

		usnprintf(val, NUMBEROF(val) - 1, L"%ld XP (%ld/%ld)",
			rk.total_xp, rk.xp_in_rank, rk.xp_for_next_rank);
		service_record_set_row(desc, 2, L"CAREER XP:", val);

		usnprintf(val, NUMBEROF(val) - 1, L"%ld", career.total_matches);
		service_record_set_row(desc, 3, L"MATCHES PLAYED:", val);

		usnprintf(val, NUMBEROF(val) - 1, L"%ld", career.total_score);
		service_record_set_row(desc, 4, L"CAREER SCORE:", val);

		usnprintf(val, NUMBEROF(val) - 1, L"%ld", career.total_kills);
		service_record_set_row(desc, 5, L"TOTAL KILLS:", val);

		usnprintf(val, NUMBEROF(val) - 1, L"%ld", career.total_sets_completed);
		service_record_set_row(desc, 6, L"SETS COMPLETED:", val);

		usnprintf(val, NUMBEROF(val) - 1, L"%d/%dG (%d/%d)",
			(int)ach_score, (int)ach_max_score, (int)unlocked_ach, (int)HALO_ACHIEVEMENT_COUNT);
		service_record_set_row(desc, 7, L"ACHIEVEMENT SCORE:", val);
	}
	else if (view == 1)
	{
		/* Tab 1: FIREFIGHT STATS */
		long ff_k = career.ff_kills;
		long ff_d = career.ff_deaths;
		long kd_whole = ff_d > 0 ? (ff_k / ff_d) : ff_k;
		long kd_frac = ff_d > 0 ? (((ff_k % ff_d) * 100) / ff_d) : 0;
		short ff_map_shown = 0;
		short r;

		usnprintf(val, NUMBEROF(val) - 1, L"%ld", career.total_sets_completed);
		service_record_set_row(desc, 1, L"SETS COMPLETED:", val);

		usnprintf(val, NUMBEROF(val) - 1, L"%ld", career.total_waves_cleared);
		service_record_set_row(desc, 2, L"WAVES CLEARED:", val);

		usnprintf(val, NUMBEROF(val) - 1, L"%ld", career.total_boss_kills);
		service_record_set_row(desc, 3, L"BOSSES SLAIN:", val);

		usnprintf(val, NUMBEROF(val) - 1, L"%ld", career.best_kill_spree);
		service_record_set_row(desc, 4, L"BEST KILL SPREE:", val);

		usnprintf(val, NUMBEROF(val) - 1, L"%ld.%02ld", kd_whole, kd_frac);
		service_record_set_row(desc, 5, L"FIREFIGHT K/D:", val);

		for (r = 0; r < 32 && ff_map_shown < 2; r++)
		{
			char map_key[32];
			struct firefight_map_record rec;

			if (!firefight_stats_get_indexed_map_record(r, NONE, map_key, sizeof(map_key), &rec))
				break;
			if (rec.best_set <= 0 && is_campaign_map_key(map_key))
				continue;

			for (i = 0; map_key[i] && i < 16; i++)
			{
				char c = map_key[i];
				lbl[i] = (wchar_t)((c >= 'a' && c <= 'z') ? (c - 'a' + 'A') : c);
			}
			lbl[i++] = L':';
			lbl[i] = 0;
			usnprintf(val, NUMBEROF(val) - 1, L"%ld (S%d R%d W%d)",
				rec.best_score, (int)rec.best_set, (int)rec.best_round, (int)rec.best_wave);
			service_record_set_row(desc, 6 + ff_map_shown, lbl, val);
			ff_map_shown++;
		}
		while (ff_map_shown < 2)
		{
			service_record_set_row(desc, 6 + ff_map_shown,
				(ff_map_shown == 0) ? L"TOP MAP RECORD:" : L"2ND MAP RECORD:",
				L"PLAY FIREFIGHT");
			ff_map_shown++;
		}
	}
	else if (view == 2)
	{
		/* Tab 2: CAMPAIGN STATS */
		static char const *const camp_levels[10] =
		{
			"levels\\a10\\a10", "levels\\a30\\a30", "levels\\a50\\a50",
			"levels\\b30\\b30", "levels\\b40\\b40", "levels\\c10\\c10",
			"levels\\c20\\c20", "levels\\c40\\c40", "levels\\d20\\d20",
			"levels\\d40\\d40"
		};
		static char const *const camp_short[10] =
		{
			"a10", "a30", "a50", "b30", "b40",
			"c10", "c20", "c40", "d20", "d40"
		};
		static wchar_t const *const diff_names[4] =
		{
			L"EASY", L"NORMAL", L"HEROIC", L"LEGENDARY"
		};
		long missions_cleared = 0;
		long total_camp_score = 0;
		long best_camp_score = 0;
		long fastest_secs = 0;
		long total_camp_medals = 0;
		long highest_diff = -1;
		short unlocked_skulls = 0;
		struct skull_set u_set = skulls_unlocked_set();

		for (i = 0; i < NUMBER_OF_SKULLS; i++)
		{
			if (skull_set_has(&u_set, i))
				unlocked_skulls++;
		}

		for (i = 0; i < 10; i++)
		{
			struct campaign_score_record crec;
			struct firefight_map_record frec;
			boolean has_c = campaign_score_level_record(camp_levels[i], NONE, &crec);
			boolean has_f = firefight_stats_get_map_record(camp_short[i], NONE, &frec);
			long lvl_score = 0;
			long lvl_secs = 0;
			long lvl_medals = 0;
			long lvl_diff = -1;

			if (has_c)
			{
				if (crec.score > lvl_score)
					lvl_score = crec.score;
				if (crec.seconds > 0)
					lvl_secs = crec.seconds;
				if (crec.medals > lvl_medals)
					lvl_medals = crec.medals;
				if (crec.difficulty >= 0 && crec.difficulty <= 3)
					lvl_diff = crec.difficulty;
			}
			if (has_f && frec.best_set == 0)
			{
				if (frec.best_score > lvl_score)
					lvl_score = frec.best_score;
				if (frec.best_seconds > 0 && (lvl_secs == 0 || frec.best_seconds < lvl_secs))
					lvl_secs = frec.best_seconds;
				if (frec.best_round > lvl_medals)
					lvl_medals = frec.best_round;
				if (frec.best_difficulty > lvl_diff && frec.best_difficulty <= 3)
					lvl_diff = frec.best_difficulty;
			}

			if (has_c || (has_f && frec.best_set == 0 && frec.best_score > 0))
			{
				missions_cleared++;
				total_camp_score += MAX(0L, lvl_score);
				if (lvl_score > best_camp_score)
					best_camp_score = lvl_score;
				if (lvl_secs > 0 && (fastest_secs == 0 || lvl_secs < fastest_secs))
					fastest_secs = lvl_secs;
				total_camp_medals += MAX(0L, lvl_medals);
				if (lvl_diff > highest_diff)
					highest_diff = lvl_diff;
			}
		}

		usnprintf(val, NUMBEROF(val) - 1, L"%ld / 10", missions_cleared);
		service_record_set_row(desc, 1, L"MISSIONS CLEARED:", val);

		usnprintf(val, NUMBEROF(val) - 1, L"%ld", total_camp_score);
		service_record_set_row(desc, 2, L"CAMPAIGN SCORE:", val);

		usnprintf(val, NUMBEROF(val) - 1, L"%ld", best_camp_score);
		service_record_set_row(desc, 3, L"BEST MISSION SCORE:", val);

		if (fastest_secs > 0)
			usnprintf(val, NUMBEROF(val) - 1, L"%02ld:%02ld", fastest_secs / 60, fastest_secs % 60);
		else
			usnprintf(val, NUMBEROF(val) - 1, L"--:--");
		service_record_set_row(desc, 4, L"FASTEST MISSION:", val);

		usnprintf(val, NUMBEROF(val) - 1, L"%ld", total_camp_medals);
		service_record_set_row(desc, 5, L"CAMPAIGN MEDALS:", val);

		service_record_set_row(desc, 6, L"HIGHEST DIFFICULTY:",
			(highest_diff >= 0 && highest_diff <= 3) ? diff_names[highest_diff] : L"NONE");

		usnprintf(val, NUMBEROF(val) - 1, L"%d / %d", (int)unlocked_skulls, (int)NUMBER_OF_SKULLS);
		service_record_set_row(desc, 7, L"SKULLS UNLOCKED:", val);
	}
	else if (view == 3)
	{
		/* Tab 3: SOCIAL MP (strictly isolated from Firefight & Custom/Meme totals) */
		long mp_k = career.mp_kills;
		long mp_d = career.mp_deaths;
		long mp_a = career.mp_assists;
		long mp_m = career.mp_matches;
		long mp_s = career.mp_score;
		long kd_whole = mp_d > 0 ? (mp_k / mp_d) : mp_k;
		long kd_frac = mp_d > 0 ? (((mp_k % mp_d) * 100) / mp_d) : 0;
		long avg_score = mp_m > 0 ? (mp_s / mp_m) : 0;

		usnprintf(val, NUMBEROF(val) - 1, L"%ld", mp_m);
		service_record_set_row(desc, 1, L"SOCIAL MP MATCHES:", val);

		usnprintf(val, NUMBEROF(val) - 1, L"%ld", mp_k);
		service_record_set_row(desc, 2, L"SOCIAL MP KILLS:", val);

		usnprintf(val, NUMBEROF(val) - 1, L"%ld", mp_d);
		service_record_set_row(desc, 3, L"SOCIAL MP DEATHS:", val);

		usnprintf(val, NUMBEROF(val) - 1, L"%ld.%02ld", kd_whole, kd_frac);
		service_record_set_row(desc, 4, L"SOCIAL MP K/D:", val);

		usnprintf(val, NUMBEROF(val) - 1, L"%ld", mp_a);
		service_record_set_row(desc, 5, L"SOCIAL MP ASSISTS:", val);

		usnprintf(val, NUMBEROF(val) - 1, L"%ld", career.best_kill_spree);
		service_record_set_row(desc, 6, L"BEST KILL SPREE:", val);

		usnprintf(val, NUMBEROF(val) - 1, L"%ld", avg_score);
		service_record_set_row(desc, 7, L"AVG SCORE / MATCH:", val);
	}
	else if (view == 4)
	{
		/* Tab 4: MP RANKED (Halo 3 Ranked Mode: 0..100 pts, +2 Win, -2 Loss, 0 Draw, Recruit .. General Grade 4) */
		struct firefight_h3_ranked_info h3_rk;
		wchar_t rk_title_wide[40];
		long rk_k = career.ranked_kills;
		long rk_d = career.ranked_deaths;
		long rk_m = career.ranked_matches;
		long kd_whole = rk_d > 0 ? (rk_k / rk_d) : rk_k;
		long kd_frac = rk_d > 0 ? (((rk_k % rk_d) * 100) / rk_d) : 0;

		firefight_stats_get_h3_ranked(NONE, &h3_rk);
		text_widen(rk_title_wide, NUMBEROF(rk_title_wide), h3_rk.rank_name ? h3_rk.rank_name : "Recruit");

		service_record_set_row(desc, 1, L"RANKED RANK:", rk_title_wide);

		usnprintf(val, NUMBEROF(val) - 1, L"%ld / 100 PTS", h3_rk.points);
		service_record_set_row(desc, 2, L"RANKED POINTS:", val);

		usnprintf(val, NUMBEROF(val) - 1, L"%ldW - %ldL - %ldD", h3_rk.wins, h3_rk.losses, h3_rk.draws);
		service_record_set_row(desc, 3, L"RANKED W/L/D:", val);

		usnprintf(val, NUMBEROF(val) - 1, L"%ld", rk_m);
		service_record_set_row(desc, 4, L"RANKED MATCHES:", val);

		usnprintf(val, NUMBEROF(val) - 1, L"%ld", rk_k);
		service_record_set_row(desc, 5, L"RANKED KILLS:", val);

		usnprintf(val, NUMBEROF(val) - 1, L"%ld", rk_d);
		service_record_set_row(desc, 6, L"RANKED DEATHS:", val);

		usnprintf(val, NUMBEROF(val) - 1, L"%ld.%02ld", kd_whole, kd_frac);
		service_record_set_row(desc, 7, L"RANKED K/D:", val);
	}
	else if (view == 5)
	{
		/* Tab 5: MEDALS CHEST (5 pages of 7 rows = all 38 Halo medals) */
		static struct
		{
			wchar_t const *label;
			short medal_idx;
			short extra_count;
		} const medal_rows[5][7] =
		{
			/* page 0: Multikills */
			{
				{ L"DOUBLE KILL:", 0, 1 },
				{ L"TRIPLE KILL:", 1, 1 },
				{ L"OVERKILL:", 2, 1 },
				{ L"KILLTACULAR:", 3, 1 },
				{ L"KILLTROCITY:", 4, 1 },
				{ L"KILLIMANJARO:", 5, 1 },
				{ L"KILLTASTROPHE+:", 6, 3 },
			},
			/* page 1: Sprees */
			{
				{ L"KILLING SPREE:", 9, 1 },
				{ L"KILLING FRENZY:", 10, 1 },
				{ L"RUNNING RIOT:", 11, 1 },
				{ L"RAMPAGE:", 12, 1 },
				{ L"UNTOUCHABLE:", 13, 1 },
				{ L"INVINCIBLE:", 14, 1 },
				{ L"INCONCEIVABLE+:", 15, 2 },
			},
			/* page 2: Weapon Sprees */
			{
				{ L"SHOTGUN SPREE:", 17, 1 },
				{ L"OPEN SEASON:", 18, 1 },
				{ L"SNIPER SPREE:", 19, 1 },
				{ L"SHARPSHOOTER:", 20, 1 },
				{ L"SPLATTER SPREE:", 21, 1 },
				{ L"VEH. MANSLAUGHTER:", 22, 1 },
				{ L"STICK SPREE:", 23, 1 },
			},
			/* page 3: Style Medals 1 */
			{
				{ L"BEAT DOWN:", 24, 1 },
				{ L"ASSASSIN:", 25, 1 },
				{ L"HEADSHOT:", 26, 1 },
				{ L"SNIPER KILL:", 27, 1 },
				{ L"GRENADE STICK:", 28, 1 },
				{ L"SPLATTER:", 29, 1 },
				{ L"INCINERATION:", 30, 1 },
			},
			/* page 4: Style Medals 2 */
			{
				{ L"FROM THE GRAVE:", 31, 1 },
				{ L"CLOSE CALL:", 32, 1 },
				{ L"FIRST STRIKE:", 33, 1 },
				{ L"REVENGE:", 34, 1 },
				{ L"AVENGER:", 35, 1 },
				{ L"WHEELMAN:", 36, 1 },
				{ L"PERFECTION:", 37, 1 },
			}
		};
		short page_idx = (short)PIN(sr_medal_page, 0, 9);
		boolean showing_mp = (page_idx >= 5);
		short group = (short)(page_idx % 5);
		long const *source_medals = showing_mp ? career.mp_medal_counts : career.medal_counts;
		short r;

		for (r = 0; r < 7; r++)
		{
			long count = 0;
			short k;
			for (k = 0; k < medal_rows[group][r].extra_count; k++)
				count += source_medals[medal_rows[group][r].medal_idx + k];
			usnprintf(val, NUMBEROF(val) - 1, L"%ld", count);
			service_record_set_row(desc, r + 1, medal_rows[group][r].label, val);
		}
	}
	else if (view == 6)
	{
		/* Tab 6: ACHIEVEMENTS (6 pages of 7 rows = 39 achievements) */
		short page = (short)PIN(sr_medal_page, 0, 5);
		short r;

		for (r = 0; r < 7; r++)
		{
			short ach_idx = (short)(page * 7 + r);
			if (ach_idx < HALO_ACHIEVEMENT_COUNT)
			{
				wchar_t const *title = NULL;
				boolean is_unlocked = firefight_stats_is_achievement_unlocked(NONE, ach_idx);
				short pts = firefight_stats_get_achievement_points(ach_idx);

				firefight_stats_get_achievement_info(ach_idx, NULL, &title, NULL);
				for (i = 0; title && title[i] && i < 24; i++)
					lbl[i] = title[i];
				lbl[i++] = L':';
				lbl[i] = 0;
				usnprintf(
					val,
					NUMBEROF(val) - 1,
					is_unlocked ? L"+%dG UNLOCKED" : L"%dG LOCKED",
					(int)pts);
				service_record_set_row(desc, r + 1, lbl, val);
			}
			else
			{
				service_record_set_row(desc, r + 1, L"", L"");
			}
		}
	}
	else
	{
		/* Tab 7: MCC CHALLENGES (6 pages: Daily/Weekly x Campaign/Firefight/Multiplayer) */
		short page = (short)PIN(sr_medal_page, 0, 5);
		short period = (short)(page / 3);
		short cat = (short)(page % 3);
		struct firefight_challenge_view chals[4];
		short count = firefight_stats_get_challenges(NONE, cat, period, chals, 4);
		short cat_done = 0;
		short d_done = 0, d_total = 0;
		short w_done = 0, w_total = 0;
		short r;

		firefight_stats_get_challenge_summary(NONE, &d_done, &d_total, &w_done, &w_total);
		for (r = 0; r < 4; r++)
		{
			if (r < count)
			{
				char val_ascii[64];
				char lbl_ascii[48];

				if (chals[r].completed)
					cat_done++;
				snprintf(lbl_ascii, sizeof(lbl_ascii), "%s:", chals[r].title);
				if (chals[r].completed)
					snprintf(val_ascii, sizeof(val_ascii), "DONE (+%ld XP)", chals[r].xp_reward);
				else
					snprintf(val_ascii, sizeof(val_ascii), "%ld/%ld (+%ld XP)",
						chals[r].progress, chals[r].target, chals[r].xp_reward);
				text_widen(lbl, NUMBEROF(lbl), lbl_ascii);
				text_widen(val, NUMBEROF(val), val_ascii);
				service_record_set_row(desc, r + 1, lbl, val);
			}
			else
			{
				service_record_set_row(desc, r + 1, L"", L"");
			}
		}
		usnprintf(val, NUMBEROF(val) - 1, L"%d / %d COMPLETED", (int)cat_done, (int)count);
		service_record_set_row(desc, 5, L"CATEGORY STATUS:", val);

		usnprintf(val, NUMBEROF(val) - 1, L"%d / %d COMPLETED", (int)d_done, (int)d_total);
		service_record_set_row(desc, 6, L"DAILY CHALLENGES:", val);

		usnprintf(val, NUMBEROF(val) - 1, L"%d / %d COMPLETED", (int)w_done, (int)w_total);
		service_record_set_row(desc, 7, L"WEEKLY CHALLENGES:", val);
	}

	arrow_left = named(desc, "sr_arrow_left", 0);
	arrow_right = named(desc, "sr_arrow_right", 0);
	if (arrow_left)
		arrow_left->visible = (view == 5 || view == 6 || view == 7);
	if (arrow_right)
		arrow_right->visible = (view == 5 || view == 6 || view == 7);

	if (ff_stats_sync_time != 0 && system_milliseconds() - ff_stats_sync_time < 5000 && ff_stats_sync_status[0])
	{
		text_set(named(desc, "sr_box_footer", 0), ff_stats_sync_status);
	}
	else if (list->focused_child && list->focused_child->name &&
		!strcmp(list->focused_child->name, "sr_check_leaderboards"))
	{
		text_set(named(desc, "sr_box_footer", 0), L"OPEN HALOSTATS.CC IN OVERLAY");
	}
	else if (view == 5)
	{
		boolean showing_mp = (PIN(sr_medal_page, 0, 9) >= 5);
		if (showing_mp)
			usnprintf(val, NUMBEROF(val) - 1, L"MP MEDALS: %ld (A: CAMP/FF)", mp_total_medals);
		else
			usnprintf(val, NUMBEROF(val) - 1, L"CAMP/FF MEDALS: %ld (A: MP)", total_medals);
		text_set(named(desc, "sr_box_footer", 0), val);
	}
	else if (view == 6)
	{
		usnprintf(val, NUMBEROF(val) - 1, L"PAGE %d / 6  (%d / %dG)",
			(int)(PIN(sr_medal_page, 0, 5) + 1), (int)ach_score, (int)ach_max_score);
		text_set(named(desc, "sr_box_footer", 0), val);
	}
	else if (view == 7)
	{
		usnprintf(val, NUMBEROF(val) - 1, L"PAGE %d / 6  (LEFT/RIGHT CATEGORY)",
			(int)(PIN(sr_medal_page, 0, 5) + 1));
		text_set(named(desc, "sr_box_footer", 0), val);
	}
	else
	{
		text_set(named(desc, "sr_box_footer", 0), L"WEB LEADERBOARDS: HALOSTATS.CC");
	}

	profile_name_show(desc);
}

/* "game settings lists text update": the help of the option with the
focus, for its value (the description's strings are each option's values'
helps in turn), as the Xbox's, which stops the game on the buttons' row */
static void gametype_option_help(struct widget_instance *list)
{
	struct widget_instance *description = list->parameters.list.extended_description;
	struct widget_instance *row;
	short index = 0;

	/* Firefight 5-page Custom Gametype Editor & Unit Toggle Validation Guard */
	if (named(list, "ff_page_spinner", 0))
	{
		short page = (short)PIN(named(list, "ff_page_spinner", 0)->parameters.list.selected_index, 0, FF_SETTINGS_PAGE_COUNT - 1);
		short y = 100;
		unsigned short candidate_unit_mask = FIREFIGHT_UNIT_MASK_ALL;
		byte wave_faction = _firefight_faction_covenant;

		if (named(list, "ff_faction_spinner", 0))
		{
			struct gametype_option const *f_opt = gametype_option_named("ff_faction_spinner");
			short f_idx = named(list, "ff_faction_spinner", 0)->parameters.list.selected_index;
			if (f_opt)
				wave_faction = (byte)f_opt->values[PIN(f_idx, 0, f_opt->count - 1)];
		}

		for (row = list->child; row; row = row->next)
		{
			if (!strncmp(row->name, "op_ff", 5) && row->name[5] >= '0' && row->name[5] <= ('0' + FF_SETTINGS_PAGE_COUNT - 1))
			{
				boolean show = (row->name[5] - '0') == page;
				visible_set(row, show);
				if (show)
				{
					row->vertical_offset = y;
					y += 27;
				}
			}
			if (!strncmp(row->name, "op_ff2_u_", 9))
			{
				struct widget_instance *sp;
				for (sp = row->child; sp && sp->type != 2; sp = sp->next)
					;
				if (sp)
				{
					struct gametype_option const *opt = gametype_option_named(sp->name);
					if (opt && opt->kind == _option_unit_mask && sp->parameters.list.selected_index == 1)
						candidate_unit_mask &= ~(unsigned short)opt->argument;
				}
			}
		}

		if (list->focused_child && !list->focused_child->visible && named(list, "op_ff_page", 0))
			list->focused_child = named(list, "op_ff_page", 0);

		/* Enforce: at least 1 enemy unit type must remain enabled for the active faction(s) */
		if (!firefight_validate_unit_toggles(wave_faction, candidate_unit_mask))
		{
			if (list->focused_child && !strncmp(list->focused_child->name, "op_ff2_u_", 9))
			{
				struct widget_instance *sp;
				for (sp = list->focused_child->child; sp && sp->type != 2; sp = sp->next)
					;
				if (sp && sp->parameters.list.selected_index == 1)
				{
					sp->parameters.list.selected_index = 0;
					ui_play_audio_feedback_sound(SOUND_ERROR);
					ff_unit_guard_warning_time = system_milliseconds();
				}
			}
			else
			{
				char const *fallback_spinner =
					(wave_faction == _firefight_faction_flood) ? "ff_u_flood_c_spinner" :
					(wave_faction == _firefight_faction_sentinels || wave_faction == _firefight_faction_unsc_humans) ? "ff_u_sents_spinner" :
					"ff_u_grunts_spinner";
				if (named(list, fallback_spinner, 0))
					named(list, fallback_spinner, 0)->parameters.list.selected_index = 0;
			}
		}

		if (page == 2 && ff_unit_guard_warning_time != 0 &&
			system_milliseconds() - ff_unit_guard_warning_time < 3000 && description)
		{
			description->parameters.text_box.string_list_index = FF_UNIT_GUARD_HELP_STRING_INDEX;
			return;
		}
	}

	/* Hide conflicting vanilla MP settings when editing a Firefight variant */
	if (edit_variant() && edit_variant()->game_engine_index == game_engine_firefight)
	{
		if (named(list, "op_number_of_lives", 0))
		{
			short y = 73;

			visible_set(named(list, "op_number_of_lives", 0), FALSE);
			visible_set(named(list, "op_shields", 0), FALSE);
			visible_set(named(list, "op_odd_man_out", 0), FALSE);
			for (row = list->child; row; row = row->next)
			{
				if (row->visible && !strncmp(row->name, "op_", 3))
				{
					row->vertical_offset = y;
					y += 30;
				}
			}
			if (list->focused_child && !list->focused_child->visible && named(list, "op_maximum_health", 0))
				list->focused_child = named(list, "op_maximum_health", 0);
		}
		if (named(list, "op_autobalance", 0))
		{
			short y = 73;

			visible_set(named(list, "op_autobalance", 0), FALSE);
			for (row = list->child; row; row = row->next)
			{
				if (row->visible && !strncmp(row->name, "op_", 3))
				{
					row->vertical_offset = y;
					y += 30;
				}
			}
			if (list->focused_child && !list->focused_child->visible && named(list, "op_friendly_fire", 0))
				list->focused_child = named(list, "op_friendly_fire", 0);
		}
	}

	/* (Item Options: the weapon set's row for a category loadout, the two
	weapons' for a custom one, and the rows shown one under another, so
	that the grenades' rows below them fit above the help) */
	if (named(list, "loadout_spinner", 0))
	{
		boolean custom = named(list, "loadout_spinner", 0)->parameters.list.selected_index == _loadout_custom;
		short place = 73;

		visible_set(named(list, "op_weapon_set", 0), !custom);
		visible_set(named(list, "op_primary_weapon", 0), custom);
		visible_set(named(list, "op_secondary_weapon", 0), custom);
		for (row = list->child; row; row = row->next)
		{
			if (row->visible && !strncmp(row->name, "op_", 3))
			{
				row->vertical_offset = place;
				place += 30;
			}
		}
	}
	/* (OPENCE OPTIONS: the mode's own rows, Infection's or Gun Game's, below
	MODE and HARDCORE) */
	if (named(list, "oce_mode_spinner", 0))
	{
		short mode = named(list, "oce_mode_spinner", 0)->parameters.list.selected_index;
		short place = 73 + 2 * 30;

		for (row = list->child; row; row = row->next)
		{
			boolean infection = !strncmp(row->name, "op_inf_", 7);

			if (!infection && strncmp(row->name, "op_gg_", 6))
				continue;
			row->visible = infection ? mode == _game_mode_infection : mode == _game_mode_gun_game;
			if (row->visible)
			{
				row->vertical_offset = place;
				place += 30;
			}
		}
	}
	/* CO-OP OPTIONS: enemies, pickups and vehicles share the amount rows.
	Mixed modes may need both rows at once. */
	if (named(list, "coop_extra_enemies_spinner", 0))
	{
		short mode = named(list, "coop_extra_enemies_spinner", 0)->parameters.list.selected_index;

		struct widget_instance *pickups = named(list, "coop_extra_pickups_spinner", 0);
		struct widget_instance *vehicles = named(list, "coop_extra_vehicles_spinner", 0);
		boolean per_player = mode == _cooperative_enemies_per_player ||
			(pickups && pickups->parameters.list.selected_index == _cooperative_enemies_per_player) ||
			(vehicles && vehicles->parameters.list.selected_index == _cooperative_enemies_per_player);
		boolean multiplier = mode == _cooperative_enemies_multiplier ||
			(pickups && pickups->parameters.list.selected_index == _cooperative_enemies_multiplier) ||
			(vehicles && vehicles->parameters.list.selected_index == _cooperative_enemies_multiplier);

		visible_set(named(list, "op_coop_enemies_per_player", 0), per_player);
		visible_set(named(list, "op_coop_enemies_multiplier", 0), multiplier);

		/* Hidden amounts must not reserve a blank row. Offsets are relative
		to the parent: moving only the row carries its labels and spinners
		with it when widget_instance_render_recursive draws and notes targets. */
		{
			short y = 73;
			short visible = 0;
			short spacing = 30;

			for (row = list->child; row; row = row->next)
				if (row->visible && !strncmp(row->name, "op_coop_", 8))
					visible++;
			if (visible > 1)
				spacing = MIN(30, (356 - 1 - 73 - 28) / (visible - 1));

			for (row = list->child; row; row = row->next)
				if (row->visible && !strncmp(row->name, "op_coop_", 8))
				{
					row->vertical_offset = y;
					y += spacing;
				}
		}
	}
	/* BOT OPTIONS: Campaign / Co-op / Firefight vs Standard Multiplayer */
	if (named(list, "bots_count_spinner", 0))
	{
		static short const bot_counts[14] = { 0, 1, 2, 3, 4, 5, 6, 7, 8, 9, 10, 11, 12, 15 };
		struct widget_instance *count_sp = named(list, "bots_count_spinner", 0);
		boolean pve_bots = campaign_bots_screen_active || hosting_cooperative() ||
			(gametype_edit.setup && gametype_edit.setup_variant.game_engine_index == game_engine_firefight);
		short max_idx = 3;
		short y = 73;

		if (!pve_bots)
		{
			short max_p = maximum_players[PIN(*server_settings_maximum_players_index(), 0, NUMBEROF(maximum_players) - 1)];
			short max_bots = (short)MAX(0, max_p - 1);
			short k;

			max_idx = 0;
			for (k = 0; k < 14; k++)
			{
				if (bot_counts[k] <= max_bots)
					max_idx = k;
			}
		}
		if (count_sp->parameters.list.selected_index > max_idx)
		{
			if (count_sp->parameters.list.selected_index == 13 && max_idx < 13)
				count_sp->parameters.list.selected_index = max_idx;
			else
				count_sp->parameters.list.selected_index = 0;
		}
		visible_set(named(list, "op_bots_replace", 0), !pve_bots);
		visible_set(named(list, "op_bots_teams", 0), !pve_bots);
		visible_set(named(list, "op_bots_scoring", 0), pve_bots);
		for (row = list->child; row; row = row->next)
		{
			if (row->visible && !strncmp(row->name, "op_bots_", 8))
			{
				row->vertical_offset = y;
				y += 30;
			}
		}
	}
	/* (the server browser's filters, hidden: their helps are fewer than
	their values, filters_help) */
	if (!description || !list->focused_child || !strncmp(list->name, "filters", 7))
		return;
	for (row = list->child; row; row = row->next)
	{
		struct widget_instance *spinner;

		for (spinner = row->child; spinner && spinner->type != 2 /* spinner */; spinner = spinner->next)
			;
		if (row == list->focused_child)
		{
			if (spinner)
				description->parameters.text_box.string_list_index = (short)(index + spinner->parameters.list.selected_index);
			return;
		}
		if (spinner)
			index += spinner->parameters.list.number_of_items;
	}
}

static char const *const engine_items[] =
{
	/* (the type list's rows, in order: game_engine_ctf and so on) */
	"gametype_select_ctf_item", "gametype_select_koth_item", "gametype_select_slayer_item",
	"gametype_select_oddball_item", "gametype_select_race_item", "gametype_select_firefight_item"
};
static long const engine_of_item[] = { 1, 4, 2, 3, 5, 6 };

/* the same option lists in Server Setup have their own settings bar */
static boolean gametype_editor_page(struct widget_instance *list)
{
	static char const *const pages[] =
	{
		"edit_playlist_select_list", "gametype_select_list", "opence_menu",
		"player_options_menu", "item_options_menu", "vehicle_options_menu",
		"indicator_options_menu", "teamplay_options_menu", "ctf_options_menu",
		"koth_options_menu", "slayer_options_menu", "oddball_options_menu", "race_options_menu",
		"firefight_options_menu"
	};
	short i;

	if (gametype_edit.setup || !list->name)
		return FALSE;
	for (i = 0; i < NUMBEROF(pages); i++)
		if (!strcmp(list->name, pages[i]))
			return pc_menu_tag(list->definition_tag_index);
	return FALSE;
}

/* "mp edit profile set rule text": the gametype's type (its string in
ui\multiplayer_game_text, as the Xbox's: capture the flag 3, slayer 4,
oddball 5, king of the hill 6, race 7, unknown 8, firefight 191) */
static void gametype_engine_name(struct widget_instance *text_box)
{
	static short const strings[] = { 8, 3, 4, 5, 6, 7, 191 };
	struct game_variant *variant = edit_variant();

	if (variant)
		text_box->parameters.text_box.string_list_index = strings[PIN(variant->game_engine_index, 0, 6)];
}

/* the original spinners hold even the hidden values needed when changing mode */
struct widget_instance *pc_menu_gametype_editor_draw(struct widget_instance *list, point2d offset)
{
	struct widget_instance *rows[MAXIMUM_ROWS], *row, *help;
	struct map_selection_view view;
	struct game_variant *variant;
	boolean hub, rules;
	short count = 0, i, length;

	if (!ui_theme_menu_uses_modern(UI_THEME_LAYOUT_MAP_SELECTION) ||
		!gametype_editor_page(list) || !(variant = edit_variant()))
	{
		return NULL;
	}
	if (gametype_edit.page != list->definition_tag_index)
	{
		gametype_edit.page = list->definition_tag_index;
		gametype_edit.modern_selected = gametype_edit.modern_first = 0;
	}
	for (row = list->child; row && row->next; row = row->next)
	{
		if (!row->visible)
			continue;
		if (count >= NUMBEROF(rows))
			return NULL;
		if (row == list->focused_child)
			gametype_edit.modern_selected = count;
		rows[count++] = row;
	}
	if (!count || !row)
		return NULL;
	hub = !strcmp(list->name, "edit_playlist_select_list");
	rules = !strcmp(list->name, "gametype_select_list");
	gametype_edit.modern_selected = (short)MIN(gametype_edit.modern_selected, count - 1);
	gametype_edit.modern_first = map_kind_scroll(gametype_edit.modern_first, gametype_edit.modern_selected, count);
	memset(&view, 0, sizeof(view));
	view.gametype = view.editor = TRUE;
	view.count = (short)MIN(count - gametype_edit.modern_first, menu_map_selection_rows());
	view.selected = (short)(gametype_edit.modern_selected - gametype_edit.modern_first);
	for (i = 0; i < view.count; i++)
	{
		struct widget_instance *item = rows[gametype_edit.modern_first + i];
		struct widget_instance *spinner = item->child;

		while (spinner && spinner->type != 2 /* spinner */)
			spinner = spinner->next;
		view.controls[i] = spinner ? spinner : item;
		view.names[i] = ui_widget_port_editor_text(spinner ? item->child : item, NONE);
		if (spinner)
			view.values[i] = ui_widget_port_editor_text(spinner, NONE);
		view.pictures[i] = rules ? sibling_index(item) : gametype_picture_frame(variant->game_engine_index);
	}
	if (view.names[view.selected])
		text_append(view.title, NUMBEROF(view.title), view.names[view.selected]);
	length = (short)ustrlen(view.title);
	if (length && view.title[length - 1] == L':')
		view.title[length - 1] = 0;
	help = list->parameters.list.extended_description;
	if (hub || rules)
	{
		short index = (gametype_edit.modern_selected >= 0 && gametype_edit.modern_selected < NUMBEROF(rows) && rows[gametype_edit.modern_selected]) ?
			sibling_index(rows[gametype_edit.modern_selected]) : gametype_edit.modern_selected;
		wchar_t name[NUMBEROF(variant->human_readable_game_description) + 1];
		struct widget_instance *label = named(list->parent, hub ? "gametype_label" : "rules_label", 0);

		visible_set(label, FALSE);
		if (hub && index == PLAYLIST_EDIT_OPENCE_ROW)
			index = PLAYLIST_EDIT_OPENCE_WORDS;
		text_append(view.description, NUMBEROF(view.description), ui_widget_port_editor_text(help ? help->child : NULL, index));
		text_append(view.description, NUMBEROF(view.description), L" ");
		if (hub)
		{
			ustrncpy(name, variant->human_readable_game_description, NUMBEROF(name) - 1);
			name[NUMBEROF(name) - 1] = 0;
			text_append(view.description, NUMBEROF(view.description), name);
		}
		else if (label)
		{
			gametype_engine_name(label);
			text_append(view.description, NUMBEROF(view.description), ui_widget_port_editor_text(label, NONE));
		}
	}
	else
	{
		text_append(view.description, NUMBEROF(view.description), ui_widget_port_editor_text(help, NONE));
	}
	menu_map_selection_draw(&view, offset);
	return row;
}

/* "mp profile init game engine": the gametype's type focused */
static boolean gametype_engine_init(struct widget_instance *list)
{
	struct game_variant *variant = edit_variant();
	short index;
	short y = 100;

	if (!variant)
		return campaign_fail();

	if (multiplayer.firefight_mode && variant->game_engine_index != game_engine_firefight)
	{
		csmemset(&variant->game_engine_variant, 0, sizeof(variant->game_engine_variant));
		variant->game_engine_index = game_engine_firefight;
		variant->universal_variant.teams = TRUE;
		variant->game_engine_variant.firefight.starting_lives = 7;
		variant->game_engine_variant.firefight.bonus_lives_per_round = 1;
		variant->game_engine_variant.firefight.bonus_lives_per_set = 3;
		variant->game_engine_variant.firefight.max_lives_cap = 20;
		variant->game_engine_variant.firefight.difficulty = 2;
		variant->game_engine_variant.firefight.ordnance_drops = 2;
		variant->game_engine_variant.firefight.bonus_round_enabled = 1;
		variant->game_engine_variant.firefight.progression_skulls = 1;
		variant->game_engine_variant.firefight.vehicle_drops_enabled = 1;
		if (edit_options())
			firefight_variant_options_default(edit_options());
	}
	else if (!multiplayer.firefight_mode && variant->game_engine_index == game_engine_firefight)
	{
		csmemset(&variant->game_engine_variant, 0, sizeof(variant->game_engine_variant));
		variant->game_engine_index = game_engine_slayer;
	}

	for (index = 0; index < NUMBEROF(engine_items); index++)
	{
		struct widget_instance *row = named(list, engine_items[index], 0);
		boolean is_ff = (engine_of_item[index] == game_engine_firefight);
		boolean show = (multiplayer.gamemode == _gamemode_firefight || multiplayer.firefight_mode) ? is_ff :
			(multiplayer.gamemode == _gamemode_standard) ? !is_ff : FALSE;

		if (row)
		{
			visible_set(row, show);
			if (show)
			{
				row->vertical_offset = y;
				y += 30;
			}
		}
		if (show && engine_of_item[index] == variant->game_engine_index)
			focus_row(list, index);
	}
	return TRUE;
}

/* "mp profile set game engine" (a type's A): another type clears the type's
own rules (as the Xbox's) */
static boolean gametype_engine_set(struct widget_instance *item)
{
	struct game_variant *variant = edit_variant();
	short index;

	if (!variant)
		return campaign_fail();
	for (index = 0; index < NUMBEROF(engine_items); index++)
	{
		if (!strcmp(item->name, engine_items[index]))
		{
			if (variant->game_engine_index != engine_of_item[index])
			{
				csmemset(&variant->game_engine_variant, 0, sizeof(variant->game_engine_variant));
				if (engine_of_item[index] == game_engine_firefight)
				{
					variant->universal_variant.teams = TRUE;
					variant->game_engine_variant.firefight.starting_lives = 7;
					variant->game_engine_variant.firefight.bonus_lives_per_round = 1;
					variant->game_engine_variant.firefight.bonus_lives_per_set = 3;
					variant->game_engine_variant.firefight.max_lives_cap = 20;
					variant->game_engine_variant.firefight.difficulty = 2;
					variant->game_engine_variant.firefight.ordnance_drops = 2;
					variant->game_engine_variant.firefight.bonus_round_enabled = 1;
					variant->game_engine_variant.firefight.progression_skulls = 1;
					variant->game_engine_variant.firefight.vehicle_drops_enabled = 1;
					if (edit_options())
						firefight_variant_options_default(edit_options());
				}
			}
			variant->game_engine_index = engine_of_item[index];
			return TRUE;
		}
	}
	return campaign_fail();
}

/* ---------- the renderer, under the version number */

/* the renderer the game draws with, and the driver it was given if it is not the system's own, as a line for the main menu
(a second, the driver's, after a '\r'); each renderer says (d3d8_gl.c, port/android/guest/d3d8_vk.c). A renderer that does
not leaves the line empty. */
__attribute__((weak)) char const *d3d8_renderer_description(void)
{
	return NULL;
}

extern const int halo_build_number;
extern char const *forge_version_string(void);

unsigned short const *pc_menu_build_number_replace(void)
{
	static wchar_t build_text[160];
	char ascii[160];
	char rend_line[64];
	char const *flavor;
	char const *faber_ver;
	char const *renderer;
	char *cr;

#ifdef HALO_RELEASE
	flavor = "release";
#else
	flavor = "debug";
#endif
	faber_ver = forge_version_string();
	renderer = d3d8_renderer_description();
	if (!renderer || !renderer[0])
		renderer = "Unknown";
	snprintf(rend_line, sizeof(rend_line), "%s", renderer);
	cr = strpbrk(rend_line, "\r\n");
	if (cr)
		*cr = 0;

	if (faber_ver && faber_ver[0])
	{
		if (halo_build_number > 0)
			snprintf(ascii, sizeof(ascii),
				"OpenCE : Faber v%s\rBuild %d (%s)\rRenderer: %s",
				faber_ver, halo_build_number, flavor, rend_line);
		else
			snprintf(ascii, sizeof(ascii),
				"OpenCE : Faber v%s\r01.01.14.2342 (%s)\rRenderer: %s",
				faber_ver, flavor, rend_line);
	}
	else
	{
		if (halo_build_number > 0)
			snprintf(ascii, sizeof(ascii),
				"OpenCE\rBuild %d (%s)\rRenderer: %s",
				halo_build_number, flavor, rend_line);
		else
			snprintf(ascii, sizeof(ascii),
				"OpenCE\r01.01.14.2342 (%s)\rRenderer: %s",
				flavor, rend_line);
	}
	ascii[sizeof(ascii) - 1] = 0;
	ascii_to_wide(ascii, build_text, sizeof(build_text));
	return build_text;
}

static void renderer_text_update(struct widget_instance *text_box)
{
	char const *description = d3d8_renderer_description();
	wchar_t text[ROW_TEXT_LENGTH];

	if (!description || !ascii_to_wide(description, text, sizeof(text)))
		return;
	text_set(text_box, text);
}

/* port: a map's own lists mark no row with the menus' arrows */
static void hide_row_arrows(struct widget_instance *list)
{
	struct widget_instance *child;

	for (child = list->child; child; child = child->next)
		visible_set(named(child, "list_item_arrows", 0), FALSE);
}

#include "custom_edition_menu_gamepad.inl"

/* Launchpad & SPV3 installer UI removed from standalone FaberCE (lives in FaberOnline/FaberCore).
   Kept minimal event stubs below so menu_tags action names remain resolved cleanly. */
char const *platform_data_root(void);

static void launchpad_ui_update(struct widget_instance *list)
{
	(void)list;
}

static boolean lp_setup_open(void) { return TRUE; }
static boolean lp_setup_pick_xiso(void) { return TRUE; }
static boolean lp_setup_pick_spv3_zip(void) { return TRUE; }
static boolean lp_setup_pick_spv3_folder(void) { return TRUE; }
static boolean lp_setup_start(void) { return TRUE; }
static boolean lp_setup_delete_spv3(void) { return TRUE; }
static boolean lp_setup_delete_xbox(void) { return TRUE; }
static boolean lp_setup_back(struct widget_instance *widget, boolean *widget_deleted)
{
	ui_widget_port_go_back(widget);
	*widget_deleted = TRUE;
	return TRUE;
}
static void lp_setup_update(struct widget_instance *screen) { (void)screen; }
static void lp_setup_text(struct widget_instance *widget) { (void)widget; }

static void ui_layouts_load(struct widget_instance *screen)
{
	static struct
	{
		char const *spinner_name;
		int slot;
	} const slot_spinners[] =
	{
		{ "server_browser_spinner", UI_THEME_LAYOUT_SERVER_BROWSER },
		{ "lobby_spinner", UI_THEME_LAYOUT_LOBBY },
		{ "map_vote_spinner", UI_THEME_LAYOUT_MAP_VOTE },
		{ "map_selection_spinner", UI_THEME_LAYOUT_MAP_SELECTION },
		{ "video_settings_spinner", UI_THEME_LAYOUT_VIDEO_SETTINGS }
	};
	struct widget_instance *sp;
	short i;

	if (!screen)
		return;
	for (i = 0; i < (short)NUMBEROF(slot_spinners); i++)
	{
		sp = named(screen, slot_spinners[i].spinner_name, 0);
		if (sp)
			sp->parameters.list.selected_index = (short)PIN(ui_theme_menu_layout_get_override(slot_spinners[i].slot), 0, 2);
	}
	sp = named(screen, "map_strip_spinner", 0);
	if (sp)
		sp->parameters.list.selected_index = (short)PIN(ui_theme_map_strip_get_override(), 0, 2);
	sp = named(screen, "map_thumb_spinner", 0);
	if (sp)
		sp->parameters.list.selected_index = (short)PIN(ui_theme_map_thumb_get_override(), 0, 2);
}

static boolean ui_layouts_save(struct widget_instance *screen)
{
	static struct
	{
		char const *spinner_name;
		int slot;
	} const slot_spinners[] =
	{
		{ "server_browser_spinner", UI_THEME_LAYOUT_SERVER_BROWSER },
		{ "lobby_spinner", UI_THEME_LAYOUT_LOBBY },
		{ "map_vote_spinner", UI_THEME_LAYOUT_MAP_VOTE },
		{ "map_selection_spinner", UI_THEME_LAYOUT_MAP_SELECTION },
		{ "video_settings_spinner", UI_THEME_LAYOUT_VIDEO_SETTINGS }
	};
	struct widget_instance *sp;
	short i;

	if (!screen)
		return FALSE;
	ui_theme_ensure_editable_active(NULL, 0);
	for (i = 0; i < (short)NUMBEROF(slot_spinners); i++)
	{
		sp = named(screen, slot_spinners[i].spinner_name, 0);
		if (sp)
			ui_theme_menu_layout_set_override(slot_spinners[i].slot, sp->parameters.list.selected_index);
	}
	sp = named(screen, "map_strip_spinner", 0);
	if (sp)
		ui_theme_map_strip_set_override(sp->parameters.list.selected_index);
	sp = named(screen, "map_thumb_spinner", 0);
	if (sp)
		ui_theme_map_thumb_set_override(sp->parameters.list.selected_index);
	ui_theme_menu_layouts_save_toml();
	ui_play_audio_feedback_sound(SOUND_FORWARD);
	return TRUE;
}

/* ---------- public code */

boolean pc_menu_event_function_invoke(
	struct widget_instance *widget,
	struct event_record *event,
	long function_index,
	boolean *widget_deleted)
{
	short controller = event_controller(widget, event);

	switch (function_index)
	{
	case _pc_menu_function_quit_game:
		platform_request_quit();
		return TRUE;
	case _pc_menu_function_setting_load:
		return setting_load(widget);
	case _pc_menu_function_setting_save:
		return setting_save(widget);
	}
	{
		char const *name = pc_menu_function_name(function_index);

		if (!name)
			return FALSE;
		if (!strncmp(name, "port controller ", 16))
			return pad_editor_event(widget, name);
		if (!strcmp(name, "main menu quit game"))
		{
			platform_request_quit();
		}
		else if (!strcmp(name, "profile set edit begin"))
		{
			return profile_edit_begin(widget, event, widget_deleted);
		}
		else if (!strcmp(name, "new campaign decision"))
		{
			return new_profile_decision(widget, event, widget_deleted);
		}
		/* (the press posted is the controller's that chose the button: a
		split screen player's LEAVE is theirs) */
		else if (!strcmp(name, "mouse emit accept event"))
		{
			event_manager_post_button(controller, BUTTON_A);
		}
		else if (!strcmp(name, "mouse emit back event"))
		{
			event_manager_post_button(controller, BUTTON_B);
		}
		else if (!strcmp(name, "mouse emit x event"))
		{
			event_manager_post_button(controller, BUTTON_X);
		}
		else if (!strcmp(name, "emit custom activation event"))
		{
			struct widget_instance *top = widget;
			boolean deleted;

			while (top->parent)
				top = top->parent;
			ui_widget_port_dispatch_event(top, EVENT_CUSTOM_ACTIVATION, event_controller(widget, event), &deleted);
			if (deleted)
				*widget_deleted = TRUE;
		}
		else if (!strcmp(name, "mp type set mode"))
		{
			lan_mode = strstr(widget->name, "_lan_") != NULL;
			multiplayer_mode_set(widget);
			/* (Create's: the map list only for a game made, "join controller
			to mp game" before; it fails with the game's port in use, by
			another copy of the game) */
			if ((multiplayer.mode == _multiplayer_mode_host_internet ||
				multiplayer.mode == _multiplayer_mode_host_lan ||
				multiplayer.mode == _multiplayer_mode_host_local) && !global_network_game_server_get())
			{
				platform_log("menus: the game could not be made (is its port in use?)");
				return campaign_fail();
			}
		}
		else if (!strcmp(name, "gamespy screen init"))
		{
			return browser_initialize(widget, event, widget_deleted);
		}
		else if (!strcmp(name, "gamespy select item") || !strcmp(name, "gamespy select button"))
		{
			return browser_select(widget, event, controller, widget_deleted);
		}
		else if (!strcmp(name, "gamespy back handler") && text_field_editing(NULL))
		{
			text_field_end(FALSE);
		}
		/* (the server browser's panels: B, or their own buttons, close them
		over the list) */
		else if ((!strcmp(name, "gamespy back handler") || !strcmp(name, "gamespy dismiss error") ||
			!strcmp(name, "gamespy dismiss filters")) && browser_panel_close(widget))
		{
			ui_play_audio_feedback_sound(SOUND_BACK);
		}
		else if (!strcmp(name, "gamespy select header"))
		{
			return lobby_browser_sort_choose(widget);
		}
		else if (!strcmp(name, "port browser favourite"))
		{
			browser_favourite(widget);
			return TRUE;
		}
		else if (!strcmp(name, "port browser page"))
		{
			return browser_page(widget, event);
		}
		else if (!strncmp(name, "port browser ", 13))
		{
			return browser_shortcut(widget, name);
		}
		else if (!strcmp(name, "gamespy update filter settings"))
		{
			filters_show(screen_of(widget), FALSE, TRUE);
			ui_play_audio_feedback_sound(SOUND_FORWARD);
		}
		else if (!strcmp(name, "port setup edit"))
		{
			return gametype_setup_edit();
		}
		/* (co-op's options' screens: their settings shown, and OK's) */
		else if (!strcmp(name, "port setup options init"))
		{
			setting_options_each(widget, FALSE);
		}
		else if (!strcmp(name, "port setup options save"))
		{
			struct widget_instance *list = gametype_options_list(widget);

			if (list)
				setting_options_each(list, TRUE);
			if (campaign_bots_screen_active && list && named(list, "bots_count_spinner", 0))
			{
				campaign_bots_screen_active = FALSE;
				campaign_start(campaign_pending.map_name, campaign_pending.difficulty, campaign_pending.controller, FALSE);
				return TRUE;
			}
			ui_play_audio_feedback_sound(SOUND_FORWARD);
			ui_widget_port_go_back(widget);
			*widget_deleted = TRUE;
			return TRUE;
		}
		else if (!strcmp(name, "mp profile save changes"))
		{
			gametype_shown_forget();
			return ui_widget_port_gametype_save(widget, widget_deleted);
		}
		else if (!strcmp(name, "mp profile begin editing"))
		{
			return gametype_edit_begin(widget);
		}
		else if (!strcmp(name, "request del playlist profile"))
		{
			return gametype_delete_request(widget);
		}
		else if (!strcmp(name, "final del playlist profile"))
		{
			return gametype_delete_final();
		}
		else if (!strcmp(name, "mp profile init game engine"))
		{
			return gametype_engine_init(widget);
		}
		else if (!strcmp(name, "mp profile set game engine"))
		{
			return gametype_engine_set(widget);
		}
		else if (!strncmp(name, "mp profile init ", 16) || !strcmp(name, "mp prof init teamplay options") ||
			!strcmp(name, "mp prof init vehicle options"))
		{
			return gametype_options_init(widget);
		}
		else if ((!strncmp(name, "mp profile set ", 15) && strcmp(name, "mp profile set for game")) ||
			!strcmp(name, "mp prof save teamplay options") || !strcmp(name, "mp prof save vehicle options"))
		{
			return gametype_options_save(widget);
		}
		else if (!strcmp(name, "port lobby preview join"))
		{
			return preview_join(widget, controller, widget_deleted);
		}
		else if (!strcmp(name, "gamespy screen dispose"))
		{
			lobby_browser_end();
		}
		else if (!strcmp(name, "port pause end game"))
		{
			return pause_end_game();
		}
		else if (!strcmp(name, "port coop friendly fire"))
		{
			return coop_friendly_fire_change();
		}
		else if (!strcmp(name, "port team red"))
		{
			return pc_menu_team_set(widget, event, 0);
		}
		else if (!strcmp(name, "port team blue"))
		{
			return pc_menu_team_set(widget, event, 1);
		}
		else if (!strcmp(name, "player profile save changes"))
		{
			return profile_save_changes(widget, widget_deleted);
		}
		else if (!strcmp(name, "port profile settings save"))
		{
			return profile_settings_save(widget);
		}
		else if (!strcmp(name, "direct ip connect go"))
		{
#ifndef HALO_WEB
			if (multiplayer.mode == _multiplayer_mode_lan && screen_is_modern(screen_of(widget)))
			{
				lan_direct.controller = controller;
				return ui_widget_port_open(widget, LAN_DIRECT_NAME, widget_deleted);
			}
#endif
			return direct_link_from_clipboard();
		}
		else if (!strcmp(name, "port lan direct init"))
		{
			lan_direct.text[0] = 0;
			lan_direct.status = L"Enter the host's IPv4 address.";
			lan_direct_edit(widget);
			return TRUE;
		}
		else if (!strcmp(name, "port lan direct submit"))
		{
			return lan_direct_submit(screen_of(widget));
		}
		else if (!strcmp(name, "port lan direct dispose"))
		{
			lan_direct_dispose(widget);
			return TRUE;
		}
		else if (!strcmp(name, "join controller to mp game"))
		{
			return multiplayer_host(widget, event, controller, widget_deleted);
		}
		else if (!strcmp(name, "port spv3 coop mp"))
		{
			return spv3_coop_mp_open(widget, event, controller, widget_deleted);
		}
		else if (!strcmp(name, "mp level list initialize"))
		{
			return map_list_initialize(widget);
		}
		else if (!strcmp(name, "mp level select"))
		{
			return map_list_choose(widget, widget_deleted);
		}
		else if (!strcmp(name, "port map list back"))
		{
			return map_list_back(widget, widget_deleted);
		}
		else if (!strcmp(name, "port mcc host folder back"))
		{
			return mcc_host_back(widget, widget_deleted);
		}
		else if (!strcmp(name, "mp profiles list initialize"))
		{
			if (!strcmp(widget->name, "playlist_select_list"))
				return gametype_edit_list_initialize(widget);
			return gametype_list_initialize(widget);
		}
		else if (!strcmp(name, "mp profile set for game"))
		{
			return gametype_choose(widget);
		}
		else if (!strcmp(name, "server settings init"))
		{
			return server_settings_initialize(widget);
		}
		else if (!strcmp(name, "ss edit server name"))
		{
			return server_name_edit(widget);
		}
		else if (!strcmp(name, "ss edit server password"))
		{
			return server_password_edit(widget);
		}
		else if (!strcmp(name, "port password init"))
		{
			return password_screen_initialize(widget);
		}
		else if (!strcmp(name, "port password edit"))
		{
			return password_screen_edit(widget, widget_deleted);
		}
		else if (!strcmp(name, "port password join"))
		{
			return password_screen_join(widget, widget_deleted);
		}
		else if (!strcmp(name, "port password back"))
		{
			return password_screen_back(widget, widget_deleted);
		}
		else if (!strcmp(name, "ss copy invite"))
		{
			return invite_copy(widget, widget_deleted);
		}
		else if (!strcmp(name, "ss invite qr back"))
		{
			return invite_qr_back(widget, widget_deleted);
		}
		else if (!strcmp(name, "ss start game"))
		{
			if (!server_start())
				return FALSE;
			if (ui_widget_port_previous_screen(widget, tag_loaded('DeLa', LOBBY_NAME)) ||
				ui_widget_port_previous_screen(widget, tag_loaded('DeLa', "pc\\main_menu\\multiplayer_type_select\\lobby\\modern\\lobby_screen")))
			{
				ui_widget_port_go_back(widget);
				*widget_deleted = TRUE;
			}
			return TRUE;
		}
		else if (!strcmp(name, "single prev cl item activated"))
		{
			item_activated(widget, event_controller(widget, event), widget_deleted);
		}
		else if (!strcmp(name, "port settings save"))
		{
			char prev_ui_map[128];
			char cur_ui_map[128];
			char prev_ui_style[32];
			char cur_ui_style[32];
			char prev_ui_theme[64];
			char cur_ui_theme[64];
			int prev_hud_force;
			int cur_hud_force;
			struct widget_instance *screen = screen_of(widget);
			boolean is_ui_screen = (named(screen, "ui_map_spinner", 0) != NULL);

			ui_maps_normalize_id(config_string("display.ui_map"), prev_ui_map, (long)sizeof(prev_ui_map));
			snprintf(prev_ui_style, sizeof(prev_ui_style), "%s",
				config_string("display.ui_style") ? config_string("display.ui_style") : "");
			snprintf(prev_ui_theme, sizeof(prev_ui_theme), "%s",
				config_string("display.ui_theme") ? config_string("display.ui_theme") : "default");
			prev_hud_force = config_boolean("display.ui_theme_hud_force");
			settings_each(screen, setting_changed_save);
			platform_display_apply();
			mendicant_settings_changed();
			recast_halo_settings_changed();
			ui_maps_normalize_id(config_string("display.ui_map"), cur_ui_map, (long)sizeof(cur_ui_map));
			snprintf(cur_ui_style, sizeof(cur_ui_style), "%s",
				config_string("display.ui_style") ? config_string("display.ui_style") : "");
			snprintf(cur_ui_theme, sizeof(cur_ui_theme), "%s",
				config_string("display.ui_theme") ? config_string("display.ui_theme") : "default");
			cur_hud_force = config_boolean("display.ui_theme_hud_force");
			if (_stricmp(prev_ui_theme, cur_ui_theme) || prev_hud_force != cur_hud_force)
				ui_theme_request_reload();
			if (_stricmp(prev_ui_map, cur_ui_map) ||
				_stricmp(prev_ui_style, cur_ui_style) ||
				(is_ui_screen && cur_ui_map[0] && !ui_maps_active_is_custom()))
			{
				ui_maps_request_reload();
			}
		}
		else if (!strcmp(name, "port ui theme export"))
		{
			char status[256];
			struct widget_instance *screen = screen_of(widget);
			struct widget_instance *help = named(screen, "help", 0);

			ui_theme_export_starter("my_custom_theme", status, sizeof(status));
			if (help)
			{
				wchar_t wide[256];
				long i;

				for (i = 0; i + 1 < (long)NUMBEROF(wide) && status[i]; i++)
					wide[i] = (wchar_t)(unsigned char)status[i];
				wide[i] = 0;
				text_set_length(help, wide, (short)NUMBEROF(wide));
			}
			return TRUE;
		}
		else if (!strcmp(name, "port ui theme reload"))
		{
			ui_theme_request_reload();
			return TRUE;
		}
		else if (!strcmp(name, "port ui edit start"))
		{
			if (ui_live_editor_blocked_by_modern_layout())
			{
				struct widget_instance *screen = screen_of(widget);
				struct widget_instance *help = named(screen, "help", 0);

				ui_live_editor_toggle();
				if (help)
				{
					static wchar_t const msg[] =
						L"Live UI Edit Mode [F7] is only available in CLASSIC UI layout. Switch UI LAYOUT to CLASSIC to edit menus.";
					text_set_length(help, msg, (short)NUMBEROF(msg));
				}
				return TRUE;
			}
			ui_live_editor_toggle();
			return TRUE;
		}
		else if (!strcmp(name, "port ui layout load"))
		{
			ui_layouts_load(screen_of(widget));
			return TRUE;
		}
		else if (!strcmp(name, "port ui layout save"))
		{
			return ui_layouts_save(screen_of(widget));
		}
		else if (!strcmp(name, "port credits open"))
		{
			faber_credits_open();
			return TRUE;
		}
		else if (!strcmp(name, "port ui theme new"))
		{
			char new_id[UI_THEME_ID_MAX];
			char status[256];
			struct widget_instance *screen = screen_of(widget);
			struct widget_instance *help = named(screen, "help", 0);

			ui_theme_create_new("custom_theme", new_id, sizeof(new_id), status, sizeof(status));
			if (help)
			{
				wchar_t wide[256];
				long i;

				for (i = 0; i + 1 < (long)NUMBEROF(wide) && status[i]; i++)
					wide[i] = (wchar_t)(unsigned char)status[i];
				wide[i] = 0;
				text_set_length(help, wide, (short)NUMBEROF(wide));
			}
			return TRUE;
		}
		else if (!strcmp(name, "port ui theme sync"))
		{
			char status[256];
			struct widget_instance *screen = screen_of(widget);
			struct widget_instance *help = named(screen, "help", 0);

			ui_theme_sync_repair_active(status, sizeof(status));
			if (help)
			{
				wchar_t wide[256];
				long i;

				for (i = 0; i + 1 < (long)NUMBEROF(wide) && status[i]; i++)
					wide[i] = (wchar_t)(unsigned char)status[i];
				wide[i] = 0;
				text_set_length(help, wide, (short)NUMBEROF(wide));
			}
			return TRUE;
		}
		else if (!strcmp(name, "port ui theme reset"))
		{
			char status[256];
			struct widget_instance *screen = screen_of(widget);
			struct widget_instance *help = named(screen, "help", 0);

			ui_theme_reset_to_default(status, sizeof(status));
			if (help)
			{
				wchar_t wide[256];
				long i;

				for (i = 0; i + 1 < (long)NUMBEROF(wide) && status[i]; i++)
					wide[i] = (wchar_t)(unsigned char)status[i];
				wide[i] = 0;
				text_set_length(help, wide, (short)NUMBEROF(wide));
			}
			return TRUE;
		}
		else if (!strcmp(name, "port settings defaults"))
		{
			settings_each(screen_of(widget), setting_default_show);
		}
		else if (!strcmp(name, "port settings keep"))
		{
			settings_each(screen_of(widget), setting_keep);
		}
        else if (!strcmp(name,"port mcc share closed"))
            mcc_share_game_prompt_closed();
        else if (!strcmp(name,"port steam init") || !strcmp(name,"port steam close"))
            return steam_screen_reset(!strcmp(name,"port steam init"));
        else if (!strcmp(name,"port steam choose"))
            return steam_choose(widget);
        else if (!strcmp(name,"port steam back"))
            return steam_back(widget, widget_deleted);
        else if (!strcmp(name,"port mcc downloads open")) mcc_share_menu_open();
        else if (!strcmp(name,"port mcc downloads previous")) mcc_share_menu_step(-1);
        else if (!strcmp(name,"port mcc downloads next")) mcc_share_menu_step(1);
        else if (!strcmp(name,"port mcc downloads remove")) mcc_share_menu_remove();
        else if (!strcmp(name,"port mcc share download") || !strcmp(name,"port mcc share workshop") ||
            !strcmp(name,"port mcc share cancel") || !strcmp(name,"port mcc share browser")) {
            int action=!strcmp(name,"port mcc share download") ? 0 : !strcmp(name,"port mcc share workshop") ? 1 : !strcmp(name,"port mcc share browser") ? 3 : 2;
            *widget_deleted=TRUE;
            mcc_share_game_prompt_action(action);
            return TRUE;
        }
		else if (!strcmp(name, "port mods init") || !strcmp(name, "port mods close"))
		{
			return mods_screen_reset();
		}
		else if (!strcmp(name, "port mods toggle"))
		{
			return mods_toggle(widget);
		}
		else if (!strcmp(name, "port mods accept"))
		{
			return mods_accept(widget, widget_deleted);
		}
		else if (!strcmp(name, "port mods move up") || !strcmp(name, "port mods move down"))
		{
			return mods_move(widget, (short)(!strcmp(name, "port mods move up") ? -1 : 1));
		}
		else if (!strcmp(name, "port mods save"))
		{
			return mods_save();
		}
		else if (!strcmp(name, "controls screen init") || !strcmp(name, "controls screen defaults"))
		{
			return controls_load(!strcmp(name, "controls screen defaults"));
		}
		else if (!strcmp(name, "controls screen change set"))
		{
			return controls_save();
		}
		else if (!strcmp(name, "controls begin binding"))
		{
			return control_capture_begin(widget);
		}
		else if (!strcmp(name, "controls back handler"))
		{
			return controls_back(widget, widget_deleted);
		}
		else if (!strcmp(name, "player profile list initialize"))
		{
			return profile_list_initialize(widget);
		}
		else if (!strcmp(name, "profile manager select"))
		{
			return profile_choose(widget, controller);
		}
		else if (!strcmp(name, "port lobby open"))
		{
			csmemset(&multiplayer.lobby_pages, 0, sizeof(multiplayer.lobby_pages));
			return lobby_join_reset();
		}
		else if (!strcmp(name, "port lobby column"))
		{
			return lobby_column(widget);
		}
		else if (!strcmp(name, "port lobby page"))
		{
			return lobby_page(widget);
		}
		else if (!strcmp(name, "port lobby setup"))
		{
			struct network_game *game = lobby_game();

			if (!game || !global_network_game_server_get() || controller > 0)
				return FALSE;
			ustrncpy(multiplayer.game_name, game->name, NUMBEROF(multiplayer.game_name) - 1);
			multiplayer.game_name[NUMBEROF(multiplayer.game_name) - 1] = 0;
			gametype_setup_end();
			return ui_widget_port_open(widget, SERVER_SETUP_NAME, widget_deleted);
		}
		else if (!strcmp(name, "port map vote open"))
		{
			struct widget_instance *team = named(widget, "lobby_button_team", 0);

			if (map_vote_open())
				return TRUE;
			if (screen_is_modern(screen_of(widget)) && team && team->visible)
				ui_widget_port_dispatch_event(team, BUTTON_A, controller, widget_deleted);
			return FALSE;
		}
		else if (!strcmp(name, "port map vote choose"))
		{
			return map_vote_choose(widget);
		}
		else if (!strcmp(name, "port map vote move"))
		{
			return map_vote_move(widget, event);
		}
		else if (!strcmp(name, "port lobby add player"))
		{
			struct widget_instance *screen = screen_of(widget);

			if (screen && screen->name && !strcmp(screen->name, "preview_screen") &&
				screen_is_modern(screen) &&
				!preview_has_room(preview_game(), lobby_local_player_count() + 1))
			{
				return campaign_fail();
			}
			return lobby_add_player(controller);
		}
		else if (!strcmp(name, "port join4 open"))
		{
			return join4_open(widget);
		}
		else if (!strcmp(name, "port join4 playing") || !strcmp(name, "port join4 opener"))
		{
			/* (join4_open sends their events only to the quarters to set) */
			return TRUE;
		}
		else if (!strcmp(name, "port join4 select"))
		{
			return join4_select(widget, event, widget_deleted);
		}
		else if (!strcmp(name, "port join4 join"))
		{
			return join4_join(controller_of(widget));
		}
		else if (!strcmp(name, "port join4 choosing"))
		{
			/* (the spinner on a profile no other player has) */
			extern long ui_widget_port_spinner_first_available(struct widget_instance *widget,
				boolean (*usable)(short controller, long profile));
			long profile = ui_widget_port_spinner_first_available(widget, join4_profile_free);

			if (controller_of(widget) < MAXIMUM_LOCAL_PLAYERS)
				join4.starting[controller_of(widget)] = profile;
			return join4_set(controller_of(widget), _join4_choosing);
		}
		else if (!strcmp(name, "port join4 unready"))
		{
			return join4_set(controller_of(widget), _join4_choosing);
		}
		else if (!strcmp(name, "port join4 leave"))
		{
			return join4_set(controller_of(widget), _join4_away);
		}
		else if (!strcmp(name, "port join4 ready"))
		{
			return join4_set(controller_of(widget), _join4_selected);
		}
		else if (!strcmp(name, "port join4 back"))
		{
			return join4_back(event_controller(widget, event));
		}
		else if (!strcmp(name, "port join4 done"))
		{
			return join4_done(controller_of(widget));
		}
		else if (!strcmp(name, "port lobby join"))
		{
			return lobby_join_start(widget, controller, widget_deleted);
		}
		else if (!strcmp(name, "port lobby leave"))
		{
			return lobby_leave(widget, event, controller, widget_deleted);
		}
		else if (!strcmp(name, "port lobby player list initialize"))
		{
			return lobby_player_list_initialize(widget);
		}
		else if (!strcmp(name, "port lobby player choose"))
		{
			return lobby_player_choose();
		}
		else if (!strcmp(name, "port lobby preview add"))
		{
			return preview_add(widget, controller, widget_deleted);
		}
		else if (!strcmp(name, "port lobby preview leave"))
		{
			return preview_leave(controller);
		}
		else if (!strcmp(name, "port coop begin"))
		{
			return coop_begin(controller);
		}
		else if (!strcmp(name, "port coop player 2 list initialize"))
		{
			return coop_player2_list_initialize(widget);
		}
		else if (!strcmp(name, "port coop player 2"))
		{
			return coop_player2_choose(controller);
		}
		else if (!strcmp(name, "request del player profile"))
		{
			return profile_delete_request();
		}
		else if (!strcmp(name, "final del player profile"))
		{
			return profile_delete();
		}
		else if (!strcmp(name, "color picker menu initialize"))
		{
			return color_list_initialize(widget);
		}
		else if (!strcmp(name, "color picker select color"))
		{
			return color_choose();
		}
		else if (!strcmp(name, "controls binding slot"))
		{
			controls_screen.slot = (short)!controls_screen.slot;
		}
		else if (!strcmp(name, "campaign menu init"))
		{
			return campaign_menu_initialize(controller);
		}
		else if (!strcmp(name, "campaign menu continue"))
		{
			return campaign_continue(controller);
		}
		else if (!strcmp(name, "initialize sp level list solo"))
		{
			return level_list_initialize(widget, controller);
		}
		else if (!strcmp(name, "solo level set map"))
		{
			if (map_kind_mcc(level_list.kind) && mcc_solo_folder_choose(widget))
				return FALSE;
			if (map_kind_yelo(level_list.kind) && yelo_solo_folder_choose(widget))
				return FALSE;
			return level_choose(widget, controller);
		}
		else if (!strcmp(name, "port mcc solo folder back"))
		{
			return mcc_solo_back(widget, widget_deleted);
		}
		else if (!strcmp(name, "difficulty item select"))
		{
			return difficulty_start_with_screens(widget, sibling_index(widget), controller, widget_deleted);
		}
		else if (!strcmp(name, "set difficulty"))
		{
			short difficulty = PIN(difficulty_shown(widget), 0, 3);
			boolean result = difficulty_start_with_screens(widget, difficulty, controller, widget_deleted);

			*widget_deleted = TRUE;
			return result;
		}
		else if (!strcmp(name, "ss skulls"))
		{
			return server_campaign_screen(widget, widget_deleted);
		}
		else if (!strcmp(name, "skull toggle"))
		{
			return skull_toggle(widget, widget_deleted);
		}
		else if (!strcmp(name, "skulls toggle all"))
		{
			struct skull_set unlocked = skulls_unlocked_set();
			struct skull_set on = skull_set_intersection(skulls_menu_set, unlocked);

			skulls_menu_set = skull_set_is_empty(&on) ? unlocked : skull_set_none();
			ui_play_audio_feedback_sound(skull_set_is_empty(&on) ? SOUND_FORWARD : SOUND_BACK);
		}
		else if (!strcmp(name, "skulls start"))
		{
			return skulls_start(widget, widget_deleted);
		}
		else if (!strcmp(name, "skulls reset progress"))
		{
			skulls_reset_progress(widget);
		}
		else if (!strcmp(name, "skulls unlock all"))
		{
			return skulls_unlock_choose(widget, FALSE, FALSE, TRUE, widget_deleted);
		}
		else if (!strcmp(name, "skulls unlock play"))
		{
			return skulls_question_open("pc\\main_menu\\difficulty_select\\skulls\\death_screen", TRUE,
				widget_deleted);
		}
		else if (!strcmp(name, "skulls unlock pickup"))
		{
			return skulls_unlock_choose(widget, TRUE, TRUE, TRUE, widget_deleted);
		}
		else if (!strcmp(name, "skulls death lose"))
		{
			return skulls_unlock_choose(widget, TRUE, FALSE, TRUE, widget_deleted);
		}
		else if (!strcmp(name, "skulls death keep"))
		{
			return skulls_unlock_choose(widget, TRUE, FALSE, FALSE, widget_deleted);
		}
		else if (!strcmp(name, "skulls death back"))
		{
			return skulls_question_open("pc\\main_menu\\difficulty_select\\skulls\\unlock_screen", FALSE,
				widget_deleted);
		}
		else if (!strcmp(name, "skulls up"))
		{
			return skulls_move(widget, 0, -1);
		}
		else if (!strcmp(name, "skulls down"))
		{
			return skulls_move(widget, 0, 1);
		}
		else if (!strcmp(name, "skulls left"))
		{
			return skulls_move(widget, -1, 0);
		}
		else if (!strcmp(name, "skulls right"))
		{
			return skulls_move(widget, 1, 0);
		}
		else if (!strcmp(name, "load game menu init"))
		{
			return saved_game_list_initialize(widget, controller);
		}
		else if (!strcmp(name, "load game menu activated"))
		{
			return saved_game_continue(controller);
		}
		else if (!strcmp(name, "load game menu delete request"))
		{
			return saved_game_delete_request();
		}
		else if (!strcmp(name, "load game menu delete finish"))
		{
			return saved_game_delete(controller);
		}
		else if (!strcmp(name, "gamemode menu init"))
		{
			return gamemode_menu_init(widget);
		}
		else if (!strcmp(name, "gamemode select standard"))
		{
			return gamemode_select_standard();
		}
		else if (!strcmp(name, "gamemode select ranked"))
		{
			return gamemode_select_ranked();
		}
		else if (!strcmp(name, "gamemode select firefight"))
		{
			return gamemode_select_firefight();
		}
		else if (!strcmp(name, "gamemode select forge"))
		{
			return gamemode_select_forge();
		}
		else if (!strcmp(name, "gamemode select theater"))
		{
			return gamemode_select_theater();
		}
		else if (!strcmp(name, "port theater init") || !strcmp(name, "theater screen init"))
		{
			return theater_refresh(widget);
		}
		else if (!strcmp(name, "port theater watch") || !strcmp(name, "theater select"))
		{
			return theater_watch(widget);
		}
		else if (!strcmp(name, "port theater record"))
		{
			return theater_record();
		}
		else if (!strcmp(name, "port theater delete"))
		{
			return theater_delete(widget);
		}
		else if (!strcmp(name, "port theater export"))
		{
			return theater_export();
		}
		else if (!strcmp(name, "service record init"))
		{
			return service_record_init(widget);
		}
		else if (!strcmp(name, "service record select tab"))
		{
			return service_record_select_tab(widget);
		}
		else if (!strcmp(name, "service record medals prev"))
		{
			return service_record_medals_prev(widget);
		}
		else if (!strcmp(name, "service record medals next"))
		{
			return service_record_medals_next(widget);
		}
		else if (!strcmp(name, "service record check leaderboards"))
		{
			return service_record_check_leaderboards(widget);
		}
		else if (!strcmp(name, "service record export json"))
		{
			return service_record_export_json(widget);
		}
		else if (!strcmp(name, "service record copy id"))
		{
			return service_record_copy_id(widget);
		}
		else if (!strcmp(name, "service record link account"))
		{
			return service_record_link_account(widget);
		}
		else if (!strcmp(name, "controls back handler") || !strcmp(name, "gamespy back handler") ||
			!strcmp(name, "gamespy dismiss error") || !strcmp(name, "gamespy dismiss filters"))
		{
			ui_widget_port_go_back(widget);
			*widget_deleted = TRUE;
		}
		else if (!strcmp(name, "port launchpad xbox") ||
			!strcmp(name, "port launchpad opence") ||
			!strcmp(name, "port launchpad spv3"))
		{
			ui_play_audio_feedback_sound(SOUND_FORWARD);
			launchpad_select_title(_launchpad_title_opence);
		}
		else if (!strcmp(name, "port return to launchpad"))
		{
			ui_play_audio_feedback_sound(SOUND_BACK);
			launchpad_return_to_screen();
		}
		else if (!strcmp(name, "port setup open"))
		{
			return lp_setup_open();
		}
		else if (!strcmp(name, "port setup pick xiso"))
		{
			return lp_setup_pick_xiso();
		}
		else if (!strcmp(name, "port setup pick spv3 zip"))
		{
			return lp_setup_pick_spv3_zip();
		}
		else if (!strcmp(name, "port setup pick spv3 folder"))
		{
			return lp_setup_pick_spv3_folder();
		}
		else if (!strcmp(name, "port setup start"))
		{
			return lp_setup_start();
		}
		else if (!strcmp(name, "port setup delete spv3"))
		{
			return lp_setup_delete_spv3();
		}
		else if (!strcmp(name, "port setup delete xbox"))
		{
			return lp_setup_delete_xbox();
		}
		else if (!strcmp(name, "port setup back"))
		{
			return lp_setup_back(widget, widget_deleted);
		}
		return TRUE;
	}
}

void pc_menu_game_data_function_invoke(
	struct widget_instance *widget,
	long function)
{
	char const *name = pc_menu_game_data_input_name(function);

	if (!name)
		return;
	/* (a text field whose screen has gone: let go of) */
	if (text_field.row && system_milliseconds() - text_field_shown_time > 500)
		text_field_end(FALSE);
	if (!strcmp(name, "solo map list update"))
		level_list_update(widget);
	else if (!strcmp(name, "mp map list update"))
		map_list_update(widget);
	else if (!strcmp(name, "gt select list update"))
		gametype_list_update(widget);
	else if (!strcmp(name, "server settings update"))
		server_settings_update(widget);
	else if (!strcmp(name, "port password update"))
		password_screen_update(widget);
	else if (!strcmp(name, "gamespy screen update"))
		browser_update(widget);
	else if (!strcmp(name, "gt edit list update"))
		gametype_edit_list_update(widget);
	else if (!strcmp(name, "get edit game settings name"))
		gametype_edit_name(widget);
	else if (!strcmp(name, "game settings lists text update"))
	{
		gametype_option_help(widget);
		filters_help(widget);
	}
	else if (!strcmp(name, "mp edit profile set rule text"))
		gametype_engine_name(widget);
	else if (!strcmp(name, "mp prof vehicles update"))
	{
		vehicles_update(widget);
		if (!gametype_edit.setup)
			gametype_option_help(widget);
	}
	else if (!strcmp(name, "port lobby preview update"))
		preview_update(widget);
	else if (!strcmp(name, "port lobby update"))
		lobby_update(widget);
	else if (!strcmp(name, "port map vote update"))
		map_vote_update(widget);
	else if (!strcmp(name, "port join4 update"))
		join4_update(widget);
	else if (!strcmp(name, "port settings help"))
	{
		menu_style_rows_show(widget);
		video_rows_show(widget);
		vk_driver_row_show(widget);
		hud_button_style_row_show(widget);
		master_servers_show(widget);
		discord_account_show(widget);
		hdr_calibration_row_show(widget);
		settings_help(widget);
	}
	else if (!strcmp(name, "port shadow rows"))
		shadow_rows_show(widget);
	else if (!strcmp(name, "port hdr calibration"))
		hdr_calibration_update(widget);
	else if (!strcmp(name, "controls update menu"))
		controls_update(widget);
	else if (!strcmp(name, "port controller update"))
		pad_editor_update(widget);
    else if (!strcmp(name,"port mcc share text")) {
        wchar_t text[512];
        mcc_share_game_prompt_text(text);
        text_set_length(widget,text,512);
    }
    else if (!strcmp(name,"port mcc downloads text")) {
        wchar_t text[512];
        mcc_share_menu_text(text);
        text_set_length(widget,text,512);
    }
    else if (!strcmp(name,"port steam update"))
        steam_update(widget);
    else if (!strcmp(name,"port mcc downloads update")) {
        struct widget_instance *remove=named(widget,"remove",0);
        if (remove) {
            remove->visible=mcc_share_menu_can_remove();
            text_set(remove,mcc_share_menu_confirming() ? L"CONFIRM REMOVAL" : L"REMOVE SELECTED");
        }
        if (!widget->focused_child || !widget->focused_child->visible ||
            widget->parameters.list.selected_index<1 || widget->parameters.list.selected_index>4 ||
            (widget->parameters.list.selected_index==3 && !mcc_share_menu_can_remove()))
            focus_row(widget,4);
    }
    else if (!strcmp(name,"port mcc share update")) {
        struct widget_instance *download=named(widget,"download",0);
        struct widget_instance *workshop=named(widget,"workshop",0);
        struct widget_instance *browser=named(widget,"browser",0);
        boolean steam=mcc_share_game_has_workshop();
#if defined(HALO_ANDROID) || defined(HALO_WEB)
        steam=FALSE;
#endif
        if (download) download->visible=mcc_share_game_can_download();
        if (workshop) workshop->visible=steam;
        if (browser) browser->visible=mcc_share_game_has_workshop();
        if (widget->parameters.list.selected_index<1 ||
            (widget->parameters.list.selected_index==1 && !mcc_share_game_can_download()) ||
            (widget->parameters.list.selected_index==2 && !steam) ||
            (widget->parameters.list.selected_index==3 && !mcc_share_game_has_workshop()))
            focus_row(widget,mcc_share_game_can_download() ? 1 : steam ? 2 : mcc_share_game_has_workshop() ? 3 : 4);
    }
	else if (!strcmp(name, "port mods update"))
		mods_update(widget);
	else if (!strcmp(name, "color picker update"))
		color_list_update(widget);
	else if (!strcmp(name, "3wide player profile list update"))
		profile_list_update(widget);
	else if (!strcmp(name, "load game list update"))
		saved_game_list_update(widget);
	else if (!strcmp(name, "port gamepad layout preview"))
		profile_gamepad_layout(widget);
	else if (!strcmp(name, "skulls screen update"))
		skulls_screen_update(widget);
	else if (!strcmp(name, "gameplay screen update"))
		gameplay_screen_update(widget);
	else if (!strcmp(name, "port gamepad layout overlay"))
		gamepad_layout_overlay(widget);
	else if (!strcmp(name, "port renderer textbox"))
		renderer_text_update(widget);
	else if (!strcmp(name, "port coop friendly fire text"))
		coop_friendly_fire_text(widget);
	else if (!strcmp(name, "port playlist edit desc"))
		playlist_edit_description(widget);
	else if (!strcmp(name, "gamemode menu update"))
		gamemode_menu_update(widget);
	else if (!strcmp(name, "mp type screen update"))
		mp_type_screen_update(widget);
	else if (!strcmp(name, "service record update"))
		service_record_update(widget);
	else if (!strcmp(name, "port theater update") || !strcmp(name, "theater screen update"))
		theater_update(widget);
	else if (!strcmp(name, "port launchpad update"))
		launchpad_ui_update(widget);
	else if (!strcmp(name, "port setup update"))
		lp_setup_update(widget);
	else if (!strcmp(name, "port setup text"))
		lp_setup_text(widget);
}

extern void draw_quad(rectangle2d const *rect, pixel32 color);

static void menu_draw_quad_rect(short x0, short y0, short x1, short y1, pixel32 color)
{
	rectangle2d r;

	if (x1 <= x0 || y1 <= y0)
		return;
	r.x0 = x0;
	r.y0 = y0;
	r.x1 = x1;
	r.y1 = y1;
	draw_quad(&r, color);
}

static void menu_draw_unicode_text(
	short x0,
	short y0,
	short x1,
	short y1,
	long font_tag,
	short justification,
	real_argb_color const *color,
	wchar_t const *text)
{
	rectangle2d bounds;

	if (font_tag == NONE || !text || !text[0])
		return;
	bounds.x0 = x0;
	bounds.y0 = y0;
	bounds.x1 = x1;
	bounds.y1 = y1;
	draw_string_set_draw_mode(font_tag, NONE, justification, 0, color);
	rasterizer_draw_unicode_string(&bounds, &bounds, NULL, 0, text);
}

static void menu_draw_unicode_text_scaled_vcentered(
	short x0,
	short x1,
	real mid_y,
	long font_tag,
	real base_scale,
	real_argb_color const *color,
	wchar_t const *text)
{
	rectangle2d measure_bounds, text_bounds, cursor_bounds, draw_bounds;
	short cap_mid;
	real scale = base_scale;
	real avail_w = (real)(x1 - x0);
	real raw_w;
	short draw_y;

	if (font_tag == NONE || !text || !text[0] || x1 <= x0)
		return;

	measure_bounds.x0 = 0;
	measure_bounds.y0 = 0;
	measure_bounds.x1 = 2000;
	measure_bounds.y1 = 200;
	draw_string_set_draw_mode(font_tag, NONE, 0, 0, color);
	draw_unicode_string_compute_bounds(&measure_bounds, text, &text_bounds, &cursor_bounds);
	raw_w = (real)(text_bounds.x1 - text_bounds.x0);
	if (raw_w * scale > avail_w && raw_w > 1.0f)
	{
		scale = avail_w / raw_w;
		if (scale < 0.50f)
			scale = 0.50f;
	}

	cap_mid = draw_unicode_string_capital_middle(&measure_bounds, text);
	if (cap_mid <= 0)
		cap_mid = 9;
	draw_y = (short)(mid_y - (real)cap_mid * scale + 0.5f);

	draw_bounds.x0 = x0;
	draw_bounds.y0 = draw_y;
	draw_bounds.x1 = (short)(x0 + (short)(avail_w / scale) + 32);
	draw_bounds.y1 = (short)(draw_y + 64);

	rasterizer_text_set_scale(scale, (real)x0, (real)draw_y);
	draw_string_set_draw_mode(font_tag, NONE, 0, 0, color);
	rasterizer_draw_unicode_string(&draw_bounds, &draw_bounds, NULL, 0, text);
	rasterizer_text_set_scale(1.0f, 0.0f, 0.0f);
}

static void menu_draw_unicode_text_scaled_centered(
	short x0,
	short x1,
	real mid_y,
	long font_tag,
	real base_scale,
	real_argb_color const *color,
	wchar_t const *text)
{
	rectangle2d measure_bounds, text_bounds, cursor_bounds, draw_bounds;
	short cap_mid;
	real scale = base_scale;
	real avail_w = (real)(x1 - x0);
	real raw_w, origin_x;
	short draw_y;

	if (font_tag == NONE || !text || !text[0] || x1 <= x0)
		return;

	measure_bounds.x0 = 0;
	measure_bounds.y0 = 0;
	measure_bounds.x1 = 2000;
	measure_bounds.y1 = 200;
	draw_string_set_draw_mode(font_tag, NONE, 0, 0, color);
	draw_unicode_string_compute_bounds(&measure_bounds, text, &text_bounds, &cursor_bounds);
	raw_w = (real)(text_bounds.x1 - text_bounds.x0);
	if (raw_w * scale > avail_w && raw_w > 1.0f)
	{
		scale = avail_w / raw_w;
		if (scale < 0.50f)
			scale = 0.50f;
	}

	origin_x = (real)x0 + (avail_w - raw_w * scale) * 0.5f;
	if (origin_x < (real)x0)
		origin_x = (real)x0;

	cap_mid = draw_unicode_string_capital_middle(&measure_bounds, text);
	if (cap_mid <= 0)
		cap_mid = 9;
	draw_y = (short)(mid_y - (real)cap_mid * scale + 0.5f);

	draw_bounds.x0 = (short)origin_x;
	draw_bounds.y0 = draw_y;
	draw_bounds.x1 = (short)(draw_bounds.x0 + (short)(avail_w / scale) + 16);
	draw_bounds.y1 = (short)(draw_y + 64);

	rasterizer_text_set_scale(scale, (real)draw_bounds.x0, (real)draw_bounds.y0);
	draw_string_set_draw_mode(font_tag, NONE, 0, 0, color);
	rasterizer_draw_unicode_string(&draw_bounds, &draw_bounds, NULL, 0, text);
	rasterizer_text_set_scale(1.0f, 0.0f, 0.0f);
}

static short menu_draw_wrapped_text(
	short x0,
	short y0,
	short x1,
	short max_lines,
	short line_h,
	long font_tag,
	real scale,
	real_argb_color const *color,
	char const *ascii_text)
{
	char copy[512];
	char *p;
	short lines = 0;
	real max_w = (real)(x1 - x0);
	rectangle2d measure_bounds, text_bounds, cursor_bounds;

	if (font_tag == NONE || !ascii_text || !ascii_text[0] || x1 <= x0 || max_lines <= 0)
		return 0;

	snprintf(copy, sizeof(copy), "%s", ascii_text);
	measure_bounds.x0 = 0;
	measure_bounds.y0 = 0;
	measure_bounds.x1 = 2000;
	measure_bounds.y1 = 200;
	p = copy;

	while (*p && lines < max_lines)
	{
		char line_buf[160];
		wchar_t line_w[160];
		rectangle2d draw_bounds;
		short draw_y;
		size_t cur_len = 0;

		while (*p == ' ')
			p++;
		if (!*p)
			break;

		line_buf[0] = '\0';
		while (*p && *p != '\n')
		{
			char word[96];
			char test_buf[160];
			wchar_t test_w[160];
			size_t wi = 0;
			size_t ti;
			real w_px;

			while (*p == ' ')
				p++;
			if (!*p || *p == '\n')
				break;
			while (p[wi] && p[wi] != ' ' && p[wi] != '\n' && wi + 1 < sizeof(word))
			{
				word[wi] = p[wi];
				wi++;
			}
			word[wi] = '\0';

			if (cur_len == 0)
				snprintf(test_buf, sizeof(test_buf), "%s", word);
			else
				snprintf(test_buf, sizeof(test_buf), "%s %s", line_buf, word);

			for (ti = 0; test_buf[ti] && ti + 1 < NUMBEROF(test_w); ti++)
				test_w[ti] = (wchar_t)(unsigned char)test_buf[ti];
			test_w[ti] = 0;

			draw_string_set_draw_mode(font_tag, NONE, 0, 0, color);
			draw_unicode_string_compute_bounds(&measure_bounds, test_w, &text_bounds, &cursor_bounds);
			w_px = (real)(text_bounds.x1 - text_bounds.x0) * scale;
			if (cur_len > 0 && w_px > max_w)
				break;

			snprintf(line_buf, sizeof(line_buf), "%s", test_buf);
			cur_len = strlen(line_buf);
			p += wi;
			if (*p == '\n')
			{
				p++;
				break;
			}
		}
		if (cur_len == 0 && *p == '\n')
			p++;

		{
			size_t li;
			for (li = 0; line_buf[li] && li + 1 < NUMBEROF(line_w); li++)
				line_w[li] = (wchar_t)(unsigned char)line_buf[li];
			line_w[li] = 0;
		}
		draw_y = (short)(y0 + lines * line_h);
		draw_bounds.x0 = x0;
		draw_bounds.y0 = draw_y;
		draw_bounds.x1 = (short)(x0 + (short)(max_w / MAX(scale, 0.2f)) + 32);
		draw_bounds.y1 = (short)(draw_y + 64);

		rasterizer_text_set_scale(scale, (real)x0, (real)draw_y);
		draw_string_set_draw_mode(font_tag, NONE, 0, 0, color);
		rasterizer_draw_unicode_string(&draw_bounds, &draw_bounds, NULL, 0, line_w);
		rasterizer_text_set_scale(1.0f, 0.0f, 0.0f);
		lines++;
	}
	return lines;
}

struct menu_custom_overlay_bmp_cache
{
	struct bitmap_data bmp;
	int active;
	unsigned long gen;
	char path[128];
};

static struct bitmap_data *menu_resolve_custom_overlay_bitmap(
	struct menu_custom_overlay_bmp_cache *cache,
	char const *want_png,
	char const *virtual_path)
{
	unsigned long cur_theme_gen = ui_theme_generation();

	if (!cache)
		return NULL;
	if (!want_png)
		want_png = "";
	if (cache->active && (cache->gen != cur_theme_gen || strcmp(cache->path, want_png) != 0))
	{
		if (cache->bmp.hardware_format)
			halo_menus_art_unregister(cache->bmp.hardware_format);
		rasterizer_bitmap_delete(&cache->bmp);
		memset(&cache->bmp, 0, sizeof(cache->bmp));
		cache->active = 0;
		cache->path[0] = 0;
	}
	if (!want_png[0])
		return NULL;
	if (!cache->active)
	{
		unsigned long psz = 0;
		unsigned char *pdata = ui_theme_read_file(want_png, &psz);
		if (!pdata && strncmp(want_png, "menus/", 6) != 0)
		{
			char alt[160];
			snprintf(alt, sizeof(alt), "menus/%s", want_png);
			pdata = ui_theme_read_file(alt, &psz);
		}
		if (pdata && psz >= 24 && memcmp(pdata, "\x89PNG\r\n\x1a\n", 8) == 0)
		{
			unsigned long pw = ((unsigned long)pdata[16] << 24) | ((unsigned long)pdata[17] << 16) |
				((unsigned long)pdata[18] << 8) | (unsigned long)pdata[19];
			unsigned long ph = ((unsigned long)pdata[20] << 24) | ((unsigned long)pdata[21] << 16) |
				((unsigned long)pdata[22] << 8) | (unsigned long)pdata[23];
			memset(&cache->bmp, 0, sizeof(cache->bmp));
			cache->bmp.signature = BITMAP_GROUP_TAG;
			cache->bmp.width = 4;
			cache->bmp.height = 4;
			cache->bmp.depth = 1;
			cache->bmp.type = 0; /* _bitmap_type_2d */
			cache->bmp.format = 11; /* _bitmap_format_a8r8g8b8 */
			cache->bmp.flags = FLAG(0); /* _bitmap_has_power_of_two_dimensions_bit */
			cache->bmp.tag_index = NONE;
			cache->bmp.cache_block_index = NONE;
			if (rasterizer_bitmap_new(&cache->bmp) && cache->bmp.hardware_format)
			{
				cache->bmp.width = (short)PIN((long)pw, 1L, 4096L);
				cache->bmp.height = (short)PIN((long)ph, 1L, 4096L);
				halo_menus_art_register_bytes(cache->bmp.hardware_format, virtual_path, pdata, psz);
				cache->active = 1;
				cache->gen = cur_theme_gen;
				snprintf(cache->path, sizeof(cache->path), "%s", want_png);
			}
		}
		if (pdata)
			free(pdata);
	}
	return cache->active ? &cache->bmp : NULL;
}

void menu_functions_post_render(void *active_widget, boolean at_main_menu)
{
	struct widget_instance *screen = (struct widget_instance *)active_widget;
	static struct player_profile cached_profile;
	static long cached_index = NONE;
	static unsigned long cached_time = 0;
	static boolean cached_valid = FALSE;
	static long cached_stats_index = NONE;
	static unsigned long cached_stats_time = 0;
	static struct firefight_mcc_rank_info cached_rank_info;
	static struct firefight_h3_ranked_info cached_h3_ranked;
	static struct firefight_emblem_info cached_emblem;
	static long sel_cached_index = NONE;
	static struct firefight_mcc_rank_info sel_cached_rank;
	static struct firefight_emblem_info sel_cached_emblem;
	long active_index;
	long large_font;
	long small_font;
	unsigned long now_ms;

	if (!screen)
		return;

	if (at_main_menu)
		hud_theme_frame_begin();

	now_ms = system_milliseconds();
	large_font = tag_loaded('font', "ui\\large_ui");
	small_font = tag_loaded('font', "ui\\small_ui");
	if (small_font == NONE)
		small_font = large_font;

	faber_events_update();
	faber_social_update();

	/* Resolve Player 1's active or last-used profile */
	active_index = player_ui_get_active_player_profile_index(0);
	if (active_index != NONE)
	{
		player_ui_get_active_player_profile(0, &cached_profile);
		cached_index = active_index;
		cached_valid = TRUE;
	}
	else
	{
		active_index = player_ui_get_player1_last_used_profile_index();
		if (active_index == NONE && profile_list.count > 0)
			active_index = profile_list.indices[0];
		if (active_index != NONE &&
			(active_index != cached_index || now_ms - cached_time > 1000))
		{
			cached_index = active_index;
			cached_valid = player_profile_get(active_index, &cached_profile);
			cached_time = now_ms;
		}
	}

	/* 1. Configurable Corner Menu UI Player Card + Auto-Snapping Top-Right FABER Logo */
	{
		struct faber_remote_profile const *rp_hdr = faber_social_get_cached_profile();
		boolean fullscreen_glass =
			named(screen, "header_skulls", 0) || named(screen, "skull_anger", 0) ||
			named(screen, "header_service_record", 0) || named(screen, "sr_tab_0", 0) ||
			named(screen, "header_join_game", 0) || named(screen, "join_game_items_list", 0) ||
			named(screen, "lobby_list", 0) || named(screen, "bots_options_menu", 0) ||
			named(screen, "gametype_select_list_2", 0) ||
			(named(screen, "profile_manager_select_list_2", 0) &&
			 (profile_list.step == PROFILE_STEP_NAMEPLATE ||
			  profile_list.step == PROFILE_STEP_EMBLEM_GRID ||
			  profile_list.step == PROFILE_STEP_ARMOR)) ||
			(rp_hdr && (rp_hdr->loaded || rp_hdr->loading));
		if (at_main_menu && !fullscreen_glass && !launchpad_is_at_screen())
	{
		short screen_left = (short)(-(halo_screen_width() - 640) / 2);
		short screen_right = (short)(640 + (halo_screen_width() - 640) / 2);
		boolean np_enabled = !faber_overlay_host_active() &&
			(config_boolean("display.nameplate_enabled") != 0) &&
			(config_boolean("social.enabled") != 0) &&
			(config_boolean("social.main_menu_ui") != 0);
		short np_corner = menu_nameplate_corner_get();
		short card_w = 236;
		short card_h = 34;
		short card_x0 = (short)(screen_right - 6 - card_w);
		short card_x1 = (short)(screen_right - 6);
		short card_y0 = 6, card_y1 = 40;
		short default_card_y1 = 40;
		struct ui_theme_overlay_override const *ov_np = ui_theme_overlay_get("menu_nameplate");
		struct ui_theme_overlay_override const *ov_logo = ui_theme_overlay_get("faber_logo");
		long faber_tag = NONE;
		struct bitmap_data *faber_bmp = NULL;

		if (np_corner == _np_corner_top_left)
		{
			card_x0 = (short)(screen_left + 6);
			card_x1 = (short)(card_x0 + card_w);
			card_y0 = 6;
			card_y1 = (short)(card_y0 + card_h);
		}
		else if (np_corner == _np_corner_bottom_left)
		{
			card_x0 = (short)(screen_left + 6);
			card_x1 = (short)(card_x0 + card_w);
			card_y0 = (short)(474 - card_h);
			card_y1 = 474;
		}
		else if (np_corner == _np_corner_bottom_right)
		{
			card_x1 = (short)(screen_right - 6);
			card_x0 = (short)(card_x1 - card_w);
			card_y0 = (short)(474 - card_h);
			card_y1 = 474;
		}
		default_card_y1 = card_y1;

		if (ov_np)
		{
			short np_w = (ov_np->has_w && ov_np->w >= 120) ? ov_np->w : card_w;
			short np_h = (ov_np->has_h && ov_np->h >= 24) ? ov_np->h : card_h;
			if (np_corner == _np_corner_top_left || np_corner == _np_corner_bottom_left)
				card_x1 = (short)(card_x0 + np_w);
			else
				card_x0 = (short)(card_x1 - np_w);
			if (np_corner == _np_corner_bottom_left || np_corner == _np_corner_bottom_right)
				card_y0 = (short)(card_y1 - np_h);
			else
				card_y1 = (short)(card_y0 + np_h);
			if (ov_np->has_x)
			{
				card_x0 = (short)(card_x0 + ov_np->x);
				card_x1 = (short)(card_x1 + ov_np->x);
			}
			if (ov_np->has_y)
			{
				card_y0 = (short)(card_y0 + ov_np->y);
				card_y1 = (short)(card_y1 + ov_np->y);
			}
			card_w = np_w;
			card_h = np_h;
		}

		if (np_enabled && cached_valid)
		{
			hud_theme_record_rect("menu_nameplate", 1, card_x0, card_y0, card_x1, card_y1);
		}

		if (np_enabled && cached_valid && !(ov_np && ov_np->hidden))
		{
			struct firefight_mcc_rank_info rank_info;
			struct firefight_emblem_info emblem;
			real_rgb_color armor_rgb = player_profile_get_rgb_color(
				PIN(cached_profile.primary_color_index, 0, COLOR_COUNT - 1));
			pixel32 accent_col = (0xFFU << 24) |
				((unsigned long)(PIN((long)(armor_rgb.red * 255.0f + 0.5f), 0L, 255L)) << 16) |
				((unsigned long)(PIN((long)(armor_rgb.green * 255.0f + 0.5f), 0L, 255L)) << 8) |
				(unsigned long)(PIN((long)(armor_rgb.blue * 255.0f + 0.5f), 0L, 255L));
			real_argb_color name_col = { 1.0f, 1.0f, 1.0f, 1.0f };
			pixel32 trim_col = accent_col;
			unsigned long theme_trim = 0;

			if (ui_theme_color_override(UI_THEME_COLOR_ACCENT, &theme_trim))
				trim_col = (pixel32)(0xFF000000UL | (theme_trim & 0x00FFFFFFUL));

			if (ov_np && ov_np->has_text)
			{
				name_col.alpha = (real)((ov_np->text_argb >> 24) & 0xFFu) / 255.0f;
				name_col.red = (real)((ov_np->text_argb >> 16) & 0xFFu) / 255.0f;
				name_col.green = (real)((ov_np->text_argb >> 8) & 0xFFu) / 255.0f;
				name_col.blue = (real)(ov_np->text_argb & 0xFFu) / 255.0f;
			}

			if (cached_stats_index != cached_index || now_ms - cached_stats_time > 1500)
			{
				memset(&cached_rank_info, 0, sizeof(cached_rank_info));
				memset(&cached_h3_ranked, 0, sizeof(cached_h3_ranked));
				firefight_stats_get_mcc_rank(cached_index, &cached_rank_info);
				firefight_stats_get_h3_ranked(cached_index, &cached_h3_ranked);
				firefight_stats_get_emblem(cached_index, &cached_emblem);
				cached_stats_index = cached_index;
				cached_stats_time = now_ms;
			}
			rank_info = cached_rank_info;
			if ((profile_list.step == PROFILE_STEP_EMBLEM ||
				 profile_list.step == PROFILE_STEP_EMBLEM_GRID ||
				 profile_list.step == PROFILE_STEP_NAMEPLATE) &&
				profile_list.chosen >= 0 && profile_list.chosen < profile_list.count &&
				profile_list.indices[profile_list.chosen] == cached_index)
			{
				emblem = profile_list.emblem;
			}
			else
			{
				firefight_stats_get_emblem(cached_index, &emblem);
				cached_emblem = emblem;
			}

			{
				short emb_sz = (card_h == 34) ? 24 : (short)PIN((long)card_h - 10L, 14L, 48L);
				short emb_x = (short)(card_x0 + 6);
				short emb_y = (short)(card_y0 + (card_h - emb_sz) / 2);
				short rank_sz = (card_h == 34) ? 20 : (short)PIN((long)card_h - 14L, 12L, 44L);
				short rank_x = (short)(emb_x + emb_sz + 4);
				short rank_y = (short)(card_y0 + (card_h - rank_sz) / 2);
				short text_x0 = (short)(rank_x + rank_sz + 6);
				short text_x1 = (short)(card_x1 - 8);
				real card_mid_y = 0.5f * (real)(card_y0 + card_y1);
				char clan_tag[16];
				wchar_t display_name[64];
				size_t di = 0, ci = 0;

				clan_tag[0] = '\0';
				firefight_stats_get_clan_tag(cached_index, clan_tag, sizeof(clan_tag));
				if (clan_tag[0])
				{
					display_name[di++] = L'[';
					while (clan_tag[ci] && di + 3 < (sizeof(display_name) / sizeof(display_name[0])))
						display_name[di++] = (wchar_t)(unsigned char)clan_tag[ci++];
					display_name[di++] = L']';
					display_name[di++] = L' ';
				}
				ci = 0;
				while (cached_profile.player_name[ci] && di + 1 < (sizeof(display_name) / sizeof(display_name[0])))
					display_name[di++] = cached_profile.player_name[ci++];
				display_name[di] = L'\0';

				/* Canonical 236x34 single-line MCC banner (shared with OpenForge & FaberOnline) */
				/* (a) Full-bleed nameplate art */
				firefight_draw_mcc_nameplate(card_x0, card_y0, card_x1, card_y1, emblem.nameplate, accent_col, 1.0f);
				/* (b) Subtle dark readability scrim + crisp 1px outer trim matching accent/HUD theme */
				menu_draw_quad_rect((short)(card_x0 + 1), (short)(card_y0 + 1), (short)(card_x1 - 1), (short)(card_y1 - 1), 0x58060C16UL);
				menu_draw_quad_rect(card_x0, card_y0, card_x1, (short)(card_y0 + 1), trim_col);
				menu_draw_quad_rect(card_x0, (short)(card_y1 - 1), card_x1, card_y1, trim_col);
				menu_draw_quad_rect(card_x0, card_y0, (short)(card_x0 + 1), card_y1, trim_col);
				menu_draw_quad_rect((short)(card_x1 - 1), card_y0, card_x1, card_y1, trim_col);

				/* (c) Emblem (24x24 at x0+6, y0+5) */
				firefight_draw_player_emblem(emb_x, emb_y, emb_sz, &emblem, 1.0f);
				/* (d) MCC Rank Shield (20x20 at x0+34, y0+7) */
				firefight_draw_mcc_rank_icon(rank_x, rank_y, rank_sz,
					rank_info.tour_number, rank_info.rank_in_tour, 1.0f);

				/* (e) Single-line bold white "[CLAN] Gamertag" or "Gamertag" vertically centered */
				if (text_x1 > text_x0 + 8)
				{
					menu_draw_unicode_text_scaled_vcentered(
						text_x0,
						text_x1,
						card_mid_y,
						large_font,
						0.80f,
						&name_col,
						display_name);
				}
			}
		}

		/* Top-Right FABER logo: ONLY visible on root Main Menu screen */
		{
			boolean on_root_main_menu =
				(named(screen, "main_menu_select_list", 0) != NULL ||
				 named(screen, "halo_logo", 0) != NULL);
			if (on_root_main_menu)
		{
			extern struct bitmap_data *ui_live_editor_faber_logo_preview(void);
			static struct menu_custom_overlay_bmp_cache s_faber_logo_custom;
			char const *want_png = (ov_logo && ov_logo->png[0]) ? ov_logo->png : "";

			faber_bmp = ui_live_editor_faber_logo_preview();
			if (!faber_bmp)
			{
				faber_bmp = menu_resolve_custom_overlay_bitmap(
					&s_faber_logo_custom, want_png, "live_preview/faber_logo_saved.png");
			}
			if (!faber_bmp)
			{
				faber_tag = tag_loaded(BITMAP_GROUP_TAG, "pc\\main_menu\\faber_logo");
				faber_bmp = (faber_tag != NONE) ? bitmap_group_try_and_get_bitmap(faber_tag, 0) : NULL;
			}
		}
		if (on_root_main_menu && faber_bmp)
		{
			short logo_w = (ov_logo && ov_logo->has_w && ov_logo->w >= 24) ? ov_logo->w : (short)104;
			short logo_h = (ov_logo && ov_logo->has_h && ov_logo->h >= 8) ? ov_logo->h : (short)18;
			rectangle2d logo_rect;
			rectangle2d shadow_rect;
			pixel32 logo_tint = (ov_logo && ov_logo->has_text) ? (pixel32)ov_logo->text_argb : 0xEBFFFFFFUL;

			logo_rect.x1 = (short)(screen_right - 8);
			logo_rect.x0 = (short)(logo_rect.x1 - logo_w);
			logo_rect.y0 = (np_enabled && cached_valid && !(ov_np && ov_np->hidden) && np_corner == _np_corner_top_right)
				? (short)(card_y1 + 4)
				: (short)8;
			logo_rect.y1 = (short)(logo_rect.y0 + logo_h);
			if (ov_logo)
			{
				if (ov_logo->has_x)
				{
					logo_rect.x0 = (short)(logo_rect.x0 + ov_logo->x);
					logo_rect.x1 = (short)(logo_rect.x1 + ov_logo->x);
				}
				if (ov_logo->has_y)
				{
					logo_rect.y0 = (short)(logo_rect.y0 + ov_logo->y);
					logo_rect.y1 = (short)(logo_rect.y1 + ov_logo->y);
				}
			}

			hud_theme_record_rect("faber_logo", 1, logo_rect.x0, logo_rect.y0, logo_rect.x1, logo_rect.y1);

			if (!(ov_logo && ov_logo->hidden))
			{
				shadow_rect.x0 = (short)(logo_rect.x0 + 1);
				shadow_rect.y0 = (short)(logo_rect.y0 + 1);
				shadow_rect.x1 = (short)(logo_rect.x1 + 1);
				shadow_rect.y1 = (short)(logo_rect.y1 + 1);
				draw_bitmap_in_rect(faber_bmp, &shadow_rect, NULL, NULL, 0x80000000UL, NULL, TRUE);
				draw_bitmap_in_rect(faber_bmp, &logo_rect, NULL, NULL, logo_tint, NULL, TRUE);
			}
		}
		}
		}
	}

	/* 2. Profiles -> SELECT PROFILE nameplate rows & EDIT PROFILE / CUSTOMISE EMBLEM / CHANGE COLOUR overlays */
	if (named(screen, "profile_manager_select_list_2", 0))
	{
		if (profile_list.step == PROFILE_STEP_SELECT)
		{
			static struct
			{
				long profile_index;
				struct firefight_emblem_info emblem;
				struct firefight_mcc_rank_info rank;
				struct firefight_h3_ranked_info h3_rank;
				boolean valid;
			} s_row_stats[MAXIMUM_PROFILES];
			static unsigned long s_row_stats_time = 0;
			boolean refresh_rows = (now_ms - s_row_stats_time > 1500);
			short r;

			if (!refresh_rows)
			{
				for (r = 0; r < PROFILE_ROWS; r++)
				{
					short row_item = (short)(profile_list.first + r);
					if (row_item >= 0 && row_item < profile_list.count)
					{
						if (!s_row_stats[row_item].valid ||
							s_row_stats[row_item].profile_index != profile_list.indices[row_item])
						{
							refresh_rows = TRUE;
							break;
						}
					}
				}
			}
			if (refresh_rows)
			{
				short i;
				for (i = 0; i < profile_list.count && i < MAXIMUM_PROFILES; i++)
				{
					s_row_stats[i].profile_index = profile_list.indices[i];
					memset(&s_row_stats[i].rank, 0, sizeof(s_row_stats[i].rank));
					memset(&s_row_stats[i].h3_rank, 0, sizeof(s_row_stats[i].h3_rank));
					firefight_stats_get_emblem(profile_list.indices[i], &s_row_stats[i].emblem);
					firefight_stats_get_mcc_rank(profile_list.indices[i], &s_row_stats[i].rank);
					firefight_stats_get_h3_ranked(profile_list.indices[i], &s_row_stats[i].h3_rank);
					s_row_stats[i].valid = TRUE;
				}
				s_row_stats_time = now_ms;
			}

			for (r = 0; r < PROFILE_ROWS; r++)
			{
				short row_item = (short)(profile_list.first + r);
				short x0, y0, x1, y1;
				boolean is_foc;
				real row_alpha;
				real_rgb_color r_rgb;
				pixel32 r_accent;
				real_argb_color r_name_col;
				short st_num, sr_in_tour;

				if (row_item < 0 || row_item >= profile_list.count || !s_row_stats[row_item].valid)
					continue;
				x0 = 42;
				y0 = (short)(74 + r * 30);
				x1 = 376;
				y1 = (short)(y0 + 26);
				is_foc = (row_item == profile_list.chosen);
				row_alpha = is_foc ? 1.0f : 0.78f;

				r_rgb = player_profile_get_rgb_color(
					PIN(profile_list.profiles[row_item].primary_color_index, 0, COLOR_COUNT - 1));
				r_accent = (0xFFU << 24) |
					((unsigned long)(PIN((long)(r_rgb.red * 255.0f + 0.5f), 0L, 255L)) << 16) |
					((unsigned long)(PIN((long)(r_rgb.green * 255.0f + 0.5f), 0L, 255L)) << 8) |
					(unsigned long)(PIN((long)(r_rgb.blue * 255.0f + 0.5f), 0L, 255L));

				firefight_draw_mcc_nameplate(x0, y0, x1, y1,
					s_row_stats[row_item].emblem.nameplate, r_accent, row_alpha);
				menu_draw_quad_rect((short)(x0 + 4), (short)(y0 + 1), (short)(x0 + 196), (short)(y1 - 1),
					is_foc ? 0x62050D1AUL : 0x7A050D1AUL);

				if (is_foc)
				{
					menu_draw_quad_rect(x0, y0, x1, (short)(y0 + 1), 0xFF72E2FFUL);
					menu_draw_quad_rect(x0, (short)(y1 - 1), x1, y1, 0xFF72E2FFUL);
					menu_draw_quad_rect((short)(x1 - 1), y0, x1, y1, 0xFF72E2FFUL);
				}

				st_num = s_row_stats[row_item].rank.tour_number > 0 ? s_row_stats[row_item].rank.tour_number : 1;
				sr_in_tour = s_row_stats[row_item].rank.rank_in_tour > 0 ? s_row_stats[row_item].rank.rank_in_tour : 1;
				firefight_draw_player_emblem((short)(x0 + 7), (short)(y0 + 3), 20,
					&s_row_stats[row_item].emblem, row_alpha);
				firefight_draw_mcc_rank_icon((short)(x0 + 31), (short)(y0 + 3), 20,
					st_num, sr_in_tour, row_alpha);
				firefight_draw_h3_ranked_icon((short)(x0 + 55), (short)(y0 + 3), 20,
					s_row_stats[row_item].h3_rank.rank_index, row_alpha);

				r_name_col.alpha = row_alpha;
				r_name_col.red = is_foc ? 1.0f : 0.88f;
				r_name_col.green = is_foc ? 1.0f : 0.94f;
				r_name_col.blue = 1.0f;
				menu_draw_unicode_text_scaled_vcentered((short)(x0 + 81), (short)(x1 - 8),
					(real)y0 + 13.0f, large_font, 0.76f, &r_name_col,
					profile_list.profiles[row_item].player_name);
			}
		}

		if (profile_list.step != PROFILE_STEP_SELECT)
		{
			extern struct bitmap_data *ui_live_editor_profile_header_preview(void);
			static struct menu_custom_overlay_bmp_cache s_profile_hdr_custom;
			struct ui_theme_overlay_override const *ov_hdr = ui_theme_overlay_get("profile_edit_header");
			short hdr_w = (ov_hdr && ov_hdr->has_w && ov_hdr->w >= 24) ? ov_hdr->w : (short)340;
			short hdr_h = (ov_hdr && ov_hdr->has_h && ov_hdr->h >= 12) ? ov_hdr->h : (short)34;
			rectangle2d hdr_rect;
			wchar_t const *hdr_text =
				(profile_list.step == PROFILE_STEP_NAMEPLATE) ? L"SELECT NAMEPLATE" :
				(profile_list.step == PROFILE_STEP_EMBLEM_GRID) ? L"SELECT EMBLEM" :
				(profile_list.step == PROFILE_STEP_ARMOR) ? L"ARMOR HALL" :
				(profile_list.step == PROFILE_STEP_EMBLEM) ? L"CUSTOMISE EMBLEM" :
				(profile_list.step == PROFILE_STEP_COLOR) ? L"CHANGE COLOUR" :
				L"EDIT PROFILE";

			hdr_rect.x0 = (short)(35 + ((ov_hdr && ov_hdr->has_x) ? ov_hdr->x : 0));
			hdr_rect.y0 = (short)(11 + ((ov_hdr && ov_hdr->has_y) ? ov_hdr->y : 0));
			hdr_rect.x1 = (short)(hdr_rect.x0 + hdr_w);
			hdr_rect.y1 = (short)(hdr_rect.y0 + hdr_h);
			hud_theme_record_rect("profile_edit_header", 1, hdr_rect.x0, hdr_rect.y0, hdr_rect.x1, hdr_rect.y1);

			if (!(ov_hdr && ov_hdr->hidden))
			{
				char const *want_png = (ov_hdr && ov_hdr->png[0]) ? ov_hdr->png : "";
				struct bitmap_data *hdr_bmp = ui_live_editor_profile_header_preview();
				if (!hdr_bmp)
				{
					hdr_bmp = menu_resolve_custom_overlay_bitmap(
						&s_profile_hdr_custom, want_png, "live_preview/profile_edit_header_saved.png");
				}
				if (hdr_bmp)
				{
					pixel32 tint = (ov_hdr && ov_hdr->has_text) ? (pixel32)ov_hdr->text_argb : 0xFFFFFFFFUL;
					draw_bitmap_in_rect(hdr_bmp, &hdr_rect, NULL, NULL, tint, NULL, TRUE);
				}
				else
				{
					real_argb_color hdr_col = { 1.0f, 0.16f, 0.59f, 1.0f };
					pixel32 line_col = 0xCC2896FFUL;
					if (ov_hdr && ov_hdr->has_text)
					{
						unsigned long c = (unsigned long)ov_hdr->text_argb;
						hdr_col.alpha = (real)((c >> 24) & 0xFFu) / 255.0f;
						hdr_col.red   = (real)((c >> 16) & 0xFFu) / 255.0f;
						hdr_col.green = (real)((c >> 8)  & 0xFFu) / 255.0f;
						hdr_col.blue  = (real)(c & 0xFFu) / 255.0f;
						line_col = (pixel32)c;
					}
					menu_draw_unicode_text(hdr_rect.x0, (short)(hdr_rect.y0 + 3), hdr_rect.x1,
						(short)(hdr_rect.y1 + 4), large_font, 0, &hdr_col, hdr_text);
					menu_draw_quad_rect(hdr_rect.x0, (short)(hdr_rect.y1 - 7),
						(short)(hdr_rect.x1 - 15), (short)(hdr_rect.y1 - 5), line_col);
				}
			}
		}

		if (profile_list.chosen >= 0 && profile_list.chosen < profile_list.count)
		{
			long sel_index = profile_list.indices[profile_list.chosen];
			struct firefight_mcc_rank_info sel_rank;
			struct firefight_emblem_info sel_emblem;
			short t_num, r_in_tour;

			if (sel_cached_index != sel_index)
			{
				memset(&sel_cached_rank, 0, sizeof(sel_cached_rank));
				firefight_stats_get_mcc_rank(sel_index, &sel_cached_rank);
				firefight_stats_get_emblem(sel_index, &sel_cached_emblem);
				sel_cached_index = sel_index;
				if (sel_index == cached_index)
				{
					cached_rank_info = sel_cached_rank;
					cached_emblem = sel_cached_emblem;
					cached_stats_index = cached_index;
					cached_stats_time = now_ms;
				}
			}
			sel_rank = sel_cached_rank;
			if (profile_list.step == PROFILE_STEP_EMBLEM ||
				profile_list.step == PROFILE_STEP_EMBLEM_GRID ||
				profile_list.step == PROFILE_STEP_NAMEPLATE)
			{
				sel_emblem = profile_list.emblem;
			}
			else
			{
				firefight_stats_get_emblem(sel_index, &sel_emblem);
				sel_cached_emblem = sel_emblem;
			}
			t_num = sel_rank.tour_number > 0 ? sel_rank.tour_number : 1;
			r_in_tour = sel_rank.rank_in_tour > 0 ? sel_rank.rank_in_tour : 1;

			if (profile_list.step == PROFILE_STEP_EMBLEM)
			{
				real_argb_color lbl_col = { 1.0f, 0.16f, 0.59f, 1.0f };
				real_argb_color white_col = { 1.0f, 0.95f, 0.98f, 1.0f };
				real_argb_color lock_col = { 1.0f, 1.0f, 0.42f, 0.25f };
				real_argb_color unlock_col = { 1.0f, 0.35f, 0.92f, 0.55f };
				wchar_t r_wide[32];
				wchar_t t_wide[48];
				char req_buf[128] = "";
				long cur_val = 0, target_val = 0;
				boolean is_unlocked = TRUE;
				short erow = profile_list.emblem_row;
				long pid = (profile_list.chosen >= 0 && profile_list.chosen < profile_list.count)
					? profile_list.indices[profile_list.chosen] : NONE;

				/* Large Live Emblem Preview Box + Primary/Secondary/BG Color Swatches */
				menu_draw_quad_rect(438, 114, 544, 220, 0xCC050E1A);
				menu_draw_quad_rect(438, 114, 544, 116, 0xFF2896FF);
				menu_draw_quad_rect(438, 218, 544, 220, 0xFF2896FF);
				menu_draw_quad_rect(438, 114, 440, 220, 0xFF2896FF);
				menu_draw_quad_rect(542, 114, 544, 220, 0xFF2896FF);
				firefight_draw_player_emblem(445, 121, 92, &profile_list.emblem, 1.0f);

				{
					static wchar_t const *const s_sw_lbl[3] = { L"P", L"S", L"B" };
					short sw_idx[3];
					short si;
					sw_idx[0] = (short)PIN(profile_list.emblem.primary_color, 0, FIREFIGHT_EMBLEM_COLOR_COUNT - 1);
					sw_idx[1] = (short)PIN(profile_list.emblem.secondary_color, 0, FIREFIGHT_EMBLEM_COLOR_COUNT - 1);
					sw_idx[2] = (short)PIN(profile_list.emblem.background_color, 0, FIREFIGHT_EMBLEM_COLOR_COUNT - 1);
					for (si = 0; si < 3; si++)
					{
						short sy0 = (short)(122 + si * 32);
						short sy1 = (short)(sy0 + 20);
						boolean row_foc = (erow == (3 + si));
						pixel32 bord = row_foc ? 0xFF72E2FFUL : 0xAA2896FFUL;
						menu_draw_quad_rect(552, sy0, 584, sy1, 0xCC06101EUL);
						menu_draw_quad_rect(552, sy0, 584, (short)(sy0 + 1), bord);
						menu_draw_quad_rect(552, (short)(sy1 - 1), 584, sy1, bord);
						menu_draw_quad_rect(552, sy0, 553, sy1, bord);
						menu_draw_quad_rect(583, sy0, 584, sy1, bord);
						menu_draw_quad_rect(555, (short)(sy0 + 3), 569, (short)(sy1 - 3), g_emblem_swatch_colors[sw_idx[si]]);
						menu_draw_unicode_text_scaled_vcentered(571, 582, (real)sy0 + 10.0f, small_font, 0.62f,
							row_foc ? &white_col : &lbl_col, s_sw_lbl[si]);
					}
				}

				menu_draw_unicode_text(414, 226, 604, 246, small_font, 2, &lbl_col, L"LIVE EMBLEM PREVIEW");

				/* MCC Nameplate + Rank & Tour Card below preview (432..586 x 252..294 = 154x42, 3.67:1) */
				firefight_draw_mcc_nameplate(432, 252, 586, 294, profile_list.emblem.nameplate, 0, 1.0f);
				firefight_draw_mcc_rank_icon(438, 260, 26, t_num, r_in_tour, 1.0f);
				text_widen(r_wide, NUMBEROF(r_wide), sel_rank.rank_name ? sel_rank.rank_name : "Recruit");
				text_widen(t_wide, NUMBEROF(t_wide), sel_rank.tour_name ? sel_rank.tour_name : "Tour 1 (Bronze)");
				menu_draw_unicode_text_scaled_vcentered(470, 582, 266.0f, large_font, 0.78f, &white_col, r_wide);
				menu_draw_unicode_text_scaled_vcentered(470, 582, 283.0f, small_font, 0.75f, &lbl_col, t_wide);

				/* Unlock requirement & live progress readout */
				if (pid != NONE)
				{
					if (erow == 0)
						is_unlocked = firefight_stats_emblem_fg_unlocked(pid, profile_list.emblem.foreground, req_buf, sizeof(req_buf), &cur_val, &target_val);
					else if (erow == 2)
						is_unlocked = firefight_stats_emblem_bg_unlocked(pid, profile_list.emblem.background, req_buf, sizeof(req_buf), &cur_val, &target_val);
					else if (erow == 6)
						is_unlocked = firefight_stats_nameplate_unlocked(pid, profile_list.emblem.nameplate, req_buf, sizeof(req_buf), &cur_val, &target_val);
				}

				menu_draw_quad_rect(432, 302, 586, 360, 0xC006101E);
				menu_draw_quad_rect(432, 302, 586, 304, is_unlocked ? 0xFF2896FF : 0xFFFF6838);
				if (!is_unlocked && req_buf[0])
				{
					wchar_t req_wide[96];
					wchar_t prog_wide[48];
					text_widen(req_wide, NUMBEROF(req_wide), req_buf);
					menu_draw_unicode_text(438, 306, 580, 322, small_font, 0, &lock_col, L"LOCKED");
					menu_draw_unicode_text_scaled_vcentered(438, 580, 332.0f, small_font, 0.85f, &white_col, req_wide);
					if (target_val > 0)
					{
						long pct_w = (142 * PIN(cur_val, 0, target_val)) / target_val;
						usnprintf(prog_wide, NUMBEROF(prog_wide) - 1, L"%ld / %ld", cur_val, target_val);
						menu_draw_quad_rect(438, 346, 580, 352, 0xFF162436);
						if (pct_w > 0)
							menu_draw_quad_rect(438, 346, (short)(438 + pct_w), 352, 0xFF3CB4FF);
						menu_draw_unicode_text(504, 306, 580, 322, small_font, 1, &lbl_col, prog_wide);
					}
				}
				else
				{
					char next_lbl[64] = "";
					long next_cur = 0, next_target = 0;
					boolean anim = (erow == 6) && firefight_stats_nameplate_is_animated(profile_list.emblem.nameplate);
					menu_draw_unicode_text_scaled_vcentered(438, 580, 314.0f, small_font, 0.80f, &unlock_col,
						anim ? L"UNLOCKED [ANIMATED 60FPS]" : L"UNLOCKED & EQUIPPED");
					if (erow == 0)
					{
						menu_draw_unicode_text_scaled_vcentered(438, 580, 336.0f, small_font, 0.78f, &lbl_col,
							L"ENTER / CLICK TO BROWSE 196 EMBLEMS");
					}
					else if (erow == 7)
					{
						menu_draw_unicode_text_scaled_vcentered(438, 580, 336.0f, small_font, 0.80f, &lbl_col,
							L"SHOW OR HIDE MAIN MENU NAMEPLATE");
					}
					else if (erow == 8)
					{
						menu_draw_unicode_text_scaled_vcentered(438, 580, 336.0f, small_font, 0.80f, &lbl_col,
							L"CORNER; FABER SNAPS TOP-RIGHT");
					}
					else if (pid != NONE && firefight_stats_get_next_weapon_mastery(pid, next_lbl, sizeof(next_lbl), &next_cur, &next_target) && next_target > 0)
					{
						wchar_t nw[64];
						long pct_w = (142 * PIN(next_cur, 0, next_target)) / next_target;
						text_widen(nw, NUMBEROF(nw), next_lbl);
						menu_draw_unicode_text_scaled_vcentered(438, 580, 332.0f, small_font, 0.85f, &white_col, nw);
						menu_draw_quad_rect(438, 346, 580, 352, 0xFF162436);
						if (pct_w > 0)
							menu_draw_quad_rect(438, 346, (short)(438 + pct_w), 352, 0xFFFFB830);
					}
					else
					{
						menu_draw_unicode_text_scaled_vcentered(438, 580, 336.0f, small_font, 0.85f, &lbl_col,
							L"LEFT/RIGHT OR CLICK TO CUSTOMISE");
					}
				}
			}
			else if (profile_list.step == PROFILE_STEP_NAMEPLATE)
			{
				static wchar_t const *const s_np_tabs[6] =
				{
					L"ALL (84)", L"CORE (10)", L"PRESTIGE (6)", L"EVENTS (4)", L"FLAGS (24)", L"WEAPONS (40)"
				};
				static short const s_tab_x0[6] = { 36, 102, 176, 268, 352, 432 };
				static short const s_tab_x1[6] = { 98, 172, 264, 348, 428, 516 };
				static short const s_col_x[2] = { 44, 200 };
				short ids[FIREFIGHT_NAMEPLATE_COUNT];
				short cnt = np_grid_collect(profile_list.np_tab, ids);
				short total_rows = (short)((cnt + 1) / 2);
				short unlocked_total = 0;
				short sel_np = (cnt > 0) ? ids[PIN(profile_list.np_cursor, 0, cnt - 1)] : 0;
				real_rgb_color sp_rgb = player_profile_get_rgb_color(
					PIN(profile_list.profiles[profile_list.chosen].primary_color_index, 0, COLOR_COUNT - 1));
				pixel32 sp_accent = (0xFFU << 24) |
					((unsigned long)(PIN((long)(sp_rgb.red * 255.0f + 0.5f), 0L, 255L)) << 16) |
					((unsigned long)(PIN((long)(sp_rgb.green * 255.0f + 0.5f), 0L, 255L)) << 8) |
					(unsigned long)(PIN((long)(sp_rgb.blue * 255.0f + 0.5f), 0L, 255L));
				real_argb_color lbl_col = { 1.0f, 0.45f, 0.78f, 1.0f };
				real_argb_color white_col = { 1.0f, 0.96f, 0.98f, 1.0f };
				real_argb_color gold_col = { 1.0f, 1.0f, 0.80f, 0.28f };
				real_argb_color green_col = { 1.0f, 0.35f, 0.92f, 0.55f };
				real_argb_color lock_col = { 1.0f, 1.0f, 0.44f, 0.28f };
				real_argb_color muted_col = { 1.0f, 0.68f, 0.78f, 0.90f };
				short i, r, c;
				char req_buf[96] = "";
				char cat_buf[32] = "";
				char desc_buf[224] = "";
				long cur_val = 0, tgt_val = 1;
				boolean sel_unlocked;
				boolean sel_equipped;
				boolean sel_anim;
				wchar_t cnt_w[40];
				struct firefight_h3_ranked_info sel_h3;

				for (i = 0; i < FIREFIGHT_NAMEPLATE_COUNT; i++)
				{
					if (firefight_stats_nameplate_unlocked(sel_index, i, NULL, 0, NULL, NULL))
						unlocked_total++;
				}

				/* Full clean panel backdrop */
				menu_draw_quad_rect(32, 50, 608, 412, 0xEB050C18UL);
				menu_draw_quad_rect(32, 50, 608, 51, 0xCC2896FFUL);
				menu_draw_quad_rect(32, 411, 608, 412, 0xCC2896FFUL);
				menu_draw_quad_rect(32, 50, 33, 412, 0xCC2896FFUL);
				menu_draw_quad_rect(607, 50, 608, 412, 0xCC2896FFUL);

				/* 6 Category Filter Pills */
				for (i = 0; i < 6; i++)
				{
					boolean active = (profile_list.np_tab == i);
					menu_draw_quad_rect(s_tab_x0[i], 56, s_tab_x1[i], 76, active ? 0xD814426EUL : 0xB0091828UL);
					menu_draw_quad_rect(s_tab_x0[i], 56, s_tab_x1[i], 57, active ? 0xFF56D4FFUL : 0x882896FFUL);
					menu_draw_quad_rect(s_tab_x0[i], 75, s_tab_x1[i], 76, active ? 0xFF56D4FFUL : 0x882896FFUL);
					menu_draw_unicode_text_scaled_vcentered((short)(s_tab_x0[i] + 3), (short)(s_tab_x1[i] - 3),
						66.0f, small_font, 0.66f, active ? &white_col : &lbl_col, s_np_tabs[i]);
				}
				usnprintf(cnt_w, NUMBEROF(cnt_w) - 1, L"%d / %d", (int)unlocked_total, (int)FIREFIGHT_NAMEPLATE_COUNT);
				menu_draw_unicode_text(520, 58, 602, 76, small_font, 1, &gold_col, cnt_w);

				/* Left Scrollable 2x5 Nameplate Grid */
				menu_draw_quad_rect(38, 84, 366, 400, 0xAA040A14UL);
				for (r = 0; r < 5; r++)
				{
					for (c = 0; c < 2; c++)
					{
						short idx = (short)((profile_list.np_scroll + r) * 2 + c);
						short tx0, ty0, tx1, ty1;
						short np_id;
						boolean unlocked, equipped, focused, anim;
						struct faber_live_event ev;
						boolean is_event_live = FALSE;

						if (idx >= cnt)
							continue;
						np_id = ids[idx];
						tx0 = s_col_x[c];
						tx1 = (short)(tx0 + 150);
						ty0 = (short)(90 + r * 60);
						ty1 = (short)(ty0 + 42);
						unlocked = firefight_stats_nameplate_unlocked(sel_index, np_id, NULL, 0, NULL, NULL);
						equipped = (np_id == profile_list.emblem_saved.nameplate);
						focused = (idx == profile_list.np_cursor);
						anim = firefight_stats_nameplate_is_animated(np_id);
						if (np_id >= FIREFIGHT_NAMEPLATE_EVENT_START &&
							np_id < FIREFIGHT_NAMEPLATE_FLAG_START &&
							faber_events_find_by_nameplate(np_id, &ev) &&
							ev.currently_active)
						{
							is_event_live = TRUE;
						}

						firefight_draw_mcc_nameplate(tx0, ty0, tx1, ty1, np_id, sp_accent, unlocked ? 1.0f : 0.42f);
						if (!unlocked)
						{
							menu_draw_quad_rect(tx0, ty0, tx1, ty1, 0x70040812UL);
							menu_draw_quad_rect((short)(tx1 - 44), (short)(ty0 + 2), (short)(tx1 - 2), (short)(ty0 + 13), 0xCC280E08UL);
							menu_draw_unicode_text_scaled_vcentered((short)(tx1 - 42), (short)(tx1 - 4),
								(real)ty0 + 7.5f, small_font, 0.56f, &lock_col, L"LOCKED");
						}
						if (equipped)
						{
							menu_draw_quad_rect((short)(tx0 + 2), (short)(ty0 + 2), (short)(tx0 + 52), (short)(ty0 + 13), 0xD80A3018UL);
							menu_draw_unicode_text_scaled_vcentered((short)(tx0 + 4), (short)(tx0 + 50),
								(real)ty0 + 7.5f, small_font, 0.56f, &green_col, L"EQUIPPED");
						}
						if (is_event_live)
						{
							menu_draw_quad_rect((short)(tx0 + 2), (short)(ty1 - 12), (short)(tx0 + 34), (short)(ty1 - 2), 0xDD0E3A20UL);
							menu_draw_unicode_text_scaled_vcentered((short)(tx0 + 4), (short)(tx0 + 32),
								(real)ty1 - 7.0f, small_font, 0.54f, &green_col, L"LIVE");
						}
						else if (np_id >= FIREFIGHT_NAMEPLATE_FLAG_START)
						{
							menu_draw_quad_rect((short)(tx0 + 2), (short)(ty1 - 12), (short)(tx0 + 34), (short)(ty1 - 2), 0xCC0D2B48UL);
							menu_draw_unicode_text_scaled_vcentered((short)(tx0 + 4), (short)(tx0 + 32),
								(real)ty1 - 7.0f, small_font, 0.54f, &lbl_col, L"FREE");
						}
						if (anim)
						{
							menu_draw_quad_rect((short)(tx1 - 32), (short)(ty1 - 12), (short)(tx1 - 2), (short)(ty1 - 2), 0xCC302006UL);
							menu_draw_unicode_text_scaled_vcentered((short)(tx1 - 30), (short)(tx1 - 4),
								(real)ty1 - 7.0f, small_font, 0.54f, &gold_col, L"ANIM");
						}
						if (focused)
						{
							menu_draw_quad_rect((short)(tx0 - 2), (short)(ty0 - 2), (short)(tx1 + 2), ty0, 0xFF72E2FFUL);
							menu_draw_quad_rect((short)(tx0 - 2), ty1, (short)(tx1 + 2), (short)(ty1 + 2), 0xFF72E2FFUL);
							menu_draw_quad_rect((short)(tx0 - 2), ty0, tx0, ty1, 0xFF72E2FFUL);
							menu_draw_quad_rect(tx1, ty0, (short)(tx1 + 2), ty1, 0xFF72E2FFUL);
						}
						menu_draw_unicode_text_scaled_vcentered(tx0, tx1, (real)ty1 + 7.0f,
							small_font, 0.62f, focused ? &white_col : &muted_col, g_mcc_nameplate_names[np_id]);
					}
				}
				if (total_rows > 5)
				{
					short max_scroll = (short)(total_rows - 5);
					short trk_h = 286;
					short th_h = (short)MAX(24, (trk_h * 5) / total_rows);
					short th_y = (short)(90 + ((trk_h - th_h) * profile_list.np_scroll) / MAX(1, max_scroll));
					menu_draw_quad_rect(358, 90, 363, 376, 0x88102030UL);
					menu_draw_quad_rect(358, th_y, 363, (short)(th_y + th_h), 0xFF38A8FFUL);
				}

				/* Right Spacious Live Preview & Requirement Card */
				menu_draw_quad_rect(374, 84, 600, 400, 0xD8071324UL);
				menu_draw_quad_rect(374, 84, 600, 85, 0xCC2896FFUL);
				menu_draw_quad_rect(374, 399, 600, 400, 0xCC2896FFUL);
				menu_draw_quad_rect(374, 84, 375, 400, 0xCC2896FFUL);
				menu_draw_quad_rect(599, 84, 600, 400, 0xCC2896FFUL);

				menu_draw_unicode_text_scaled_vcentered(384, 590, 97.0f, small_font, 0.72f, &lbl_col, L"LIVE NAMEPLATE PREVIEW");
				sel_unlocked = firefight_stats_nameplate_unlocked(sel_index, sel_np, req_buf, sizeof(req_buf), &cur_val, &tgt_val);
				sel_equipped = (sel_np == profile_list.emblem_saved.nameplate);
				sel_anim = firefight_stats_nameplate_is_animated(sel_np);
				firefight_stats_nameplate_unlock_details(sel_np, cat_buf, sizeof(cat_buf), desc_buf, sizeof(desc_buf));
				memset(&sel_h3, 0, sizeof(sel_h3));
				firefight_stats_get_h3_ranked(sel_index, &sel_h3);

				/* Wide live nameplate preview card (206x52) */
				firefight_draw_mcc_nameplate(384, 108, 590, 160, sel_np, sp_accent, 1.0f);
				menu_draw_quad_rect(386, 110, 520, 158, 0x58050D1AUL);
				firefight_draw_player_emblem(390, 118, 28, &profile_list.emblem, 1.0f);
				firefight_draw_mcc_rank_icon(422, 118, 28, t_num, r_in_tour, 1.0f);
				firefight_draw_h3_ranked_icon(454, 118, 28, sel_h3.rank_index, 1.0f);
				menu_draw_unicode_text_scaled_vcentered(486, 584, 134.0f, large_font, 0.76f, &white_col,
					profile_list.profiles[profile_list.chosen].player_name);

				/* Category + Animated Badges */
				{
					wchar_t cat_w[32];
					text_widen(cat_w, NUMBEROF(cat_w), cat_buf);
					menu_draw_quad_rect(384, 168, 456, 184, 0xCC12304C);
					menu_draw_unicode_text_scaled_vcentered(388, 452, 176.0f, small_font, 0.66f, &lbl_col, cat_w);
					if (sel_anim)
					{
						menu_draw_quad_rect(462, 168, 558, 184, 0xCC332208);
						menu_draw_unicode_text_scaled_vcentered(466, 554, 176.0f, small_font, 0.66f, &gold_col, L"ANIMATED 60FPS");
					}
				}

				/* Title & Status */
				menu_draw_unicode_text_scaled_vcentered(384, 590, 198.0f, large_font, 0.80f, &white_col,
					g_mcc_nameplate_names[sel_np]);
				menu_draw_unicode_text_scaled_vcentered(384, 590, 217.0f, small_font, 0.74f,
					sel_equipped ? &green_col : (sel_unlocked ? &lbl_col : &lock_col),
					sel_equipped ? L"UNLOCKED & EQUIPPED" :
					sel_unlocked ? L"UNLOCKED - CLICK TO EQUIP" : L"LOCKED");

				/* Progress Bar (cur / target + %) */
				{
					long safe_tgt = MAX(1L, tgt_val);
					long clamped_cur = PIN(cur_val, 0L, safe_tgt);
					long pct = (100L * clamped_cur) / safe_tgt;
					long fill_w = (204L * clamped_cur) / safe_tgt;
					wchar_t prog_w[48];

					menu_draw_unicode_text_scaled_vcentered(384, 468, 236.0f, small_font, 0.70f, &muted_col, L"PROGRESS");
					usnprintf(prog_w, NUMBEROF(prog_w) - 1, L"%ld / %ld (%ld%%)", cur_val, safe_tgt, pct);
					menu_draw_unicode_text(470, 229, 590, 244, small_font, 1, &white_col, prog_w);
					menu_draw_quad_rect(384, 247, 590, 256, 0xFF142436UL);
					if (fill_w > 0)
						menu_draw_quad_rect(384, 247, (short)(384 + fill_w), 256, sel_unlocked ? 0xFF3CE07AUL : 0xFF3CB4FFUL);
				}

				/* Spacious HOW TO UNLOCK card */
				menu_draw_quad_rect(384, 266, 590, 356, 0xB8040B16UL);
				menu_draw_quad_rect(384, 266, 590, 268, sel_unlocked ? 0xFF2896FFUL : 0xFFFF6838UL);
				menu_draw_unicode_text_scaled_vcentered(392, 582, 278.0f, small_font, 0.72f, &lbl_col, L"HOW TO UNLOCK");
				menu_draw_wrapped_text(392, 289, 584, 4, 15, small_font, 0.76f, &white_col, desc_buf);

				/* Bottom EQUIP & BACK buttons */
				menu_draw_quad_rect(384, 364, 482, 390, sel_unlocked ? 0xD8144674UL : 0x88141E28UL);
				menu_draw_quad_rect(384, 364, 482, 365, sel_unlocked ? 0xFF56D4FFUL : 0x66405060UL);
				menu_draw_quad_rect(384, 389, 482, 390, sel_unlocked ? 0xFF56D4FFUL : 0x66405060UL);
				menu_draw_unicode_text_scaled_vcentered(388, 478, 377.0f, small_font, 0.78f,
					sel_unlocked ? &white_col : &muted_col, L"EQUIP");

				menu_draw_quad_rect(492, 364, 590, 390, 0xC00B1C30UL);
				menu_draw_quad_rect(492, 364, 590, 365, 0xAA2896FFUL);
				menu_draw_quad_rect(492, 389, 590, 390, 0xAA2896FFUL);
				menu_draw_unicode_text_scaled_vcentered(496, 586, 377.0f, small_font, 0.78f, &white_col, L"BACK");
			}
			else if (profile_list.step == PROFILE_STEP_EMBLEM_GRID)
			{
				static wchar_t const *const s_em_tabs[4] =
				{
					L"ALL (196)", L"HALO 3 (47)", L"HALO 4 (117)", L"SEASON 2 (32)"
				};
				static short const s_tab_x0[4] = { 36, 130, 232, 344 };
				static short const s_tab_x1[4] = { 124, 226, 338, 466 };
				static short const s_col_x[4] = { 46, 122, 198, 274 };
				short ids[FIREFIGHT_EMBLEM_FOREGROUND_COUNT];
				short cnt = em_grid_collect(profile_list.em_tab, ids);
				short total_rows = (short)((cnt + 3) / 4);
				short sel_fg = (cnt > 0) ? ids[PIN(profile_list.em_cursor, 0, cnt - 1)] : 0;
				short c1 = (short)PIN(profile_list.emblem.primary_color, 0, FIREFIGHT_EMBLEM_COLOR_COUNT - 1);
				short c2 = (short)PIN(profile_list.emblem.secondary_color, 0, FIREFIGHT_EMBLEM_COLOR_COUNT - 1);
				short c3 = (short)PIN(profile_list.emblem.background_color, 0, FIREFIGHT_EMBLEM_COLOR_COUNT - 1);
				real_rgb_color sp_rgb = player_profile_get_rgb_color(
					PIN(profile_list.profiles[profile_list.chosen].primary_color_index, 0, COLOR_COUNT - 1));
				pixel32 sp_accent = (0xFFU << 24) |
					((unsigned long)(PIN((long)(sp_rgb.red * 255.0f + 0.5f), 0L, 255L)) << 16) |
					((unsigned long)(PIN((long)(sp_rgb.green * 255.0f + 0.5f), 0L, 255L)) << 8) |
					(unsigned long)(PIN((long)(sp_rgb.blue * 255.0f + 0.5f), 0L, 255L));
				real_argb_color lbl_col = { 1.0f, 0.45f, 0.78f, 1.0f };
				real_argb_color white_col = { 1.0f, 0.96f, 0.98f, 1.0f };
				real_argb_color gold_col = { 1.0f, 1.0f, 0.80f, 0.28f };
				real_argb_color green_col = { 1.0f, 0.35f, 0.92f, 0.55f };
				real_argb_color muted_col = { 1.0f, 0.68f, 0.78f, 0.90f };
				short i, r, c;
				wchar_t cnt_w[40];
				boolean sel_equipped = (sel_fg == profile_list.emblem_saved.foreground);
				boolean sel_h3 = (sel_fg < FIREFIGHT_EMBLEM_HALO4_START);
				boolean sel_s2 = (sel_fg >= FIREFIGHT_EMBLEM_S2_START);

				/* Full clean Forge glass panel backdrop */
				menu_draw_quad_rect(32, 50, 608, 412, 0xEB050C18UL);
				menu_draw_quad_rect(32, 50, 608, 51, 0xCC2896FFUL);
				menu_draw_quad_rect(32, 411, 608, 412, 0xCC2896FFUL);
				menu_draw_quad_rect(32, 50, 33, 412, 0xCC2896FFUL);
				menu_draw_quad_rect(607, 50, 608, 412, 0xCC2896FFUL);

				/* 4 Collection Filter Tabs */
				for (i = 0; i < 4; i++)
				{
					boolean active = (profile_list.em_tab == i);
					menu_draw_quad_rect(s_tab_x0[i], 56, s_tab_x1[i], 76, active ? 0xD814426EUL : 0xB0091828UL);
					menu_draw_quad_rect(s_tab_x0[i], 56, s_tab_x1[i], 57, active ? 0xFF56D4FFUL : 0x882896FFUL);
					menu_draw_quad_rect(s_tab_x0[i], 75, s_tab_x1[i], 76, active ? 0xFF56D4FFUL : 0x882896FFUL);
					menu_draw_unicode_text_scaled_vcentered((short)(s_tab_x0[i] + 4), (short)(s_tab_x1[i] - 4),
						66.0f, small_font, 0.64f, active ? &white_col : &lbl_col, s_em_tabs[i]);
				}
				usnprintf(cnt_w, NUMBEROF(cnt_w) - 1, L"%d / %d",
					(int)(sel_fg + 1), (int)FIREFIGHT_EMBLEM_FOREGROUND_COUNT);
				menu_draw_unicode_text(520, 58, 602, 76, small_font, 1, &gold_col, cnt_w);

				/* Left Scrollable 4x5 Emblem Grid */
				menu_draw_quad_rect(38, 84, 366, 400, 0xAA040A14UL);
				for (r = 0; r < 5; r++)
				{
					for (c = 0; c < 4; c++)
					{
						short idx = (short)((profile_list.em_scroll + r) * 4 + c);
						short tx0, ty0, tx1, ty1;
						short fg_id;
						boolean equipped, focused;
						struct firefight_emblem_info tile_em;

						if (idx >= cnt)
							continue;
						fg_id = ids[idx];
						tx0 = s_col_x[c];
						tx1 = (short)(tx0 + 68);
						ty0 = (short)(88 + r * 60);
						ty1 = (short)(ty0 + 46);
						equipped = (fg_id == profile_list.emblem_saved.foreground);
						focused = (idx == profile_list.em_cursor);

						menu_draw_quad_rect(tx0, ty0, tx1, ty1, focused ? 0xCC112A48UL : 0x99081322UL);
						tile_em = profile_list.emblem;
						tile_em.foreground = fg_id;
						firefight_draw_player_emblem((short)(tx0 + 13), (short)(ty0 + 2), 42, &tile_em, 1.0f);

						if (equipped)
						{
							menu_draw_quad_rect((short)(tx0 + 1), (short)(ty0 + 1), (short)(tx0 + 20), (short)(ty0 + 11), 0xD80A3018UL);
							menu_draw_unicode_text_scaled_vcentered((short)(tx0 + 2), (short)(tx0 + 19),
								(real)ty0 + 6.0f, small_font, 0.50f, &green_col, L"EQ");
						}
						if (focused)
						{
							menu_draw_quad_rect((short)(tx0 - 2), (short)(ty0 - 2), (short)(tx1 + 2), ty0, 0xFF72E2FFUL);
							menu_draw_quad_rect((short)(tx0 - 2), ty1, (short)(tx1 + 2), (short)(ty1 + 2), 0xFF72E2FFUL);
							menu_draw_quad_rect((short)(tx0 - 2), ty0, tx0, ty1, 0xFF72E2FFUL);
							menu_draw_quad_rect(tx1, ty0, (short)(tx1 + 2), ty1, 0xFF72E2FFUL);
						}
						menu_draw_unicode_text_scaled_vcentered(tx0, tx1, (real)ty1 + 7.0f,
							small_font, 0.56f, focused ? &white_col : &muted_col, g_emblem_fg_names[fg_id]);
					}
				}
				if (total_rows > 5)
				{
					short max_scroll = (short)(total_rows - 5);
					short trk_h = 286;
					short th_h = (short)MAX(24, (trk_h * 5) / total_rows);
					short th_y = (short)(88 + ((trk_h - th_h) * profile_list.em_scroll) / MAX(1, max_scroll));
					menu_draw_quad_rect(358, 88, 363, 374, 0x88102030UL);
					menu_draw_quad_rect(358, th_y, 363, (short)(th_y + th_h), 0xFF38A8FFUL);
				}

				/* Right Spacious Live Emblem Preview & Details Card */
				menu_draw_quad_rect(374, 84, 600, 400, 0xD8071324UL);
				menu_draw_quad_rect(374, 84, 600, 85, 0xCC2896FFUL);
				menu_draw_quad_rect(374, 399, 600, 400, 0xCC2896FFUL);
				menu_draw_quad_rect(374, 84, 375, 400, 0xCC2896FFUL);
				menu_draw_quad_rect(599, 84, 600, 400, 0xCC2896FFUL);

				menu_draw_unicode_text_scaled_vcentered(384, 590, 97.0f, small_font, 0.72f, &lbl_col, L"LIVE EMBLEM PREVIEW");

				/* Mini Live Nameplate Context Strip */
				firefight_draw_mcc_nameplate(384, 107, 590, 149, profile_list.emblem.nameplate, sp_accent, 1.0f);
				menu_draw_quad_rect(386, 109, 588, 147, 0x58050D1AUL);
				firefight_draw_player_emblem(390, 114, 28, &profile_list.emblem, 1.0f);
				firefight_draw_mcc_rank_icon(422, 114, 28, t_num, r_in_tour, 1.0f);
				menu_draw_unicode_text_scaled_vcentered(456, 584, 128.0f, large_font, 0.76f, &white_col,
					profile_list.profiles[profile_list.chosen].player_name);

				/* Large Centered Multi-Layer Emblem Showcase (84x84) + Live Color Swatches */
				menu_draw_quad_rect(384, 155, 590, 251, 0xB8040B16UL);
				menu_draw_quad_rect(384, 155, 590, 156, 0x992896FFUL);
				firefight_draw_player_emblem(468, 161, 84, &profile_list.emblem, 1.0f);

				/* Active Layer Swatch Indicators (P / S / BG) */
				menu_draw_unicode_text_scaled_vcentered(392, 412, 174.0f, small_font, 0.62f, &muted_col, L"P");
				menu_draw_quad_rect(412, 168, 428, 180, g_emblem_swatch_colors[c1]);
				menu_draw_unicode_text_scaled_vcentered(392, 412, 194.0f, small_font, 0.62f, &muted_col, L"S");
				menu_draw_quad_rect(412, 188, 428, 200, g_emblem_swatch_colors[c2]);
				menu_draw_unicode_text_scaled_vcentered(392, 412, 214.0f, small_font, 0.62f, &muted_col, L"BG");
				menu_draw_quad_rect(412, 208, 428, 220, g_emblem_swatch_colors[c3]);

				/* Collection Pill + Title + Status */
				menu_draw_quad_rect(384, 258, 502, 274, sel_s2 ? 0xCC222E4E : (sel_h3 ? 0xCC12304C : 0xCC1C2648));
				menu_draw_unicode_text_scaled_vcentered(388, 498, 266.0f, small_font, 0.66f, &lbl_col,
					sel_s2 ? L"SEASON 2" : (sel_h3 ? L"HALO 3 CLASSIC" : L"HALO 4 CLASSIC"));
				menu_draw_quad_rect(508, 258, 590, 274, 0xCC0D281CUL);
				menu_draw_unicode_text_scaled_vcentered(512, 586, 266.0f, small_font, 0.64f, &gold_col, L"MULTI-LAYER");

				menu_draw_unicode_text_scaled_vcentered(384, 590, 290.0f, large_font, 0.82f, &white_col,
					g_emblem_fg_names[sel_fg]);
				menu_draw_unicode_text_scaled_vcentered(384, 590, 310.0f, small_font, 0.72f,
					sel_equipped ? &green_col : &lbl_col,
					sel_equipped ? L"UNLOCKED & EQUIPPED" : L"UNLOCKED - CLICK TO EQUIP");
				menu_draw_unicode_text_scaled_vcentered(384, 590, 336.0f, small_font, 0.64f, &muted_col,
					L"ARROWS/WHEEL TO BROWSE | Q/E FILTER");

				/* Bottom EQUIP & BACK buttons */
				menu_draw_quad_rect(384, 364, 482, 390, 0xD8144674UL);
				menu_draw_quad_rect(384, 364, 482, 365, 0xFF56D4FFUL);
				menu_draw_quad_rect(384, 389, 482, 390, 0xFF56D4FFUL);
				menu_draw_unicode_text_scaled_vcentered(388, 478, 377.0f, small_font, 0.78f, &white_col, L"EQUIP");

				menu_draw_quad_rect(492, 364, 590, 390, 0xC00B1C30UL);
				menu_draw_quad_rect(492, 364, 590, 365, 0xAA2896FFUL);
				menu_draw_quad_rect(492, 389, 590, 390, 0xAA2896FFUL);
				menu_draw_unicode_text_scaled_vcentered(496, 586, 377.0f, small_font, 0.78f, &white_col, L"BACK");
			}
			else if (profile_list.step == PROFILE_STEP_ARMOR)
			{
				static char const *const s_sp_presets[FABER_SPARTAN_PRESET_COUNT] =
				{
					"Mk V Standard", "ODST Drop", "CQB Breacher", "Recon Stealth", "Legendary Cmdr"
				};
				short species = (short)PIN(profile_list.armor.species, 0, FABER_SPECIES_COUNT - 1);
				short r;
				real_argb_color lbl_col = { 1.0f, 0.45f, 0.78f, 1.0f };
				real_argb_color white_col = { 1.0f, 0.96f, 0.98f, 1.0f };
				real_argb_color gold_col = { 1.0f, 1.0f, 0.80f, 0.28f };
				real_argb_color green_col = { 1.0f, 0.35f, 0.92f, 0.55f };
				real_argb_color lock_col = { 1.0f, 1.0f, 0.44f, 0.28f };
				real_argb_color muted_col = { 1.0f, 0.68f, 0.78f, 0.90f };
				char req_buf[128] = "";
				boolean loadout_ok = armor_hall_loadout_unlocked(sel_index, &profile_list.armor, req_buf, sizeof(req_buf));

				/* Outer Glass Panel */
				menu_draw_quad_rect(32, 50, 608, 412, 0xEE050C18UL);
				menu_draw_quad_rect(32, 50, 608, 51, 0xCC2896FFUL);
				menu_draw_quad_rect(32, 411, 608, 412, 0xCC2896FFUL);
				menu_draw_quad_rect(32, 50, 33, 412, 0xCC2896FFUL);
				menu_draw_quad_rect(607, 50, 608, 412, 0xCC2896FFUL);

				/* Left Customization Panel */
				menu_draw_quad_rect(38, 54, 368, 404, 0xAA040A14UL);

				/* Species Toggle Pills (SPARTAN-II vs SANGHEILI ELITE) */
				for (r = 0; r < 2; r++)
				{
					short bx0 = (r == 0) ? 42 : 204;
					short bx1 = (r == 0) ? 198 : 364;
					boolean act = (species == r);
					menu_draw_quad_rect(bx0, 56, bx1, 74, act ? 0xD8144674UL : 0xB0091828UL);
					menu_draw_quad_rect(bx0, 56, bx1, 57, act ? 0xFF56D4FFUL : 0x882896FFUL);
					menu_draw_unicode_text_scaled_vcentered((short)(bx0 + 4), (short)(bx1 - 4), 65.0f,
						small_font, 0.68f, act ? &white_col : &lbl_col,
						(r == 0) ? L"SPARTAN-II [Q/E]" : L"SANGHEILI ELITE");
				}

				/* OpenCE Compatibility Badge */
				menu_draw_quad_rect(42, 76, 364, 90, 0xCC0A281EUL);
				menu_draw_unicode_text_scaled_vcentered(46, 360, 83.0f, small_font, 0.60f, &green_col,
					L"100% OPENCE CROSS-PLAY COMPATIBLE (CLIENT RENDER)");

				/* Interactive Armor Rows (14 for Spartan-II, 10 for Sangheili Elite) */
				{
					short row_cnt = armor_hall_row_count(species);
					for (r = 0; r < row_cnt; r++)
					{
						short lr = armor_hall_logical_row(species, r);
						short ry0 = (short)(94 + r * 19);
						short ry1 = (short)(ry0 + 18);
						boolean foc = (profile_list.armor_cursor == r);
						wchar_t left_w[32];
						wchar_t right_w[48];
						short swatch_color_idx = -1;

						menu_draw_quad_rect(42, ry0, 364, ry1, foc ? 0xD8143F68UL : ((r & 1) ? 0x90071222UL : 0x70050E1CUL));
						if (foc)
						{
							menu_draw_quad_rect(42, ry0, 364, (short)(ry0 + 1), 0xFF72E2FFUL);
							menu_draw_quad_rect(42, (short)(ry1 - 1), 364, ry1, 0xFF72E2FFUL);
						}

						left_w[0] = 0;
						right_w[0] = 0;
						if (lr == 0)
						{
							ustrncpy(left_w, L"SPECIES", NUMBEROF(left_w) - 1);
							ustrncpy(right_w, (species == _faber_species_elite) ? L"< SANGHEILI ELITE >" : L"< SPARTAN-II >", NUMBEROF(right_w) - 1);
						}
						else if (lr == 1)
						{
							char const *pname = (species == _faber_species_elite)
								? faber_armor_elite_preset_name(profile_list.armor.elite_preset)
								: s_sp_presets[PIN(profile_list.armor.spartan_preset, 0, FABER_SPARTAN_PRESET_COUNT - 1)];
							char tmp[48];
							ustrncpy(left_w, L"PRESET", NUMBEROF(left_w) - 1);
							snprintf(tmp, sizeof(tmp), "< %s >", pname ? pname : "Standard");
							text_widen(right_w, NUMBEROF(right_w), tmp);
						}
						else if (lr >= 2 && lr <= 9)
						{
							short slot = (short)(lr - 2);
							char const *sname = faber_armor_slot_name(species, slot);
							char const *pname = faber_armor_perm_name(species, slot, profile_list.armor.region_perms[slot]);
							char tmp[48];
							text_widen(left_w, NUMBEROF(left_w), sname ? sname : "SLOT");
							snprintf(tmp, sizeof(tmp), "< %s >", pname ? pname : "Standard");
							text_widen(right_w, NUMBEROF(right_w), tmp);
						}
						else if (lr == 10)
						{
							swatch_color_idx = (short)PIN(profile_list.armor.primary_color, 0, FIREFIGHT_EMBLEM_COLOR_COUNT - 1);
							ustrncpy(left_w, L"PRIMARY COLOR", NUMBEROF(left_w) - 1);
							usnprintf(right_w, NUMBEROF(right_w) - 1, L"< %s >", g_halo_color_names[swatch_color_idx]);
						}
						else if (lr == 11)
						{
							swatch_color_idx = (short)PIN(profile_list.armor.secondary_color, 0, FIREFIGHT_EMBLEM_COLOR_COUNT - 1);
							ustrncpy(left_w, L"SECONDARY COLOR", NUMBEROF(left_w) - 1);
							usnprintf(right_w, NUMBEROF(right_w) - 1, L"< %s >", g_halo_color_names[swatch_color_idx]);
						}
						else if (lr == 12)
						{
							swatch_color_idx = (short)PIN(profile_list.armor.visor_color, 0, FIREFIGHT_EMBLEM_COLOR_COUNT - 1);
							ustrncpy(left_w, (species == _faber_species_elite) ? L"PLASMA GLOW" : L"VISOR TINT", NUMBEROF(left_w) - 1);
							usnprintf(right_w, NUMBEROF(right_w) - 1, L"< %s >", g_halo_color_names[swatch_color_idx]);
						}
						else
						{
							short c_idx = firefight_stats_get_country_code_idx(sel_index);
							char tmp[48];
							ustrncpy(left_w, L"NATIONALITY", NUMBEROF(left_w) - 1);
							snprintf(tmp, sizeof(tmp), "< %s [%s] >",
								firefight_stats_country_name_str(c_idx), firefight_stats_country_code_str(c_idx));
							text_widen(right_w, NUMBEROF(right_w), tmp);
						}

						menu_draw_unicode_text_scaled_vcentered(48, 178, (real)ry0 + 9.0f, small_font, 0.68f,
							foc ? &white_col : &lbl_col, left_w);
						if (swatch_color_idx >= 0)
						{
							real_rgb_color sw_rgb = player_profile_get_rgb_color(PIN(swatch_color_idx, 0, COLOR_COUNT - 1));
							pixel32 sw_argb = (0xFFU << 24) |
								((unsigned long)(PIN((long)(sw_rgb.red * 255.0f + 0.5f), 0L, 255L)) << 16) |
								((unsigned long)(PIN((long)(sw_rgb.green * 255.0f + 0.5f), 0L, 255L)) << 8) |
								(unsigned long)(PIN((long)(sw_rgb.blue * 255.0f + 0.5f), 0L, 255L));
							menu_draw_quad_rect(180, (short)(ry0 + 3), 194, (short)(ry1 - 3), sw_argb);
						}
						menu_draw_unicode_text_scaled_vcentered(198, 360, (real)ry0 + 9.0f, small_font, 0.68f,
							foc ? &white_col : &muted_col, right_w);
					}
				}

				/* Xbox Elite Auto-Extraction Bar + Re-scan Button */
				{
					char const *xstat = faber_armor_xbox_status_text();
					wchar_t xw[64];
					text_widen(xw, NUMBEROF(xw), xstat ? xstat : "Xbox Elite donor ready");
					menu_draw_quad_rect(42, 372, 158, 398, 0xC80F2D4AUL);
					menu_draw_quad_rect(42, 372, 158, 373, 0xFF3CB4FFUL);
					menu_draw_unicode_text_scaled_vcentered(46, 154, 385.0f, small_font, 0.66f, &white_col, L"RE-SCAN XBOX");
					menu_draw_unicode_text_scaled_vcentered(164, 364, 385.0f, small_font, 0.62f,
						faber_armor_xbox_elites_ready() ? &green_col : &gold_col, xw);
				}

				/* Right Armor Showcase Preview */
				menu_draw_quad_rect(376, 54, 602, 404, 0xD8071324UL);
				menu_draw_quad_rect(376, 54, 602, 55, 0xCC2896FFUL);
				if (!menu_chief_draw_loadout(380, 58, 598, 280, &profile_list.armor, TRUE))
				{
					menu_draw_unicode_text_scaled_vcentered(388, 590, 169.0f, small_font, 0.68f, &lbl_col,
						L"LOADING 3D MODEL...");
				}
				firefight_draw_player_emblem(384, 64, 28, &sel_emblem, 1.0f);
				firefight_draw_mcc_rank_icon(566, 64, 28, t_num, r_in_tour, 1.0f);

				/* 3D Showcase Interactive Controls: < TURN | WEAPON [R] | TURN > */
				{
					char const *wname = menu_chief_current_weapon_name(species);
					wchar_t wlabel[32];
					text_widen(wlabel, NUMBEROF(wlabel), wname ? wname : "WEAPON [R]");

					menu_draw_quad_rect(384, 282, 438, 300, 0xC00B1E34UL);
					menu_draw_quad_rect(384, 282, 438, 283, 0x993CB4FFUL);
					menu_draw_unicode_text_scaled_vcentered(386, 436, 291.0f, small_font, 0.56f, &lbl_col, L"< TURN");

					menu_draw_quad_rect(442, 282, 536, 300, 0xC8102A48UL);
					menu_draw_quad_rect(442, 282, 536, 283, 0xCC56D4FFUL);
					menu_draw_unicode_text_scaled_vcentered(444, 534, 291.0f, small_font, 0.54f, &white_col, wlabel);

					menu_draw_quad_rect(540, 282, 594, 300, 0xC00B1E34UL);
					menu_draw_quad_rect(540, 282, 594, 283, 0x993CB4FFUL);
					menu_draw_unicode_text_scaled_vcentered(542, 592, 291.0f, small_font, 0.56f, &lbl_col, L"TURN >");
				}

				/* Unlock & Status Card */
				menu_draw_quad_rect(384, 306, 594, 364, 0xB8040B16UL);
				menu_draw_quad_rect(384, 306, 594, 308, loadout_ok ? 0xFF3CE07AUL : 0xFFFF6838UL);
				if (loadout_ok)
				{
					menu_draw_unicode_text_scaled_vcentered(392, 586, 320.0f, small_font, 0.74f, &green_col, L"UNLOCKED & READY TO EQUIP");
					menu_draw_unicode_text_scaled_vcentered(392, 586, 342.0f, small_font, 0.62f, &muted_col,
						menu_chief_species_ready(species)
							? L"3D live preview ready (A/D turn, R weapon)"
							: ((species == _faber_species_elite)
								? L"Loading Sangheili 3D donor model..."
								: L"Loading 3D donor model..."));
				}
				else
				{
					menu_draw_unicode_text_scaled_vcentered(392, 586, 318.0f, small_font, 0.72f, &lock_col, L"LOCKED LOADOUT");
					menu_draw_wrapped_text(392, 330, 586, 2, 14, small_font, 0.68f, &white_col, req_buf);
				}

				/* SAVE & EQUIP / BACK buttons */
				menu_draw_quad_rect(384, 372, 486, 398, loadout_ok ? 0xD8144674UL : 0x88141E28UL);
				menu_draw_quad_rect(384, 372, 486, 373, loadout_ok ? 0xFF56D4FFUL : 0x66405060UL);
				menu_draw_unicode_text_scaled_vcentered(388, 482, 385.0f, small_font, 0.72f,
					loadout_ok ? &white_col : &muted_col, L"SAVE & EQUIP");

				menu_draw_quad_rect(494, 372, 594, 398, 0xC00B1C30UL);
				menu_draw_quad_rect(494, 372, 594, 373, 0xAA2896FFUL);
				menu_draw_unicode_text_scaled_vcentered(498, 590, 385.0f, small_font, 0.72f, &white_col, L"BACK");
			}
			else
			{
				struct faber_armor_loadout sel_ar;
				short sp_color = (profile_list.step == PROFILE_STEP_COLOR) ?
					color_list.color : profile_list.profiles[profile_list.chosen].primary_color_index;
				sp_color = (short)PIN(sp_color, 0, COLOR_COUNT - 1);
				faber_armor_get_loadout(sel_index, &sel_ar);
				sel_ar.primary_color = (byte)sp_color;
				if (!menu_chief_draw_loadout(436, 108, 586, 396, &sel_ar, (profile_list.step != PROFILE_STEP_SELECT)))
				{
					real_argb_color load_col = { 1.0f, 0.45f, 0.78f, 1.0f };
					menu_draw_unicode_text_scaled_vcentered(438, 584, 252.0f, small_font, 0.64f, &load_col,
						L"LOADING 3D MODEL...");
				}
				/* Draw Custom Emblem & MCC Rank Icon in the top corners of the Spartan preview box */
				firefight_draw_player_emblem(435, 108, 28, &sel_emblem, 1.0f);
				firefight_draw_mcc_rank_icon(553, 108, 28, t_num, r_in_tour, 1.0f);
			}
		}
	}
	else if (named(screen, "color_select_list_2", 0) || named(screen, "color_select_list", 0))
	{
		short ci = (short)PIN(color_list.color, 0, COLOR_COUNT - 1);
		if (!menu_chief_draw(436, 108, 586, 396, ci, TRUE))
		{
			real_argb_color load_col = { 1.0f, 0.45f, 0.78f, 1.0f };
			menu_draw_unicode_text_scaled_vcentered(438, 584, 252.0f, small_font, 0.64f, &load_col,
				L"LOADING 3D MODEL...");
		}
	}

	/* 3. Bot & Scoring Options Screen: Live Campaign / Firefight Score Multiplier Display */
	if (named(screen, "bots_options_menu", 0))
	{
		struct widget_instance *list = named(screen, "bots_options_menu", 0);
		boolean pve_bots = campaign_bots_screen_active || hosting_cooperative() ||
			(gametype_edit.setup && gametype_edit.setup_variant.game_engine_index == game_engine_firefight);

		if (pve_bots)
		{
			struct widget_instance *count_sp = named(list, "bots_count_spinner", 0);
			struct widget_instance *skill_sp = named(list, "bots_skill_spinner", 0);
			struct widget_instance *score_sp = named(list, "bots_scoring_spinner", 0);
			short bot_cnt = count_sp ? PIN(count_sp->parameters.list.selected_index, 0, 3) : 0;
			short bot_sk = skill_sp ? PIN(skill_sp->parameters.list.selected_index, 0, 3) : 1;
			boolean score_on = score_sp ? (score_sp->parameters.list.selected_index == 0) :
				(config_boolean("game.campaign_score") != 0);
			short diff = campaign_bots_screen_active ? PIN(campaign_pending.difficulty, 0, 3) :
				(!hosting_cooperative() && gametype_edit.setup &&
				 gametype_edit.setup_variant.game_engine_index == game_engine_firefight) ?
				PIN(gametype_edit.setup_variant.game_engine_variant.firefight.difficulty, 0, 3) :
				PIN(main_get_difficulty(), 0, 3);
			float diff_mult = campaign_score_difficulty_multiplier_for(diff);
			float skull_mult = (!hosting_cooperative() && gametype_edit.setup &&
				gametype_edit.setup_variant.game_engine_index == game_engine_firefight) ? 1.0f :
				campaign_score_skulls_multiplier();
			float base_mult = diff_mult * skull_mult;
			float bot_pen = (bot_cnt > 0) ? bots_difficulty_multiplier_penalty(bot_sk) : 0.0f;
			float final_mult = (base_mult <= 0.0f) ? 0.0f : MAX(0.0f, base_mult - bot_pen);
			real_argb_color cyan_col = { 1.0f, 0.16f, 0.59f, 1.0f };
			real_argb_color white_col = { 1.0f, 0.95f, 0.98f, 1.0f };
			real_argb_color warn_col = { 1.0f, 1.0f, 0.55f, 0.25f };
			real_argb_color green_col = { 1.0f, 0.45f, 0.95f, 0.65f };
			char buf_a[96], buf_b[96], buf_c[96];
			wchar_t wbuf[96];

			firefight_draw_ce_rounded_box(54, 174, 566, 260, 0, 1.0f, 0xFFFFFFFFUL, 0xCC061326UL, 0xFF2896FFUL);

			snprintf(buf_a, sizeof(buf_a), "BASE MULTIPLIER (DIFFICULTY %.2fX * SKULLS %.2fX): %.2fX",
				diff_mult, skull_mult, base_mult);
			text_widen(wbuf, NUMBEROF(wbuf), buf_a);
			menu_draw_unicode_text(68, 182, 554, 202, small_font, 0, &cyan_col, wbuf);

			if (bot_cnt > 0)
			{
				static char const *const sk_names[4] = { "EASY", "NORMAL", "HEROIC", "LEGENDARY" };
				snprintf(buf_b, sizeof(buf_b), "BOT MODIFIER (%d %s %s): -%.1fX",
					(int)bot_cnt, sk_names[bot_sk], bot_cnt == 1 ? "BOT" : "BOTS", bot_pen);
				text_widen(wbuf, NUMBEROF(wbuf), buf_b);
				menu_draw_unicode_text(68, 205, 554, 225, small_font, 0, &warn_col, wbuf);
			}
			else
			{
				text_widen(wbuf, NUMBEROF(wbuf), "BOT MODIFIER (NO BOTS): -0.0X");
				menu_draw_unicode_text(68, 205, 554, 225, small_font, 0, &green_col, wbuf);
			}

			if (!score_on)
			{
				text_widen(wbuf, NUMBEROF(wbuf), "CAMPAIGN SCORE MULTIPLIER: OFF (0.00X)");
				menu_draw_unicode_text(68, 230, 554, 252, large_font, 0, &warn_col, wbuf);
			}
			else
			{
				snprintf(buf_c, sizeof(buf_c), "CAMPAIGN SCORE MULTIPLIER: %.2fX", final_mult);
				text_widen(wbuf, NUMBEROF(wbuf), buf_c);
				menu_draw_unicode_text(68, 230, 554, 252, large_font, 0, &white_col, wbuf);
			}
		}
	}

	/* 4. Redesigned Scrollable SKULLS Menu (4x4 Skull Icon Grid + Showcase Pedestal & How to Unlock) */
	if (named(screen, "header_skulls", 0) || named(screen, "skull_anger", 0))
	{
		static wchar_t const *const s_sk_tabs[5] =
		{
			L"ALL (40)", L"LEGENDARY (10)", L"ELITE (9)", L"FIREFIGHT (10)", L"MILESTONES (11)"
		};
		static short const s_sk_tab_x0[5] = { 32, 106, 224, 310, 420 };
		static short const s_sk_tab_x1[5] = { 100, 218, 304, 414, 540 };
		static short const s_sk_col_x[4] = { 36, 114, 192, 270 };
		static wchar_t const *const s_sk_btns[4] =
		{
			L"TOGGLE ALL", L"CLEAR ALL", L"OK / CONTINUE", L"BACK"
		};
		static short const s_sk_btn_x0[4] = { 36, 176, 326, 488 };
		static short const s_sk_btn_x1[4] = { 166, 306, 478, 604 };
		short filtered[NUMBER_OF_SKULLS];
		short cnt = skulls_ui_collect(skulls_ui.tab, filtered);
		short total_rows = (short)((cnt + 3) / 4);
		struct skull_set unlocked = skulls_unlocked_set();
		long skulls_bmp_tag = tag_loaded(BITMAP_GROUP_TAG, "pc\\skulls\\icons");
		long skulls_on_tag = tag_loaded(BITMAP_GROUP_TAG, "pc\\skulls\\icons_on");
		long skulls_lg_tag = tag_loaded(BITMAP_GROUP_TAG, "pc\\skulls\\large");
		long skulls_lg_on_tag = tag_loaded(BITMAP_GROUP_TAG, "pc\\skulls\\large_on");
		short unlocked_cnt = 0;
		short active_cnt = 0;
		int s_i;
		short r, c, i;
		short sel_skull;
		struct skull_unlock_info sel_info;
		boolean sel_unlocked, sel_active;
		real mult_val = campaign_score_skulls_multiplier_for_set(&skulls_menu_set);
		real_argb_color hdr_col = { 1.0f, 0.18f, 0.62f, 1.0f };
		real_argb_color lbl_col = { 1.0f, 0.45f, 0.78f, 1.0f };
		real_argb_color white_col = { 1.0f, 0.96f, 0.98f, 1.0f };
		real_argb_color gold_col = { 1.0f, 1.0f, 0.80f, 0.28f };
		real_argb_color green_col = { 1.0f, 0.35f, 0.92f, 0.55f };
		real_argb_color lock_col = { 1.0f, 1.0f, 0.44f, 0.28f };
		real_argb_color muted_col = { 1.0f, 0.68f, 0.78f, 0.90f };

		for (s_i = 0; s_i < NUMBER_OF_SKULLS; s_i++)
		{
			if (skull_set_has(&unlocked, s_i))
				unlocked_cnt++;
			if (skull_set_has(&skulls_menu_set, s_i))
				active_cnt++;
		}

		/* Full dark glass panel */
		menu_draw_quad_rect(24, 16, 616, 464, 0xEE050C18UL);
		menu_draw_quad_rect(24, 16, 616, 17, 0xCC2896FFUL);
		menu_draw_quad_rect(24, 463, 616, 464, 0xCC2896FFUL);
		menu_draw_quad_rect(24, 16, 25, 464, 0xCC2896FFUL);
		menu_draw_quad_rect(615, 16, 616, 464, 0xCC2896FFUL);

		/* Header + Status Chips */
		menu_draw_unicode_text(34, 19, 260, 47, large_font, 0, &hdr_col, L"SKULLS");
		menu_draw_quad_rect(34, 45, 220, 47, 0xAA2896FFUL);

		{
			char chip_a[32], chip_b[32], chip_c[32];
			wchar_t wchip[40];

			snprintf(chip_a, sizeof(chip_a), "ACTIVE: %d", (int)active_cnt);
			text_widen(wchip, NUMBEROF(wchip), chip_a);
			menu_draw_quad_rect(268, 23, 358, 43, 0xC80D2B48UL);
			menu_draw_quad_rect(268, 23, 358, 24, 0xFF3CB4FFUL);
			menu_draw_unicode_text_scaled_vcentered(272, 354, 33.0f, small_font, 0.72f, &lbl_col, wchip);

			snprintf(chip_b, sizeof(chip_b), "UNLOCKED: %d / 40", (int)unlocked_cnt);
			text_widen(wchip, NUMBEROF(wchip), chip_b);
			menu_draw_quad_rect(366, 23, 496, 43, 0xC80A261AUL);
			menu_draw_quad_rect(366, 23, 496, 24, 0xFF3CE07AUL);
			menu_draw_unicode_text_scaled_vcentered(370, 492, 33.0f, small_font, 0.72f, &green_col, wchip);

			snprintf(chip_c, sizeof(chip_c), "SCORE: %.2fX", mult_val);
			text_widen(wchip, NUMBEROF(wchip), chip_c);
			menu_draw_quad_rect(504, 23, 604, 43, 0xC82A2008UL);
			menu_draw_quad_rect(504, 23, 604, 24, 0xFFFFCA48UL);
			menu_draw_unicode_text_scaled_vcentered(508, 600, 33.0f, small_font, 0.72f, &gold_col, wchip);
		}

		/* 5 Category Filter Pills */
		for (i = 0; i < 5; i++)
		{
			boolean active = (skulls_ui.tab == i);
			menu_draw_quad_rect(s_sk_tab_x0[i], 52, s_sk_tab_x1[i], 72, active ? 0xD814426EUL : 0xB0091828UL);
			menu_draw_quad_rect(s_sk_tab_x0[i], 52, s_sk_tab_x1[i], 53, active ? 0xFF56D4FFUL : 0x882896FFUL);
			menu_draw_quad_rect(s_sk_tab_x0[i], 71, s_sk_tab_x1[i], 72, active ? 0xFF56D4FFUL : 0x882896FFUL);
			menu_draw_unicode_text_scaled_vcentered((short)(s_sk_tab_x0[i] + 4), (short)(s_sk_tab_x1[i] - 4),
				62.0f, small_font, 0.68f, active ? &white_col : &lbl_col, s_sk_tabs[i]);
		}
		menu_draw_unicode_text(544, 54, 608, 72, small_font, 1, &muted_col, L"Q / E");

		/* Left 4x4 Scrollable Skull Icon Grid */
		menu_draw_quad_rect(32, 80, 360, 402, 0xAA040A14UL);
		for (r = 0; r < 4; r++)
		{
			for (c = 0; c < 4; c++)
			{
				short idx = (short)((skulls_ui.scroll + r) * 4 + c);
				short tx0, ty0, tx1, ty1;
				short sk_id;
				boolean sk_unl, sk_act, sk_foc;
				wchar_t sk_name[36];

				if (idx >= cnt)
					continue;
				sk_id = filtered[idx];
				tx0 = s_sk_col_x[c];
				tx1 = (short)(tx0 + 72);
				ty0 = (short)(86 + r * 78);
				ty1 = (short)(ty0 + 72);
				sk_unl = skull_set_has(&unlocked, sk_id);
				sk_act = skull_set_has(&skulls_menu_set, sk_id);
				sk_foc = (skulls_ui.focus_bar < 0 && idx == skulls_ui.cursor);

				menu_draw_quad_rect(tx0, ty0, tx1, ty1,
					sk_act ? 0xDD0E2B48UL : (sk_unl ? 0xCC0A1828UL : 0xAA060C14UL));
				{
					pixel32 brd = sk_foc ? 0xFF72E2FFUL :
						(sk_act ? 0xFF3CB4FFUL : (sk_unl ? 0x882868A8UL : 0x553A4A5AUL));
					short bw = sk_foc ? 2 : 1;
					menu_draw_quad_rect(tx0, ty0, tx1, (short)(ty0 + bw), brd);
					menu_draw_quad_rect(tx0, (short)(ty1 - bw), tx1, ty1, brd);
					menu_draw_quad_rect(tx0, ty0, (short)(tx0 + bw), ty1, brd);
					menu_draw_quad_rect((short)(tx1 - bw), ty0, tx1, ty1, brd);
				}

				if (skulls_bmp_tag != NONE || skulls_on_tag != NONE)
				{
					long tile_tag = (sk_act && sk_unl && skulls_on_tag != NONE) ? skulls_on_tag : skulls_bmp_tag;
					struct bitmap_data *sk_bmp = (tile_tag != NONE) ? bitmap_group_try_and_get_bitmap(tile_tag, sk_id) : NULL;
					if (!sk_bmp && skulls_bmp_tag != NONE)
						sk_bmp = bitmap_group_try_and_get_bitmap(skulls_bmp_tag, sk_id);
					if (sk_bmp)
					{
						rectangle2d ir;
						ir.x0 = (short)(tx0 + 14);
						ir.y0 = (short)(ty0 + 6);
						ir.x1 = (short)(tx0 + 58);
						ir.y1 = (short)(ty0 + 50);
						draw_bitmap_in_rect(sk_bmp, &ir, NULL, NULL,
							sk_unl ? 0xFFFFFFFFUL : 0x58708090UL, NULL, TRUE);
					}
				}

				if (!sk_unl)
				{
					menu_draw_quad_rect((short)(tx1 - 30), (short)(ty0 + 3), (short)(tx1 - 3), (short)(ty0 + 13), 0xCC280E08UL);
					menu_draw_unicode_text_scaled_vcentered((short)(tx1 - 29), (short)(tx1 - 4),
						(real)ty0 + 8.0f, small_font, 0.50f, &lock_col, L"LOCK");
				}

				text_widen(sk_name, NUMBEROF(sk_name), skull_descriptions[sk_id].label);
				menu_draw_unicode_text_scaled_vcentered((short)(tx0 + 3), (short)(tx1 - 3),
					(real)ty1 - 11.0f, small_font, 0.58f,
					sk_unl ? (sk_foc ? &white_col : &lbl_col) : &muted_col, sk_name);
			}
		}
		if (total_rows > 4)
		{
			short max_scroll = (short)(total_rows - 4);
			short trk_h = 306;
			short th_h = (short)MAX(28, (trk_h * 4) / total_rows);
			short th_y = (short)(86 + ((trk_h - th_h) * skulls_ui.scroll) / MAX(1, max_scroll));
			menu_draw_quad_rect(352, 86, 357, 392, 0x88102030UL);
			menu_draw_quad_rect(352, th_y, 357, (short)(th_y + th_h), 0xFF38A8FFUL);
		}

		/* Right Showcase Pedestal & Unlock Card */
		sel_skull = (cnt > 0) ? filtered[PIN(skulls_ui.cursor, 0, cnt - 1)] : 0;
		skulls_get_unlock_info(sel_skull, &sel_info);
		sel_unlocked = skull_set_has(&unlocked, sel_skull);
		sel_active = skull_set_has(&skulls_menu_set, sel_skull);

		menu_draw_quad_rect(368, 80, 606, 402, 0xD8071324UL);
		menu_draw_quad_rect(368, 80, 606, 81, 0xCC2896FFUL);
		menu_draw_quad_rect(368, 401, 606, 402, 0xCC2896FFUL);
		menu_draw_quad_rect(368, 80, 369, 402, 0xCC2896FFUL);
		menu_draw_quad_rect(605, 80, 606, 402, 0xCC2896FFUL);

		/* Large HD Showcase Pedestal (Map-preview proportions, lit eyes when ON) */
		menu_draw_quad_rect(374, 86, 600, 206, 0xC8091B30UL);
		{
			long hero_tag = sel_active
				? (skulls_lg_on_tag != NONE ? skulls_lg_on_tag : (skulls_on_tag != NONE ? skulls_on_tag : skulls_bmp_tag))
				: (skulls_lg_tag != NONE ? skulls_lg_tag : skulls_bmp_tag);
			struct bitmap_data *hero_bmp = (hero_tag != NONE) ? bitmap_group_try_and_get_bitmap(hero_tag, sel_skull) : NULL;
			if (!hero_bmp && skulls_bmp_tag != NONE)
				hero_bmp = bitmap_group_try_and_get_bitmap(skulls_bmp_tag, sel_skull);
			if (hero_bmp)
			{
				short max_h = 94;
				short draw_h = max_h;
				short draw_w = (hero_bmp->height > 0 && hero_bmp->width > 0)
					? (short)PIN(((long)hero_bmp->width * draw_h) / hero_bmp->height, 64L, 212L)
					: draw_h;
				short cx = 487;
				rectangle2d hr;
				hr.x0 = (short)(cx - draw_w / 2);
				hr.y0 = 89;
				hr.x1 = (short)(hr.x0 + draw_w);
				hr.y1 = (short)(hr.y0 + draw_h);
				menu_draw_quad_rect((short)(hr.x0 - 4), (short)(hr.y0 - 2), (short)(hr.x1 + 4), (short)(hr.y1 + 2),
					sel_active ? 0x552896FFUL : (sel_unlocked ? 0x382868A8UL : 0x28303844UL));
				draw_bitmap_in_rect(hero_bmp, &hr, NULL, NULL,
					sel_unlocked ? 0xFFFFFFFFUL : 0x788090A0UL, NULL, TRUE);
			}
		}
		{
			wchar_t hero_name[48];
			text_widen(hero_name, NUMBEROF(hero_name), skull_descriptions[sel_skull].label);
			menu_draw_unicode_text_scaled_centered(378, 596, 194.5f, large_font, 0.80f, &white_col, hero_name);
		}
		menu_draw_quad_rect(536, 90, 596, 104,
			sel_active ? 0xD80A3018UL : (sel_unlocked ? 0xD8102840UL : 0xD8301008UL));
		menu_draw_unicode_text_scaled_vcentered(538, 594, 97.0f, small_font, 0.56f,
			sel_active ? &green_col : (sel_unlocked ? &lbl_col : &lock_col),
			sel_active ? L"ACTIVE" : (sel_unlocked ? L"UNLOCKED" : L"LOCKED"));

		/* Badges Row */
		{
			wchar_t cat_w[32];
			text_widen(cat_w, NUMBEROF(cat_w), sel_info.category_label ? sel_info.category_label : "SKULL");
			menu_draw_quad_rect(374, 210, 466, 226, 0xCC12304CUL);
			menu_draw_unicode_text_scaled_vcentered(378, 462, 218.0f, small_font, 0.62f, &lbl_col, cat_w);
			if (sel_info.has_achievement)
			{
				menu_draw_quad_rect(472, 210, 540, 226, 0xCC332208UL);
				menu_draw_unicode_text_scaled_vcentered(475, 537, 218.0f, small_font, 0.60f, &gold_col, L"+ACHIEVEMENT");
			}
			if (sel_info.disables_achievements)
			{
				menu_draw_quad_rect(544, 210, 600, 226, 0xCC3A1010UL);
				menu_draw_unicode_text_scaled_vcentered(546, 598, 218.0f, small_font, 0.58f, &lock_col, L"NO ACHS");
			}
		}

		/* Effect Box */
		menu_draw_quad_rect(374, 230, 600, 288, 0xB8040B16UL);
		menu_draw_quad_rect(374, 230, 600, 232, 0xFF2896FFUL);
		menu_draw_unicode_text_scaled_vcentered(382, 592, 240.0f, small_font, 0.66f, &lbl_col, L"EFFECT");
		menu_draw_wrapped_text(382, 250, 592, 3, 12, small_font, 0.70f, &white_col,
			skull_descriptions[sel_skull].description);

		/* HOW TO UNLOCK Card + Progress Bar */
		menu_draw_quad_rect(374, 292, 600, 398, 0xB8040B16UL);
		menu_draw_quad_rect(374, 292, 600, 294, sel_unlocked ? 0xFF3CE07AUL : 0xFFFF6838UL);
		menu_draw_unicode_text_scaled_vcentered(382, 496, 302.0f, small_font, 0.66f, &lbl_col, L"HOW TO UNLOCK");
		{
			long safe_tgt = MAX(1L, sel_info.progress_target);
			long cl_cur = PIN(sel_info.progress_cur, 0L, safe_tgt);
			long bar_w = (210L * cl_cur) / safe_tgt;
			wchar_t prog_w[40];

			usnprintf(prog_w, NUMBEROF(prog_w) - 1, L"%ld / %ld", cl_cur, safe_tgt);
			menu_draw_unicode_text(500, 295, 592, 310, small_font, 1,
				sel_unlocked ? &green_col : &white_col, prog_w);
			menu_draw_wrapped_text(382, 314, 592, 4, 13, small_font, 0.70f, &white_col,
				sel_info.how_to_unlock ? sel_info.how_to_unlock : "");
			menu_draw_quad_rect(382, 381, 592, 391, 0xFF142436UL);
			if (bar_w > 0)
				menu_draw_quad_rect(382, 381, (short)(382 + bar_w), 391, sel_unlocked ? 0xFF3CE07AUL : 0xFF3CB4FFUL);
		}

		/* Bottom Action Bar */
		for (i = 0; i < 4; i++)
		{
			boolean bfoc = (skulls_ui.focus_bar == i);
			boolean is_ok = (i == 2);
			pixel32 bg = bfoc ? 0xEE185084UL : (is_ok ? 0xD8123C66UL : 0xC00B1C30UL);
			pixel32 brd = bfoc ? 0xFF72E2FFUL : (is_ok ? 0xFF56D4FFUL : 0xAA2896FFUL);
			menu_draw_quad_rect(s_sk_btn_x0[i], 414, s_sk_btn_x1[i], 446, bg);
			menu_draw_quad_rect(s_sk_btn_x0[i], 414, s_sk_btn_x1[i], 416, brd);
			menu_draw_quad_rect(s_sk_btn_x0[i], 444, s_sk_btn_x1[i], 446, brd);
			menu_draw_unicode_text_scaled_vcentered((short)(s_sk_btn_x0[i] + 4), (short)(s_sk_btn_x1[i] - 4),
				430.0f, small_font, 0.78f, &white_col, s_sk_btns[i]);
		}
	}

	/* 5. Upgraded 6-Tab Service Record Glass Dossier */
	if (named(screen, "header_service_record", 0) || named(screen, "sr_tab_0", 0))
	{
		static wchar_t const *const s_sr_tabs[6] =
		{
			L"OVERVIEW", L"WEAPONS", L"MEDALS", L"CAMPAIGN & FF", L"ACHIEVEMENTS", L"MATCHES"
		};
		static short const s_sr_x0[6] = { 26, 118, 212, 302, 414, 530 };
		static short const s_sr_x1[6] = { 114, 208, 298, 410, 526, 614 };
		static char const *const s_weap_names[FIREFIGHT_MASTERY_WEAPON_COUNT] =
		{
			"M6D Magnum", "MA5B Assault Rifle", "M90 Shotgun", "S2 AM Sniper", "M19 Rocket",
			"Plasma Pistol", "Plasma Rifle", "Needler", "Flamethrower", "Fuel Rod Gun"
		};
		static char const *const s_camp_names[10] =
		{
			"01 Pillar of Autumn", "02 Halo", "03 Truth & Reconcil.", "04 Silent Cartographer",
			"05 Assault on C.R.", "06 343 Guilty Spark", "07 The Library",
			"08 Two Betrayals", "09 Keyes", "10 The Maw"
		};
		static char const *const s_medal_labels[38] =
		{
			"Double Kill", "Triple Kill", "Overkill", "Killtacular", "Killtrocity",
			"Killimanjaro", "Killtastrophe", "Killpocalypse", "Killionaire",
			"Killing Spree", "Killing Frenzy", "Running Riot", "Rampage", "Untouchable",
			"Invincible", "Inconceivable", "Unfrigginbelievable",
			"Shotgun Spree", "Open Season", "Sniper Spree", "Sharpshooter",
			"Splatter Spree", "Vehicular Manslaughter", "Sword Spree", "Slice N Dice",
			"Stick", "Beat Down", "Assassin", "Headcase", "Wheelman",
			"Killjoy", "Avenger", "Extermination", "Bulltrue", "Hail Mary",
			"From The Grave", "Showstopper", "Revenge"
		};
		struct firefight_career_stats career;
		struct firefight_mcc_rank_info rk;
		struct firefight_h3_ranked_info h3;
		struct firefight_emblem_info emb;
		struct faber_armor_loadout ar;
		short c_idx = firefight_stats_get_country_code_idx(NONE);
		char fcode[16] = "";
		char pid_str[24] = "";
		short unlocked_ach = 0, total_ach = HALO_ACHIEVEMENT_COUNT, ach_score = 0, ach_max = 1000;
		long total_medals = 0;
		real_argb_color lbl_col = { 1.0f, 0.45f, 0.78f, 1.0f };
		real_argb_color white_col = { 1.0f, 0.96f, 0.98f, 1.0f };
		real_argb_color gold_col = { 1.0f, 1.0f, 0.80f, 0.28f };
		real_argb_color green_col = { 1.0f, 0.35f, 0.92f, 0.55f };
		real_argb_color muted_col = { 1.0f, 0.68f, 0.78f, 0.90f };
		real_argb_color warn_col = { 1.0f, 1.0f, 0.50f, 0.25f };
		short i;

		firefight_stats_get_career(NONE, &career);
		firefight_stats_get_mcc_rank(NONE, &rk);
		firefight_stats_get_h3_ranked(NONE, &h3);
		firefight_stats_get_emblem(NONE, &emb);
		faber_armor_get_loadout(NONE, &ar);
		firefight_stats_get_friend_code(NONE, fcode, sizeof(fcode));
		firefight_stats_get_player_id(NONE, pid_str, sizeof(pid_str));
		firefight_stats_get_achievement_count(NONE, &unlocked_ach, &total_ach);
		firefight_stats_get_achievement_score(NONE, &ach_score, &ach_max);
		for (i = 0; i < 38; i++)
			total_medals += career.medal_counts[i] + career.mp_medal_counts[i];

		/* Full-screen Social-style black cover + opaque Halo CE Dossier backdrop */
		{
			short screen_left = (short)(-(halo_screen_width() - 640) / 2);
			short screen_right = (short)(640 + (halo_screen_width() - 640) / 2);
			menu_draw_quad_rect(screen_left, 0, screen_right, 480, 0xE4020710UL);
		}
		menu_draw_quad_rect(20, 14, 620, 466, 0xF6040C18UL);
		firefight_draw_social_box(18, 12, 604, 456, TRUE, 0.99f);
		firefight_draw_social_divider(24, 49, 616, 2, 0.92f);

		/* Top Identity Header (y=16..48) */
		firefight_draw_mcc_nameplate(26, 16, 356, 48, emb.nameplate, 0xFF2896FFUL, 1.0f);
		menu_draw_quad_rect(28, 18, 280, 46, 0x84050D1AUL);
		firefight_draw_player_emblem(30, 19, 26, &emb, 1.0f);
		firefight_draw_mcc_rank_icon(60, 19, 26, rk.tour_number > 0 ? rk.tour_number : 1, rk.rank_in_tour > 0 ? rk.rank_in_tour : 1, 1.0f);
		firefight_draw_h3_ranked_icon(90, 19, 26, h3.rank_index, 1.0f);
		if (cached_valid)
			menu_draw_unicode_text_scaled_vcentered(122, 348, 32.0f, large_font, 0.78f, &white_col, cached_profile.player_name);

		{
			char idbuf[64];
			wchar_t idw[64];
			snprintf(idbuf, sizeof(idbuf), "[%s] CODE: %s", firefight_stats_country_code_str(c_idx), fcode);
			text_widen(idw, NUMBEROF(idw), idbuf);
			firefight_draw_social_pill(364, 18, 140, 28, TRUE, 0.98f);
			menu_draw_unicode_text_scaled_vcentered(368, 500, 32.0f, small_font, 0.66f, &lbl_col, idw);

			usnprintf(idw, NUMBEROF(idw) - 1, L"%d/%dG (%d/%d)", (int)ach_score, (int)ach_max, (int)unlocked_ach, (int)total_ach);
			firefight_draw_social_pill(510, 18, 104, 28, TRUE, 0.98f);
			menu_draw_unicode_text_scaled_vcentered(514, 610, 32.0f, small_font, 0.68f, &gold_col, idw);
		}

		/* 6 Halo CE Navigation Tabs (y=52..72) */
		for (i = 0; i < 6; i++)
		{
			boolean act = (sr_dossier_tab == i);
			boolean hov = (s_sr_hover_x >= s_sr_x0[i] && s_sr_hover_x <= s_sr_x1[i] &&
				s_sr_hover_y >= 52 && s_sr_hover_y <= 72);
			firefight_draw_social_button(s_sr_x0[i], 52, (short)(s_sr_x1[i] - s_sr_x0[i]), 20, act || hov, 1.0f);
			menu_draw_unicode_text_scaled_vcentered((short)(s_sr_x0[i] + 3), (short)(s_sr_x1[i] - 3), 62.0f,
				small_font, 0.66f, act ? &white_col : (hov ? &gold_col : &lbl_col), s_sr_tabs[i]);
		}

		/* Content Frame (y=76..428) */
		menu_draw_quad_rect(26, 76, 614, 428, 0xE8040B16UL);
		firefight_draw_social_box(26, 76, 588, 352, FALSE, 0.96f);

		if (sr_dossier_tab == 0)
		{
			/* TAB 0: OVERVIEW (4-Way Separated Firefight / Social MP / Custom MP / Ranked MP K/D Cards) */
			long ff_w = career.ff_deaths > 0 ? (career.ff_kills / career.ff_deaths) : career.ff_kills;
			long ff_f = career.ff_deaths > 0 ? (((career.ff_kills % career.ff_deaths) * 100) / career.ff_deaths) : 0;
			long mp_w = career.mp_deaths > 0 ? (career.mp_kills / career.mp_deaths) : career.mp_kills;
			long mp_f = career.mp_deaths > 0 ? (((career.mp_kills % career.mp_deaths) * 100) / career.mp_deaths) : 0;
			long rk_w = career.ranked_deaths > 0 ? (career.ranked_kills / career.ranked_deaths) : career.ranked_kills;
			long rk_f = career.ranked_deaths > 0 ? (((career.ranked_kills % career.ranked_deaths) * 100) / career.ranked_deaths) : 0;
			struct firefight_gametype_stats custom;
			long cu_w;
			long cu_f;
			real_argb_color aqua_col = { 1.0f, 0.40f, 0.89f, 0.96f };
			long hrs = career.total_seconds / 3600L;
			long mins = (career.total_seconds % 3600L) / 60L;
			short pinned[4];
			char ed_pub[80] = "";
			char line[112];
			wchar_t wline[112];

			firefight_stats_get_ed25519_pubkey(NONE, ed_pub, sizeof(ed_pub));
			firefight_stats_get_custom_mp(NONE, &custom);
			cu_w = custom.deaths > 0 ? (custom.kills / custom.deaths) : custom.kills;
			cu_f = custom.deaths > 0 ? (((custom.kills % custom.deaths) * 100) / custom.deaths) : 0;

			/* Top Left: Character & Armor Summary */
			menu_draw_quad_rect(34, 84, 210, 304, 0xCC061120UL);
			firefight_draw_social_box(34, 84, 176, 220, FALSE, 0.96f);
			if (!menu_chief_draw_loadout(44, 88, 200, 248, &ar, FALSE))
				menu_draw_unicode_text_scaled_vcentered(48, 196, 168.0f, small_font, 0.58f, &lbl_col, L"LOADING 3D MODEL...");
			snprintf(line, sizeof(line), "%s (%s)",
				(ar.species == _faber_species_elite) ? "SANGHEILI" : "SPARTAN-II",
				(ar.species == _faber_species_elite) ? faber_armor_elite_preset_name(ar.elite_preset) : "Custom");
			text_widen(wline, NUMBEROF(wline), line);
			menu_draw_unicode_text_scaled_vcentered(38, 206, 260.0f, small_font, 0.62f, &lbl_col, wline);
			snprintf(line, sizeof(line), "TIME: %ldh %ldm | MEDALS: %ld", hrs, mins, total_medals);
			text_widen(wline, NUMBEROF(wline), line);
			menu_draw_unicode_text_scaled_vcentered(38, 206, 276.0f, small_font, 0.56f, &muted_col, wline);
			snprintf(line, sizeof(line), "KEY: %.18s...", ed_pub[0] ? ed_pub : pid_str);
			text_widen(wline, NUMBEROF(wline), line);
			menu_draw_unicode_text_scaled_vcentered(38, 206, 292.0f, small_font, 0.55f, &green_col, wline);

			/* Middle: Career Header + 4 Side-by-Side Mode K/D Cards */
			menu_draw_quad_rect(218, 84, 606, 176, 0xCC061120UL);
			firefight_draw_social_box(218, 84, 388, 92, FALSE, 0.96f);
			snprintf(line, sizeof(line), "MCC: %s (%s)  |  XP: %ld  |  H3: %s (%ld PTS, %ldW-%ldL)",
				rk.rank_name ? rk.rank_name : "Recruit",
				rk.tour_name ? rk.tour_name : "Tour 1",
				rk.total_xp,
				h3.rank_name ? h3.rank_name : "Recruit",
				h3.points, h3.wins, h3.losses);
			text_widen(wline, NUMBEROF(wline), line);
			menu_draw_unicode_text_scaled_vcentered(224, 600, 93.0f, small_font, 0.60f, &gold_col, wline);

			/* Card 1: Firefight PvE K/D */
			menu_draw_quad_rect(222, 105, 314, 173, 0xCC0A1B30UL);
			menu_draw_quad_rect(222, 105, 314, 107, 0xFF36A3FFUL);
			menu_draw_unicode_text_scaled_vcentered(226, 310, 114.0f, small_font, 0.54f, &lbl_col, L"FIREFIGHT PvE K/D");
			snprintf(line, sizeof(line), "%ld.%02ld", ff_w, ff_f);
			text_widen(wline, NUMBEROF(wline), line);
			menu_draw_unicode_text_scaled_vcentered(226, 310, 132.0f, large_font, 0.78f, &white_col, wline);
			snprintf(line, sizeof(line), "%ldK / %ldD (%ldA)", career.ff_kills, career.ff_deaths, career.ff_assists);
			text_widen(wline, NUMBEROF(wline), line);
			menu_draw_unicode_text_scaled_vcentered(226, 310, 150.0f, small_font, 0.52f, &muted_col, wline);
			snprintf(line, sizeof(line), "%ld Matches | %ld Sets", career.ff_matches, career.total_sets_completed);
			text_widen(wline, NUMBEROF(wline), line);
			menu_draw_unicode_text_scaled_vcentered(226, 310, 163.0f, small_font, 0.48f, &lbl_col, wline);

			/* Card 2: Social MP K/D */
			menu_draw_quad_rect(318, 105, 410, 173, 0xCC092222UL);
			menu_draw_quad_rect(318, 105, 410, 107, 0xFF34D399UL);
			menu_draw_unicode_text_scaled_vcentered(322, 406, 114.0f, small_font, 0.54f, &green_col, L"SOCIAL MP K/D");
			snprintf(line, sizeof(line), "%ld.%02ld", mp_w, mp_f);
			text_widen(wline, NUMBEROF(wline), line);
			menu_draw_unicode_text_scaled_vcentered(322, 406, 132.0f, large_font, 0.78f, &white_col, wline);
			snprintf(line, sizeof(line), "%ldK / %ldD (%ldA)", career.mp_kills, career.mp_deaths, career.mp_assists);
			text_widen(wline, NUMBEROF(wline), line);
			menu_draw_unicode_text_scaled_vcentered(322, 406, 150.0f, small_font, 0.52f, &muted_col, wline);
			snprintf(line, sizeof(line), "%ld Social Matches", career.mp_matches);
			text_widen(wline, NUMBEROF(wline), line);
			menu_draw_unicode_text_scaled_vcentered(322, 406, 163.0f, small_font, 0.48f, &green_col, wline);

			/* Card 3: Custom MP K/D (custom games, bot games among them, which the other cards leave out) */
			menu_draw_quad_rect(414, 105, 506, 173, 0xCC08202BUL);
			menu_draw_quad_rect(414, 105, 506, 107, 0xFF22D3EEUL);
			menu_draw_unicode_text_scaled_vcentered(418, 502, 114.0f, small_font, 0.54f, &aqua_col, L"CUSTOM MP K/D");
			snprintf(line, sizeof(line), "%ld.%02ld", cu_w, cu_f);
			text_widen(wline, NUMBEROF(wline), line);
			menu_draw_unicode_text_scaled_vcentered(418, 502, 132.0f, large_font, 0.78f, &white_col, wline);
			snprintf(line, sizeof(line), "%ldK / %ldD (%ldA)", custom.kills, custom.deaths, custom.assists);
			text_widen(wline, NUMBEROF(wline), line);
			menu_draw_unicode_text_scaled_vcentered(418, 502, 150.0f, small_font, 0.52f, &muted_col, wline);
			snprintf(line, sizeof(line), "%ld Custom Matches", custom.matches);
			text_widen(wline, NUMBEROF(wline), line);
			menu_draw_unicode_text_scaled_vcentered(418, 502, 163.0f, small_font, 0.48f, &aqua_col, wline);

			/* Card 4: Ranked MP K/D */
			menu_draw_quad_rect(510, 105, 602, 173, 0xCC241C0AUL);
			menu_draw_quad_rect(510, 105, 602, 107, 0xFFFFD040UL);
			menu_draw_unicode_text_scaled_vcentered(514, 598, 114.0f, small_font, 0.54f, &gold_col, L"RANKED MP K/D");
			snprintf(line, sizeof(line), "%ld.%02ld", rk_w, rk_f);
			text_widen(wline, NUMBEROF(wline), line);
			menu_draw_unicode_text_scaled_vcentered(514, 598, 132.0f, large_font, 0.78f, &white_col, wline);
			snprintf(line, sizeof(line), "%ldK / %ldD (%ldA)", career.ranked_kills, career.ranked_deaths, career.ranked_assists);
			text_widen(wline, NUMBEROF(wline), line);
			menu_draw_unicode_text_scaled_vcentered(514, 598, 150.0f, small_font, 0.52f, &muted_col, wline);
			snprintf(line, sizeof(line), "%ld Ranked Matches", career.ranked_matches);
			text_widen(wline, NUMBEROF(wline), line);
			menu_draw_unicode_text_scaled_vcentered(514, 598, 163.0f, small_font, 0.48f, &gold_col, wline);

			/* Bottom Right: Pinned Achievements Showcase */
			menu_draw_quad_rect(218, 182, 606, 304, 0xCC061120UL);
			firefight_draw_social_box(218, 182, 388, 122, FALSE, 0.96f);
			menu_draw_unicode_text_scaled_vcentered(226, 598, 196.0f, small_font, 0.70f, &lbl_col,
				L"PINNED ACHIEVEMENTS SHOWCASE (PIN ANY IN ACHIEVEMENTS TAB)");
			firefight_stats_get_pinned_achievements(NONE, pinned);
			for (i = 0; i < 4; i++)
			{
				short py0 = (short)(210 + i * 22);
				short aid = pinned[i];
				boolean valid_pin = (aid >= 0 && aid < HALO_ACHIEVEMENT_COUNT);
				firefight_draw_social_pill(226, py0, 306, 19, valid_pin, 0.95f);
				if (valid_pin)
				{
					wchar_t const *atitle = NULL;
					boolean aun = firefight_stats_is_achievement_unlocked(NONE, aid);
					boolean hov_u = (s_sr_hover_x >= 538 && s_sr_hover_x <= 594 &&
						s_sr_hover_y >= (short)(py0 + 1) && s_sr_hover_y <= (short)(py0 + 18));
					firefight_stats_get_achievement_info(aid, NULL, &atitle, NULL);
					usnprintf(wline, NUMBEROF(wline) - 1, L"%s  [%dG]", atitle ? atitle : L"Achievement",
						(int)firefight_stats_get_achievement_points(aid));
					menu_draw_unicode_text_scaled_vcentered(232, 470, (real)py0 + 9.5f, small_font, 0.64f,
						aun ? &white_col : &muted_col, wline);
					menu_draw_unicode_text_scaled_vcentered(474, 528, (real)py0 + 9.5f, small_font, 0.56f,
						aun ? &green_col : &warn_col, aun ? L"UNLOCKED" : L"LOCKED");
					firefight_draw_social_button(538, (short)(py0 + 1), 56, 17, hov_u, 1.0f);
					menu_draw_unicode_text_scaled_vcentered(540, 592, (real)py0 + 9.5f, small_font, 0.56f,
						hov_u ? &gold_col : &lbl_col, L"UNPIN");
				}
				else
				{
					menu_draw_unicode_text_scaled_vcentered(232, 528, (real)py0 + 9.5f, small_font, 0.60f,
						&muted_col, L"EMPTY SLOT - PIN IN ACHIEVEMENTS TAB");
				}
			}

			/* Bottom Full-Width Strip: Live Seasonal Event Summary */
			menu_draw_quad_rect(34, 312, 606, 420, 0xCC061120UL);
			firefight_draw_social_box(34, 312, 572, 108, FALSE, 0.96f);
			menu_draw_unicode_text_scaled_vcentered(42, 600, 326.0f, small_font, 0.70f, &lbl_col,
				L"LIMITED-TIME EVENTS & HALOSTATS.CC LIVE SYNC");
			{
				short ev_cnt = faber_events_count();
				for (i = 0; i < ev_cnt && i < 4; i++)
				{
					struct faber_live_event ev;
					short ey0 = (short)(338 + i * 19);
					if (!faber_events_get(i, &ev))
						continue;
					firefight_draw_social_pill(42, ey0, 556, 17, ev.currently_active, 0.92f);
					snprintf(line, sizeof(line), "%s  (%s -> %s UTC)", ev.title, ev.start_utc, ev.end_utc);
					text_widen(wline, NUMBEROF(wline), line);
					menu_draw_unicode_text_scaled_vcentered(48, 390, (real)ey0 + 8.5f, small_font, 0.62f,
						ev.currently_active ? &white_col : &muted_col, wline);
					snprintf(line, sizeof(line), "%ld/%ld  [%s]", ev.player_progress, ev.challenge_target,
						ev.unlocked_by_player ? "CLAIMED" : (ev.currently_active ? "LIVE" : "INACTIVE"));
					text_widen(wline, NUMBEROF(wline), line);
					menu_draw_unicode_text_scaled_vcentered(396, 592, (real)ey0 + 8.5f, small_font, 0.62f,
						ev.unlocked_by_player ? &gold_col : (ev.currently_active ? &green_col : &muted_col), wline);
				}
			}
		}
		else if (sr_dossier_tab == 1)
		{
			/* TAB 1: WEAPON MASTERY (2x5 grid: 50/100/200/500 Bronze/Silver/Gold/Platinum) */
			for (i = 0; i < FIREFIGHT_MASTERY_WEAPON_COUNT; i++)
			{
				short col = (short)(i % 2);
				short row = (short)(i / 2);
				short x0 = (short)(36 + col * 290);
				short x1 = (short)(x0 + 278);
				short y0 = (short)(84 + row * 68);
				short y1 = (short)(y0 + 60);
				long k = career.weapon_kills[i];
				char const *tier = (k >= 500) ? "PLATINUM" : (k >= 200) ? "GOLD" : (k >= 100) ? "SILVER" : (k >= 50) ? "BRONZE" : "UNRANKED";
				long next_t = (k < 50) ? 50 : (k < 100) ? 100 : (k < 200) ? 200 : 500;
				long bar_w = (262L * PIN(k, 0L, next_t)) / MAX(1L, next_t);
				char buf[64];
				wchar_t wbuf[64];

				menu_draw_quad_rect(x0, y0, x1, y1, 0xCC061120UL);
				firefight_draw_social_box(x0, y0, (short)(x1 - x0), (short)(y1 - y0), FALSE, 0.96f);
				menu_draw_quad_rect(x0, y0, x1, (short)(y0 + 2),
					(k >= 500) ? 0xFF72E2FFUL : (k >= 200) ? 0xFFFFCC44UL : (k >= 100) ? 0xFFC8D4E2UL : (k >= 50) ? 0xFFCD7F32UL : 0xFF2896FFUL);
				text_widen(wbuf, NUMBEROF(wbuf), s_weap_names[i]);
				menu_draw_unicode_text_scaled_vcentered((short)(x0 + 8), (short)(x1 - 92), (real)y0 + 14.0f, small_font, 0.72f, &white_col, wbuf);
				text_widen(wbuf, NUMBEROF(wbuf), tier);
				menu_draw_unicode_text((short)(x1 - 90), (short)(y0 + 6), (short)(x1 - 8), (short)(y0 + 22), small_font, 1,
					(k >= 500) ? &lbl_col : (k >= 200) ? &gold_col : &muted_col, wbuf);

				snprintf(buf, sizeof(buf), "%ld / %ld KILLS", k, next_t);
				text_widen(wbuf, NUMBEROF(wbuf), buf);
				menu_draw_unicode_text_scaled_vcentered((short)(x0 + 8), (short)(x1 - 8), (real)y0 + 32.0f, small_font, 0.64f, &muted_col, wbuf);

				menu_draw_quad_rect((short)(x0 + 8), (short)(y0 + 44), (short)(x1 - 8), (short)(y0 + 52), 0xFF142436UL);
				if (bar_w > 0)
					menu_draw_quad_rect((short)(x0 + 8), (short)(y0 + 44), (short)(x0 + 8 + bar_w), (short)(y0 + 52), 0xFF3CB4FFUL);
			}
		}
		else if (sr_dossier_tab == 2)
		{
			/* TAB 2: MEDALS (Toggle CAMP/FF vs MP + scrollable 2x10 grid of all 38) */
			short max_sc = 9;
			boolean hov_m_cf = (s_sr_hover_x >= 36 && s_sr_hover_x <= 224 && s_sr_hover_y >= 82 && s_sr_hover_y <= 102);
			boolean hov_m_mp = (s_sr_hover_x >= 232 && s_sr_hover_x <= 412 && s_sr_hover_y >= 82 && s_sr_hover_y <= 102);
			sr_dossier_scroll = (short)PIN(sr_dossier_scroll, 0, max_sc);
			firefight_draw_social_button(36, 82, 188, 20, !sr_mp_medals || hov_m_cf, 1.0f);
			menu_draw_unicode_text_scaled_vcentered(40, 220, 92.0f, small_font, 0.68f, !sr_mp_medals ? &white_col : (hov_m_cf ? &gold_col : &lbl_col), L"CAMP / FIREFIGHT MEDALS");
			firefight_draw_social_button(232, 82, 180, 20, sr_mp_medals || hov_m_mp, 1.0f);
			menu_draw_unicode_text_scaled_vcentered(236, 408, 92.0f, small_font, 0.68f, sr_mp_medals ? &white_col : (hov_m_mp ? &gold_col : &lbl_col), L"MULTIPLAYER MEDALS");

			for (i = 0; i < 20; i++)
			{
				short idx = (short)(sr_dossier_scroll * 2 + i);
				short col = (short)(i % 2);
				short row = (short)(i / 2);
				short x0 = (short)(36 + col * 290);
				short x1 = (short)(x0 + 278);
				short y0 = (short)(108 + row * 31);
				wchar_t ml[40], mv[24];
				long cnt;
				if (idx >= 38)
					break;
				cnt = sr_mp_medals ? career.mp_medal_counts[idx] : career.medal_counts[idx];
				firefight_draw_social_pill(x0, y0, (short)(x1 - x0), 27, (cnt > 0), (cnt > 0) ? 0.96f : 0.78f);
				text_widen(ml, NUMBEROF(ml), s_medal_labels[idx]);
				usnprintf(mv, NUMBEROF(mv) - 1, L"%ld", cnt);
				menu_draw_unicode_text_scaled_vcentered((short)(x0 + 8), (short)(x1 - 56), (real)y0 + 13.5f, small_font, 0.68f,
					(cnt > 0) ? &white_col : &muted_col, ml);
				menu_draw_unicode_text((short)(x1 - 54), (short)(y0 + 5), (short)(x1 - 8), (short)(y0 + 23), small_font, 1,
					(cnt > 0) ? &gold_col : &muted_col, mv);
			}
		}
		else if (sr_dossier_tab == 3)
		{
			/* TAB 3: CAMPAIGN & FF MATRIX (Left 10 Missions, Right Top FF Maps) */
			static char const *const s_diff_txt[4] = { "EASY", "NORM", "HERO", "LEG" };
			menu_draw_unicode_text_scaled_vcentered(36, 396, 88.0f, small_font, 0.68f, &lbl_col,
				L"CAMPAIGN MISSION COMPLETION MATRIX (SCORE / DIFF / TIME / SKULLS)");
			for (i = 0; i < FIREFIGHT_CAMPAIGN_MISSION_COUNT; i++)
			{
				struct firefight_campaign_mission_rec cm;
				short y0 = (short)(100 + i * 32);
				char rbuf[80];
				wchar_t wname[40], rwide[80];
				boolean cleared;

				memset(&cm, 0, sizeof(cm));
				cm.best_difficulty = -1;
				firefight_stats_get_campaign_mission(NONE, i, &cm);
				cleared = (cm.best_difficulty >= 0 && cm.best_difficulty <= 3);
				firefight_draw_social_pill(36, y0, 376, 28, cleared, cleared ? 0.96f : 0.80f);
				text_widen(wname, NUMBEROF(wname), s_camp_names[i]);
				menu_draw_unicode_text_scaled_vcentered(42, 200, (real)y0 + 14.0f, small_font, 0.64f,
					cleared ? &white_col : &muted_col, wname);
				if (cleared)
				{
					snprintf(rbuf, sizeof(rbuf), "%s  %ldpts  %ld:%02ld  Sk:%d%s%s",
						s_diff_txt[cm.best_difficulty], cm.best_score,
						cm.best_seconds / 60L, cm.best_seconds % 60L,
						(int)cm.skulls_found, cm.laso_cleared ? " LASO" : "", cm.coop_cleared ? " COOP" : "");
				}
				else
				{
					snprintf(rbuf, sizeof(rbuf), "UNPLAYED");
				}
				text_widen(rwide, NUMBEROF(rwide), rbuf);
				menu_draw_unicode_text_scaled_vcentered(204, 406, (real)y0 + 14.0f, small_font, 0.60f,
					cleared ? &gold_col : &muted_col, rwide);
			}

			menu_draw_unicode_text_scaled_vcentered(422, 606, 88.0f, small_font, 0.68f, &lbl_col, L"TOP FIREFIGHT RECORDS");
			{
				short shown = 0, r;
				for (r = 0; r < 32 && shown < 9; r++)
				{
					char mkey[32];
					struct firefight_map_record frec;
					char mbuf[64];
					wchar_t mw[64];
					short y0;
					if (!firefight_stats_get_indexed_map_record(r, NONE, mkey, sizeof(mkey), &frec))
						break;
					if (frec.best_set <= 0)
						continue;
					y0 = (short)(100 + shown * 34);
					firefight_draw_social_pill(422, y0, 184, 30, TRUE, 0.95f);
					snprintf(mbuf, sizeof(mbuf), "%s: %ld (S%d R%d W%d)", mkey, frec.best_score,
						(int)frec.best_set, (int)frec.best_round, (int)frec.best_wave);
					text_widen(mw, NUMBEROF(mw), mbuf);
					menu_draw_unicode_text_scaled_vcentered(428, 600, (real)y0 + 15.0f, small_font, 0.60f, &white_col, mw);
					shown++;
				}
			}
		}
		else if (sr_dossier_tab == 4)
		{
			/* TAB 4: ACHIEVEMENTS (Scrollable list with click-to-PIN) */
			short max_sc = (short)MAX(0, (int)HALO_ACHIEVEMENT_COUNT - 9);
			short pinned[4];
			sr_dossier_scroll = (short)PIN(sr_dossier_scroll, 0, max_sc);
			firefight_stats_get_pinned_achievements(NONE, pinned);
			for (i = 0; i < 9; i++)
			{
				short aid = (short)(sr_dossier_scroll + i);
				wchar_t const *atitle = NULL;
				wchar_t const *adesc = NULL;
				boolean aun, is_pin = FALSE, hov_pin;
				short pts, k;
				short y0 = (short)(84 + i * 37);
				wchar_t hdr_w[80];
				if (aid >= HALO_ACHIEVEMENT_COUNT)
					break;
				firefight_stats_get_achievement_info(aid, NULL, &atitle, &adesc);
				aun = firefight_stats_is_achievement_unlocked(NONE, aid);
				pts = firefight_stats_get_achievement_points(aid);
				for (k = 0; k < 4; k++)
				{
					if (pinned[k] == aid)
						is_pin = TRUE;
				}
				hov_pin = (s_sr_hover_x >= 542 && s_sr_hover_x <= 606 &&
					s_sr_hover_y >= y0 && s_sr_hover_y <= (short)(y0 + 33));
				menu_draw_quad_rect(36, y0, 536, (short)(y0 + 33), aun ? 0xCC071528UL : 0xAA050D1AUL);
				firefight_draw_social_box(36, y0, 500, 33, FALSE, 0.95f);
				usnprintf(hdr_w, NUMBEROF(hdr_w) - 1, L"%s  (%dG)  -  %s",
					atitle ? atitle : L"Achievement", (int)pts, aun ? L"UNLOCKED" : L"LOCKED");
				menu_draw_unicode_text_scaled_vcentered(44, 530, (real)y0 + 10.0f, small_font, 0.66f,
					aun ? &gold_col : &muted_col, hdr_w);
				if (adesc)
					menu_draw_unicode_text_scaled_vcentered(44, 530, (real)y0 + 24.0f, small_font, 0.58f, &white_col, adesc);

				firefight_draw_social_button(542, (short)(y0 + 2), 64, 29, is_pin || hov_pin, 1.0f);
				menu_draw_unicode_text_scaled_vcentered(544, 604, (real)y0 + 16.5f, small_font, 0.62f,
					(is_pin && hov_pin) ? &gold_col : (is_pin ? &green_col : (hov_pin ? &white_col : &lbl_col)),
					(is_pin && hov_pin) ? L"UNPIN" : (is_pin ? L"PINNED" : L"PIN"));
			}
		}
		else
		{
			/* TAB 5: RECENT MATCHES & CHALLENGES SUMMARY */
			struct firefight_recent_match rms[FIREFIGHT_RECENT_MATCH_MAX];
			short m_cnt = firefight_stats_get_recent_matches(NONE, rms, FIREFIGHT_RECENT_MATCH_MAX);
			menu_draw_unicode_text_scaled_vcentered(36, 606, 88.0f, small_font, 0.68f, &lbl_col,
				L"RECENT MATCH HISTORY (LATEST 10 GAMES)");
			if (m_cnt <= 0)
			{
				menu_draw_unicode_text_scaled_vcentered(36, 606, 150.0f, small_font, 0.76f, &muted_col,
					L"NO RECENT MATCHES RECORDED YET");
			}
			for (i = 0; i < m_cnt && i < 10; i++)
			{
				short y0 = (short)(100 + i * 32);
				char rbuf[96];
				wchar_t rw[96];
				firefight_draw_social_pill(36, y0, 570, 28, rms[i].won, 0.94f);
				snprintf(rbuf, sizeof(rbuf), "%s  |  %s  |  %s  |  K:%d  D:%d  A:%d  |  SCORE: %ld",
					rms[i].mode_name, rms[i].map_name,
					rms[i].won ? "VICTORY" : "COMPLETED",
					(int)rms[i].kills, (int)rms[i].deaths, (int)rms[i].assists, rms[i].score);
				text_widen(rw, NUMBEROF(rw), rbuf);
				menu_draw_unicode_text_scaled_vcentered(44, 598, (real)y0 + 14.0f, small_font, 0.64f,
					rms[i].won ? &green_col : &white_col, rw);
			}
		}

		/* Bottom Halo CE Action Bar (y=434..458, 6 buttons) */
		firefight_draw_social_divider(24, 430, 616, 2, 0.90f);
		{
			static wchar_t const *const s_act_lbl[6] =
			{
				L"HALOSTATS.CC", L"EXPORT JSON", L"LINK CODE", L"COPY KEY", L"RESET STATS", L"BACK"
			};
			static short const s_act_x0[6] = { 26, 134, 232, 326, 420, 526 };
			static short const s_act_x1[6] = { 130, 228, 322, 416, 522, 614 };
			for (i = 0; i < 6; i++)
			{
				boolean hov = (s_sr_hover_x >= s_act_x0[i] && s_sr_hover_x <= s_act_x1[i] &&
					s_sr_hover_y >= 434 && s_sr_hover_y <= 458);
				firefight_draw_social_button(s_act_x0[i], 434, (short)(s_act_x1[i] - s_act_x0[i]), 24, hov || (i == 0), 1.0f);
				menu_draw_unicode_text_scaled_vcentered((short)(s_act_x0[i] + 3), (short)(s_act_x1[i] - 3), 446.0f,
					small_font, 0.60f, (i == 4) ? &warn_col : (hov ? &gold_col : &white_col), s_act_lbl[i]);
			}
			if (ff_stats_sync_time != 0 && now_ms - ff_stats_sync_time < 4500 && ff_stats_sync_status[0])
			{
				firefight_draw_social_pill(26, 406, 588, 20, TRUE, 0.98f);
				menu_draw_unicode_text_scaled_vcentered(34, 606, 416.0f, small_font, 0.66f, &green_col, ff_stats_sync_status);
			}
		}
	}

	/* 6. Remote Player Inspection Modal (from [F10] Social Drawer - ZERO Public K/D) */
	{
		struct faber_remote_profile const *rp = faber_social_get_cached_profile();
		if (rp && (rp->loaded || rp->loading))
		{
			real_argb_color lbl_col = { 1.0f, 0.45f, 0.78f, 1.0f };
			real_argb_color white_col = { 1.0f, 0.96f, 0.98f, 1.0f };
			real_argb_color gold_col = { 1.0f, 1.0f, 0.80f, 0.28f };
			real_argb_color green_col = { 1.0f, 0.35f, 0.92f, 0.55f };
			real_argb_color muted_col = { 1.0f, 0.68f, 0.78f, 0.90f };

			{
				short screen_left = (short)(-(halo_screen_width() - 640) / 2);
				short screen_right = (short)(640 + (halo_screen_width() - 640) / 2);
				menu_draw_quad_rect(screen_left, 0, screen_right, 480, 0xE4020710UL);
			}
			menu_draw_quad_rect(60, 44, 580, 436, 0xF6040C18UL);
			firefight_draw_social_box(58, 42, 524, 396, TRUE, 0.99f);

			if (!rp->loaded)
			{
				menu_draw_unicode_text_scaled_vcentered(70, 570, 220.0f, large_font, 0.85f, &lbl_col, L"LOADING REMOTE SPARTAN PROFILE...");
			}
			else
			{
				char buf[96];
				wchar_t wb[96];
				long hrs = rp->total_seconds / 3600L;
				long mins = (rp->total_seconds % 3600L) / 60L;

				firefight_draw_mcc_nameplate(70, 52, 430, 88, rp->emblem.nameplate, 0xFF2896FFUL, 1.0f);
				firefight_draw_player_emblem(76, 57, 26, &rp->emblem, 1.0f);
				firefight_draw_mcc_rank_icon(106, 57, 26, rp->mcc_rank.tour_number > 0 ? rp->mcc_rank.tour_number : 1,
					rp->mcc_rank.rank_in_tour > 0 ? rp->mcc_rank.rank_in_tour : 1, 1.0f);
				firefight_draw_h3_ranked_icon(136, 57, 26, rp->h3_ranked.rank_index, 1.0f);
				snprintf(buf, sizeof(buf), "%s  [%s]", rp->gamertag, firefight_stats_country_code_str(rp->country_idx));
				text_widen(wb, NUMBEROF(wb), buf);
				menu_draw_unicode_text_scaled_vcentered(168, 424, 70.0f, large_font, 0.78f, &white_col, wb);

				text_widen(wb, NUMBEROF(wb), rp->activity[0] ? rp->activity : (rp->online ? "Online" : "Offline"));
				menu_draw_unicode_text_scaled_vcentered(436, 572, 62.0f, small_font, 0.66f,
					rp->online ? &green_col : &muted_col, wb);
				snprintf(buf, sizeof(buf), "CODE: %s", rp->friend_code);
				text_widen(wb, NUMBEROF(wb), buf);
				menu_draw_unicode_text_scaled_vcentered(436, 572, 78.0f, small_font, 0.62f, &lbl_col, wb);

				/* Armor showcase */
				menu_draw_quad_rect(70, 96, 214, 344, 0xCC061120UL);
				firefight_draw_social_box(70, 96, 144, 248, FALSE, 0.96f);
				if (!menu_chief_draw_loadout(76, 102, 208, 298, &rp->armor, FALSE))
					menu_draw_unicode_text_scaled_vcentered(78, 206, 200.0f, small_font, 0.58f, &lbl_col, L"LOADING 3D MODEL...");
				snprintf(buf, sizeof(buf), "%s", (rp->armor.species == _faber_species_elite) ? "SANGHEILI ELITE" : "SPARTAN-II");
				text_widen(wb, NUMBEROF(wb), buf);
				menu_draw_unicode_text_scaled_vcentered(74, 210, 320.0f, small_font, 0.64f, &lbl_col, wb);

				/* Remote Positive Career Metrics (K/D & deaths omitted) */
				menu_draw_quad_rect(222, 96, 570, 344, 0xCC061120UL);
				firefight_draw_social_box(222, 96, 348, 248, FALSE, 0.96f);
				snprintf(buf, sizeof(buf), "CAREER XP: %ld   |   ACHIEVEMENTS: %dG (%d UNLOCKED)",
					rp->mcc_rank.total_xp, (int)rp->achievement_score, (int)rp->achievements_unlocked);
				text_widen(wb, NUMBEROF(wb), buf);
				menu_draw_unicode_text_scaled_vcentered(232, 562, 118.0f, small_font, 0.68f, &gold_col, wb);

				snprintf(buf, sizeof(buf), "MATCHES: %ld   ASSISTS: %ld   TIME PLAYED: %ldh %ldm",
					rp->total_matches, rp->total_assists, hrs, mins);
				text_widen(wb, NUMBEROF(wb), buf);
				menu_draw_unicode_text_scaled_vcentered(232, 562, 146.0f, small_font, 0.68f, &white_col, wb);

				snprintf(buf, sizeof(buf), "MEDALS: %ld   BEST SPREE: %ld   RANKED WINS: %ldW",
					rp->total_medals, rp->best_spree, rp->ranked_wins);
				text_widen(wb, NUMBEROF(wb), buf);
				menu_draw_unicode_text_scaled_vcentered(232, 562, 174.0f, small_font, 0.66f, &green_col, wb);

				menu_draw_unicode_text_scaled_vcentered(232, 562, 206.0f, small_font, 0.64f, &lbl_col,
					L"PUBLIC K/D & DEATHS HIDDEN BY HALOSTATS.CC PRIVACY");
				snprintf(buf, sizeof(buf), "MASTERY  M6D:%ld  MA5B:%ld  M90:%ld  S2:%ld  SPNKr:%ld",
					rp->weapon_kills[0], rp->weapon_kills[1], rp->weapon_kills[2], rp->weapon_kills[3], rp->weapon_kills[4]);
				text_widen(wb, NUMBEROF(wb), buf);
				menu_draw_unicode_text_scaled_vcentered(232, 562, 236.0f, small_font, 0.62f, &white_col, wb);
			}

			/* Halo CE Modal Action Buttons (y=396..424) */
			firefight_draw_social_divider(66, 388, 574, 2, 0.90f);
			{
				boolean h_dm  = (s_rp_hover_x >= 76  && s_rp_hover_x <= 190 && s_rp_hover_y >= 396 && s_rp_hover_y <= 424);
				boolean h_inv = (s_rp_hover_x >= 198 && s_rp_hover_x <= 314 && s_rp_hover_y >= 396 && s_rp_hover_y <= 424);
				boolean h_hs  = (s_rp_hover_x >= 322 && s_rp_hover_x <= 444 && s_rp_hover_y >= 396 && s_rp_hover_y <= 424);
				boolean h_cls = (s_rp_hover_x >= 452 && s_rp_hover_x <= 564 && s_rp_hover_y >= 396 && s_rp_hover_y <= 424);
				firefight_draw_social_button(76, 396, 114, 28, h_dm, 1.0f);
				menu_draw_unicode_text_scaled_vcentered(80, 186, 410.0f, small_font, 0.68f, h_dm ? &gold_col : &white_col, L"SEND DM");
				firefight_draw_social_button(198, 396, 116, 28, h_inv, 1.0f);
				menu_draw_unicode_text_scaled_vcentered(202, 310, 410.0f, small_font, 0.68f, h_inv ? &white_col : &green_col, L"INVITE");
				firefight_draw_social_button(322, 396, 122, 28, h_hs || TRUE, 1.0f);
				menu_draw_unicode_text_scaled_vcentered(326, 440, 410.0f, small_font, 0.68f, h_hs ? &white_col : &gold_col, L"HALOSTATS");
				firefight_draw_social_button(452, 396, 112, 28, h_cls, 1.0f);
				menu_draw_unicode_text_scaled_vcentered(456, 560, 410.0f, small_font, 0.68f, h_cls ? &gold_col : &white_col, L"CLOSE");
			}
		}
	}

	/* 7. Always-on MCC Social Drawer [F10], Global/Party/DM Chat [T] & Invite Toast [F9]/[F8] */
	if (!launchpad_is_at_screen())
		faber_social_draw(at_main_menu);
}
/* port: a Custom Edition map's own New Game screen names Halo PC's functions
26 (the list's start) and 46 or 52 (its update): the menus' map list runs for it */
boolean pc_menu_map_list_initialize(struct widget_instance *widget)
{
	custom_edition_menu_cancel_draft();
	return map_list_initialize(widget);
}
/* port: the map list's update for a map's own screen, with its arrows placed and the menus' row marks hidden */
void pc_menu_map_list_update(struct widget_instance *widget)
{
	char const *const *names;
	short last;

	map_list_update(widget);

	{
		struct widget_instance *row_top = named(widget, "list_item_0", 0);
		struct widget_instance *row_end = named(widget, "list_item_10", 0);
		short total = ui_widget_port_multiplayer_maps(&names, &last);

		if (row_top)
		{
			scroll_button_set(row_top, "scroll_up_button", TRUE, map_list.first > 0);
			scroll_button_set(row_top, "scroll_down_button", FALSE, FALSE);
		}
		if (row_end)
		{
			/* port: the last row is the down arrow's, not a map's */
			row_end->visible = TRUE;
			visible_set(named(row_end, "list_item_text", 0), FALSE);
			visible_set(named(row_end, "list_item_arrows", 0), FALSE);
			scroll_button_set(row_end, "scroll_up_button", FALSE, FALSE);
			scroll_button_set(row_end, "scroll_down_button", TRUE, map_list.first + 9 < total);
		}
	}
	hide_row_arrows(widget);
}

#include "custom_edition_menu_session.inl"

/* port: the menus' gametype list, for a map's own gametype screen */
boolean pc_menu_gametype_list_initialize(struct widget_instance *list)
{
	return gametype_list_initialize(list);
}
/* port: the menus' gametype list, for a map's own gametype screen */
void pc_menu_gametype_list_update(struct widget_instance *list)
{
	gametype_list_update(list);
	hide_row_arrows(list);
}
/* port: a map's own list's first and last rows are its scroll arrows: a page up or down */
void pc_menu_map_row_click(struct widget_instance *row)
{
	char const *const *names;
	short last_used;
	short total;

	if (!strcmp(row->name, "list_item_0"))
	{
		if (map_list.first > 0)
			ui_play_audio_feedback_sound(SOUND_CURSOR);
		map_list.first = (short)MAX(0, map_list.first - 9);
	}
	else if (!strcmp(row->name, "list_item_10"))
	{
		total = ui_widget_port_multiplayer_maps(&names, &last_used);
		if (map_list.first + 9 < total)
			ui_play_audio_feedback_sound(SOUND_CURSOR);
		map_list.first = (short)MIN(MAX(0, total - 9), map_list.first + 9);
	}
}

/* port: a map's own OK button (Halo PC's function 164) runs the handlers its
screen's list has for the custom activation event */
boolean pc_menu_activate_screen(
	struct widget_instance *widget,
	struct event_record *event,
	boolean *widget_deleted)
{
	boolean deleted = FALSE;
	boolean found;

	found = ui_widget_port_dispatch_event(screen_of(widget), EVENT_CUSTOM_ACTIVATION, event_controller(widget, event), &deleted);
	if (deleted)
		*widget_deleted = TRUE;
	return found;
}

boolean network_game_client_update_local_player_data(void *client, struct network_player *player);
struct network_game *network_game_get_game(void);

/* port: red 0, blue 1, for the pressing controller's player: in the lobby,
and in a game (the host applies it: mcc_ui_team_request) */
boolean pc_menu_team_set(struct widget_instance *widget, struct event_record *event, char team)
{
	struct network_game *game = network_game_get_game();
	short machine_index = network_game_client_get_local_machine_index();
	short controller = event_controller(widget, event);
	long index;

	if (!game || machine_index == NONE || !game->variant.universal_variant.teams ||
		game->variant_options.auto_team_balance)
	{
		return campaign_fail();
	}
	for (index = 0; index < (long)NUMBEROF(game->players); index++)
	{
		if (network_player_is_valid(&game->players[index]) &&
			(short)game->players[index].machine_index == machine_index &&
			(short)game->players[index].controller_index == controller)
		{
			struct network_player player = game->players[index];

			player.team_index = team;
			return network_game_client_update_local_player_data(global_network_game_client_get(), &player)
				|| campaign_fail();
		}
	}
	return campaign_fail();
}

/* port: a Custom Edition map's choose team screen (Halo PC's function 157):
the pressed control identifies the team, independent of its place in the list */
boolean pc_menu_team_choose(struct widget_instance *widget, struct event_record *event)
{
	if (!widget || !widget->name)
		return campaign_fail();
	if (!strcmp(widget->name, "blue_team_button"))
		return pc_menu_team_set(widget, event, 1);
	if (!strcmp(widget->name, "red_team_button"))
		return pc_menu_team_set(widget, event, 0);
	return campaign_fail();
}

boolean menu_functions_handle_pointer(struct halo_ui_pointer const *pointer)
{
	struct widget_instance *screen;

	if (!pointer)
		return FALSE;

	screen = ui_widget_port_active_screen();
	if (!screen)
		return FALSE;

	{
		struct faber_remote_profile const *rp_ptr = faber_social_get_cached_profile();
		if (rp_ptr && (rp_ptr->loaded || rp_ptr->loading))
		{
			s_rp_hover_x = pointer->x;
			s_rp_hover_y = pointer->y;
			if (pointer->right_clicks > 0)
			{
				faber_social_close_remote_profile();
				ui_play_audio_feedback_sound(SOUND_BACK);
				return TRUE;
			}
			if (pointer->left_clicks > 0)
			{
				short cx = pointer->click_x;
				short cy = pointer->click_y;
				if (cy >= 396 && cy <= 424)
				{
					if (cx >= 76 && cx <= 190 && rp_ptr->loaded)
					{
						faber_social_open_dm(rp_ptr->player_id, rp_ptr->gamertag);
						faber_social_close_remote_profile();
						ui_play_audio_feedback_sound(SOUND_FORWARD);
					}
					else if (cx >= 198 && cx <= 314 && rp_ptr->loaded)
					{
						faber_social_send_invite(rp_ptr->player_id);
						ui_play_audio_feedback_sound(SOUND_FORWARD);
					}
					else if (cx >= 322 && cx <= 444 && rp_ptr->loaded)
					{
						char gt[32], pid[24];
						snprintf(gt, sizeof(gt), "%s", rp_ptr->gamertag);
						snprintf(pid, sizeof(pid), "%s", rp_ptr->player_id);
						faber_social_close_remote_profile();
						faber_guide_open_profile(gt, pid);
						ui_play_audio_feedback_sound(SOUND_FORWARD);
					}
					else if (cx >= 452 && cx <= 564)
					{
						faber_social_close_remote_profile();
						ui_play_audio_feedback_sound(SOUND_BACK);
					}
				}
			}
			return TRUE;
		}
	}

	if (faber_social_handle_pointer(pointer))
		return TRUE;

	if (named(screen, "header_service_record", 0) || named(screen, "sr_tab_0", 0))
	{
		static short const s_sr_x0[6] = { 26, 118, 212, 302, 414, 530 };
		static short const s_sr_x1[6] = { 114, 208, 298, 410, 526, 614 };
		static short const s_act_x0[6] = { 26, 134, 232, 326, 420, 526 };
		static short const s_act_x1[6] = { 130, 228, 322, 416, 522, 614 };
		static unsigned long s_sr_reset_arm_ms = 0;
		short i;

		s_sr_hover_x = pointer->x;
		s_sr_hover_y = pointer->y;

		if (pointer->wheel_steps != 0)
		{
			short max_sc = (sr_dossier_tab == 2) ? 9 : (sr_dossier_tab == 4) ? (short)MAX(0, (int)HALO_ACHIEVEMENT_COUNT - 9) : 0;
			sr_dossier_scroll = (short)PIN(sr_dossier_scroll - pointer->wheel_steps, 0, max_sc);
			ui_play_audio_feedback_sound(SOUND_CURSOR);
			return TRUE;
		}
		if (pointer->right_clicks > 0)
		{
			ui_widget_port_go_back(screen);
			ui_play_audio_feedback_sound(SOUND_BACK);
			return TRUE;
		}
		if (pointer->left_clicks > 0)
		{
			short cx = pointer->click_x;
			short cy = pointer->click_y;
			if (cy >= 52 && cy <= 72)
			{
				for (i = 0; i < 6; i++)
				{
					if (cx >= s_sr_x0[i] && cx <= s_sr_x1[i])
					{
						sr_dossier_tab = i;
						sr_dossier_scroll = 0;
						ui_play_audio_feedback_sound(SOUND_CURSOR);
						return TRUE;
					}
				}
			}
			if (sr_dossier_tab == 0 && cx >= 538 && cx <= 594)
			{
				short pinned[4];
				firefight_stats_get_pinned_achievements(NONE, pinned);
				for (i = 0; i < 4; i++)
				{
					short py0 = (short)(210 + i * 22);
					if (cy >= py0 && cy <= py0 + 19 &&
						pinned[i] >= 0 && pinned[i] < HALO_ACHIEVEMENT_COUNT)
					{
						firefight_stats_toggle_pinned_achievement(NONE, pinned[i]);
						ui_play_audio_feedback_sound(SOUND_BACK);
						return TRUE;
					}
				}
			}
			if (sr_dossier_tab == 2 && cy >= 82 && cy <= 102)
			{
				if (cx >= 36 && cx <= 224)
					sr_mp_medals = FALSE;
				else if (cx >= 232 && cx <= 412)
					sr_mp_medals = TRUE;
				ui_play_audio_feedback_sound(SOUND_CURSOR);
				return TRUE;
			}
			if (sr_dossier_tab == 4 && cx >= 542 && cx <= 606)
			{
				for (i = 0; i < 9; i++)
				{
					short y0 = (short)(84 + i * 37);
					if (cy >= y0 && cy <= y0 + 33)
					{
						short aid = (short)(sr_dossier_scroll + i);
						if (aid < HALO_ACHIEVEMENT_COUNT)
						{
							firefight_stats_toggle_pinned_achievement(NONE, aid);
							ui_play_audio_feedback_sound(SOUND_FORWARD);
						}
						return TRUE;
					}
				}
			}
			if (cy >= 434 && cy <= 458)
			{
				for (i = 0; i < 6; i++)
				{
					if (cx >= s_act_x0[i] && cx <= s_act_x1[i])
					{
						if (i == 0) service_record_check_leaderboards(NULL);
						else if (i == 1) service_record_export_json(NULL);
						else if (i == 2) service_record_link_account(NULL);
						else if (i == 3)
						{
							firefight_stats_copy_key_to_clipboard(NONE);
							service_record_set_status("COPIED ED25519 PUBLIC KEY TO CLIPBOARD");
							ui_play_audio_feedback_sound(SOUND_FORWARD);
						}
						else if (i == 4)
						{
							unsigned long now_arm = system_milliseconds();
							if (s_sr_reset_arm_ms != 0 && (now_arm - s_sr_reset_arm_ms) < 4500UL)
							{
								s_sr_reset_arm_ms = 0;
								firefight_stats_reset_career(NONE, "all");
								service_record_set_status("CAREER STATS RESET (SIGNED EPOCH UPDATED)");
								ui_play_audio_feedback_sound(SOUND_FORWARD);
							}
							else
							{
								s_sr_reset_arm_ms = now_arm;
								service_record_set_status("CLICK RESET STATS AGAIN TO CLEAR CAREER");
								ui_play_audio_feedback_sound(SOUND_CURSOR);
							}
						}
						else { ui_widget_port_go_back(screen); ui_play_audio_feedback_sound(SOUND_BACK); }
						return TRUE;
					}
				}
			}
		}
		return TRUE;
	}

	if (named(screen, "profile_manager_select_list_2", 0) &&
		profile_list.step == PROFILE_STEP_ARMOR)
	{
		struct widget_instance *prof_list = named(screen, "profile_manager_select_list_2", 0);
		long pid = (profile_list.chosen >= 0 && profile_list.chosen < profile_list.count)
			? profile_list.indices[profile_list.chosen] : NONE;

		if (pointer->wheel_steps != 0)
		{
			if (pointer->x >= 376 && pointer->x <= 602 && pointer->y >= 54 && pointer->y <= 304)
				menu_chief_rotate_by((real)pointer->wheel_steps * 0.35f);
			else
				armor_hall_adjust(pid, armor_hall_logical_row(profile_list.armor.species, profile_list.armor_cursor),
					(pointer->wheel_steps > 0) ? 1 : -1);
			return TRUE;
		}
		if (pointer->right_clicks > 0)
		{
			profile_list.armor = profile_list.armor_saved;
			profile_list.step = PROFILE_STEP_EDIT_MENU;
			profile_list.edit_row = 3;
			if (prof_list)
				focus_row(prof_list, 3);
			ui_play_audio_feedback_sound(SOUND_BACK);
			return TRUE;
		}
		if (pointer->moved && pointer->x >= 42 && pointer->x <= 364)
		{
			short r;
			short row_cnt = armor_hall_row_count(profile_list.armor.species);
			for (r = 0; r < row_cnt; r++)
			{
				short ry0 = (short)(94 + r * 19);
				if (pointer->y >= ry0 && pointer->y < ry0 + 18)
				{
					profile_list.armor_cursor = r;
					break;
				}
			}
		}
		if (pointer->left_clicks > 0)
		{
			short cx = pointer->click_x;
			short cy = pointer->click_y;
			short r;
			short row_cnt = armor_hall_row_count(profile_list.armor.species);
			if (cy >= 56 && cy <= 74)
			{
				if (cx >= 42 && cx <= 198 && profile_list.armor.species != _faber_species_spartan)
					armor_hall_adjust(pid, 0, -1);
				else if (cx >= 204 && cx <= 364 && profile_list.armor.species != _faber_species_elite)
					armor_hall_adjust(pid, 0, 1);
				return TRUE;
			}
			for (r = 0; r < row_cnt; r++)
			{
				short ry0 = (short)(94 + r * 19);
				if (cx >= 42 && cx <= 364 && cy >= ry0 && cy < ry0 + 18)
				{
					profile_list.armor_cursor = r;
					armor_hall_adjust(pid, armor_hall_logical_row(profile_list.armor.species, r), (cx < 200) ? -1 : 1);
					return TRUE;
				}
			}
			if (cy >= 282 && cy <= 300 && cx >= 384 && cx <= 594)
			{
				if (cx <= 438)
					menu_chief_rotate_by(-0.45f);
				else if (cx >= 442 && cx <= 536)
				{
					menu_chief_cycle_weapon(profile_list.armor.species);
					ui_play_audio_feedback_sound(SOUND_CURSOR);
				}
				else if (cx >= 540)
					menu_chief_rotate_by(0.45f);
				return TRUE;
			}
			if (cx >= 376 && cx <= 602 && cy >= 54 && cy <= 281)
			{
				menu_chief_rotate_by(0.55f);
				return TRUE;
			}
			if (cy >= 372 && cy <= 398)
			{
				if (cx >= 42 && cx <= 158)
				{
					faber_armor_ensure_xbox_elites_extracted(TRUE);
					ui_play_audio_feedback_sound(SOUND_FORWARD);
					return TRUE;
				}
				if (cx >= 384 && cx <= 486)
				{
					armor_hall_commit_and_exit(prof_list);
					return TRUE;
				}
				if (cx >= 494 && cx <= 594)
				{
					profile_list.armor = profile_list.armor_saved;
					profile_list.step = PROFILE_STEP_EDIT_MENU;
					profile_list.edit_row = 3;
					if (prof_list)
						focus_row(prof_list, 3);
					ui_play_audio_feedback_sound(SOUND_BACK);
					return TRUE;
				}
			}
		}
		return TRUE;
	}

	if (named(screen, "profile_manager_select_list_2", 0) &&
		profile_list.step == PROFILE_STEP_NAMEPLATE)
	{
		static short const s_tab_x0[6] = { 36, 102, 176, 268, 352, 432 };
		static short const s_tab_x1[6] = { 98, 172, 264, 348, 428, 516 };
		static short const s_col_x[2] = { 44, 200 };
		short ids[FIREFIGHT_NAMEPLATE_COUNT];
		short cnt = np_grid_collect(profile_list.np_tab, ids);
		short total_rows = (short)((cnt + 1) / 2);
		short max_scroll = (short)MAX(0, total_rows - 5);
		struct widget_instance *prof_list = named(screen, "profile_manager_select_list_2", 0);
		long pid = (profile_list.chosen >= 0 && profile_list.chosen < profile_list.count)
			? profile_list.indices[profile_list.chosen] : NONE;

		if (pointer->wheel_steps != 0)
		{
			profile_list.np_scroll = (short)PIN(profile_list.np_scroll - pointer->wheel_steps, 0, max_scroll);
			ui_play_audio_feedback_sound(SOUND_CURSOR);
		}

		if (pointer->right_clicks > 0)
		{
			profile_list.emblem.nameplate = profile_list.emblem_saved.nameplate;
			profile_list.step = PROFILE_STEP_EMBLEM;
			profile_list.emblem_row = 6;
			if (prof_list)
				focus_row(prof_list, 6);
			ui_play_audio_feedback_sound(SOUND_BACK);
			return TRUE;
		}

		if (pointer->moved && cnt > 0)
		{
			short r, c;
			for (r = 0; r < 5; r++)
			{
				short ty0 = (short)(90 + r * 60);
				short ty1 = (short)(ty0 + 48);
				if (pointer->y < ty0 || pointer->y > ty1)
					continue;
				for (c = 0; c < 2; c++)
				{
					short tx0 = s_col_x[c];
					short tx1 = (short)(tx0 + 150);
					short idx = (short)((profile_list.np_scroll + r) * 2 + c);
					if (idx < cnt && pointer->x >= tx0 && pointer->x <= tx1)
					{
						if (profile_list.np_cursor != idx)
						{
							profile_list.np_cursor = idx;
							profile_list.emblem.nameplate = ids[idx];
						}
						break;
					}
				}
			}
		}

		if (pointer->left_clicks > 0)
		{
			short cx = pointer->click_x;
			short cy = pointer->click_y;
			short i, r, c;

			if (cy >= 54 && cy <= 78)
			{
				for (i = 0; i < 6; i++)
				{
					if (cx >= s_tab_x0[i] && cx <= s_tab_x1[i])
					{
						profile_list.np_tab = i;
						cnt = np_grid_collect(profile_list.np_tab, ids);
						profile_list.np_cursor = 0;
						profile_list.np_scroll = 0;
						if (cnt > 0)
							profile_list.emblem.nameplate = ids[0];
						ui_play_audio_feedback_sound(SOUND_CURSOR);
						return TRUE;
					}
				}
			}

			for (r = 0; r < 5; r++)
			{
				short ty0 = (short)(90 + r * 60);
				short ty1 = (short)(ty0 + 50);
				if (cy < ty0 || cy > ty1)
					continue;
				for (c = 0; c < 2; c++)
				{
					short tx0 = s_col_x[c];
					short tx1 = (short)(tx0 + 150);
					short idx = (short)((profile_list.np_scroll + r) * 2 + c);
					if (idx < cnt && cx >= tx0 && cx <= tx1)
					{
						short np_id = ids[idx];
						boolean unlocked = (pid == NONE) ||
							firefight_stats_nameplate_unlocked(pid, np_id, NULL, 0, NULL, NULL);
						profile_list.np_cursor = idx;
						profile_list.emblem.nameplate = np_id;
						if (!unlocked)
						{
							ui_play_audio_feedback_sound(SOUND_ERROR);
						}
						else if (profile_list.emblem_saved.nameplate == np_id)
						{
							profile_list.step = PROFILE_STEP_EMBLEM;
							profile_list.emblem_row = 6;
							if (prof_list)
								focus_row(prof_list, 6);
							ui_play_audio_feedback_sound(SOUND_FORWARD);
						}
						else
						{
							profile_list.emblem_saved.nameplate = np_id;
							if (pid != NONE)
								firefight_stats_set_emblem(pid, &profile_list.emblem_saved);
							ui_play_audio_feedback_sound(SOUND_FORWARD);
						}
						return TRUE;
					}
				}
			}

			if ((cx >= 384 && cx <= 482 && cy >= 364 && cy <= 390) ||
				(cx >= 370 && cx <= 480 && cy >= 412 && cy <= 448))
			{
				if (cnt > 0)
				{
					short np_id = ids[PIN(profile_list.np_cursor, 0, cnt - 1)];
					boolean unlocked = (pid == NONE) ||
						firefight_stats_nameplate_unlocked(pid, np_id, NULL, 0, NULL, NULL);
					if (!unlocked)
					{
						ui_play_audio_feedback_sound(SOUND_ERROR);
						return TRUE;
					}
					profile_list.emblem.nameplate = np_id;
					profile_list.emblem_saved.nameplate = np_id;
					if (pid != NONE)
						firefight_stats_set_emblem(pid, &profile_list.emblem_saved);
				}
				profile_list.step = PROFILE_STEP_EMBLEM;
				profile_list.emblem_row = 6;
				if (prof_list)
					focus_row(prof_list, 6);
				ui_play_audio_feedback_sound(SOUND_FORWARD);
				return TRUE;
			}

			if ((cx >= 492 && cx <= 590 && cy >= 364 && cy <= 390) ||
				(cx >= 490 && cx <= 605 && cy >= 412 && cy <= 448))
			{
				profile_list.emblem.nameplate = profile_list.emblem_saved.nameplate;
				profile_list.step = PROFILE_STEP_EMBLEM;
				profile_list.emblem_row = 6;
				if (prof_list)
					focus_row(prof_list, 6);
				ui_play_audio_feedback_sound(SOUND_BACK);
				return TRUE;
			}
		}

		return TRUE;
	}

	if (named(screen, "profile_manager_select_list_2", 0) &&
		profile_list.step == PROFILE_STEP_EMBLEM_GRID)
	{
		static short const s_tab_x0[4] = { 36, 130, 232, 344 };
		static short const s_tab_x1[4] = { 124, 226, 338, 466 };
		static short const s_col_x[4] = { 46, 122, 198, 274 };
		short ids[FIREFIGHT_EMBLEM_FOREGROUND_COUNT];
		short cnt = em_grid_collect(profile_list.em_tab, ids);
		short total_rows = (short)((cnt + 3) / 4);
		short max_scroll = (short)MAX(0, total_rows - 5);
		struct widget_instance *prof_list = named(screen, "profile_manager_select_list_2", 0);
		long pid = (profile_list.chosen >= 0 && profile_list.chosen < profile_list.count)
			? profile_list.indices[profile_list.chosen] : NONE;

		if (pointer->wheel_steps != 0)
		{
			profile_list.em_scroll = (short)PIN(profile_list.em_scroll - pointer->wheel_steps, 0, max_scroll);
			ui_play_audio_feedback_sound(SOUND_CURSOR);
		}

		if (pointer->right_clicks > 0)
		{
			profile_list.emblem.foreground = profile_list.emblem_saved.foreground;
			profile_list.step = PROFILE_STEP_EMBLEM;
			profile_list.emblem_row = 0;
			if (prof_list)
				focus_row(prof_list, 0);
			ui_play_audio_feedback_sound(SOUND_BACK);
			return TRUE;
		}

		if (pointer->moved && cnt > 0)
		{
			short r, c;
			for (r = 0; r < 5; r++)
			{
				short ty0 = (short)(88 + r * 60);
				short ty1 = (short)(ty0 + 52);
				if (pointer->y < ty0 || pointer->y > ty1)
					continue;
				for (c = 0; c < 4; c++)
				{
					short tx0 = s_col_x[c];
					short tx1 = (short)(tx0 + 68);
					short idx = (short)((profile_list.em_scroll + r) * 4 + c);
					if (idx < cnt && pointer->x >= tx0 && pointer->x <= tx1)
					{
						if (profile_list.em_cursor != idx)
						{
							profile_list.em_cursor = idx;
							profile_list.emblem.foreground = ids[idx];
						}
						break;
					}
				}
			}
		}

		if (pointer->left_clicks > 0)
		{
			short cx = pointer->click_x;
			short cy = pointer->click_y;
			short i, r, c;

			if (cy >= 54 && cy <= 78)
			{
				for (i = 0; i < 4; i++)
				{
					if (cx >= s_tab_x0[i] && cx <= s_tab_x1[i])
					{
						profile_list.em_tab = i;
						cnt = em_grid_collect(profile_list.em_tab, ids);
						profile_list.em_cursor = 0;
						profile_list.em_scroll = 0;
						if (cnt > 0)
							profile_list.emblem.foreground = ids[0];
						ui_play_audio_feedback_sound(SOUND_CURSOR);
						return TRUE;
					}
				}
			}

			for (r = 0; r < 5; r++)
			{
				short ty0 = (short)(88 + r * 60);
				short ty1 = (short)(ty0 + 54);
				if (cy < ty0 || cy > ty1)
					continue;
				for (c = 0; c < 4; c++)
				{
					short tx0 = s_col_x[c];
					short tx1 = (short)(tx0 + 68);
					short idx = (short)((profile_list.em_scroll + r) * 4 + c);
					if (idx < cnt && cx >= tx0 && cx <= tx1)
					{
						short fg_id = ids[idx];
						boolean unlocked = (pid == NONE) ||
							firefight_stats_emblem_fg_unlocked(pid, fg_id, NULL, 0, NULL, NULL);
						profile_list.em_cursor = idx;
						profile_list.emblem.foreground = fg_id;
						if (!unlocked)
						{
							ui_play_audio_feedback_sound(SOUND_ERROR);
						}
						else if (profile_list.emblem_saved.foreground == fg_id)
						{
							profile_list.step = PROFILE_STEP_EMBLEM;
							profile_list.emblem_row = 0;
							if (prof_list)
								focus_row(prof_list, 0);
							ui_play_audio_feedback_sound(SOUND_FORWARD);
						}
						else
						{
							profile_list.emblem_saved.foreground = fg_id;
							if (pid != NONE)
								firefight_stats_set_emblem(pid, &profile_list.emblem_saved);
							ui_play_audio_feedback_sound(SOUND_FORWARD);
						}
						return TRUE;
					}
				}
			}

			if ((cx >= 384 && cx <= 482 && cy >= 364 && cy <= 390) ||
				(cx >= 370 && cx <= 480 && cy >= 412 && cy <= 448))
			{
				if (cnt > 0)
				{
					short fg_id = ids[PIN(profile_list.em_cursor, 0, cnt - 1)];
					boolean unlocked = (pid == NONE) ||
						firefight_stats_emblem_fg_unlocked(pid, fg_id, NULL, 0, NULL, NULL);
					if (!unlocked)
					{
						ui_play_audio_feedback_sound(SOUND_ERROR);
						return TRUE;
					}
					profile_list.emblem.foreground = fg_id;
					profile_list.emblem_saved.foreground = fg_id;
					if (pid != NONE)
						firefight_stats_set_emblem(pid, &profile_list.emblem_saved);
				}
				profile_list.step = PROFILE_STEP_EMBLEM;
				profile_list.emblem_row = 0;
				if (prof_list)
					focus_row(prof_list, 0);
				ui_play_audio_feedback_sound(SOUND_FORWARD);
				return TRUE;
			}

			if ((cx >= 492 && cx <= 590 && cy >= 364 && cy <= 390) ||
				(cx >= 490 && cx <= 605 && cy >= 412 && cy <= 448))
			{
				profile_list.emblem.foreground = profile_list.emblem_saved.foreground;
				profile_list.step = PROFILE_STEP_EMBLEM;
				profile_list.emblem_row = 0;
				if (prof_list)
					focus_row(prof_list, 0);
				ui_play_audio_feedback_sound(SOUND_BACK);
				return TRUE;
			}
		}

		return TRUE;
	}

	if (named(screen, "header_skulls", 0) || named(screen, "skull_anger", 0))
	{
		static short const s_sk_tab_x0[5] = { 32, 106, 224, 310, 420 };
		static short const s_sk_tab_x1[5] = { 100, 218, 304, 414, 540 };
		static short const s_sk_col_x[4] = { 36, 114, 192, 270 };
		static short const s_sk_btn_x0[4] = { 36, 176, 326, 488 };
		static short const s_sk_btn_x1[4] = { 166, 306, 478, 604 };
		short filtered[NUMBER_OF_SKULLS];
		short cnt = skulls_ui_collect(skulls_ui.tab, filtered);
		short total_rows = (short)((cnt + 3) / 4);
		short max_scroll = (short)MAX(0, total_rows - 4);
		struct skull_set unlocked = skulls_unlocked_set();

		if (pointer->wheel_steps != 0)
		{
			skulls_ui.scroll = (short)PIN(skulls_ui.scroll - pointer->wheel_steps, 0, max_scroll);
			ui_play_audio_feedback_sound(SOUND_CURSOR);
		}

		if (pointer->right_clicks > 0)
		{
			ui_widget_port_go_back(screen);
			ui_play_audio_feedback_sound(SOUND_BACK);
			return TRUE;
		}

		if (pointer->moved && cnt > 0)
		{
			short r, c;
			for (r = 0; r < 4; r++)
			{
				short ty0 = (short)(86 + r * 78);
				short ty1 = (short)(ty0 + 72);
				if (pointer->y < ty0 || pointer->y > ty1)
					continue;
				for (c = 0; c < 4; c++)
				{
					short tx0 = s_sk_col_x[c];
					short tx1 = (short)(tx0 + 72);
					short idx = (short)((skulls_ui.scroll + r) * 4 + c);
					if (idx < cnt && pointer->x >= tx0 && pointer->x <= tx1)
					{
						skulls_ui.cursor = idx;
						skulls_ui.focus_bar = -1;
						break;
					}
				}
			}
		}

		if (pointer->left_clicks > 0)
		{
			short cx = pointer->click_x;
			short cy = pointer->click_y;
			short i, r, c;

			if (cy >= 50 && cy <= 74)
			{
				for (i = 0; i < 5; i++)
				{
					if (cx >= s_sk_tab_x0[i] && cx <= s_sk_tab_x1[i])
					{
						skulls_ui.tab = i;
						skulls_ui.cursor = 0;
						skulls_ui.scroll = 0;
						skulls_ui.focus_bar = -1;
						ui_play_audio_feedback_sound(SOUND_CURSOR);
						return TRUE;
					}
				}
			}

			for (r = 0; r < 4; r++)
			{
				short ty0 = (short)(86 + r * 78);
				short ty1 = (short)(ty0 + 72);
				if (cy < ty0 || cy > ty1)
					continue;
				for (c = 0; c < 4; c++)
				{
					short tx0 = s_sk_col_x[c];
					short tx1 = (short)(tx0 + 72);
					short idx = (short)((skulls_ui.scroll + r) * 4 + c);
					if (idx < cnt && cx >= tx0 && cx <= tx1)
					{
						int sk_id = filtered[idx];
						skulls_ui.cursor = idx;
						skulls_ui.focus_bar = -1;
						if (!skull_set_has(&unlocked, sk_id))
						{
							ui_play_audio_feedback_sound(SOUND_ERROR);
						}
						else if (skull_set_has(&skulls_menu_set, sk_id))
						{
							skulls_menu_set = skull_set_difference(skulls_menu_set, skull_set_of(sk_id));
							ui_play_audio_feedback_sound(SOUND_BACK);
						}
						else
						{
							skull_set_add(&skulls_menu_set, sk_id);
							if (skull_disables_achievements(sk_id))
							{
								display_error_text_deferred(
									L"\rActivating this skull will\rdisable achievements.", 0);
							}
							ui_play_audio_feedback_sound(SOUND_FORWARD);
						}
						return TRUE;
					}
				}
			}

			if (cy >= 412 && cy <= 448)
			{
				for (i = 0; i < 4; i++)
				{
					if (cx >= s_sk_btn_x0[i] && cx <= s_sk_btn_x1[i])
					{
						if (i == 0)
						{
							struct skull_set on = skull_set_intersection(skulls_menu_set, unlocked);
							skulls_menu_set = skull_set_is_empty(&on) ? unlocked : skull_set_none();
							ui_play_audio_feedback_sound(skull_set_is_empty(&on) ? SOUND_FORWARD : SOUND_BACK);
						}
						else if (i == 1)
						{
							skulls_menu_set = skull_set_none();
							ui_play_audio_feedback_sound(SOUND_BACK);
						}
						else if (i == 2)
						{
							boolean dummy = FALSE;
							skulls_start(screen, &dummy);
						}
						else
						{
							ui_widget_port_go_back(screen);
							ui_play_audio_feedback_sound(SOUND_BACK);
						}
						return TRUE;
					}
				}
			}
		}

		return TRUE;
	}

	return FALSE;
}

static void startup_join_trim_copy(char *dst, size_t dst_size, char const *src)
{
	size_t len;

	if (!dst || dst_size == 0)
		return;
	dst[0] = '\0';
	if (!src)
		return;
	while (*src == ' ' || *src == '\t' || *src == '\r' || *src == '\n')
		src++;
	len = strlen(src);
	while (len > 0 && (src[len - 1] == ' ' || src[len - 1] == '\t' || src[len - 1] == '\r' || src[len - 1] == '\n'))
		len--;
	if (len >= dst_size)
		len = dst_size - 1;
	if (len > 0)
		memcpy(dst, src, len);
	dst[len] = '\0';
}

enum
{
	STARTUP_JOIN_NONE = 0,
	STARTUP_JOIN_INVITE = 1,
	STARTUP_JOIN_DIRECT = 2
};

static struct
{
	boolean initialized;
	boolean done;
	boolean search_started;
	boolean esc_prev;
	int mode;
	char payload[512];
	unsigned char target_id[6];
	unsigned long target_ip;
	real menu_elapsed;
	real search_elapsed;
} s_startup_join;

static void startup_join_cleanup(void)
{
	xnet_clear_direct_join_target();
	dispose_global_network_game_client();
	game_connection_set(0);
	s_startup_join.done = TRUE;
}

/* 1-click startup join via HALO_JOIN_ADDR (ip/host[:port] or halo://join/...) or HALO_JOIN_INVITE */
void menu_functions_startup_join_update(boolean main_menu_loaded, real seconds)
{
	extern struct widget_instance *ui_widget_port_active_screen(void);
	struct widget_instance *screen;
	void *client;
	struct advertised_game *games;
	struct advertised_game *found = NULL;
	short i;

	if (!s_startup_join.initialized)
	{
		char inv_buf[512];
		char addr_buf[512];

		s_startup_join.initialized = TRUE;
		startup_join_trim_copy(inv_buf, sizeof(inv_buf), getenv("HALO_JOIN_INVITE"));
		startup_join_trim_copy(addr_buf, sizeof(addr_buf), getenv("HALO_JOIN_ADDR"));
		if (!inv_buf[0] && !addr_buf[0])
		{
			s_startup_join.done = TRUE;
			return;
		}
		if (inv_buf[0] && p2p_join_invite_target_id(inv_buf, s_startup_join.target_id) > 0)
		{
			s_startup_join.mode = STARTUP_JOIN_INVITE;
			snprintf(s_startup_join.payload, sizeof(s_startup_join.payload), "%s", inv_buf);
		}
		else if (addr_buf[0] && p2p_join_invite_target_id(addr_buf, s_startup_join.target_id) > 0)
		{
			/* FaberOnline v4.0.0 routes tokens containing ':' (including halo://join/...) to HALO_JOIN_ADDR */
			s_startup_join.mode = STARTUP_JOIN_INVITE;
			snprintf(s_startup_join.payload, sizeof(s_startup_join.payload), "%s", addr_buf);
		}
		else if (addr_buf[0])
		{
			s_startup_join.mode = STARTUP_JOIN_DIRECT;
			snprintf(s_startup_join.payload, sizeof(s_startup_join.payload), "%s", addr_buf);
		}
		else
		{
			platform_log("startup_join: ignoring invalid HALO_JOIN_INVITE");
			s_startup_join.done = TRUE;
			return;
		}
		platform_log("startup_join: queued %s join", s_startup_join.mode == STARTUP_JOIN_INVITE ? "invite" : "direct");
	}
	if (s_startup_join.done)
		return;
	if (!main_menu_loaded)
		return;
	if (bink_playback_in_progress())
	{
		bink_playback_stop();
		return;
	}
	screen = ui_widget_port_active_screen();
	if (!screen)
		return;
	if (seconds > 0.0f)
		s_startup_join.menu_elapsed += seconds;
	if (s_startup_join.menu_elapsed < 0.75f)
		return;

	if (!s_startup_join.search_started)
	{
		if (s_startup_join.mode == STARTUP_JOIN_INVITE && !config_boolean("network.online"))
		{
			platform_log("startup_join: network.online is false; aborting invite join immediately");
			display_error_text_deferred(L"\rEnable Internet Play in Network Settings to join invites.", 0);
			ui_play_audio_feedback_sound(SOUND_ERROR);
			s_startup_join.done = TRUE;
			return;
		}
		if (!multiplayer_player(0))
			platform_log("startup_join: no active local profile yet; continuing network discovery");
		dispose_global_network_game_server();
		dispose_global_network_game_client();
		if (!create_global_network_game_client())
		{
			platform_log("startup_join: failed to create network game client");
			game_connection_set(0);
			display_error_text_deferred(L"\rCould not initialize network client.", 0);
			ui_play_audio_feedback_sound(SOUND_ERROR);
			s_startup_join.done = TRUE;
			return;
		}
		game_connection_set(1); /* _game_connection_network_client */
		if (s_startup_join.mode == STARTUP_JOIN_INVITE)
		{
			if (!p2p_join_invite(s_startup_join.payload))
			{
				platform_log("startup_join: failed to start P2P invite join");
				startup_join_cleanup();
				display_error_text_deferred(L"\rUnable to parse startup invite link.", 0);
				ui_play_audio_feedback_sound(SOUND_ERROR);
				return;
			}
		}
		else if (s_startup_join.mode == STARTUP_JOIN_DIRECT)
		{
			if (!xnet_set_direct_join_target(s_startup_join.payload))
			{
				platform_log("startup_join: invalid HALO_JOIN_ADDR \"%s\"", s_startup_join.payload);
				startup_join_cleanup();
				display_error_text_deferred(L"\rInvalid startup server address.", 0);
				ui_play_audio_feedback_sound(SOUND_ERROR);
				return;
			}
			s_startup_join.target_ip = xnet_get_direct_join_ip();
		}
		s_startup_join.search_started = TRUE;
		s_startup_join.search_elapsed = 0.0f;
		s_startup_join.esc_prev = (platform_halo_key_is_down(_key_escape) != 0);
		return;
	}

	{
		boolean esc_now = (platform_halo_key_is_down(_key_escape) != 0);
		if (esc_now && !s_startup_join.esc_prev)
		{
			platform_log("startup_join: cancelled by user");
			startup_join_cleanup();
			ui_play_audio_feedback_sound(SOUND_BACK);
			s_startup_join.esc_prev = TRUE;
			return;
		}
		s_startup_join.esc_prev = esc_now;
	}

	if (seconds > 0.0f)
		s_startup_join.search_elapsed += seconds;
	client = global_network_game_client_get();
	if (!client)
	{
		xnet_clear_direct_join_target();
		game_connection_set(0);
		s_startup_join.done = TRUE;
		return;
	}

	games = network_game_client_get_available_games(client);
	if (games)
	{
		for (i = 0; i < MAXIMUM_ADVERTISED_GAMES; i++)
		{
			if (!network_game_client_advertised_game_is_valid(&games[i]))
				continue;
			if (s_startup_join.mode == STARTUP_JOIN_INVITE)
			{
				if (!memcmp(games[i].xnaddr + 2, s_startup_join.target_id, 6))
				{
					found = &games[i];
					break;
				}
			}
			else if (s_startup_join.mode == STARTUP_JOIN_DIRECT)
			{
				if (!memcmp(games[i].xnaddr + 8, &s_startup_join.target_ip, 4))
				{
					found = &games[i];
					break;
				}
				if (!found && s_startup_join.search_elapsed >= 1.5f && xnet_direct_join_target_responded())
					found = &games[i];
			}
		}
	}

	if (found)
	{
		boolean deleted = FALSE;

		xnet_clear_direct_join_target();
		if (!network_game_client_advertised_game_compatible(client, found, TRUE))
		{
			platform_log("startup_join: found server is incompatible");
			startup_join_cleanup();
			return;
		}
		multiplayer_player(0);
		if (advertised_in_progress(found))
		{
			csmemcpy(multiplayer.preview_key_id, found->key_id, sizeof(multiplayer.preview_key_id));
			csmemcpy(multiplayer.preview_xnaddr, found->xnaddr, sizeof(multiplayer.preview_xnaddr));
			ui_widget_port_open(screen, PREVIEW_NAME, &deleted);
			platform_log("startup_join: opened preview screen for in-progress game");
			s_startup_join.done = TRUE;
			return;
		}
		if (!found->open)
		{
			platform_log("startup_join: target server is closed");
			startup_join_cleanup();
			display_error_text_deferred(L"\rThat game is closed.", 0);
			ui_play_audio_feedback_sound(SOUND_ERROR);
			return;
		}
		if (!ui_widget_port_join(screen, found, LOBBY_NAME, 0, &deleted))
		{
			platform_log("startup_join: ui_widget_port_join declined target game");
			startup_join_cleanup();
			ui_play_audio_feedback_sound(SOUND_ERROR);
			return;
		}
		platform_log("startup_join: joined target lobby");
		s_startup_join.done = TRUE;
		return;
	}

	if (s_startup_join.mode == STARTUP_JOIN_INVITE)
	{
		int stage = P2P_JOIN_NONE;
		char reason[16];

		p2p_join_progress(&stage, reason, sizeof(reason));
		if (stage == P2P_JOIN_FAILED)
		{
			platform_log("startup_join: P2P invite join failed (%s)", reason[0] ? reason : "unknown");
			startup_join_cleanup();
			display_error_text_deferred(L"\rCould not reach invited host.", 0);
			ui_play_audio_feedback_sound(SOUND_ERROR);
			return;
		}
	}

	if (s_startup_join.search_elapsed > 25.0f)
	{
		platform_log("startup_join: timed out after 25s waiting for server");
		startup_join_cleanup();
		display_error_text_deferred(L"\rCould not reach startup server.", 0);
		ui_play_audio_feedback_sound(SOUND_ERROR);
	}
}

void menu_functions_startup_join_draw(void)
{
	long font_tag;
	real_argb_color col = { 1.0f, 0.78f, 0.91f, 1.0f };
	wchar_t msg[96];
	int secs;

	if (s_startup_join.done || !s_startup_join.search_started)
		return;
	font_tag = tag_loaded('font', "ui\\small_ui");
	if (font_tag == NONE)
		font_tag = tag_loaded('font', "ui\\large_ui");
	if (font_tag == NONE)
		return;
	secs = (int)s_startup_join.search_elapsed;
	usnprintf(msg, NUMBEROF(msg) - 1, L"%ls (%ds)  [ESC CANCEL]",
		s_startup_join.mode == STARTUP_JOIN_INVITE ? L"CONNECTING TO INVITE..." : L"CONNECTING TO SERVER...",
		secs);
	menu_draw_quad_rect(140, 10, 500, 34, 0xD8061428UL);
	menu_draw_quad_rect(140, 10, 500, 11, 0xCC2896FFUL);
	menu_draw_quad_rect(140, 33, 500, 34, 0xCC2896FFUL);
	menu_draw_quad_rect(140, 10, 141, 34, 0xCC2896FFUL);
	menu_draw_quad_rect(499, 10, 500, 34, 0xCC2896FFUL);
	menu_draw_unicode_text(146, 14, 494, 32, font_tag, 2, &col, msg);
}

#include "custom_edition_menu_events.inl"
