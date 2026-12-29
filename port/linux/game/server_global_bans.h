/*
 * SERVER_GLOBAL_BANS.H
 * Suite-wide Ed25519-signed banlist fetcher, atomic cache, and fail-open
 * join checker keyed strictly on verified player_id / Ed25519 pubkey / HWID SHA-256
 * (never raw IPs). Strict C89 (gnu89), -Wall -Wextra clean.
 */

#ifndef SERVER_GLOBAL_BANS_H
#define SERVER_GLOBAL_BANS_H

#ifdef __cplusplus
extern "C" {
#endif

/* Initializes global ban subsystem (loads last verified cache if present). */
void server_global_bans_init(void);

/* Returns 1 if server.global_bans is active (default false standalone, true when
 * HALO_SUITE_MODE=faberce unless explicitly overridden). */
int server_global_bans_enabled(void);

/* Polls background fetch / refreshes every 5 minutes when enabled. */
void server_global_bans_tick(void);

/* Forces an immediate async refresh from server.global_bans_url. */
void server_global_bans_refresh_now(void);

/* Parses, Ed25519-verifies, and atomically applies a JSON snapshot from /api/blam-live/bans.
 * If pubkey_hex is empty, fails closed (returns 0). Returns 1 if accepted. */
int server_global_bans_apply_json(
	const char *json,
	const char *pubkey_hex,
	unsigned long now_unix,
	int write_cache);

/* Checks player identity against active Ed25519-verified global bans.
 * Returns 1 if banned (populating out_reason if non-NULL), 0 otherwise. */
int server_global_bans_check(
	const char *player_id,
	const char *ed25519_pubkey,
	const char *hwid_sha256,
	char *out_reason,
	int out_reason_size);

/* Number of active entries currently loaded. */
int server_global_bans_count(void);

/* Returns unix timestamp of last verified snapshot (0 if none). */
unsigned long server_global_bans_last_sync(void);

/* Enables/disables at runtime (1=on, 0=off, -1=reset to auto config/env). */
void server_global_bans_set_enabled(int enabled);

#ifdef __cplusplus
}
#endif

#endif /* SERVER_GLOBAL_BANS_H */
