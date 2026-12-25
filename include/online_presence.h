/* The presence of a user: the four bytes that the user's friends receive and that tell what the user is
   doing. online_presence_build packs them and online_friend_get_presence_status reads them back. */

#ifndef ONLINE_PRESENCE_H
#define ONLINE_PRESENCE_H

#include <xtl.h>
#include <xonline.h>
#include "base_definitions.h"

struct s_online_presence_source
{
	long state;  /* 1 in a menu, 5 in a campaign, 6 in a multiplayer game */
	long lobby_privacy;  /* 0 without a session, else the choice of session_lobby_get_privacy plus one */
	long multiplayer_mode;
	short minutes_a;  /* the minutes spent in this state */
	short minutes_b;  /* Session minutes apply only if minutes_b > 0 and minutes_a <= 0. */
};

/* The signature is 0xfcf1. The time byte uses larger steps for longer durations. Session minutes add
   127 to the encoded time. The low four bits of the last byte encode the activity, and the high four
   hold lobby privacy and multiplayer mode. */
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
};

void online_presence_build(s_online_presence *presence, const s_online_presence_source *source);

struct s_presence_name_cache;

/* Reads the first clan as soon as the task is running or has succeeded, then tries the next queued user. A
   failed task or an empty list leaves a cached answer with an empty name and a clan id of zero. */
void __fastcall presence_name_cache_update(s_presence_name_cache *cache);

/* Returns true for a cached answer, even one with no clan. */
bool __stdcall presence_name_cache_find_team(
	void *cache, long allow_stale, unsigned __int64 *user_id, void *name, unsigned __int64 *team_id);

/* Starts the task (type 33) that watches the presence of other users for a controller, or returns NONE. */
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
