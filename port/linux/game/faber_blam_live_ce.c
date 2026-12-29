/*
 * FABER_BLAM_LIVE_CE.C
 * Optional RAM-only Live Ticket minting, unified halostats.cc lobby mirroring,
 * and Ranked TrueSkill submission for FaberCE.
 * Strict C89 (gnu89), -Wall -Wextra clean.
 */

#include "faber_blam_live_ce.h"

#include "../src/community_net.h"
#include "../src/port_config.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>

#define BLAM_TICKET_REFRESH_MARGIN_SEC 600UL
#define BLAM_TICKET_RETRY_ERR_SEC      60UL
#define BLAM_TICKET_RETRY_AUTH_SEC     300UL
#define BLAM_LOBBY_HEARTBEAT_SEC       45UL

/* RAM-only: NEVER persisted to disk or logs */
static char s_live_ticket[FABER_BLAM_LIVE_TICKET_MAX];
static unsigned long s_ticket_expires_unix = 0;
static unsigned long s_next_ticket_try_unix = 0;
static int s_ticket_http = 0;
static int s_lobby_http = 0;
static int s_ranked_http = 0;
static unsigned long s_next_lobby_unix = 0;
static char s_last_lobby_id[64];

static int bl_copy_header_token(const char *raw, char *dst, size_t dst_sz)
{
	size_t pos = 0;
	if (!dst || dst_sz == 0)
		return 0;
	dst[0] = 0;
	if (!raw || !raw[0])
		return 0;
	while (*raw)
	{
		unsigned char ch = (unsigned char)*raw++;
		if (ch <= 0x20u || ch == 0x7Fu)
			return 0;
		if (pos + 1u >= dst_sz)
			break;
		dst[pos++] = (char)ch;
	}
	dst[pos] = 0;
	return pos > 0;
}

static int bl_extract_string(const char *json, const char *key, char *out, int out_sz)
{
	char needle[64];
	const char *p;
	const char *s;
	int pos = 0;

	if (!json || !key || !out || out_sz <= 0)
		return 0;
	out[0] = 0;
	snprintf(needle, sizeof(needle), "\"%s\"", key);
	p = strstr(json, needle);
	if (!p)
		return 0;
	p += strlen(needle);
	while (*p == ' ' || *p == '\t' || *p == '\r' || *p == '\n') p++;
	if (*p != ':')
		return 0;
	p++;
	while (*p == ' ' || *p == '\t' || *p == '\r' || *p == '\n') p++;
	if (*p != '"')
		return 0;
	p++;
	s = p;
	while (*s && *s != '"' && pos < out_sz - 1)
	{
		if (*s == '\\' && s[1])
			s++;
		out[pos++] = *s++;
	}
	out[pos] = 0;
	return (*s == '"');
}

static int bl_extract_ulong(const char *json, const char *key, unsigned long *out_val)
{
	char needle[64];
	const char *p;
	char *endp = NULL;
	unsigned long v;

	if (!json || !key || !out_val)
		return 0;
	snprintf(needle, sizeof(needle), "\"%s\"", key);
	p = strstr(json, needle);
	if (!p)
		return 0;
	p += strlen(needle);
	while (*p == ' ' || *p == '\t' || *p == '\r' || *p == '\n') p++;
	if (*p != ':')
		return 0;
	p++;
	while (*p == ' ' || *p == '\t' || *p == '\r' || *p == '\n') p++;
	v = strtoul(p, &endp, 10);
	if (endp == p)
		return 0;
	*out_val = v;
	return 1;
}

int faber_blam_live_parse_ticket_json(
	const char *json,
	char *out_ticket,
	int out_ticket_size,
	unsigned long *out_expires)
{
	char tok[FABER_BLAM_LIVE_TICKET_MAX];
	unsigned long exp = 0;

	if (out_ticket && out_ticket_size > 0)
		out_ticket[0] = 0;
	if (out_expires)
		*out_expires = 0;
	if (!json || !out_ticket || out_ticket_size <= 0)
		return 0;
	if (!bl_extract_string(json, "ticket", tok, (int)sizeof(tok)))
		return 0;
	if (strncmp(tok, "v1.", 3) != 0 || strlen(tok) < 16u)
		return 0;
	if (!bl_extract_ulong(json, "expires_at", &exp))
		bl_extract_ulong(json, "expiresAt", &exp);
	if (exp == 0)
		return 0;
	snprintf(out_ticket, (size_t)out_ticket_size, "%s", tok);
	if (out_expires)
		*out_expires = exp;
	return 1;
}

const char *faber_blam_live_ce_get_ticket(void)
{
	unsigned long now = (unsigned long)time(NULL);
	if (!s_live_ticket[0] || (s_ticket_expires_unix > 0 && now >= s_ticket_expires_unix))
		return "";
	return s_live_ticket;
}

static void bl_poll_slot(int *slot)
{
	int status = 0;
	char buf[2048];
	int rc;

	if (*slot <= 0)
		return;
	rc = community_net_poll(*slot, &status, buf, (int)sizeof(buf));
	if (rc != _community_net_waiting)
		*slot = 0;
}

void faber_blam_live_ce_tick(void)
{
	unsigned long now = (unsigned long)time(NULL);

	bl_poll_slot(&s_lobby_http);
	bl_poll_slot(&s_ranked_http);

	if (s_ticket_http > 0)
	{
		int status = 0;
		char buf[4096];
		int rc = community_net_poll(s_ticket_http, &status, buf, (int)sizeof(buf));
		if (rc == _community_net_waiting)
			return;
		s_ticket_http = 0;
		if (rc == _community_net_answered && status == 200)
		{
			char tok[FABER_BLAM_LIVE_TICKET_MAX];
			unsigned long exp = 0;
			if (faber_blam_live_parse_ticket_json(buf, tok, (int)sizeof(tok), &exp))
			{
				snprintf(s_live_ticket, sizeof(s_live_ticket), "%s", tok);
				s_ticket_expires_unix = exp;
				s_next_ticket_try_unix = 0;
			}
			else
			{
				s_next_ticket_try_unix = now + BLAM_TICKET_RETRY_ERR_SEC;
			}
		}
		else if (rc == _community_net_answered && (status == 401 || status == 403))
		{
			s_next_ticket_try_unix = now + BLAM_TICKET_RETRY_AUTH_SEC;
		}
		else
		{
			s_next_ticket_try_unix = now + BLAM_TICKET_RETRY_ERR_SEC;
		}
		return;
	}

	if (now < s_next_ticket_try_unix)
		return;
	if (s_ticket_expires_unix > 0 && now + BLAM_TICKET_REFRESH_MARGIN_SEC < s_ticket_expires_unix)
		return;
	/* Auto-mint only when a suite session bearer token is provided via env */
	{
		char safe_token[257];
		const char *url = COMMUNITY_NET_DEFAULT_SERVER "/api/blam-live/ticket";
		char headers[512];
		if (!bl_copy_header_token(getenv("HALO_FABER_SESSION_TOKEN"), safe_token, sizeof(safe_token)))
			return;
		snprintf(headers, sizeof(headers),
			"Content-Type: application/json; charset=utf-8\r\nAuthorization: Bearer %s\r\n",
			safe_token);
		s_ticket_http = community_net_post_url(url, headers, "{}", 4096);
		if (s_ticket_http <= 0)
			s_next_ticket_try_unix = now + BLAM_TICKET_RETRY_ERR_SEC;
	}
}

static void bl_json_escape(const char *src, char *dst, size_t dst_sz)
{
	size_t pos = 0;
	if (!dst || dst_sz == 0)
		return;
	if (!src)
	{
		dst[0] = 0;
		return;
	}
	while (*src && pos + 2u < dst_sz)
	{
		unsigned char ch = (unsigned char)*src++;
		if (ch == '"' || ch == '\\')
		{
			if (pos + 2u >= dst_sz) break;
			dst[pos++] = '\\';
			dst[pos++] = (char)ch;
		}
		else if (ch >= 0x20u && ch < 0x7Fu)
		{
			dst[pos++] = (char)ch;
		}
		else if (ch == '\t' || ch == '\r' || ch == '\n')
		{
			dst[pos++] = ' ';
		}
	}
	dst[pos] = 0;
}

void faber_blam_live_ce_lobby_heartbeat(
	const char *lobby_id,
	const char *title,
	const char *map_name,
	const char *gametype,
	int players,
	int max_players,
	const char *join_token,
	const char *required_packs_csv)
{
	unsigned long now = (unsigned long)time(NULL);
	char safe_token[257];
	char headers[512];
	char body[1024];
	char esc_id[49];
	char esc_title[65];
	char esc_map[37];
	char esc_gt[29];
	char esc_tok[181];
	char esc_packs[181];
	char packs_json[256];

	if (!config_boolean("server.mirror_halostats_lobby"))
		return;
	if (now < s_next_lobby_unix || s_lobby_http > 0)
		return;
	if (!bl_copy_header_token(getenv("HALO_FABER_SESSION_TOKEN"), safe_token, sizeof(safe_token)))
		return;

	bl_json_escape(lobby_id ? lobby_id : "", esc_id, sizeof(esc_id));
	bl_json_escape(title ? title : "FaberCE Server", esc_title, sizeof(esc_title));
	bl_json_escape(map_name ? map_name : "bloodgulch", esc_map, sizeof(esc_map));
	bl_json_escape(gametype ? gametype : "CTF", esc_gt, sizeof(esc_gt));
	bl_json_escape(join_token ? join_token : "", esc_tok, sizeof(esc_tok));
	packs_json[0] = 0;
	if (required_packs_csv && required_packs_csv[0])
	{
		bl_json_escape(required_packs_csv, esc_packs, sizeof(esc_packs));
		snprintf(packs_json, sizeof(packs_json), "\"!FP:%s\"", esc_packs);
	}

	snprintf(s_last_lobby_id, sizeof(s_last_lobby_id), "%s", lobby_id ? lobby_id : "");
	snprintf(headers, sizeof(headers),
		"Content-Type: application/json; charset=utf-8\r\nAuthorization: Bearer %s\r\n",
		safe_token);
	snprintf(body, sizeof(body),
		"{\"action\":\"host_heartbeat\",\"edition\":\"faberce\",\"lobby_id\":\"%s\","
		"\"title\":\"%s\",\"map_name\":\"%s\",\"gametype\":\"%s\","
		"\"players\":%d,\"max_players\":%d,\"connect_token\":\"%s\","
		"\"required_packs\":[%s]}",
		esc_id,
		esc_title,
		esc_map,
		esc_gt,
		players < 1 ? 1 : players,
		max_players < 1 ? 16 : max_players,
		esc_tok,
		packs_json);
	s_lobby_http = community_net_post_url(
		COMMUNITY_NET_DEFAULT_SERVER "/api/lobbies", headers, body, 1024);
	s_next_lobby_unix = now + BLAM_LOBBY_HEARTBEAT_SEC;
}

void faber_blam_live_ce_lobby_close(const char *lobby_id)
{
	char safe_token[257];
	const char *id = (lobby_id && lobby_id[0]) ? lobby_id : s_last_lobby_id;
	char headers[512];
	char esc_id[49];
	char body[256];

	if (!id || !id[0])
		return;
	if (!bl_copy_header_token(getenv("HALO_FABER_SESSION_TOKEN"), safe_token, sizeof(safe_token)))
		return;
	bl_json_escape(id, esc_id, sizeof(esc_id));
	snprintf(headers, sizeof(headers),
		"Content-Type: application/json; charset=utf-8\r\nAuthorization: Bearer %s\r\n",
		safe_token);
	snprintf(body, sizeof(body),
		"{\"action\":\"host_close\",\"lobby_id\":\"%s\"}", esc_id);
	community_net_post_url(COMMUNITY_NET_DEFAULT_SERVER "/api/lobbies", headers, body, 512);
	s_last_lobby_id[0] = 0;
}

int faber_blam_live_ce_submit_ranked(const char *json_payload)
{
	const char *base_url;
	char url[512];

	if (!json_payload || !json_payload[0] || s_ranked_http > 0)
		return 0;
	base_url = getenv("HALO_FABER_BLAM_LIVE_URL");
	if (!base_url || !base_url[0])
		base_url = config_string("server.blam_live_url");
	if (!base_url || !base_url[0])
		return 0;
	if (strncmp(base_url, "https://", 8) != 0 && strncmp(base_url, "http://127.0.0.1", 16) != 0)
		return 0;
	snprintf(url, sizeof(url), "%s/t/halo1/api/ce/ranked-result", base_url);
	s_ranked_http = community_net_post_url(url, "Content-Type: application/json; charset=utf-8\r\n", json_payload, 4096);
	return s_ranked_http > 0;
}
