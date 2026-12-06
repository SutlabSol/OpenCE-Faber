/*
 * FABER_SOCIAL.H
 *
 * Built-in MCC-style collapsible Social Roster ([F10]), Global / Party / Direct
 * Friend Chat ([T]), live Invite Toasts ([F9]/[F8]), 15s rich presence heartbeat,
 * and remote Profile Inspection tied 1:1 to https://halostats.cc/api/social.
 */
#ifndef __FABER_SOCIAL_H
#define __FABER_SOCIAL_H
#pragma once

#include "cseries/cseries.h"
#include "halo_firefight.h"
#include "halo_ui_pointer.h"
#include "faber_armor.h"

#ifdef __cplusplus
extern "C" {
#endif

#define FABER_SOCIAL_MAX_FRIENDS 48
#define FABER_SOCIAL_MAX_REQUESTS 16
#define FABER_SOCIAL_MAX_MESSAGES 48
#define FABER_SOCIAL_MAX_CHAT_LEN 180

enum faber_social_drawer_tab
{
	_social_tab_friends = 0,
	_social_tab_lobby = 1,
	_social_tab_recent = 2,
	_social_tab_requests = 3,
	FABER_SOCIAL_TAB_COUNT = 4
};

enum faber_social_chat_channel
{
	_chat_channel_global = 0,
	_chat_channel_party = 1,
	_chat_channel_dm = 2,
	FABER_CHAT_CHANNEL_COUNT = 3
};

struct faber_social_friend
{
	char player_id[24];
	char gamertag[32];
	char friend_code[16];
	char activity[80];
	short players_cur;
	short players_max;
	char join_address[64];
	boolean online;
	boolean joinable;
	short country_idx;
	struct firefight_emblem_info emblem;
	struct faber_armor_loadout armor;
	long last_seen_sec;
};

struct faber_social_request
{
	char player_id[24];
	char gamertag[32];
	char friend_code[16];
	boolean incoming;
};

struct faber_social_message
{
	long id;
	short channel;
	char sender_id[24];
	char sender_name[32];
	char target_id[24];
	char body[FABER_SOCIAL_MAX_CHAT_LEN];
	char join_code[64];
	long timestamp_sec;
	short country_idx;
};

struct faber_social_invite
{
	long id;
	char from_id[24];
	char from_name[32];
	char map_mode[80];
	char join_address[64];
	unsigned long received_ms;
	boolean active;
};

struct faber_remote_profile
{
	boolean loaded;
	boolean loading;
	char player_id[24];
	char gamertag[32];
	char friend_code[16];
	char activity[80];
	boolean online;
	short country_idx;
	struct firefight_emblem_info emblem;
	struct faber_armor_loadout armor;
	struct firefight_mcc_rank_info mcc_rank;
	struct firefight_h3_ranked_info h3_ranked;
	long total_kills;
	long total_deaths;
	long total_assists;
	long total_headshots;
	long total_matches;
	long total_seconds;
	long best_spree;
	long ranked_wins;
	long ranked_losses;
	short achievement_score;
	short achievements_unlocked;
	long total_medals;
	long weapon_kills[FIREFIGHT_MASTERY_WEAPON_COUNT];
	long top_medal_counts[6];
};

void faber_social_initialize(void);
void faber_social_update(void);
void faber_social_draw(boolean in_main_menu);
boolean faber_social_handle_pointer(struct halo_ui_pointer const *pointer);
boolean faber_social_is_drawer_open(void);
boolean faber_social_is_chat_open(void);
boolean faber_social_is_typing(void);
void faber_social_toggle_drawer(void);
void faber_social_open_dm(char const *player_id, char const *gamertag);
void faber_social_send_invite(char const *player_id);
void faber_social_request_friend(char const *code_or_name);
void faber_social_inspect_profile(char const *player_id, char const *gamertag);
boolean faber_social_consume_pending_inspect(struct faber_remote_profile *out_prof);
struct faber_remote_profile const *faber_social_get_cached_profile(void);
void faber_social_close_remote_profile(void);

#ifdef __cplusplus
}
#endif

#endif /* __FABER_SOCIAL_H */
