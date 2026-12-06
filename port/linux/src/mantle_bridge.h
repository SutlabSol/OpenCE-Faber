/*
MANTLE_BRIDGE.H

Opt-in localhost-only Mantle Editor Bridge (Protocol v1).
100% dormant unless both debug.editor_bridge_port (> 0) and
debug.editor_bridge_token (non-empty) are configured.
*/

#ifndef __MANTLE_BRIDGE_H
#define __MANTLE_BRIDGE_H

#ifdef __cplusplus
extern "C" {
#endif

void mantle_bridge_initialize(void);
void mantle_bridge_process(void);
void mantle_bridge_dispose(void);
void mantle_bridge_on_map_unload(void);

#ifdef __cplusplus
}
#endif

#endif /* __MANTLE_BRIDGE_H */
