/* SPDX-License-Identifier: MIT */
/* Copyright (c) 2026 FaberSuite Contributors */
/*
 * faber_theater_tap.h — Header-only strict C89 universal telemetry recorder
 * for the five Faber Halo builds (FaberCE, FaberH2, FaberH3, FaberODST, FaberHR).
 *
 * Emits crash-safe zlib-compressed FTHTR001 telemetry sidecars alongside native
 * films inside HALO_THEATER_SHARED_ROOT/films/<game_id>/<match_id>/.
 * Completely inert (zero I/O, zero allocations) when HALO_THEATER_SHARED_ROOT
 * is unset or HALO_THEATER_AUTO_RECORD == "0".
 */

#ifndef FABER_THEATER_TAP_H
#define FABER_THEATER_TAP_H

#include <stddef.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>

#if defined(_WIN32) && !defined(FABER_THEATER_NO_WINDOWS_H)
#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#include <windows.h>
#elif !defined(_WIN32)
#include <sys/stat.h>
#include <sys/types.h>
#include <unistd.h>
#endif

#ifndef FABER_THEATER_ZLIB_HEADER
#include <zlib.h>
#else
#include FABER_THEATER_ZLIB_HEADER
#endif

#ifdef __cplusplus
extern "C" {
#endif

#define FTHTR_MAGIC              "FTHTR001"
#define FTHTR_VERSION            1u
#define FTHTR_HEADER_SIZE        256u
#define FTHTR_MAX_PLAYERS        32u
#define FTHTR_MAX_OBJECTIVES     16u
#define FTHTR_MAX_HIGHLIGHTS     64u
#define FTHTR_SYNC_BUF_SIZE      32768u
#define FTHTR_MIN_DURATION_MS    15000u

#define FTHTR_CHUNK_HEADER_EXT   0x01u
#define FTHTR_CHUNK_MAP_VARIANT  0x02u
#define FTHTR_CHUNK_FRAME        0x03u
#define FTHTR_CHUNK_EVENT        0x04u
#define FTHTR_CHUNK_SEEK_TABLE   0x05u

#define FTHTR_EVT_KILL           1u
#define FTHTR_EVT_ASSIST         2u
#define FTHTR_EVT_DAMAGE         3u
#define FTHTR_EVT_MEDAL          4u
#define FTHTR_EVT_SPAWN          5u
#define FTHTR_EVT_WEAPON_FIRE    6u
#define FTHTR_EVT_PROJ_SPAWN     7u
#define FTHTR_EVT_PROJ_DETONATE  8u
#define FTHTR_EVT_ITEM_PICKUP    9u
#define FTHTR_EVT_ITEM_RESPAWN   10u
#define FTHTR_EVT_OBJECTIVE      11u

#define FTHTR_FLAG_ALIVE         0x0001u
#define FTHTR_FLAG_IN_VEHICLE    0x0002u
#define FTHTR_FLAG_CROUCHING     0x0004u
#define FTHTR_FLAG_AIRBORNE      0x0008u
#define FTHTR_FLAG_ZOOMED        0x0010u
#define FTHTR_FLAG_CARRYING_OBJ  0x0020u
#define FTHTR_FLAG_FIRING        0x0040u

typedef struct ft_player_meta
{
    unsigned char slot;
    unsigned char team;
    unsigned char color_rgb[3];
    unsigned char reserved[3];
    char gamertag[32];
    int kills;
    int deaths;
    int assists;
    int score;
} ft_player_meta;

typedef struct ft_player_frame
{
    unsigned char slot;
    unsigned char team;
    unsigned short state_flags;
    float pos[3];
    float vel[3];
    float yaw;
    float pitch;
    float health;
    float shields;
    unsigned short weapon_id;
    unsigned char zoom_level;
    signed char vehicle_seat;
    unsigned short vehicle_id;
    unsigned short reserved;
} ft_player_frame;

typedef struct ft_objective_frame
{
    unsigned char obj_type;   /* 1=flag, 2=oddball, 3=bomb, 4=hill */
    unsigned char team;
    unsigned short carrier_slot; /* 0xFFFF = dropped/world */
    float pos[3];
} ft_objective_frame;

typedef struct ft_event_rec
{
    unsigned long tick;
    unsigned char type;
    unsigned char actor_slot;
    unsigned char target_slot;
    unsigned char reserved;
    unsigned short weapon_id;
    unsigned short medal_id;
    float damage;
    float spread_deg;
    float pos[3];
    float dir[3];
    char label[24];
} ft_event_rec;

typedef struct ft_highlight_rec
{
    char label[32];
    unsigned char player_slot;
    unsigned long start_ms;
    unsigned long end_ms;
    float score;
} ft_highlight_rec;

typedef struct ft_variant_obj
{
    unsigned short obj_type;
    unsigned short team;
    float pos[3];
    float rot[3];
    float scale[3];
    char tag_name[32];
} ft_variant_obj;

typedef struct ft_seek_entry
{
    unsigned long tick;
    unsigned long time_ms;
} ft_seek_entry;

typedef struct ft_tap_config
{
    const char *game_id;
    const char *map_file;
    const char *map_scenario;
    const char *map_sha256;
    const char *map_source;
    const char *gametype;
    const char *title;
    const char *engine_build;
    unsigned long tick_rate;
    unsigned short max_players;
    unsigned char xbox360_pure;
    int bypass_min_duration;
    const char *override_root;
} ft_tap_config;

typedef struct ft_tap_ctx
{
    int active;
    int zlib_ready;
    int bypass_min_duration;
    FILE *fp;
    z_stream zs;
    unsigned char zbuf[FTHTR_SYNC_BUF_SIZE];
    char root_dir[512];
    char match_dir[768];
    char match_id[96];
    char game_id[24];
    char map_file[72];
    char map_scenario[128];
    char map_sha256[68];
    char map_source[24];
    char gametype[32];
    char title[96];
    char engine_build[48];
    unsigned long tick_rate;
    unsigned short max_players;
    unsigned char xbox360_pure;
    unsigned long recorded_utc;
    unsigned long start_tick;
    unsigned long last_tick;
    unsigned long last_flush_tick;
    unsigned long frame_count;
    unsigned long event_count;
    unsigned long compressed_bytes;
    int player_count;
    ft_player_meta players[FTHTR_MAX_PLAYERS];
    int highlight_count;
    ft_highlight_rec highlights[FTHTR_MAX_HIGHLIGHTS];
    unsigned long last_kill_ms[FTHTR_MAX_PLAYERS];
    int kill_streak[FTHTR_MAX_PLAYERS];
    int multi_kill[FTHTR_MAX_PLAYERS];
    ft_seek_entry seeks[256];
    int seek_count;
    unsigned long last_seek_tick;
} ft_tap_ctx;

/* ---------- Little-endian serialization helpers ---------- */

static void ft_put_u16_le(unsigned char *p, unsigned short v)
{
    p[0] = (unsigned char)(v & 0xFFu);
    p[1] = (unsigned char)((v >> 8) & 0xFFu);
}

static void ft_put_u32_le(unsigned char *p, unsigned long v)
{
    p[0] = (unsigned char)(v & 0xFFu);
    p[1] = (unsigned char)((v >> 8) & 0xFFu);
    p[2] = (unsigned char)((v >> 16) & 0xFFu);
    p[3] = (unsigned char)((v >> 24) & 0xFFu);
}

static void ft_put_f32_le(unsigned char *p, float f)
{
    unsigned long v;
    memcpy(&v, &f, sizeof(v));
    ft_put_u32_le(p, v);
}

static void ft_sanitize_token(char *dst, size_t cap, const char *src, const char *fallback)
{
    size_t i = 0;
    size_t j = 0;
    if (!dst || cap == 0)
        return;
    if (src)
    {
        while (src[i] && j + 1 < cap)
        {
            unsigned char c = (unsigned char)src[i++];
            if ((c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') ||
                (c >= '0' && c <= '9') || c == '_' || c == '-' || c == '.')
            {
                dst[j++] = (char)c;
            }
            else if (c == ' ')
            {
                dst[j++] = '_';
            }
        }
    }
    if (j == 0 && fallback)
    {
        while (fallback[j] && j + 1 < cap)
        {
            dst[j] = fallback[j];
            j++;
        }
    }
    dst[j] = '\0';
}

static void ft_json_escape(char *dst, size_t cap, const char *src)
{
    size_t i = 0;
    size_t j = 0;
    if (!dst || cap == 0)
        return;
    if (!src)
    {
        dst[0] = '\0';
        return;
    }
    while (src[i] && j + 2 < cap)
    {
        unsigned char c = (unsigned char)src[i++];
        if (c == '"' || c == '\\')
        {
            dst[j++] = '\\';
            dst[j++] = (char)c;
        }
        else if (c >= 0x20u && c < 0x7Fu)
        {
            dst[j++] = (char)c;
        }
        else
        {
            dst[j++] = ' ';
        }
    }
    dst[j] = '\0';
}

static void ft_mkdir_recursive(const char *path)
{
    char tmp[768];
    size_t i;
    size_t len;
    if (!path || !path[0])
        return;
    len = strlen(path);
    if (len >= sizeof(tmp))
        return;
    memcpy(tmp, path, len + 1);
    for (i = 0; tmp[i]; ++i)
    {
        if (tmp[i] == '/')
            tmp[i] = '\\';
        if (tmp[i] == '\\' && i > 2)
        {
            tmp[i] = '\0';
#if defined(FABER_THEATER_MKDIR_FN)
            FABER_THEATER_MKDIR_FN(tmp);
#elif defined(_WIN32) && !defined(FABER_THEATER_NO_WINDOWS_H)
            CreateDirectoryA(tmp, NULL);
#elif !defined(_WIN32)
            mkdir(tmp, 0755);
#endif
            tmp[i] = '\\';
        }
    }
#if defined(FABER_THEATER_MKDIR_FN)
    FABER_THEATER_MKDIR_FN(tmp);
#elif defined(_WIN32) && !defined(FABER_THEATER_NO_WINDOWS_H)
    CreateDirectoryA(tmp, NULL);
#elif !defined(_WIN32)
    mkdir(tmp, 0755);
#endif
}

static int ft_tap_resolve_shared_root(const char *override_root, char *out_root, size_t out_cap)
{
    const char *env_root;
    const char *local_app;
    if (!out_root || out_cap == 0)
        return 0;
    out_root[0] = '\0';
    if (override_root && override_root[0])
    {
        snprintf(out_root, out_cap, "%s", override_root);
        return 1;
    }
    env_root = getenv("HALO_THEATER_SHARED_ROOT");
    if (env_root && env_root[0])
    {
        snprintf(out_root, out_cap, "%s", env_root);
        return 1;
    }
    local_app = getenv("LOCALAPPDATA");
    if (local_app && local_app[0])
    {
        snprintf(out_root, out_cap, "%s\\FaberOnline\\Theater", local_app);
        return 1;
    }
    return 0;
}

static int ft_tap_parse_bool_val(const char *s, int fallback)
{
    if (!s)
        return fallback;
    while (*s == ' ' || *s == '\t')
        s++;
    if (*s == '"' || *s == '\'')
        s++;
    if (s[0] == '0' || s[0] == 'f' || s[0] == 'F' || s[0] == 'n' || s[0] == 'N')
        return 0;
    if (s[0] == '1' || s[0] == 't' || s[0] == 'T' || s[0] == 'y' || s[0] == 'Y')
        return 1;
    return fallback;
}

static int ft_tap_get_auto_record(const char *override_root)
{
    char root[512];
    char cfg_path[600];
    char line[512];
    const char *env_auto;
    FILE *fp;
    int found = 0;
    int val = 1;

    if (ft_tap_resolve_shared_root(override_root, root, sizeof(root)))
    {
        snprintf(cfg_path, sizeof(cfg_path), "%s\\theater_config.toml", root);
        fp = fopen(cfg_path, "rb");
        if (fp)
        {
            while (fgets(line, (int)sizeof(line), fp))
            {
                char *hash = strchr(line, '#');
                char *p = line;
                char *eq;
                if (hash) *hash = '\0';
                while (*p == ' ' || *p == '\t') p++;
                if (strncmp(p, "auto_record", 11) == 0 && (p[11] == ' ' || p[11] == '\t' || p[11] == '='))
                {
                    eq = strchr(p, '=');
                    if (eq)
                    {
                        val = ft_tap_parse_bool_val(eq + 1, val);
                        found = 1;
                    }
                }
            }
            fclose(fp);
            if (found)
                return val;
        }
    }
    env_auto = getenv("HALO_THEATER_AUTO_RECORD");
    if (env_auto && env_auto[0])
        return ft_tap_parse_bool_val(env_auto, 1);
    return 1;
}

static int ft_tap_set_auto_record(const char *override_root, int enabled)
{
    char root[512];
    char cfg_path[600];
    char lines[64][512];
    int line_count = 0;
    int updated = 0;
    int i;
    FILE *fp;

    if (!ft_tap_resolve_shared_root(override_root, root, sizeof(root)))
        return 0;
    ft_mkdir_recursive(root);
    snprintf(cfg_path, sizeof(cfg_path), "%s\\theater_config.toml", root);

    fp = fopen(cfg_path, "rb");
    if (fp)
    {
        while (line_count < 64 && fgets(lines[line_count], (int)sizeof(lines[0]), fp))
        {
            char *p = lines[line_count];
            while (*p == ' ' || *p == '\t') p++;
            if (strncmp(p, "auto_record", 11) == 0 && (p[11] == ' ' || p[11] == '\t' || p[11] == '='))
            {
                snprintf(lines[line_count], sizeof(lines[0]), "auto_record = %s\n", enabled ? "true" : "false");
                updated = 1;
            }
            line_count++;
        }
        fclose(fp);
    }

    fp = fopen(cfg_path, "wb");
    if (!fp)
        return 0;
    if (line_count == 0)
    {
        fprintf(fp, "# FaberTheater configuration\n[theater]\nauto_record = %s\n", enabled ? "true" : "false");
    }
    else
    {
        int has_theater_hdr = 0;
        for (i = 0; i < line_count; ++i)
        {
            size_t len = strlen(lines[i]);
            if (strstr(lines[i], "[theater]"))
                has_theater_hdr = 1;
            fputs(lines[i], fp);
            if (len > 0 && lines[i][len - 1] != '\n')
                fputc('\n', fp);
        }
        if (!updated)
        {
            if (!has_theater_hdr)
                fprintf(fp, "\n[theater]\n");
            fprintf(fp, "auto_record = %s\n", enabled ? "true" : "false");
        }
    }
    fclose(fp);
    return 1;
}

static int ft_tap_is_enabled(const char *override_root, char *out_root, size_t out_cap)
{
    const char *env_root;
    if (out_root && out_cap > 0)
        out_root[0] = '\0';
    if (override_root && override_root[0])
    {
        if (out_root && out_cap > 0)
            snprintf(out_root, out_cap, "%s", override_root);
        return 1;
    }
    env_root = getenv("HALO_THEATER_SHARED_ROOT");
    if (!env_root || !env_root[0])
        return 0;
    if (!ft_tap_get_auto_record(env_root))
        return 0;
    if (out_root && out_cap > 0)
        snprintf(out_root, out_cap, "%s", env_root);
    return 1;
}

static int ft_tap_deflate(ft_tap_ctx *ctx, const void *data, unsigned long size, int flush)
{
    if (!ctx || !ctx->fp || !ctx->zlib_ready)
        return 0;
    ctx->zs.next_in = (Bytef *)data;
    ctx->zs.avail_in = (uInt)size;
    for (;;)
    {
        int res;
        unsigned long made;
        ctx->zs.next_out = ctx->zbuf;
        ctx->zs.avail_out = (uInt)sizeof(ctx->zbuf);
        res = deflate(&ctx->zs, flush);
        made = (unsigned long)sizeof(ctx->zbuf) - (unsigned long)ctx->zs.avail_out;
        if (res != Z_OK && res != Z_STREAM_END && res != Z_BUF_ERROR)
            return 0;
        if (made > 0)
        {
            if (fwrite(ctx->zbuf, 1, made, ctx->fp) != made)
                return 0;
            ctx->compressed_bytes += made;
        }
        if (res == Z_STREAM_END || (ctx->zs.avail_in == 0 && ctx->zs.avail_out > 0))
            return 1;
    }
}

static int ft_tap_write_chunk(ft_tap_ctx *ctx, unsigned char chunk_id, const void *payload, unsigned long payload_len)
{
    unsigned char chdr[8];
    if (!ctx || !ctx->active || !ctx->fp)
        return 0;
    if (payload_len > 16777216ul)
        return 0;
    chdr[0] = chunk_id;
    chdr[1] = 0;
    chdr[2] = 0;
    chdr[3] = 0;
    ft_put_u32_le(chdr + 4, payload_len);
    if (!ft_tap_deflate(ctx, chdr, 8u, Z_NO_FLUSH))
        return 0;
    if (payload_len > 0 && !ft_tap_deflate(ctx, payload, payload_len, Z_NO_FLUSH))
        return 0;
    return 1;
}

static void ft_tap_write_header(ft_tap_ctx *ctx, unsigned long duration_ms)
{
    unsigned char hdr[FTHTR_HEADER_SIZE];
    if (!ctx || !ctx->fp)
        return;
    memset(hdr, 0, sizeof(hdr));
    memcpy(hdr + 0, FTHTR_MAGIC, 8);
    ft_put_u32_le(hdr + 8, FTHTR_VERSION);
    ft_put_u32_le(hdr + 12, FTHTR_HEADER_SIZE);
    ft_put_u32_le(hdr + 16, ctx->tick_rate ? ctx->tick_rate : 30u);
    ft_put_u32_le(hdr + 20, duration_ms);
    ft_put_u32_le(hdr + 24, ctx->recorded_utc);
    ft_put_u32_le(hdr + 28, ctx->frame_count);
    ft_put_u32_le(hdr + 32, ctx->event_count);
    ft_put_u16_le(hdr + 36, ctx->max_players);
    hdr[38] = ctx->xbox360_pure;
    memcpy(hdr + 40, ctx->game_id, strlen(ctx->game_id) < 23 ? strlen(ctx->game_id) : 23);
    memcpy(hdr + 64, ctx->map_file, strlen(ctx->map_file) < 63 ? strlen(ctx->map_file) : 63);
    memcpy(hdr + 128, ctx->map_sha256, strlen(ctx->map_sha256) < 64 ? strlen(ctx->map_sha256) : 64);
    memcpy(hdr + 196, ctx->gametype, strlen(ctx->gametype) < 31 ? strlen(ctx->gametype) : 31);
    memcpy(hdr + 228, ctx->engine_build, strlen(ctx->engine_build) < 27 ? strlen(ctx->engine_build) : 27);
    if (fseek(ctx->fp, 0, SEEK_SET) == 0)
        fwrite(hdr, 1, sizeof(hdr), ctx->fp);
    fseek(ctx->fp, 0, SEEK_END);
}

static void ft_tap_write_sidecars(const ft_tap_ctx *ctx, const char *native_filename, unsigned long duration_ms)
{
    char path[1024];
    char esc_title[192], esc_gt[64], esc_map[128], esc_scen[256], esc_name[64];
    FILE *mf;
    int i;
    if (!ctx || !ctx->match_dir[0])
        return;

    ft_json_escape(esc_title, sizeof(esc_title), ctx->title);
    ft_json_escape(esc_gt, sizeof(esc_gt), ctx->gametype);
    ft_json_escape(esc_map, sizeof(esc_map), ctx->map_file);
    ft_json_escape(esc_scen, sizeof(esc_scen), ctx->map_scenario);

    snprintf(path, sizeof(path), "%s\\meta.json", ctx->match_dir);
    mf = fopen(path, "wb");
    if (mf)
    {
        fprintf(mf, "{\n");
        fprintf(mf, "  \"schema\": \"faber-theater-meta/v1\",\n");
        fprintf(mf, "  \"match_id\": \"%s\",\n", ctx->match_id);
        fprintf(mf, "  \"game_id\": \"%s\",\n", ctx->game_id);
        fprintf(mf, "  \"title\": \"%s\",\n", esc_title);
        fprintf(mf, "  \"gametype\": \"%s\",\n", esc_gt);
        fprintf(mf, "  \"recorded_utc\": %lu,\n", ctx->recorded_utc);
        fprintf(mf, "  \"duration_ms\": %lu,\n", duration_ms);
        fprintf(mf, "  \"tick_rate\": %lu,\n", ctx->tick_rate ? ctx->tick_rate : 30u);
        fprintf(mf, "  \"recording_flags\": { \"max_players\": %u, \"xbox360_pure\": %s, \"engine_build\": \"%s\" },\n",
            (unsigned)ctx->max_players, ctx->xbox360_pure ? "true" : "false", ctx->engine_build);
        fprintf(mf, "  \"map\": { \"map_file\": \"%s\", \"map_scenario\": \"%s\", \"map_sha256\": \"%s\", \"map_source\": \"%s\" },\n",
            esc_map, esc_scen, ctx->map_sha256, ctx->map_source);
        fprintf(mf, "  \"files\": { \"native_film\": \"%s\", \"telemetry\": \"match.ftheater\", \"project\": \"project.ftproj\", \"preview_mp4\": \"\" },\n",
            native_filename ? native_filename : "");
        fprintf(mf, "  \"pinned\": false,\n");
        fprintf(mf, "  \"source\": \"local_auto\",\n");
        fprintf(mf, "  \"frame_count\": %lu,\n", ctx->frame_count);
        fprintf(mf, "  \"event_count\": %lu,\n", ctx->event_count);
        fprintf(mf, "  \"players\": [\n");
        for (i = 0; i < ctx->player_count; ++i)
        {
            ft_json_escape(esc_name, sizeof(esc_name), ctx->players[i].gamertag);
            fprintf(mf, "    { \"slot\": %u, \"gamertag\": \"%s\", \"team\": %u, \"kills\": %d, \"deaths\": %d, \"assists\": %d, \"score\": %d, \"colors\": [%u, %u, %u] }%s\n",
                (unsigned)ctx->players[i].slot, esc_name, (unsigned)ctx->players[i].team,
                ctx->players[i].kills, ctx->players[i].deaths, ctx->players[i].assists, ctx->players[i].score,
                (unsigned)ctx->players[i].color_rgb[0], (unsigned)ctx->players[i].color_rgb[1], (unsigned)ctx->players[i].color_rgb[2],
                (i + 1 < ctx->player_count) ? "," : "");
        }
        fprintf(mf, "  ],\n");
        fprintf(mf, "  \"auto_highlights\": [\n");
        for (i = 0; i < ctx->highlight_count; ++i)
        {
            ft_json_escape(esc_name, sizeof(esc_name), ctx->highlights[i].label);
            fprintf(mf, "    { \"id\": \"hl_%02d\", \"label\": \"%s\", \"player_slot\": %u, \"start_ms\": %lu, \"end_ms\": %lu, \"score\": %.1f }%s\n",
                i + 1, esc_name, (unsigned)ctx->highlights[i].player_slot,
                ctx->highlights[i].start_ms, ctx->highlights[i].end_ms, (double)ctx->highlights[i].score,
                (i + 1 < ctx->highlight_count) ? "," : "");
        }
        fprintf(mf, "  ]\n");
        fprintf(mf, "}\n");
        fclose(mf);
    }

    snprintf(path, sizeof(path), "%s\\project.ftproj", ctx->match_dir);
    mf = fopen(path, "rb");
    if (mf)
    {
        fclose(mf);
        return;
    }
    mf = fopen(path, "wb");
    if (mf)
    {
        fprintf(mf, "{\n");
        fprintf(mf, "  \"schema\": \"faber-theater-project/v1\",\n");
        fprintf(mf, "  \"match_id\": \"%s\",\n", ctx->match_id);
        fprintf(mf, "  \"clips\": [],\n");
        fprintf(mf, "  \"dolly_keyframes\": [],\n");
        fprintf(mf, "  \"auto_director_overrides\": [],\n");
        fprintf(mf, "  \"drawings\": [],\n");
        fprintf(mf, "  \"audio\": { \"master\": 1.0, \"sfx\": 1.0, \"announcer\": 1.0, \"music\": 0.7, \"commentary_track_path\": \"\", \"commentary_gain_db\": 0.0, \"commentary_offset_ms\": 0 }\n");
        fprintf(mf, "}\n");
        fclose(mf);
    }
}

static int ft_tap_begin(ft_tap_ctx *ctx, const ft_tap_config *cfg)
{
    char map_tok[40], mode_tok[24], when_tok[24];
    char out_path[1024];
    time_t now;
    struct tm *lt;
    const char *base_map;
    unsigned char empty_hdr[FTHTR_HEADER_SIZE];
    unsigned long rand_tag;

    if (!ctx || !cfg)
        return 0;
    memset(ctx, 0, sizeof(*ctx));
    if (!ft_tap_is_enabled(cfg->override_root, ctx->root_dir, sizeof(ctx->root_dir)))
        return 0;

    ft_sanitize_token(ctx->game_id, sizeof(ctx->game_id), cfg->game_id, "faberce");
    base_map = cfg->map_file ? cfg->map_file : "map.map";
    if (strrchr(base_map, '\\'))
        base_map = strrchr(base_map, '\\') + 1;
    if (strrchr(base_map, '/'))
        base_map = strrchr(base_map, '/') + 1;
    ft_sanitize_token(ctx->map_file, sizeof(ctx->map_file), base_map, "map.map");
    if (!strstr(ctx->map_file, ".map") && strlen(ctx->map_file) + 5 < sizeof(ctx->map_file))
        strcat(ctx->map_file, ".map");
    snprintf(ctx->map_scenario, sizeof(ctx->map_scenario), "%s", cfg->map_scenario ? cfg->map_scenario : "");
    ft_sanitize_token(ctx->map_sha256, sizeof(ctx->map_sha256), cfg->map_sha256, "");
    ft_sanitize_token(ctx->map_source, sizeof(ctx->map_source), cfg->map_source, "stock_xbox");
    snprintf(ctx->gametype, sizeof(ctx->gametype), "%s", (cfg->gametype && cfg->gametype[0]) ? cfg->gametype : "Slayer");
    snprintf(ctx->title, sizeof(ctx->title), "%s", (cfg->title && cfg->title[0]) ? cfg->title : ctx->gametype);
    snprintf(ctx->engine_build, sizeof(ctx->engine_build), "%s", cfg->engine_build ? cfg->engine_build : "faber");
    ctx->tick_rate = cfg->tick_rate ? cfg->tick_rate : 30u;
    ctx->max_players = cfg->max_players ? cfg->max_players : 16u;
    ctx->xbox360_pure = cfg->xbox360_pure ? 1u : 0u;
    ctx->bypass_min_duration = cfg->bypass_min_duration ? 1 : 0;

    now = time(NULL);
    ctx->recorded_utc = (unsigned long)now;
    lt = localtime(&now);
    if (lt)
        strftime(when_tok, sizeof(when_tok), "%Y%m%d-%H%M%S", lt);
    else
        snprintf(when_tok, sizeof(when_tok), "%lu", ctx->recorded_utc);

    ft_sanitize_token(map_tok, sizeof(map_tok), ctx->map_file, "map");
    {
        char *dot = strrchr(map_tok, '.');
        if (dot) *dot = '\0';
    }
    ft_sanitize_token(mode_tok, sizeof(mode_tok), ctx->gametype, "match");
    rand_tag = ((unsigned long)clock() ^ (ctx->recorded_utc * 2654435761ul)) & 0xFFFFFFul;
    snprintf(ctx->match_id, sizeof(ctx->match_id), "%s_%s_%s_%06lx", when_tok, map_tok, mode_tok, rand_tag);
    snprintf(ctx->match_dir, sizeof(ctx->match_dir), "%s\\films\\%s\\%s", ctx->root_dir, ctx->game_id, ctx->match_id);
    ft_mkdir_recursive(ctx->match_dir);

    snprintf(out_path, sizeof(out_path), "%s\\match.ftheater", ctx->match_dir);
    ctx->fp = fopen(out_path, "wb");
    if (!ctx->fp)
        return 0;

    memset(empty_hdr, 0, sizeof(empty_hdr));
    if (fwrite(empty_hdr, 1, sizeof(empty_hdr), ctx->fp) != sizeof(empty_hdr))
    {
        fclose(ctx->fp);
        ctx->fp = NULL;
        return 0;
    }

    memset(&ctx->zs, 0, sizeof(ctx->zs));
    if (deflateInit(&ctx->zs, 1) != Z_OK)
    {
        fclose(ctx->fp);
        ctx->fp = NULL;
        return 0;
    }

    ctx->zlib_ready = 1;
    ctx->active = 1;
    return 1;
}

static void ft_tap_set_players(ft_tap_ctx *ctx, const ft_player_meta *players, int count)
{
    unsigned char buf[16 + FTHTR_MAX_PLAYERS * 40];
    int i, n;
    size_t off;
    if (!ctx || !ctx->active || !players)
        return;
    n = count;
    if (n < 0) n = 0;
    if (n > (int)FTHTR_MAX_PLAYERS) n = (int)FTHTR_MAX_PLAYERS;
    ctx->player_count = n;
    memcpy(ctx->players, players, (size_t)n * sizeof(ft_player_meta));

    memset(buf, 0, sizeof(buf));
    ft_put_u32_le(buf + 0, ctx->tick_rate);
    ft_put_u16_le(buf + 4, (unsigned short)n);
    ft_put_u16_le(buf + 6, ctx->max_players);
    off = 16;
    for (i = 0; i < n; ++i)
    {
        buf[off + 0] = players[i].slot;
        buf[off + 1] = players[i].team;
        buf[off + 2] = players[i].color_rgb[0];
        buf[off + 3] = players[i].color_rgb[1];
        buf[off + 4] = players[i].color_rgb[2];
        memcpy(buf + off + 8, players[i].gamertag, 31);
        buf[off + 39] = '\0';
        off += 40;
    }
    ft_tap_write_chunk(ctx, FTHTR_CHUNK_HEADER_EXT, buf, (unsigned long)off);
}

static void ft_tap_write_variant_objects(ft_tap_ctx *ctx, const ft_variant_obj *objs, int count)
{
    unsigned char *buf;
    int i, n;
    size_t bytes;
    size_t off;
    if (!ctx || !ctx->active || !objs || count <= 0)
        return;
    n = count > 2048 ? 2048 : count;
    bytes = 4u + (size_t)n * 72u;
    buf = (unsigned char *)malloc(bytes);
    if (!buf)
        return;
    memset(buf, 0, bytes);
    ft_put_u32_le(buf, (unsigned long)n);
    off = 4u;
    for (i = 0; i < n; ++i)
    {
        ft_put_u16_le(buf + off + 0, objs[i].obj_type);
        ft_put_u16_le(buf + off + 2, objs[i].team);
        ft_put_f32_le(buf + off + 4, objs[i].pos[0]);
        ft_put_f32_le(buf + off + 8, objs[i].pos[1]);
        ft_put_f32_le(buf + off + 12, objs[i].pos[2]);
        ft_put_f32_le(buf + off + 16, objs[i].rot[0]);
        ft_put_f32_le(buf + off + 20, objs[i].rot[1]);
        ft_put_f32_le(buf + off + 24, objs[i].rot[2]);
        ft_put_f32_le(buf + off + 28, objs[i].scale[0]);
        ft_put_f32_le(buf + off + 32, objs[i].scale[1]);
        ft_put_f32_le(buf + off + 36, objs[i].scale[2]);
        memcpy(buf + off + 40, objs[i].tag_name, 31);
        off += 72u;
    }
    ft_tap_write_chunk(ctx, FTHTR_CHUNK_MAP_VARIANT, buf, (unsigned long)bytes);
    free(buf);
}

static void ft_tap_record_frame(
    ft_tap_ctx *ctx,
    unsigned long tick,
    const ft_player_frame *players,
    int player_count,
    const ft_objective_frame *objs,
    int obj_count)
{
    unsigned char buf[12 + FTHTR_MAX_PLAYERS * 48 + FTHTR_MAX_OBJECTIVES * 16];
    int i, np, no;
    size_t off;
    unsigned long time_ms;
    if (!ctx || !ctx->active)
        return;
    if (ctx->frame_count == 0)
    {
        ctx->start_tick = tick;
        ctx->last_flush_tick = tick;
        ctx->last_seek_tick = tick;
    }
    ctx->last_tick = tick;
    np = player_count < 0 ? 0 : (player_count > (int)FTHTR_MAX_PLAYERS ? (int)FTHTR_MAX_PLAYERS : player_count);
    no = obj_count < 0 ? 0 : (obj_count > (int)FTHTR_MAX_OBJECTIVES ? (int)FTHTR_MAX_OBJECTIVES : obj_count);
    time_ms = (unsigned long)(((unsigned long)(tick - ctx->start_tick) * 1000ul) / (ctx->tick_rate ? ctx->tick_rate : 30u));

    memset(buf, 0, 12);
    ft_put_u32_le(buf + 0, tick);
    ft_put_u32_le(buf + 4, time_ms);
    buf[8] = (unsigned char)np;
    buf[9] = (unsigned char)no;
    off = 12;
    for (i = 0; i < np; ++i)
    {
        buf[off + 0] = players[i].slot;
        buf[off + 1] = players[i].team;
        ft_put_u16_le(buf + off + 2, players[i].state_flags);
        ft_put_f32_le(buf + off + 4, players[i].pos[0]);
        ft_put_f32_le(buf + off + 8, players[i].pos[1]);
        ft_put_f32_le(buf + off + 12, players[i].pos[2]);
        ft_put_f32_le(buf + off + 16, players[i].vel[0]);
        ft_put_f32_le(buf + off + 20, players[i].vel[1]);
        ft_put_f32_le(buf + off + 24, players[i].vel[2]);
        ft_put_f32_le(buf + off + 28, players[i].yaw);
        ft_put_f32_le(buf + off + 32, players[i].pitch);
        ft_put_f32_le(buf + off + 36, players[i].health);
        ft_put_f32_le(buf + off + 40, players[i].shields);
        ft_put_u16_le(buf + off + 44, players[i].weapon_id);
        buf[off + 46] = players[i].zoom_level;
        buf[off + 47] = (unsigned char)players[i].vehicle_seat;
        off += 48;
    }
    for (i = 0; i < no; ++i)
    {
        buf[off + 0] = objs[i].obj_type;
        buf[off + 1] = objs[i].team;
        ft_put_u16_le(buf + off + 2, objs[i].carrier_slot);
        ft_put_f32_le(buf + off + 4, objs[i].pos[0]);
        ft_put_f32_le(buf + off + 8, objs[i].pos[1]);
        ft_put_f32_le(buf + off + 12, objs[i].pos[2]);
        off += 16;
    }
    if (ft_tap_write_chunk(ctx, FTHTR_CHUNK_FRAME, buf, (unsigned long)off))
        ctx->frame_count++;

    if (tick - ctx->last_seek_tick >= (ctx->tick_rate ? ctx->tick_rate : 30u) * 10u && ctx->seek_count < 256)
    {
        ctx->seeks[ctx->seek_count].tick = tick;
        ctx->seeks[ctx->seek_count].time_ms = time_ms;
        ctx->seek_count++;
        ctx->last_seek_tick = tick;
    }
    if (tick - ctx->last_flush_tick >= (ctx->tick_rate ? ctx->tick_rate : 30u) * 5u)
    {
        ctx->last_flush_tick = tick;
        if (ft_tap_deflate(ctx, NULL, 0, Z_SYNC_FLUSH))
        {
            ft_tap_write_header(ctx, time_ms);
            fflush(ctx->fp);
        }
    }
}

static void ft_tap_add_highlight(ft_tap_ctx *ctx, const char *label, unsigned char slot, unsigned long event_ms, float score)
{
    ft_highlight_rec *h;
    if (!ctx || ctx->highlight_count >= (int)FTHTR_MAX_HIGHLIGHTS)
        return;
    h = &ctx->highlights[ctx->highlight_count++];
    snprintf(h->label, sizeof(h->label), "%s", label ? label : "Highlight");
    h->player_slot = slot;
    h->start_ms = event_ms > 3500u ? event_ms - 3500u : 0u;
    h->end_ms = event_ms + 2000u;
    h->score = score;
}

static void ft_tap_record_event(ft_tap_ctx *ctx, const ft_event_rec *ev)
{
    unsigned char buf[64];
    unsigned long rel_ms;
    if (!ctx || !ctx->active || !ev)
        return;
    if (ev->tick > ctx->last_tick)
        ctx->last_tick = ev->tick;
    rel_ms = (ev->tick >= ctx->start_tick)
        ? (unsigned long)(((ev->tick - ctx->start_tick) * 1000ul) / (ctx->tick_rate ? ctx->tick_rate : 30u))
        : 0u;

    memset(buf, 0, sizeof(buf));
    ft_put_u32_le(buf + 0, ev->tick);
    ft_put_u32_le(buf + 4, rel_ms);
    buf[8] = ev->type;
    buf[9] = ev->actor_slot;
    buf[10] = ev->target_slot;
    buf[11] = ev->reserved;
    ft_put_u16_le(buf + 12, ev->weapon_id);
    ft_put_u16_le(buf + 14, ev->medal_id);
    ft_put_f32_le(buf + 16, ev->damage);
    ft_put_f32_le(buf + 20, ev->spread_deg);
    ft_put_f32_le(buf + 24, ev->pos[0]);
    ft_put_f32_le(buf + 28, ev->pos[1]);
    ft_put_f32_le(buf + 32, ev->pos[2]);
    ft_put_f32_le(buf + 36, ev->dir[0]);
    ft_put_f32_le(buf + 40, ev->dir[1]);
    ft_put_f32_le(buf + 44, ev->dir[2]);
    memcpy(buf + 48, ev->label, 15);
    buf[63] = '\0';

    if (ft_tap_write_chunk(ctx, FTHTR_CHUNK_EVENT, buf, (unsigned long)sizeof(buf)))
        ctx->event_count++;

    if (ev->type == FTHTR_EVT_KILL && ev->actor_slot < FTHTR_MAX_PLAYERS)
    {
        unsigned char a = ev->actor_slot;
        unsigned char t = ev->target_slot;
        if (a != t)
        {
            ctx->players[a].kills++;
            ctx->players[a].score++;
            if (rel_ms <= ctx->last_kill_ms[a] + 4500u && ctx->last_kill_ms[a] > 0u)
                ctx->multi_kill[a]++;
            else
                ctx->multi_kill[a] = 1;
            ctx->last_kill_ms[a] = rel_ms;
            ctx->kill_streak[a]++;
            if (ctx->multi_kill[a] == 2) ft_tap_add_highlight(ctx, "Double Kill", a, rel_ms, 5.0f);
            else if (ctx->multi_kill[a] == 3) ft_tap_add_highlight(ctx, "Triple Kill", a, rel_ms, 7.0f);
            else if (ctx->multi_kill[a] >= 4) ft_tap_add_highlight(ctx, "Overkill+", a, rel_ms, 9.0f);
            if (ctx->kill_streak[a] == 5) ft_tap_add_highlight(ctx, "Killing Spree", a, rel_ms, 6.0f);
        }
        if (t < FTHTR_MAX_PLAYERS)
        {
            ctx->players[t].deaths++;
            ctx->kill_streak[t] = 0;
        }
    }
    else if (ev->type == FTHTR_EVT_ASSIST && ev->actor_slot < FTHTR_MAX_PLAYERS)
    {
        ctx->players[ev->actor_slot].assists++;
    }
    else if (ev->type == FTHTR_EVT_OBJECTIVE && ev->actor_slot < FTHTR_MAX_PLAYERS)
    {
        ft_tap_add_highlight(ctx, ev->label[0] ? ev->label : "Objective", ev->actor_slot, rel_ms, 6.5f);
    }
}

static int ft_tap_finish(ft_tap_ctx *ctx, const char *native_src_path, const char *native_dst_name)
{
    unsigned long duration_ms = 0u;
    char fpath[1024];
    int keep = 1;

    if (!ctx || !ctx->active)
        return 0;
    if (ctx->last_tick >= ctx->start_tick && ctx->tick_rate > 0u)
        duration_ms = (unsigned long)(((ctx->last_tick - ctx->start_tick) * 1000ul) / ctx->tick_rate);

    if (ctx->seek_count > 0)
    {
        unsigned char sbuf[4 + 256 * 8];
        int i;
        ft_put_u32_le(sbuf, (unsigned long)ctx->seek_count);
        for (i = 0; i < ctx->seek_count; ++i)
        {
            ft_put_u32_le(sbuf + 4 + i * 8, ctx->seeks[i].tick);
            ft_put_u32_le(sbuf + 8 + i * 8, ctx->seeks[i].time_ms);
        }
        ft_tap_write_chunk(ctx, FTHTR_CHUNK_SEEK_TABLE, sbuf, (unsigned long)(4 + ctx->seek_count * 8));
    }

    if (ctx->fp && ctx->zlib_ready)
    {
        ft_tap_deflate(ctx, NULL, 0, Z_FINISH);
        deflateEnd(&ctx->zs);
        ctx->zlib_ready = 0;
        ft_tap_write_header(ctx, duration_ms);
        fclose(ctx->fp);
        ctx->fp = NULL;
    }

    if (!ctx->bypass_min_duration && duration_ms < FTHTR_MIN_DURATION_MS)
        keep = 0;

    if (!keep)
    {
        snprintf(fpath, sizeof(fpath), "%s\\match.ftheater", ctx->match_dir);
        remove(fpath);
#if defined(_WIN32) && !defined(FABER_THEATER_NO_WINDOWS_H)
        RemoveDirectoryA(ctx->match_dir);
#endif
        ctx->active = 0;
        return 0;
    }

    if (native_src_path && native_src_path[0] && native_dst_name && native_dst_name[0])
    {
        FILE *in_f = fopen(native_src_path, "rb");
        if (in_f)
        {
            FILE *out_f;
            snprintf(fpath, sizeof(fpath), "%s\\%s", ctx->match_dir, native_dst_name);
            out_f = fopen(fpath, "wb");
            if (out_f)
            {
                unsigned char cbuf[16384];
                size_t rd;
                while ((rd = fread(cbuf, 1, sizeof(cbuf), in_f)) > 0)
                    fwrite(cbuf, 1, rd, out_f);
                fclose(out_f);
            }
            fclose(in_f);
        }
    }

    ft_tap_write_sidecars(ctx, native_dst_name, duration_ms);
    ctx->active = 0;
    return 1;
}

#ifdef __cplusplus
}
#endif

#endif /* FABER_THEATER_TAP_H */
