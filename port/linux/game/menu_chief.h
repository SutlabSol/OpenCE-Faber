/*
 * MENU_CHIEF.H
 *
 * Dual-species (Spartan-II & Sangheili Elite) animated 3D model preview
 * rendered cleanly inside UI menu panels.
 */

#ifndef MENU_CHIEF_H
#define MENU_CHIEF_H
#pragma once

struct bitmap_data;
struct faber_armor_loadout;

void menu_chief_tags_loaded(char const *map_name);
void menu_chief_tags_unloaded(void);
boolean menu_chief_bitmap_read(struct bitmap_data *bitmap, void *buffer);

boolean menu_chief_draw(short x0, short y0, short x1, short y1, short color_index, boolean controlled);
boolean menu_chief_draw_loadout(
	short x0,
	short y0,
	short x1,
	short y1,
	struct faber_armor_loadout const *loadout,
	boolean controlled);

boolean menu_chief_species_ready(short species);
void menu_chief_rotate_by(real delta_radians);
void menu_chief_cycle_weapon(short species);
char const *menu_chief_current_weapon_name(short species);

#endif
