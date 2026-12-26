/* The presence of a user: the four bytes that the user's friends receive and that tell what the user is
   doing. online_presence_build packs them and online_friend_get_presence_status reads them back. */

#ifndef ONLINE_PRESENCE_H
#define ONLINE_PRESENCE_H

#include <xtl.h>
#include <xonline.h>
#include "base_definitions.h"

struct s_online_presence_source
{
	long state;             /* in the menus, a campaign or multiplayer (online_player_status_texts.h) */
	long lobby_privacy;     /* 0 without a session, else the choice of session_lobby_get_privacy plus one */
	long multiplayer_mode;
	short state_minutes;    /* the minutes spent in this state */
	short session_minutes;  /* the minutes of the session, which count only without state_minutes */
};

enum
{
	k_online_presence_signature = 0xfcf1,
	/* The state byte: neither flag means the menus, and only a game can be multiplayer. */
	k_presence_in_game_flag = 1 << 0,
	k_presence_multiplayer_flag = 1 << 1,
	k_presence_unused_state_2_flag = 1 << 2,        /* the two flags together stand for _friend_presence_unused_4 */
	k_presence_unused_state_3_flag = 1 << 3,
	/* The time byte: codes from here on count the minutes of the session and not those in the state. */
	k_presence_first_session_time = 127
};

/* The time byte uses larger steps for longer durations. The low four bits of the last byte encode the activity,
   and the high four hold lobby privacy and multiplayer mode. */
union s_online_presence
{
	struct
	{
		dword magic : 16;
		dword time : 8;
		dword state : 8;
	};
	struct
	{
		dword unused : 28;
		dword lobby_privacy : 2;
		dword multiplayer_mode : 2;
	};
	// The friends list reads the time and activity one byte at a time.
	struct
	{
		word signature;
		byte time;
		byte state;
	} encoded;
};

void online_presence_build(s_online_presence *presence, const s_online_presence_source *source);

struct s_clan_name_cache;

/* Caches the first clan once results arrive, then tries the next queued user. A failed lookup or an
   empty list gives an empty name and a clan ID of zero. */
void __fastcall clan_name_cache_update(s_clan_name_cache *cache);

/* Returns true for a cached answer, even one with no clan. */
bool __stdcall clan_name_cache_find_team(
	void *cache, long allow_stale, unsigned __int64 *user_id, void *name, unsigned __int64 *team_id);

/* Starts the task that watches the presence of other users for a controller, or returns NONE. */
long __fastcall online_presence_task_new(DWORD controller_index);

/* Adds users to the ones the task watches, under a group id with which online_presence_get_latest reads
   them. */
void __fastcall online_presence_add(long task_index, DWORD group_id, DWORD user_count, XUID *users);

/* Sends the request for the added users to the online service. */
void __fastcall online_presence_submit(long task_index);

/* Clears the group buffer before reading it. A successful read replaces each user's state with the game's
   friend flags. */
void __fastcall online_presence_get_latest(
	long task_index, DWORD group_id, DWORD count, XONLINE_PRESENCE *presences);

bool __fastcall online_title_is_this_title(DWORD title_id);

/* Stops watching all users of the task. */
void __fastcall online_presence_task_clear(long task_index);

#endif
