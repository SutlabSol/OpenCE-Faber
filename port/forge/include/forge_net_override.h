/*
 * OpenCE : Faber - Dynamic Network Version Override Header
 * Included via -include on network_client_manager.c, network_server_message_handler.c, and p2p_lobby.c.
 * Routes HALO_PORT_NETWORK_VERSION through forge_get_network_version():
 *   - Standard Multiplayer menu -> OpenCE's own HALO_PORT_NETWORK_VERSION (standard OpenCE servers/clients)
 *   - Forge Multiplayer menu    -> FORGE_NETWORK_VERSION (Forge-only servers/clients)
 */

#ifndef FORGE_NET_OVERRIDE_H
#define FORGE_NET_OVERRIDE_H

#include "halo_port_limits.h"

#define OCEM_FABER_LOBBY_NETWORK_VERSION 144

#ifdef __cplusplus
extern "C" {
#endif

extern int g_forge_session_enabled;
extern int forge_network_version_is_isolated(void);
extern int forge_ocem_lobby_is_active(void);
extern void forge_set_ocem_lobby_client(int active);
extern long forge_get_network_version(void);
extern int forge_network_version_plays(unsigned int theirs, int mcc);

#ifdef __cplusplus
}
#endif

#undef HALO_PORT_NETWORK_VERSION
#define HALO_PORT_NETWORK_VERSION (forge_get_network_version())

#undef HALO_PORT_NETWORK_VERSION_PLAYS
#define HALO_PORT_NETWORK_VERSION_PLAYS(theirs, mcc) \
	(forge_network_version_plays((unsigned int)(theirs), (mcc) ? 1 : 0))

#endif /* FORGE_NET_OVERRIDE_H */
