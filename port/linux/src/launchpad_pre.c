/*
LAUNCHPAD_PRE.C

Pre-engine standalone first-run Xbox Disc (.iso/.xiso) importer (Desktop only).
Standalone FaberCE boots directly into FaberCE (no 3-card Launchpad, no SPV3
installer); this window only appears on first run if maps/ui.map is missing
and HALO_EXTERNAL_LAUNCHPAD!=1.
*/

#include "launchpad_pre.h"
#include "launchpad_art.h"
#include "launchpad_bridge.h"
#include "platform.h"

#include <SDL3/SDL.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static int lp_pre_initial_title = _launchpad_title_opence;

int launchpad_pre_initial_title(void)
{
	return _launchpad_title_opence;
}

#if defined(HALO_ANDROID) || defined(HALO_WEB)

int launchpad_pre_run(const char *destination, int *chosen_title_out)
{
	(void)destination;
	lp_pre_initial_title = _launchpad_title_opence;
	if (chosen_title_out)
		*chosen_title_out = _launchpad_title_opence;
	return 1;
}

#else

enum lp_pre_focus
{
	LP_PRE_PICK_ISO = 0,
	LP_PRE_QUIT = 1
};

enum lp_pre_screen
{
	LP_SCREEN_PROMPT = 0,
	LP_SCREEN_XISO_PROGRESS = 1
};

static int lp_pre_find_nearby_iso(const char *directory, char *out_path, size_t cap)
{
	static const char *const patterns[] = { "*.iso", "*.xiso" };
	int p;

	if (!directory || !directory[0])
		return 0;
	for (p = 0; p < 2; p++)
	{
		int count = 0;
		char **files = SDL_GlobDirectory(directory, patterns[p], SDL_GLOB_CASEINSENSITIVE, &count);
		if (files && count > 0)
		{
			snprintf(out_path, cap, "%s/%s", directory, files[0]);
			SDL_free(files);
			return 1;
		}
		SDL_free(files);
	}
	return 0;
}

static int lp_point_in_rect(float x, float y, const SDL_FRect *r)
{
	return x >= r->x && x < (r->x + r->w) && y >= r->y && y < (r->y + r->h);
}

static void lp_draw_button_pill(SDL_Renderer *r, const SDL_FRect *rect, const char *label, int focused)
{
	SDL_SetRenderDrawColor(r, focused ? 24 : 14, focused ? 68 : 34, focused ? 122 : 62, 240);
	SDL_RenderFillRect(r, rect);
	SDL_SetRenderDrawColor(r, focused ? 120 : 64, focused ? 218 : 124, focused ? 255 : 178, 255);
	SDL_RenderRect(r, rect);
	SDL_SetRenderDrawColor(r, 242, 248, 255, 255);
	SDL_RenderDebugText(r, rect->x + 14.0f, rect->y + (rect->h - 8.0f) * 0.5f, label);
}

static void lp_draw_background(SDL_Renderer *r)
{
	int y;

	SDL_SetRenderDrawColor(r, 6, 12, 22, 255);
	SDL_RenderClear(r);
	for (y = 0; y < 480; y += 4)
	{
		float ny = (float)y / 480.0f;
		SDL_FRect strip = { 0.0f, (float)y, 640.0f, 4.0f };
		Uint8 cr = (Uint8)(6.0f + 10.0f * (1.0f - ny));
		Uint8 cg = (Uint8)(14.0f + 24.0f * (1.0f - ny));
		Uint8 cb = (Uint8)(26.0f + 42.0f * (1.0f - ny));
		SDL_SetRenderDrawColor(r, cr, cg, cb, 255);
		SDL_RenderFillRect(r, &strip);
	}
}

int launchpad_pre_run(const char *destination, int *chosen_title_out)
{
	static const SDL_FRect r_pick = { 132.0f, 326.0f, 172.0f, 34.0f };
	static const SDL_FRect r_quit = { 336.0f, 326.0f, 172.0f, 34.0f };
	const char *ext_lp = getenv("HALO_EXTERNAL_LAUNCHPAD");
	SDL_Window *window;
	SDL_Renderer *renderer;
	enum lp_pre_screen screen = LP_SCREEN_PROMPT;
	int focus = LP_PRE_PICK_ISO;
	int result = 0;
	int done = 0;
	char status_banner[256] = "";

	lp_pre_initial_title = _launchpad_title_opence;
	if (chosen_title_out)
		*chosen_title_out = _launchpad_title_opence;

	/* Boot straight into FaberCE when maps are ready or managed externally by FaberOnline. */
	if (platform_has_xbox_maps(destination) || (ext_lp && strcmp(ext_lp, "1") == 0))
		return 1;

	window = SDL_CreateWindow("FaberCE First-Time Setup", 1280, 720,
		SDL_WINDOW_RESIZABLE | SDL_WINDOW_HIGH_PIXEL_DENSITY);
	if (!window)
		return 0;
	renderer = SDL_CreateRenderer(window, NULL);
	if (!renderer)
	{
		SDL_DestroyWindow(window);
		return 0;
	}
	SDL_SetRenderVSync(renderer, 1);
	SDL_SetRenderLogicalPresentation(renderer, 640, 480, SDL_LOGICAL_PRESENTATION_LETTERBOX);

	while (!done)
	{
		SDL_Event event;
		while (SDL_PollEvent(&event))
		{
			SDL_ConvertEventToRenderCoordinates(renderer, &event);
			if (event.type == SDL_EVENT_QUIT || event.type == SDL_EVENT_WINDOW_CLOSE_REQUESTED)
			{
				result = 0;
				done = 1;
				break;
			}
			if (screen == LP_SCREEN_PROMPT)
			{
				int activate = 0;
				if (event.type == SDL_EVENT_KEY_DOWN && !event.key.repeat)
				{
					SDL_Scancode sc = event.key.scancode;
					if (sc == SDL_SCANCODE_ESCAPE)
					{
						result = 0;
						done = 1;
						break;
					}
					else if (sc == SDL_SCANCODE_LEFT || sc == SDL_SCANCODE_RIGHT || sc == SDL_SCANCODE_TAB)
						focus = (focus == LP_PRE_PICK_ISO) ? LP_PRE_QUIT : LP_PRE_PICK_ISO;
					else if (sc == SDL_SCANCODE_RETURN || sc == SDL_SCANCODE_KP_ENTER || sc == SDL_SCANCODE_SPACE)
						activate = 1;
				}
				else if (event.type == SDL_EVENT_MOUSE_MOTION)
				{
					if (lp_point_in_rect(event.motion.x, event.motion.y, &r_pick)) focus = LP_PRE_PICK_ISO;
					if (lp_point_in_rect(event.motion.x, event.motion.y, &r_quit)) focus = LP_PRE_QUIT;
				}
				else if (event.type == SDL_EVENT_MOUSE_BUTTON_DOWN && event.button.button == SDL_BUTTON_LEFT)
				{
					if (lp_point_in_rect(event.button.x, event.button.y, &r_pick)) { focus = LP_PRE_PICK_ISO; activate = 1; }
					if (lp_point_in_rect(event.button.x, event.button.y, &r_quit)) { focus = LP_PRE_QUIT; activate = 1; }
				}

				if (activate)
				{
					if (focus == LP_PRE_QUIT)
					{
						result = 0;
						done = 1;
						break;
					}
					else
					{
						char iso_path[1024] = "";
						if (lp_pre_find_nearby_iso(destination, iso_path, sizeof(iso_path)) ||
							platform_pick_file("Xbox Disc Image", "iso;xiso", destination, iso_path, sizeof(iso_path)))
						{
							platform_extract_xbox_iso_reset();
							if (platform_extract_xbox_iso_start(iso_path, destination))
							{
								screen = LP_SCREEN_XISO_PROGRESS;
								status_banner[0] = '\0';
							}
							else
							{
								snprintf(status_banner, sizeof(status_banner), "Could not start Xbox .ISO extraction.");
							}
						}
					}
				}
			}
		}

		if (done)
			break;

		if (screen == LP_SCREEN_XISO_PROGRESS)
		{
			struct platform_xiso_progress xp;
			platform_extract_xbox_iso_poll(&xp);
			if (xp.state == 2 && platform_has_xbox_maps(destination))
			{
				result = 1;
				done = 1;
				break;
			}
			else if (xp.state == 3)
			{
				snprintf(status_banner, sizeof(status_banner), "Extraction error: %s",
					xp.error[0] ? xp.error : "unknown error");
				screen = LP_SCREEN_PROMPT;
			}
		}

		lp_draw_background(renderer);
		if (screen == LP_SCREEN_PROMPT)
		{
			SDL_FRect panel = { 60.0f, 108.0f, 520.0f, 280.0f };
			SDL_SetRenderDrawColor(renderer, 12, 24, 42, 240);
			SDL_RenderFillRect(renderer, &panel);
			SDL_SetRenderDrawColor(renderer, 100, 198, 245, 255);
			SDL_RenderRect(renderer, &panel);
			SDL_SetRenderDrawColor(renderer, 255, 255, 255, 255);
			SDL_RenderDebugText(renderer, 88.0f, 136.0f, "FABERCE STANDALONE SETUP");
			SDL_SetRenderDrawColor(renderer, 196, 224, 245, 255);
			SDL_RenderDebugText(renderer, 88.0f, 174.0f, "Xbox Halo maps (maps/ui.map) were not found.");
			SDL_RenderDebugText(renderer, 88.0f, 196.0f, "Select your Original Xbox Halo .ISO / .XISO disc image to extract maps,");
			SDL_RenderDebugText(renderer, 88.0f, 218.0f, "or copy maps/ beside FaberCE.exe.");
			if (status_banner[0])
			{
				SDL_SetRenderDrawColor(renderer, 255, 220, 140, 255);
				SDL_RenderDebugText(renderer, 88.0f, 266.0f, status_banner);
			}
			lp_draw_button_pill(renderer, &r_pick, "SELECT XBOX .ISO", focus == LP_PRE_PICK_ISO);
			lp_draw_button_pill(renderer, &r_quit, "QUIT", focus == LP_PRE_QUIT);
		}
		else
		{
			struct platform_xiso_progress xp;
			SDL_FRect panel = { 60.0f, 140.0f, 520.0f, 180.0f };
			SDL_FRect bar_bg = { 84.0f, 242.0f, 472.0f, 22.0f };
			SDL_FRect bar_fg = bar_bg;
			char line[256];
			float frac;

			platform_extract_xbox_iso_poll(&xp);
			frac = xp.total ? (float)((double)xp.done / (double)xp.total) : 0.0f;
			if (frac < 0.0f) frac = 0.0f;
			if (frac > 1.0f) frac = 1.0f;

			SDL_SetRenderDrawColor(renderer, 12, 24, 42, 245);
			SDL_RenderFillRect(renderer, &panel);
			SDL_SetRenderDrawColor(renderer, 100, 198, 245, 255);
			SDL_RenderRect(renderer, &panel);
			SDL_SetRenderDrawColor(renderer, 255, 255, 255, 255);
			SDL_RenderDebugText(renderer, 84.0f, 166.0f, "EXTRACTING ORIGINAL XBOX HALO MAPS (.ISO)...");
			snprintf(line, sizeof(line), "File: %s", xp.current_file[0] ? xp.current_file : "Preparing...");
			SDL_SetRenderDrawColor(renderer, 196, 224, 245, 255);
			SDL_RenderDebugText(renderer, 84.0f, 196.0f, line);
			snprintf(line, sizeof(line), "%llu / %llu MB  (%.0f%%)",
				xp.done >> 20, xp.total >> 20, (double)(frac * 100.0f));
			SDL_RenderDebugText(renderer, 84.0f, 218.0f, line);
			SDL_SetRenderDrawColor(renderer, 36, 48, 64, 255);
			SDL_RenderFillRect(renderer, &bar_bg);
			bar_fg.w *= frac;
			SDL_SetRenderDrawColor(renderer, 88, 204, 255, 255);
			SDL_RenderFillRect(renderer, &bar_fg);
		}
		SDL_RenderPresent(renderer);
		SDL_Delay(16);
	}

	SDL_DestroyRenderer(renderer);
	SDL_DestroyWindow(window);
	return result;
}

#endif /* !HALO_ANDROID && !HALO_WEB */
