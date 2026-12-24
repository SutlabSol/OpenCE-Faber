/*
LAUNCHPAD_MODE.C

Manages standalone FaberCE boot mode and clean return to external FaberOnline hub
when HALO_EXTERNAL_LAUNCHPAD=1.
Strict C89 (gnu89) for compatibility across Windows, Linux, Android, and Web.
*/

#include "cseries.h"
#include "main/main.h"
#include "launchpad_mode.h"
#include "spv3_coop.h"
#include "faber_lite_loader.h"

#include <stdlib.h>
#include <string.h>

extern int halo_server_mode(void);
extern char const *config_string(char const *name);
extern void main_menu_unload(void);
extern void main_goto_main_menu(void);
extern void faber_guide_close(void);
extern void faber_credits_close(void);
extern void faber_social_shutdown(void);
extern boolean main_menu_is_active(void);

static boolean lp_initialized = FALSE;
static enum launchpad_title lp_active = _launchpad_title_opence;

void launchpad_mode_initialize(void)
{
	if (lp_initialized)
		return;
	lp_initialized = TRUE;
	/* Standalone FaberCE boots directly into FaberCE (3-card Launchpad and SPV3/Xbox modes live in FaberOnline/FaberCore). */
	lp_active = _launchpad_title_opence;
}

boolean launchpad_is_at_screen(void)
{
	launchpad_mode_initialize();
	return FALSE;
}

boolean launchpad_spv3_full_ui_active(void)
{
	launchpad_mode_initialize();
	return FALSE;
}

int launchpad_is_spv3_theme_active(void)
{
	return spv3_coop_is_spv3_map(NULL) ? 1 : 0;
}

enum launchpad_title launchpad_active_title(void)
{
	launchpad_mode_initialize();
	return lp_active;
}

void launchpad_select_title(enum launchpad_title title)
{
	(void)title;
	launchpad_mode_initialize();
	lp_active = _launchpad_title_opence;
	spv3_menu_reset_for_mode_switch();
	if (main_menu_is_active())
		main_menu_unload();
	main_goto_main_menu();
}

void launchpad_return_to_screen(void)
{
	extern boolean console_is_active(void);
	extern boolean network_chat_typing(void);
	extern int halo_menu_text_typing(void);
	extern int ui_live_editor_active(void);
	char const *ext_lp = getenv("HALO_EXTERNAL_LAUNCHPAD");

	launchpad_mode_initialize();
	if (halo_server_mode())
		return;
	/* Only exit back to hub when launched externally by FaberOnline.exe, never mid-match or while typing. */
	if (!ext_lp || strcmp(ext_lp, "1") != 0 || !main_menu_is_active())
		return;
	if (console_is_active() || network_chat_typing() || halo_menu_text_typing() ||
		faber_social_is_typing() || ui_live_editor_active())
		return;
	faber_guide_close();
	faber_credits_close();
	faber_social_shutdown();
	fl_loader_shutdown();
	if (main_menu_is_active())
		main_menu_unload();
	exit(0);
}
