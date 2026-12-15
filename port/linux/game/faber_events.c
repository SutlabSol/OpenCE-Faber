/*
 * FABER_EVENTS.C
 *
 * Limited-time seasonal & admin-controlled events for FaberCE:
 * - Works offline via deterministic UTC calendar windows (Dec 15..Jan 10, etc.)
 * - Polls https://halostats.cc/api/events non-blockingly via community_net
 *   so admins can toggle override_mode ("auto", "force_active", "force_inactive"),
 *   adjust start_utc/end_utc windows, or allocate custom unlock windows at any time.
 * - Caches server manifest in Faber_data/events_cache.json for offline parity.
 */

#include <ctype.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>

#include "cseries/cseries.h"
#include "faber_events.h"
#include "faber_lite_loader.h"
#include "halo_firefight.h"
#include "../src/community_net.h"

unsigned long system_milliseconds(void);
void platform_log(char const *format, ...);
int config_boolean(const char *name);

/* ---------- constants */

#define FABER_EVENTS_CACHE_PATH "Faber_data/events_cache.json"
#define FABER_EVENTS_POLL_INTERVAL_MS (15UL * 60UL * 1000UL)

/* ---------- state */

struct faber_event_prog_entry
{
	char event_id[32];
	long progress;
	boolean unlocked;
};

static struct faber_live_event s_events[FABER_MAX_LIVE_EVENTS];
static boolean s_server_active_known[FABER_MAX_LIVE_EVENTS];
static boolean s_server_active_val[FABER_MAX_LIVE_EVENTS];
static short s_event_count = 0;
static struct faber_event_prog_entry s_profile_prog[FABER_MAX_LIVE_EVENTS];
static short s_profile_prog_count = 0;
static boolean s_initialized = FALSE;
static int s_poll_ticket = 0;
static unsigned long s_last_poll_ms = 0;
static char s_server_utc[24] = "";

/* ---------- helpers */

static int parse_utc_parts(char const *utc, int *yr, int *mo, int *dy, int *hr, int *mn)
{
	int y = 0, m = 0, d = 0, h = 0, n = 0;
	if (!utc || !utc[0])
		return 0;
	if (sscanf(utc, "%d-%d-%dT%d:%d", &y, &m, &d, &h, &n) >= 3)
	{
		*yr = y; *mo = m; *dy = d; *hr = h; *mn = n;
		return 2; /* full YYYY-MM-DD */
	}
	if (sscanf(utc, "%d-%d", &m, &d) == 2)
	{
		*yr = 0; *mo = m; *dy = d; *hr = 0; *mn = 0;
		return 1; /* recurring MM-DD */
	}
	return 0;
}

static void get_effective_utc_now(int *out_y, int *out_m, int *out_d, int *out_hr, int *out_mn)
{
	int sy = 0, sm = 0, sd = 0, sh = 0, sn = 0;
	if (s_server_utc[0] && parse_utc_parts(s_server_utc, &sy, &sm, &sd, &sh, &sn) == 2)
	{
		*out_y = sy; *out_m = sm; *out_d = sd; *out_hr = sh; *out_mn = sn;
		return;
	}
	{
#ifdef _WIN32
		__time64_t now_t = _time64(NULL);
		struct tm *gmt = _gmtime64(&now_t);
#else
		time_t now_t = time(NULL);
		struct tm *gmt = gmtime(&now_t);
#endif
		if (gmt)
		{
			*out_y = gmt->tm_year + 1900;
			*out_m = gmt->tm_mon + 1;
			*out_d = gmt->tm_mday;
			*out_hr = gmt->tm_hour;
			*out_mn = gmt->tm_min;
			return;
		}
	}
	*out_y = 2026; *out_m = 12; *out_d = 6; *out_hr = 0; *out_mn = 0;
}

static boolean evaluate_window_active(struct faber_live_event const *ev)
{
	int ny, nm, nd, nh, nn;
	int sy, sm, sd, sh, sn;
	int ey, em, ed, eh, en;
	int sk, ek;

	if (!ev)
		return FALSE;
	if (ev->override_mode == _event_override_force_active)
		return TRUE;
	if (ev->override_mode == _event_override_force_inactive)
		return FALSE;

	get_effective_utc_now(&ny, &nm, &nd, &nh, &nn);
	sk = parse_utc_parts(ev->start_utc, &sy, &sm, &sd, &sh, &sn);
	ek = parse_utc_parts(ev->end_utc, &ey, &em, &ed, &eh, &en);
	if (sk == 2 && ek == 2)
	{
		unsigned long now_k = (unsigned long)ny * 100000000UL + (unsigned long)nm * 1000000UL + (unsigned long)nd * 10000UL + (unsigned long)nh * 100UL + (unsigned long)nn;
		unsigned long st_k  = (unsigned long)sy * 100000000UL + (unsigned long)sm * 1000000UL + (unsigned long)sd * 10000UL + (unsigned long)sh * 100UL + (unsigned long)sn;
		unsigned long en_k  = (unsigned long)ey * 100000000UL + (unsigned long)em * 1000000UL + (unsigned long)ed * 10000UL + (unsigned long)eh * 100UL + (unsigned long)en;
		return (now_k >= st_k && now_k <= en_k);
	}
	if (sk >= 1 && ek >= 1)
	{
		int now_md = nm * 100 + nd;
		int st_md = sm * 100 + sd;
		int en_md = em * 100 + ed;
		if (st_md <= en_md)
			return (now_md >= st_md && now_md <= en_md);
		/* Wraps year-end (e.g., Dec 15 .. Jan 10) */
		return (now_md >= st_md || now_md <= en_md);
	}
	return FALSE;
}

static struct faber_event_prog_entry *find_or_create_prog(char const *event_id, boolean create)
{
	short i;
	if (!event_id || !event_id[0])
		return NULL;
	for (i = 0; i < s_profile_prog_count; i++)
	{
		if (strcmp(s_profile_prog[i].event_id, event_id) == 0)
			return &s_profile_prog[i];
	}
	if (create && s_profile_prog_count < FABER_MAX_LIVE_EVENTS)
	{
		struct faber_event_prog_entry *p = &s_profile_prog[s_profile_prog_count++];
		csmemset(p, 0, sizeof(*p));
		snprintf(p->event_id, sizeof(p->event_id), "%s", event_id);
		return p;
	}
	return NULL;
}

static void sync_events_with_profile_state(void)
{
	short i;
	for (i = 0; i < s_event_count; i++)
	{
		struct faber_event_prog_entry const *p = find_or_create_prog(s_events[i].event_id, FALSE);
		if (s_events[i].override_mode == _event_override_auto && s_server_active_known[i])
			s_events[i].currently_active = s_server_active_val[i];
		else
			s_events[i].currently_active = evaluate_window_active(&s_events[i]);
		if (p)
		{
			s_events[i].player_progress = p->progress;
			s_events[i].unlocked_by_player = p->unlocked ||
				(s_events[i].challenge_target > 0 && p->progress >= s_events[i].challenge_target);
		}
		else
		{
			s_events[i].player_progress = 0;
			s_events[i].unlocked_by_player = FALSE;
		}
	}
}

static void seed_default_seasonal_events(void)
{
	static struct
	{
		char const *id;
		char const *title;
		char const *desc;
		short np_id;
		char const *start_utc;
		char const *end_utc;
		char const *ctype;
		long target;
	} const s_defaults[4] =
	{
		{
			"winter_contingency",
			"Winter Contingency",
			"Complete 5 Firefight Sets during the Winter Contingency window (Dec 15 - Jan 10 UTC).",
			56, "12-15", "01-10", "ff_sets", 5L
		},
		{
			"the_yappening",
			"The Yappening",
			"Score 250 Headshots across Campaign, Firefight, or MP during The Yappening (Apr 1 - Apr 14 UTC).",
			57, "04-01", "04-14", "headshots", 250L
		},
		{
			"outbreak_night",
			"Outbreak Night",
			"Clear 10 Firefight Waves during Outbreak Night (Oct 15 - Nov 5 UTC).",
			58, "10-15", "11-05", "flood_waves", 10L
		},
		{
			"anniversary_gold",
			"Halo Anniversary Gold",
			"Complete 10 Matches in any mode during Halo CE Anniversary Week (Nov 10 - Nov 25 UTC).",
			59, "11-10", "11-25", "matches", 10L
		}
	};
	short i;

	s_event_count = 0;
	csmemset(s_server_active_known, 0, sizeof(s_server_active_known));
	csmemset(s_server_active_val, 0, sizeof(s_server_active_val));
	for (i = 0; i < 4; i++)
	{
		struct faber_live_event *ev = &s_events[s_event_count++];
		csmemset(ev, 0, sizeof(*ev));
		snprintf(ev->event_id, sizeof(ev->event_id), "%s", s_defaults[i].id);
		snprintf(ev->title, sizeof(ev->title), "%s", s_defaults[i].title);
		snprintf(ev->description, sizeof(ev->description), "%s", s_defaults[i].desc);
		ev->nameplate_id = s_defaults[i].np_id;
		ev->emblem_id = NONE;
		snprintf(ev->start_utc, sizeof(ev->start_utc), "%s", s_defaults[i].start_utc);
		snprintf(ev->end_utc, sizeof(ev->end_utc), "%s", s_defaults[i].end_utc);
		ev->override_mode = _event_override_auto;
		snprintf(ev->challenge_type, sizeof(ev->challenge_type), "%s", s_defaults[i].ctype);
		ev->challenge_target = s_defaults[i].target;
	}
	sync_events_with_profile_state();
}

/* ---------- tiny JSON object scanner */

static boolean json_extract_string(char const *obj, char const *end, char const *key, char *out, size_t out_sz)
{
	char pat[48];
	char const *p, *q;
	size_t i = 0;

	if (!obj || !key || !out || out_sz == 0)
		return FALSE;
	out[0] = '\0';
	snprintf(pat, sizeof(pat), "\"%s\"", key);
	p = strstr(obj, pat);
	if (!p || (end && p >= end))
		return FALSE;
	p += strlen(pat);
	while (*p && (unsigned char)*p <= ' ') p++;
	if (*p != ':') return FALSE;
	p++;
	while (*p && (unsigned char)*p <= ' ') p++;
	if (*p != '"') return FALSE;
	p++;
	q = p;
	while (*q && *q != '"' && (!end || q < end))
	{
		if (*q == '\\' && q[1]) q++;
		if (i + 1 < out_sz)
			out[i++] = *q;
		q++;
	}
	out[i] = '\0';
	return TRUE;
}

static boolean json_extract_long(char const *obj, char const *end, char const *key, long *out_val)
{
	char pat[48];
	char const *p;
	if (!obj || !key || !out_val)
		return FALSE;
	snprintf(pat, sizeof(pat), "\"%s\"", key);
	p = strstr(obj, pat);
	if (!p || (end && p >= end))
		return FALSE;
	p += strlen(pat);
	while (*p && (unsigned char)*p <= ' ') p++;
	if (*p != ':') return FALSE;
	p++;
	while (*p && (unsigned char)*p <= ' ') p++;
	if (!isdigit((unsigned char)*p) && *p != '-')
		return FALSE;
	*out_val = strtol(p, NULL, 10);
	return TRUE;
}

static boolean json_extract_bool(char const *obj, char const *end, char const *key, boolean *out_val)
{
	char pat[48];
	char const *p;
	if (!obj || !key || !out_val)
		return FALSE;
	snprintf(pat, sizeof(pat), "\"%s\"", key);
	p = strstr(obj, pat);
	if (!p || (end && p >= end))
		return FALSE;
	p += strlen(pat);
	while (*p && (unsigned char)*p <= ' ') p++;
	if (*p != ':') return FALSE;
	p++;
	while (*p && (unsigned char)*p <= ' ') p++;
	if (strncmp(p, "true", 4) == 0) { *out_val = TRUE; return TRUE; }
	if (strncmp(p, "false", 5) == 0) { *out_val = FALSE; return TRUE; }
	return FALSE;
}

static void parse_events_json(char const *json)
{
	char const *arr;
	char const *cur;
	struct faber_live_event parsed[FABER_MAX_LIVE_EVENTS];
	boolean parsed_srv_known[FABER_MAX_LIVE_EVENTS];
	boolean parsed_srv_val[FABER_MAX_LIVE_EVENTS];
	short count = 0;

	if (!json || !json[0])
		return;
	csmemset(parsed_srv_known, 0, sizeof(parsed_srv_known));
	csmemset(parsed_srv_val, 0, sizeof(parsed_srv_val));
	json_extract_string(json, NULL, "server_utc", s_server_utc, sizeof(s_server_utc));
	arr = strstr(json, "\"events\"");
	if (!arr)
		return;
	arr = strchr(arr, '[');
	if (!arr)
		return;
	cur = arr + 1;
	while (*cur && count < FABER_MAX_LIVE_EVENTS)
	{
		char const *obj_s = strchr(cur, '{');
		char const *obj_e;
		struct faber_live_event ev;
		long tmp_l = 0;
		char ov[24] = "auto";
		boolean server_active = FALSE;
		boolean has_srv_active = FALSE;

		if (!obj_s)
			break;
		{
			int depth = 0;
			boolean in_str = FALSE;
			char const *q = obj_s;
			obj_e = NULL;
			while (*q)
			{
				if (*q == '"')
				{
					size_t bs = 0;
					char const *b = q;
					while (b > obj_s && b[-1] == '\\') { bs++; b--; }
					if ((bs & 1u) == 0u) in_str = !in_str;
				}
				else if (!in_str)
				{
					if (*q == '{') depth++;
					else if (*q == '}' && --depth == 0) { obj_e = q; break; }
				}
				q++;
			}
		}
		if (!obj_e)
			break;

		csmemset(&ev, 0, sizeof(ev));
		ev.emblem_id = NONE;
		if (json_extract_string(obj_s, obj_e, "event_id", ev.event_id, sizeof(ev.event_id)) && ev.event_id[0])
		{
			json_extract_string(obj_s, obj_e, "title", ev.title, sizeof(ev.title));
			json_extract_string(obj_s, obj_e, "description", ev.description, sizeof(ev.description));
			if (json_extract_long(obj_s, obj_e, "nameplate_id", &tmp_l))
				ev.nameplate_id = (short)tmp_l;
			if (json_extract_long(obj_s, obj_e, "emblem_id", &tmp_l))
				ev.emblem_id = (short)tmp_l;
			json_extract_string(obj_s, obj_e, "start_utc", ev.start_utc, sizeof(ev.start_utc));
			json_extract_string(obj_s, obj_e, "end_utc", ev.end_utc, sizeof(ev.end_utc));
			json_extract_string(obj_s, obj_e, "override_mode", ov, sizeof(ov));
			if (strcmp(ov, "force_active") == 0) ev.override_mode = _event_override_force_active;
			else if (strcmp(ov, "force_inactive") == 0) ev.override_mode = _event_override_force_inactive;
			else ev.override_mode = _event_override_auto;
			json_extract_string(obj_s, obj_e, "challenge_type", ev.challenge_type, sizeof(ev.challenge_type));
			if (json_extract_long(obj_s, obj_e, "challenge_target", &tmp_l))
				ev.challenge_target = MAX(1L, tmp_l);
			else
				ev.challenge_target = 1L;
			if (json_extract_bool(obj_s, obj_e, "is_active", &server_active))
			{
				has_srv_active = TRUE;
				if (ev.override_mode == _event_override_auto)
					ev.currently_active = server_active;
			}
			parsed_srv_known[count] = has_srv_active;
			parsed_srv_val[count] = server_active;
			parsed[count++] = ev;
		}
		cur = obj_e + 1;
	}

	if (count > 0)
	{
		short i;
		s_event_count = count;
		for (i = 0; i < count; i++)
		{
			s_events[i] = parsed[i];
			s_server_active_known[i] = parsed_srv_known[i];
			s_server_active_val[i] = parsed_srv_val[i];
		}
		sync_events_with_profile_state();
	}
}

static void save_events_cache(char const *json)
{
	FILE *fp;
	if (!json || !json[0])
		return;
	fp = fopen(FABER_EVENTS_CACHE_PATH, "wb");
	if (fp)
	{
		fwrite(json, 1, strlen(json), fp);
		fclose(fp);
	}
}

static void load_events_cache(void)
{
	FILE *fp = fopen(FABER_EVENTS_CACHE_PATH, "rb");
	char *buf;
	long sz;
	if (!fp)
		return;
	fseek(fp, 0, SEEK_END);
	sz = ftell(fp);
	fseek(fp, 0, SEEK_SET);
	if (sz > 0 && sz < 65536L)
	{
		buf = (char *)malloc((size_t)sz + 1);
		if (buf)
		{
			size_t rd = fread(buf, 1, (size_t)sz, fp);
			buf[rd] = '\0';
			parse_events_json(buf);
			free(buf);
		}
	}
	fclose(fp);
}

/* ---------- public API */

void faber_events_initialize(void)
{
	if (s_initialized)
		return;
	s_initialized = TRUE;
	seed_default_seasonal_events();
	load_events_cache();
}

void faber_events_update(void)
{
	unsigned long now_ms;
	char api_base[256];
	char url[320];

	faber_events_initialize();
	now_ms = system_milliseconds();

	if (s_poll_ticket > 0)
	{
		static char s_answer[32768];
		int status = 0;
		int rc = community_net_poll(s_poll_ticket, &status, s_answer, sizeof(s_answer));
		if (rc == _community_net_waiting)
			return;
		s_poll_ticket = 0;
		if (rc == _community_net_answered && status >= 200 && status < 300 &&
			strstr(s_answer, "\"events\"") != NULL)
		{
			parse_events_json(s_answer);
			save_events_cache(s_answer);
		}
		else
		{
			sync_events_with_profile_state();
		}
		return;
	}

	if (!config_boolean("stats.web_sync") ||
		(!fl_loader_is_hub_managed() && !fl_loader_is_signed_in()))
	{
		sync_events_with_profile_state();
		return;
	}

	if (s_last_poll_ms == 0 || (now_ms - s_last_poll_ms) >= FABER_EVENTS_POLL_INTERVAL_MS)
	{
		s_last_poll_ms = now_ms ? now_ms : 1UL;
		firefight_stats_get_api_base_url(api_base, sizeof(api_base));
		snprintf(url, sizeof(url), "%s/api/events", api_base);
		s_poll_ticket = community_net_get(url, NULL, 32768);
	}
}

short faber_events_count(void)
{
	faber_events_initialize();
	return s_event_count;
}

boolean faber_events_get(short index, struct faber_live_event *out_event)
{
	faber_events_initialize();
	if (index < 0 || index >= s_event_count || !out_event)
		return FALSE;
	sync_events_with_profile_state();
	*out_event = s_events[index];
	return TRUE;
}

boolean faber_events_find_by_nameplate(short nameplate_id, struct faber_live_event *out_event)
{
	short i;
	faber_events_initialize();
	sync_events_with_profile_state();
	for (i = 0; i < s_event_count; i++)
	{
		if (s_events[i].nameplate_id == nameplate_id)
		{
			if (out_event)
				*out_event = s_events[i];
			return TRUE;
		}
	}
	return FALSE;
}

boolean faber_events_is_nameplate_unlocked(short nameplate_id, char *out_req, size_t req_sz, long *out_cur, long *out_tgt)
{
	struct faber_live_event ev;
	if (!faber_events_find_by_nameplate(nameplate_id, &ev))
	{
		if (out_req && req_sz > 0) snprintf(out_req, req_sz, "EVENT LOCKED");
		if (out_cur) *out_cur = 0;
		if (out_tgt) *out_tgt = 1;
		return FALSE;
	}
	if (out_cur) *out_cur = MIN(ev.player_progress, MAX(1L, ev.challenge_target));
	if (out_tgt) *out_tgt = MAX(1L, ev.challenge_target);
	if (out_req && req_sz > 0)
	{
		if (ev.unlocked_by_player)
			snprintf(out_req, req_sz, "%s (%ld/%ld) - EARNED", ev.title, *out_tgt, *out_tgt);
		else if (ev.currently_active)
			snprintf(out_req, req_sz, "ACTIVE NOW: %ld/%ld (%s)", *out_cur, *out_tgt, ev.end_utc);
		else
			snprintf(out_req, req_sz, "EVENT WINDOW: %s to %s", ev.start_utc, ev.end_utc);
	}
	return ev.unlocked_by_player;
}

void faber_events_notify_progress(char const *challenge_type, long delta)
{
	short i;
	if (!challenge_type || !challenge_type[0] || delta <= 0)
		return;
	faber_events_initialize();
	sync_events_with_profile_state();
	for (i = 0; i < s_event_count; i++)
	{
		if (s_events[i].currently_active &&
			strcmp(s_events[i].challenge_type, challenge_type) == 0)
		{
			struct faber_event_prog_entry *p = find_or_create_prog(s_events[i].event_id, TRUE);
			if (p)
			{
				p->progress += delta;
				if (p->progress >= MAX(1L, s_events[i].challenge_target))
					p->unlocked = TRUE;
			}
		}
	}
	sync_events_with_profile_state();
}

void faber_events_reset_profile_state(void)
{
	s_profile_prog_count = 0;
	csmemset(s_profile_prog, 0, sizeof(s_profile_prog));
	if (s_initialized)
		sync_events_with_profile_state();
}

void faber_events_load_profile_line(char const *line)
{
	char eid[32];
	long prog = 0;
	int unl = 0;
	if (!line)
		return;
	if (strncmp(line, "EVENT_PROG:", 11) == 0 &&
		sscanf(line + 11, "%31[^:]:%ld:%d", eid, &prog, &unl) >= 2)
	{
		struct faber_event_prog_entry *p = find_or_create_prog(eid, TRUE);
		if (p)
		{
			p->progress = MAX(0L, prog);
			p->unlocked = (unl != 0);
		}
		if (s_initialized)
			sync_events_with_profile_state();
	}
}

size_t faber_events_append_profile_lines(char *buf, size_t pos, size_t cap)
{
	short i;
	if (!buf || pos >= cap)
		return pos;
	for (i = 0; i < s_profile_prog_count && pos + 80 < cap; i++)
	{
		int n = snprintf(
			buf + pos,
			cap - pos,
			"EVENT_PROG:%s:%ld:%d\n",
			s_profile_prog[i].event_id,
			s_profile_prog[i].progress,
			s_profile_prog[i].unlocked ? 1 : 0);
		if (n <= 0 || (size_t)n >= cap - pos)
		{
			pos = cap - 1;
			break;
		}
		pos += (size_t)n;
	}
	return pos;
}

size_t faber_events_append_telemetry_json(char *buf, size_t pos, size_t cap)
{
	short i;
	boolean first = TRUE;
	int n;
	if (!buf || pos >= cap)
		return pos;
	n = snprintf(buf + pos, cap - pos, "  \"unlocked_events\": [");
	if (n <= 0 || (size_t)n >= cap - pos)
		return cap - 1;
	pos += (size_t)n;
	for (i = 0; i < s_profile_prog_count && pos + 64 < cap; i++)
	{
		if (s_profile_prog[i].unlocked)
		{
			n = snprintf(buf + pos, cap - pos, "%s\"%s\"", first ? "" : ",", s_profile_prog[i].event_id);
			if (n <= 0 || (size_t)n >= cap - pos)
				return cap - 1;
			pos += (size_t)n;
			first = FALSE;
		}
	}
	n = snprintf(buf + pos, cap - pos, "],\n");
	if (n <= 0 || (size_t)n >= cap - pos)
		return cap - 1;
	return pos + (size_t)n;
}
