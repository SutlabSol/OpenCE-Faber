/*
UI_LIVE_EDITOR.H

In-Engine Live UI Forge Mode ([F7]) for FaberCE UI & HUD Theme Customization.
Supports dragging/resizing/recoloring/PNG-swapping menu widgets over the live
3D ui.map background as well as in-game HUD elements and overlays.
*/

#ifndef UI_LIVE_EDITOR_H
#define UI_LIVE_EDITOR_H

struct halo_ui_pointer;
struct widget_instance;

void ui_live_editor_toggle(void);
int ui_live_editor_blocked_by_modern_layout(void);
void ui_live_editor_reset_widgets(void);
void ui_live_editor_clear_widget_refs(void);
int ui_live_editor_active(void);
int ui_live_editor_is_typing(void);
int ui_live_editor_should_draw(void);
void ui_live_editor_poll_hotkeys(void);
int ui_live_editor_pointer(struct halo_ui_pointer const *pointer);
void ui_live_editor_draw(void);
int ui_live_editor_key_down(short key_code, short ascii_code);
unsigned char const *ui_live_editor_map_card_preview_png(
	char const *map_id, unsigned long *out_size, unsigned long *out_gen);
void ui_live_editor_note_map_cards_changed(void);

#endif /* UI_LIVE_EDITOR_H */
