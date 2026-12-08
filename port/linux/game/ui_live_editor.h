/*
UI_LIVE_EDITOR.H

In-Engine Live UI Forge Mode ([F7]) for FaberCE UI & HUD Theme Customization.
Supports dragging/resizing/recoloring/PNG-swapping menu widgets over the live
3D ui.map background as well as in-game HUD elements and overlays.
*/

#ifndef UI_LIVE_EDITOR_H
#define UI_LIVE_EDITOR_H

struct halo_ui_pointer;

void ui_live_editor_toggle(void);
void ui_live_editor_reset_widgets(void);
int ui_live_editor_active(void);
void ui_live_editor_poll_hotkeys(void);
int ui_live_editor_pointer(struct halo_ui_pointer const *pointer);
void ui_live_editor_draw(void);

#endif /* UI_LIVE_EDITOR_H */
