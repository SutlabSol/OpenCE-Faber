/*
 * FABER_EVENTS.H
 *
 * Limited-time seasonal & admin-controlled events for FaberCE.
 * Works offline via deterministic UTC calendar windows and syncs live
 * admin overrides from https://halostats.cc/api/events with local cache.
 */
#ifndef __FABER_EVENTS_H
#define __FABER_EVENTS_H
#pragma once

#include "cseries/cseries.h"

#ifdef __cplusplus
extern "C" {
#endif

#define FABER_MAX_LIVE_EVENTS 16

enum faber_event_override_mode
{
	_event_override_auto = 0,
	_event_override_force_active = 1,
	_event_override_force_inactive = 2
};

struct faber_live_event
{
	char event_id[32];
	char title[48];
	char description[160];
	short nameplate_id;        /* 56..59 etc. */
	short emblem_id;           /* NONE or 0..31 */
	char start_utc[24];        /* YYYY-MM-DDTHH:MM:SSZ or MM-DD */
	char end_utc[24];
	short override_mode;       /* enum faber_event_override_mode */
	char challenge_type[24];   /* "ff_sets", "headshots", "flood_waves", "matches", "kills" */
	long challenge_target;
	long player_progress;
	boolean currently_active;
	boolean unlocked_by_player;
};

void faber_events_initialize(void);
void faber_events_update(void);

short faber_events_count(void);
boolean faber_events_get(short index, struct faber_live_event *out_event);
boolean faber_events_find_by_nameplate(short nameplate_id, struct faber_live_event *out_event);
boolean faber_events_is_nameplate_unlocked(short nameplate_id, char *out_req, size_t req_sz, long *out_cur, long *out_tgt);
void faber_events_notify_progress(char const *challenge_type, long delta);
void faber_events_load_profile_line(char const *line);
size_t faber_events_append_profile_lines(char *buf, size_t pos, size_t cap);
size_t faber_events_append_telemetry_json(char *buf, size_t pos, size_t cap);
void faber_events_reset_profile_state(void);

#ifdef __cplusplus
}
#endif

#endif /* __FABER_EVENTS_H */
