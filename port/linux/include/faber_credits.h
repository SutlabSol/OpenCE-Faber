/*
 * FABER_CREDITS.H
 *
 * In-game Halo CE-styled scrollable Credits & Source Attribution overlay
 * (port/linux/game/faber_credits.c).
 */

#ifndef FABER_CREDITS_H
#define FABER_CREDITS_H

#include "cseries/cseries.h"
#include "halo_ui_pointer.h"

void faber_credits_open(void);
void faber_credits_close(void);
void faber_credits_toggle(void);
int faber_credits_is_open(void);
int faber_credits_is_blocking_input(void);
void faber_credits_update(void);
void faber_credits_draw(void);
boolean faber_credits_handle_pointer(struct halo_ui_pointer const *pointer);

#endif /* FABER_CREDITS_H */
