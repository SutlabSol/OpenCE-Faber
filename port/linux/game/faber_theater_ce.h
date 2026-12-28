/* SPDX-License-Identifier: MIT */
/*
 * FABER_THEATER_CE.H
 *
 * Strict C89 bridge connecting FaberCE's native replay recorder & CLI flags
 * to the universal FTHTR001 telemetry tap (faber_theater_tap.h).
 * Completely inert (zero I/O, zero allocations) when HALO_THEATER_SHARED_ROOT
 * is unset or HALO_THEATER_AUTO_RECORD == "0".
 */

#ifndef FABER_THEATER_CE_H
#define FABER_THEATER_CE_H

#ifdef __cplusplus
extern "C" {
#endif

int faber_theater_ce_is_enabled(void);
int faber_theater_ce_get_auto_record(void);
int faber_theater_ce_set_auto_record(int enabled);
void faber_theater_ce_start(const char *map_scenario, const char *gametype, const char *server_name, int is_client);
void faber_theater_ce_tick(void);
void faber_theater_ce_stop(const char *native_ocreplay_path);

/* Offline headless converter: reads an OCREPLAY v2-v4 header + zlib stream
 * and emits a FaberTheater-compatible match package inside out_root/films/faberce/<match_id>/.
 * Returns 0 on success, non-zero on error. */
int faber_theater_ce_convert_ocreplay(const char *ocreplay_path, const char *out_root);

const char *faber_theater_ce_get_cli_play_path(void);
long faber_theater_ce_get_cli_seek_ms(void);
int faber_theater_ce_get_cli_pov(void);
const char *faber_theater_ce_get_cli_project_path(void);

#ifdef __cplusplus
}
#endif

#endif /* FABER_THEATER_CE_H */
