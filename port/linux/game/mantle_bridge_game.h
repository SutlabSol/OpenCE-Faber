/*
MANTLE_BRIDGE_GAME.H

Game-side request dispatch and boot/reload pose state for the
Mantle Editor Bridge (Protocol v1).
*/

#ifndef __MANTLE_BRIDGE_GAME_H
#define __MANTLE_BRIDGE_GAME_H

#ifdef __cplusplus
extern "C" {
#endif

void mantle_bridge_game_on_startup(void);
void mantle_bridge_game_tick(void);
void mantle_bridge_game_on_map_unload(void);
int mantle_bridge_game_handle_request(
	char const *method,
	char const *path,
	char const *query,
	unsigned char const *body,
	unsigned int body_len,
	int *status_code_out,
	char *resp_buf,
	unsigned int resp_cap);

#ifdef __cplusplus
}
#endif

#endif /* __MANTLE_BRIDGE_GAME_H */
