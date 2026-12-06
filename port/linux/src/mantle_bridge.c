/*
MANTLE_BRIDGE.C

Opt-in, localhost-only Mantle Editor Bridge HTTP/1.1 server (Protocol v1).
Uses posix.h non-blocking sockets on the main thread between simulation frames.

100% DORMANT by default: binds zero sockets and allocates zero buffers unless
both debug.editor_bridge_port (> 0) and debug.editor_bridge_token (non-empty)
are configured.
*/

#include "mantle_bridge.h"

#if !defined(HALO_ANDROID) && !defined(HALO_WEB) && !defined(HALO_SWITCH) && !defined(HALO_PS5)

#include "platform.h"
#include "posix.h"
#include "port_config.h"
#include "mantle_bitmap_override.h"
#include "../game/mantle_bridge_game.h"

#include <SDL3/SDL.h>
#include <ctype.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define MANTLE_MAX_CLIENTS 4
#define MANTLE_INVALID_SOCK (-1)
#define MANTLE_MAX_HEADER_BYTES 16384u
#define MANTLE_MAX_JSON_BODY_BYTES (64u * 1024u)
#define MANTLE_MAX_BITMAP_BODY_BYTES (16u * 1024u * 1024u)
#define MANTLE_CLIENT_TIMEOUT_MS 5000u
#define MANTLE_RESP_CAP (128u * 1024u)

#ifndef SOL_SOCKET
#define SOL_SOCKET 0xFFFF
#endif
#ifndef SO_REUSEADDR
#define SO_REUSEADDR 0x0004
#endif
#ifndef AF_INET
#define AF_INET 2
#endif
#ifndef SOCK_STREAM
#define SOCK_STREAM 1
#endif
#ifndef IPPROTO_TCP
#define IPPROTO_TCP 6
#endif
#ifndef INADDR_LOOPBACK
#define INADDR_LOOPBACK 0x7F000001u
#endif
#ifndef WSAEWOULDBLOCK
#define WSAEWOULDBLOCK 10035
#endif

struct mantle_sockaddr_in
{
	short sin_family;
	unsigned short sin_port;
	unsigned long sin_addr;
	char sin_zero[8];
};

static unsigned long mantle_htonl(unsigned long v)
{
	return ((v & 0xFF000000u) >> 24) |
		   ((v & 0x00FF0000u) >> 8) |
		   ((v & 0x0000FF00u) << 8) |
		   ((v & 0x000000FFu) << 24);
}

static unsigned short mantle_htons(unsigned short v)
{
	return (unsigned short)(((v & 0xFF00u) >> 8) | ((v & 0x00FFu) << 8));
}

enum mantle_conn_state
{
	MANTLE_CONN_UNUSED = 0,
	MANTLE_CONN_READING = 1,
	MANTLE_CONN_WRITING = 2
};

struct mantle_client_conn
{
	int state;
	int sock;
	Uint64 last_activity_ms;
	unsigned char *rx_buf;
	unsigned int rx_len;
	unsigned int rx_cap;
	int headers_parsed;
	unsigned int header_end;
	unsigned int content_length;
	int is_bitmap_update;
	int has_origin_header;
	int auth_ok;
	char method[16];
	char path[256];
	char query[512];
	char *tx_buf;
	unsigned int tx_len;
	unsigned int tx_sent;
};

static int s_listen_sock = MANTLE_INVALID_SOCK;
static int s_bridge_active = 0;
static char s_bridge_token[256];
static struct mantle_client_conn s_clients[MANTLE_MAX_CLIENTS];

static int mantle_const_time_eq(char const *a, char const *b)
{
	size_t la = strlen(a);
	size_t lb = strlen(b);
	unsigned char diff = (unsigned char)(la != lb);
	size_t n = la < lb ? la : lb;
	size_t i;

	for (i = 0; i < n; i++)
		diff |= (unsigned char)(a[i] ^ b[i]);
	return diff == 0;
}

static int mantle_strncasecmp(char const *a, char const *b, size_t n)
{
	size_t i;
	for (i = 0; i < n; i++)
	{
		unsigned char ca = (unsigned char)tolower((unsigned char)a[i]);
		unsigned char cb = (unsigned char)tolower((unsigned char)b[i]);
		if (ca != cb)
			return (int)ca - (int)cb;
		if (ca == '\0')
			return 0;
	}
	return 0;
}

static void mantle_client_close(struct mantle_client_conn *c)
{
	if (c->sock != MANTLE_INVALID_SOCK)
	{
		posix_socket_close(c->sock);
		c->sock = MANTLE_INVALID_SOCK;
	}
	if (c->rx_buf)
	{
		free(c->rx_buf);
		c->rx_buf = NULL;
	}
	if (c->tx_buf)
	{
		free(c->tx_buf);
		c->tx_buf = NULL;
	}
	memset(c, 0, sizeof(*c));
	c->sock = MANTLE_INVALID_SOCK;
}

static char const *mantle_http_reason(int status_code)
{
	switch (status_code)
	{
	case 200: return "OK";
	case 400: return "Bad Request";
	case 401: return "Unauthorized";
	case 403: return "Forbidden";
	case 404: return "Not Found";
	case 405: return "Method Not Allowed";
	case 409: return "Conflict";
	case 413: return "Payload Too Large";
	case 500: return "Internal Server Error";
	case 503: return "Service Unavailable";
	default: return "OK";
	}
}

static void mantle_queue_json_response(struct mantle_client_conn *c, int status_code, char const *json_body)
{
	unsigned int body_len = (unsigned int)strlen(json_body);
	unsigned int total_cap = body_len + 512u;
	int hdr_len;

	if (c->rx_buf)
	{
		free(c->rx_buf);
		c->rx_buf = NULL;
	}
	c->tx_buf = (char *)malloc(total_cap);
	if (!c->tx_buf)
	{
		mantle_client_close(c);
		return;
	}
	hdr_len = snprintf(
		c->tx_buf,
		total_cap,
		"HTTP/1.1 %d %s\r\n"
		"Content-Type: application/json\r\n"
		"Content-Length: %u\r\n"
		"Cache-Control: no-store\r\n"
		"Connection: close\r\n"
		"\r\n",
		status_code,
		mantle_http_reason(status_code),
		body_len);
	if (hdr_len < 0 || (unsigned int)hdr_len + body_len > total_cap)
	{
		mantle_client_close(c);
		return;
	}
	memcpy(c->tx_buf + hdr_len, json_body, body_len);
	c->tx_len = (unsigned int)hdr_len + body_len;
	c->tx_sent = 0;
	c->state = MANTLE_CONN_WRITING;
}

static int mantle_find_header_end(unsigned char const *buf, unsigned int len, unsigned int *end_out)
{
	unsigned int i;
	for (i = 0; i + 3 < len; i++)
	{
		if (buf[i] == '\r' && buf[i + 1] == '\n' && buf[i + 2] == '\r' && buf[i + 3] == '\n')
		{
			*end_out = i + 4u;
			return 1;
		}
	}
	return 0;
}

static int mantle_parse_headers(struct mantle_client_conn *c, int *err_status_out, char const **err_json_out)
{
	char const *head = (char const *)c->rx_buf;
	char const *line_end = strstr(head, "\r\n");
	char const *sp1;
	char const *sp2;
	char const *qmark;
	unsigned int target_len;
	char const *p;
	unsigned long cl_val = 0;
	int has_cl = 0;

	*err_status_out = 400;
	*err_json_out = "{\"ok\":false,\"error\":\"bad_request\"}";

	if (!line_end || (unsigned int)(line_end - head) >= c->header_end)
		return 0;

	sp1 = (char const *)memchr(head, ' ', (size_t)(line_end - head));
	if (!sp1 || sp1 == head || (size_t)(sp1 - head) >= sizeof(c->method))
		return 0;
	memcpy(c->method, head, (size_t)(sp1 - head));
	c->method[sp1 - head] = '\0';

	sp1++;
	sp2 = (char const *)memchr(sp1, ' ', (size_t)(line_end - sp1));
	if (!sp2 || sp2 == sp1)
		return 0;

	target_len = (unsigned int)(sp2 - sp1);
	qmark = (char const *)memchr(sp1, '?', target_len);
	if (qmark)
	{
		unsigned int plen = (unsigned int)(qmark - sp1);
		unsigned int qlen = (unsigned int)(sp2 - (qmark + 1));
		if (plen >= sizeof(c->path) || qlen >= sizeof(c->query))
			return 0;
		memcpy(c->path, sp1, plen);
		c->path[plen] = '\0';
		memcpy(c->query, qmark + 1, qlen);
		c->query[qlen] = '\0';
	}
	else
	{
		if (target_len >= sizeof(c->path))
			return 0;
		memcpy(c->path, sp1, target_len);
		c->path[target_len] = '\0';
		c->query[0] = '\0';
	}

	c->is_bitmap_update = (strcmp(c->method, "POST") == 0 && strcmp(c->path, "/mantle/bitmap/update") == 0);
	c->has_origin_header = 0;
	c->auth_ok = 0;

	p = line_end + 2;
	while (p < head + c->header_end - 2)
	{
		char const *next = strstr(p, "\r\n");
		char const *colon;
		size_t name_len;
		char const *val;
		size_t val_len;

		if (!next || next == p)
			break;
		colon = (char const *)memchr(p, ':', (size_t)(next - p));
		if (colon)
		{
			name_len = (size_t)(colon - p);
			val = colon + 1;
			while (val < next && (*val == ' ' || *val == '\t'))
				val++;
			val_len = (size_t)(next - val);
			while (val_len > 0 && (val[val_len - 1] == ' ' || val[val_len - 1] == '\t'))
				val_len--;

			if (name_len == 6 && mantle_strncasecmp(p, "origin", 6) == 0)
			{
				c->has_origin_header = 1;
			}
			else if (name_len == 13 && mantle_strncasecmp(p, "authorization", 13) == 0)
			{
				if (val_len >= 7 && mantle_strncasecmp(val, "Bearer ", 7) == 0)
				{
					char tok_buf[256];
					size_t tok_len = val_len - 7;
					if (tok_len < sizeof(tok_buf))
					{
						memcpy(tok_buf, val + 7, tok_len);
						tok_buf[tok_len] = '\0';
						if (mantle_const_time_eq(tok_buf, s_bridge_token))
							c->auth_ok = 1;
					}
				}
			}
			else if (name_len == 14 && mantle_strncasecmp(p, "content-length", 14) == 0)
			{
				size_t k;
				if (val_len == 0 || has_cl)
					return 0;
				cl_val = 0;
				for (k = 0; k < val_len; k++)
				{
					if (!isdigit((unsigned char)val[k]))
						return 0;
					if (cl_val > 20000000UL)
					{
						*err_status_out = 413;
						*err_json_out = "{\"ok\":false,\"error\":\"payload_too_large\"}";
						return 0;
					}
					cl_val = cl_val * 10UL + (unsigned long)(val[k] - '0');
				}
				has_cl = 1;
			}
			else if (name_len == 17 && mantle_strncasecmp(p, "transfer-encoding", 17) == 0)
			{
				return 0;
			}
		}
		p = next + 2;
	}

	if (c->has_origin_header)
	{
		*err_status_out = 403;
		*err_json_out = "{\"ok\":false,\"error\":\"origin_forbidden\"}";
		return 0;
	}
	if (!c->auth_ok)
	{
		*err_status_out = 401;
		*err_json_out = "{\"ok\":false,\"error\":\"unauthorized\"}";
		return 0;
	}

	{
		unsigned int max_body = c->is_bitmap_update ? MANTLE_MAX_BITMAP_BODY_BYTES : MANTLE_MAX_JSON_BODY_BYTES;
		if (cl_val > (unsigned long)max_body)
		{
			*err_status_out = 413;
			*err_json_out = "{\"ok\":false,\"error\":\"payload_too_large\"}";
			return 0;
		}
		c->content_length = (unsigned int)cl_val;
	}

	c->headers_parsed = 1;
	return 1;
}

void mantle_bridge_initialize(void)
{
	long port;
	char const *token;
	struct mantle_sockaddr_in addr;
	int opt = 1;
	int i;

	for (i = 0; i < MANTLE_MAX_CLIENTS; i++)
		s_clients[i].sock = MANTLE_INVALID_SOCK;

	mantle_bridge_game_on_startup();

	port = config_integer("debug.editor_bridge_port");
	token = config_string("debug.editor_bridge_token");
	if (port <= 0 || port > 65535 || !token || !token[0])
		return;

	s_listen_sock = posix_socket(AF_INET, SOCK_STREAM, IPPROTO_TCP);
	if (s_listen_sock < 0)
	{
		s_listen_sock = MANTLE_INVALID_SOCK;
		return;
	}

	posix_socket_setsockopt(s_listen_sock, SOL_SOCKET, SO_REUSEADDR, &opt, sizeof(opt));
	if (posix_socket_set_nonblocking(s_listen_sock, 1) != 0)
	{
		posix_socket_close(s_listen_sock);
		s_listen_sock = MANTLE_INVALID_SOCK;
		return;
	}

	memset(&addr, 0, sizeof(addr));
	addr.sin_family = AF_INET;
	addr.sin_addr = mantle_htonl(INADDR_LOOPBACK); /* 127.0.0.1 strictly */
	addr.sin_port = mantle_htons((unsigned short)port);

	if (posix_socket_bind(s_listen_sock, &addr, (int)sizeof(addr)) != 0 ||
		posix_socket_listen(s_listen_sock, 8) != 0)
	{
		posix_socket_close(s_listen_sock);
		s_listen_sock = MANTLE_INVALID_SOCK;
		return;
	}

	snprintf(s_bridge_token, sizeof(s_bridge_token), "%s", token);
	s_bridge_active = 1;
}

void mantle_bridge_process(void)
{
	Uint64 now_ms;
	int i;

	mantle_bridge_game_tick();

	if (!s_bridge_active || s_listen_sock == MANTLE_INVALID_SOCK)
		return;

	now_ms = SDL_GetTicks();

	for (;;)
	{
		struct mantle_sockaddr_in peer;
		int peer_len = (int)sizeof(peer);
		int client_sock;
		int slot = -1;

		memset(&peer, 0, sizeof(peer));
		client_sock = posix_socket_accept(s_listen_sock, &peer, &peer_len);
		if (client_sock < 0)
			break;
		if (peer.sin_addr != mantle_htonl(INADDR_LOOPBACK) ||
			posix_socket_set_nonblocking(client_sock, 1) != 0)
		{
			posix_socket_close(client_sock);
			continue;
		}
		posix_socket_set_nodelay(client_sock);
		for (i = 0; i < MANTLE_MAX_CLIENTS; i++)
		{
			if (s_clients[i].state == MANTLE_CONN_UNUSED)
			{
				slot = i;
				break;
			}
		}
		if (slot < 0)
		{
			posix_socket_close(client_sock);
			continue;
		}
		memset(&s_clients[slot], 0, sizeof(s_clients[slot]));
		s_clients[slot].state = MANTLE_CONN_READING;
		s_clients[slot].sock = client_sock;
		s_clients[slot].last_activity_ms = now_ms;
	}

	for (i = 0; i < MANTLE_MAX_CLIENTS; i++)
	{
		struct mantle_client_conn *c = &s_clients[i];
		if (c->state == MANTLE_CONN_UNUSED)
			continue;
		if (now_ms - c->last_activity_ms > MANTLE_CLIENT_TIMEOUT_MS)
		{
			mantle_client_close(c);
			continue;
		}

		if (c->state == MANTLE_CONN_READING)
		{
			unsigned char chunk[8192];
			int prog = 0;

			while (prog < 16)
			{
				int n = posix_socket_recv(c->sock, chunk, (int)sizeof(chunk), 0);
				if (n > 0)
				{
					unsigned int max_allowed = c->headers_parsed
						? (c->header_end + c->content_length)
						: (MANTLE_MAX_HEADER_BYTES + MANTLE_MAX_BITMAP_BODY_BYTES);
					c->last_activity_ms = now_ms;
					prog++;
					if (c->rx_len + (unsigned int)n > max_allowed && c->headers_parsed)
					{
						mantle_queue_json_response(c, 413, "{\"ok\":false,\"error\":\"payload_too_large\"}");
						break;
					}
					if (c->rx_len + (unsigned int)n + 1u > c->rx_cap)
					{
						unsigned int need = c->rx_cap ? c->rx_cap * 2u : 8192u;
						unsigned char *nb;
						while (need < c->rx_len + (unsigned int)n + 1u)
							need *= 2u;
						if (need > MANTLE_MAX_HEADER_BYTES + MANTLE_MAX_BITMAP_BODY_BYTES + 4096u)
							need = MANTLE_MAX_HEADER_BYTES + MANTLE_MAX_BITMAP_BODY_BYTES + 4096u;
						if (c->rx_len + (unsigned int)n + 1u > need)
						{
							mantle_queue_json_response(c, 413, "{\"ok\":false,\"error\":\"payload_too_large\"}");
							break;
						}
						nb = (unsigned char *)realloc(c->rx_buf, need);
						if (!nb)
						{
							mantle_client_close(c);
							break;
						}
						c->rx_buf = nb;
						c->rx_cap = need;
					}
					memcpy(c->rx_buf + c->rx_len, chunk, (size_t)n);
					c->rx_len += (unsigned int)n;
					c->rx_buf[c->rx_len] = '\0';

					if (!c->headers_parsed)
					{
						if (mantle_find_header_end(c->rx_buf, c->rx_len, &c->header_end))
						{
							int err_st = 400;
							char const *err_json = NULL;
							if (!mantle_parse_headers(c, &err_st, &err_json))
							{
								mantle_queue_json_response(c, err_st, err_json);
								break;
							}
						}
						else if (c->rx_len >= MANTLE_MAX_HEADER_BYTES)
						{
							mantle_queue_json_response(c, 400, "{\"ok\":false,\"error\":\"headers_too_large\"}");
							break;
						}
					}

					if (c->headers_parsed && c->rx_len >= c->header_end + c->content_length)
					{
						char *resp_buf = (char *)malloc(MANTLE_RESP_CAP);
						int status_code = 500;
						unsigned char const *body_ptr = c->rx_buf + c->header_end;
						if (!resp_buf)
						{
							mantle_client_close(c);
							break;
						}
						if (!mantle_bridge_game_handle_request(
								c->method, c->path, c->query,
								body_ptr, c->content_length,
								&status_code, resp_buf, MANTLE_RESP_CAP))
						{
							status_code = 500;
							snprintf(resp_buf, MANTLE_RESP_CAP, "{\"ok\":false,\"error\":\"internal_error\"}");
						}
						mantle_queue_json_response(c, status_code, resp_buf);
						free(resp_buf);
						break;
					}
				}
				else if (n == 0)
				{
					mantle_client_close(c);
					break;
				}
				else
				{
					if (posix_socket_last_error() != WSAEWOULDBLOCK)
						mantle_client_close(c);
					break;
				}
			}
		}

		if (c->state == MANTLE_CONN_WRITING && c->tx_buf)
		{
			while (c->tx_sent < c->tx_len)
			{
				int n = posix_socket_send(c->sock, c->tx_buf + c->tx_sent, (int)(c->tx_len - c->tx_sent), 0);
				if (n > 0)
				{
					c->last_activity_ms = now_ms;
					c->tx_sent += (unsigned int)n;
				}
				else
				{
					if (posix_socket_last_error() != WSAEWOULDBLOCK)
						mantle_client_close(c);
					break;
				}
			}
			if (c->state == MANTLE_CONN_WRITING && c->tx_sent >= c->tx_len)
				mantle_client_close(c);
		}
	}
}

void mantle_bridge_dispose(void)
{
	int i;
	for (i = 0; i < MANTLE_MAX_CLIENTS; i++)
		mantle_client_close(&s_clients[i]);
	if (s_listen_sock != MANTLE_INVALID_SOCK)
	{
		posix_socket_close(s_listen_sock);
		s_listen_sock = MANTLE_INVALID_SOCK;
	}
	s_bridge_active = 0;
	memset(s_bridge_token, 0, sizeof(s_bridge_token));
	mantle_bitmap_override_clear_all();
}

void mantle_bridge_on_map_unload(void)
{
	mantle_bitmap_override_clear_all();
	mantle_bridge_game_on_map_unload();
}

#else

void mantle_bridge_initialize(void) {}
void mantle_bridge_process(void) {}
void mantle_bridge_dispose(void) {}
void mantle_bridge_on_map_unload(void) {}

#endif
