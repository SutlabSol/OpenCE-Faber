/*
 * FABER_BLAM_LIVE_CE.H
 * Optional RAM-only Live Ticket minting, unified halostats.cc lobby mirroring
 * (45s heartbeat + clean close), and Ranked TrueSkill result submission to
 * FaberBlamLive (/t/halo1/api/ce/ranked-result).
 * Keeps WebRTC (brokers.txt) and masters.txt 100% intact and fails soft offline.
 * Strict C89 (gnu89), -Wall -Wextra clean.
 */

#ifndef FABER_BLAM_LIVE_CE_H
#define FABER_BLAM_LIVE_CE_H

#ifdef __cplusplus
extern "C" {
#endif

#define FABER_BLAM_LIVE_TICKET_MAX 1024

/* Parses a /api/blam-live/ticket JSON response into out_ticket and out_expires.
 * Returns 1 on valid response, 0 otherwise. */
int faber_blam_live_parse_ticket_json(
	const char *json,
	char *out_ticket,
	int out_ticket_size,
	unsigned long *out_expires);

/* Requests/refreshes the RAM-only 12h Live Ticket (never written to disk). */
void faber_blam_live_ce_tick(void);

/* Returns the current RAM-only ticket if unexpired, else "". */
const char *faber_blam_live_ce_get_ticket(void);

/* Sends a 45s lobby heartbeat to halostats.cc /api/lobbies (edition="faberce")
 * when server.mirror_halostats_lobby is enabled. Safe no-op when disabled/offline. */
void faber_blam_live_ce_lobby_heartbeat(
	const char *lobby_id,
	const char *title,
	const char *map_name,
	const char *gametype,
	int players,
	int max_players,
	const char *join_token,
	const char *required_packs_csv);

/* Closes the mirrored lobby on server shutdown (POST action="host_close"). */
void faber_blam_live_ce_lobby_close(const char *lobby_id);

/* Submits a Ranked match result JSON payload to FaberBlamLive /t/halo1/api/ce/ranked-result. */
int faber_blam_live_ce_submit_ranked(const char *json_payload);

#ifdef __cplusplus
}
#endif

#endif /* FABER_BLAM_LIVE_CE_H */
