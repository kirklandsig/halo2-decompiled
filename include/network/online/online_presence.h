/* What friends and clan members see about a player, from time in a game to lobby privacy.
   The friends list and the clan list share one online task that watches other players
   (online_presence_task_new). The menus cache each player's first clan (clan_name_cache_update). */

#ifndef ONLINE_PRESENCE_H
#define ONLINE_PRESENCE_H

#include <xtl.h>
#include <xonline.h>
#include "base_definitions.h"

enum
{
	k_online_presence_signature = 0xfcf1,           /* marks a record that this game wrote */

	/* In the low four bits of the state byte, zero means menus. The game bit takes precedence. */
	k_presence_in_game_flag = 1 << 0,
	k_presence_multiplayer_flag = 1 << 1,
	k_presence_unused_state_2_flag = 1 << 2,        /* the two flags together stand for _friend_presence_unused_4 */
	k_presence_unused_state_3_flag = 1 << 3,

	/* Lower codes measure time in the activity. Codes from here on measure time in the session. */
	k_presence_first_session_time = 127
};

/* Activity and session times use the same scale. Session codes add 127 to the activity code.
   The scale uses one-minute steps up to one hour, five-minute steps from one hour and
   ten-minute steps from three hours. ENCODE_MINUTES in online_logon.cpp turns minutes into codes. */
#define k_presence_five_minute_start 60  /* both a code and the minutes it stands for: up to here they are equal */

/* Codes. */
#define k_presence_ten_minute_start 84  /* for k_presence_ten_minute_threshold */
#define k_presence_time_saturated 126  /* for k_presence_maximum_minutes and more */

/* Numbers of minutes. */
#define k_presence_ten_minute_threshold 180
#define k_presence_maximum_minutes 600
#define k_presence_five_minute_step 5
#define k_presence_ten_minute_step 10

/* Widths of the fields in the four bytes sent to friends. */
enum
{
	k_presence_signature_bits = 16,
	k_presence_time_bits = 8,
	k_presence_state_bits = 8,
	k_presence_activity_bits = 4,
	k_presence_setting_bits = 2
};

/* The local player slot supplies these values. See online_player_status_texts.h for the choices. */
struct s_online_presence_source
{
	long state;             /* menus, campaign, multiplayer or one of the three unused states */
	long lobby_privacy;     /* zero without a party, otherwise the lobby privacy setting plus one */
	long multiplayer_mode;  /* zero outside multiplayer, otherwise no playlist or one with or without party limits */
	short state_minutes;    /* a positive time in this activity takes precedence */
	short session_minutes;  /* used only if positive and state_minutes is not */
};

/* The player slot saves this four-byte record for friends. The low four bits of the state byte hold
   the activity, followed by lobby privacy and multiplayer mode. */
union s_online_presence
{
	struct
	{
		dword signature : k_presence_signature_bits;
		dword time : k_presence_time_bits;
		dword state : k_presence_state_bits;
	};
	struct
	{
		dword unused : k_presence_signature_bits + k_presence_time_bits + k_presence_activity_bits;
		dword lobby_privacy : k_presence_setting_bits;
		dword multiplayer_mode : k_presence_setting_bits;
	};
	/* The friends list reads the time and activity one byte at a time. */
	struct
	{
		word signature;
		byte time;
		byte state;
	} encoded;
};

struct s_clan_name_cache;

/* Packs the player's activity, time, lobby privacy and multiplayer mode for friends to read.
   Time advances in steps of one minute, five from one hour and ten from three hours, up to ten hours.
   Friends see the upper end of each interval. With neither time positive they see one minute of activity. */
void online_presence_build(s_online_presence *presence, const s_online_presence_source *source);

/* Caches the first clan once results arrive, then tries the next queued user with a signed-in
   non-guest controller. A failed task or an empty list gives an empty name and a clan ID of zero. */
void __fastcall clan_name_cache_update(s_clan_name_cache *cache);

/* Looks up a user's first clan in the cache and gives its name and ID. Returns true for a cached answer, even one
   with no clan. A new lookup needs a non-null user_id.
   The name buffer holds k_clan_name_length wide characters. On a miss, clears name and leaves team_id untouched.
   Matches only the 64-bit user ID. With allow_stale, accepts any age and never queues a lookup.
   Otherwise queues new or expired entries when space permits. */
bool __stdcall clan_name_cache_find_team(
	s_clan_name_cache *cache, long allow_stale, const XUID *user_id, wchar_t *name, XUID *team_id);

/* Starts watching other players for this controller. Returns the task index or NONE on failure. */
long __fastcall online_presence_task_new(DWORD controller_index);

/* Adds a group of users for the task to watch. Use separate group IDs for friends and clan members.
   Add, submit and clear do nothing without a valid task and a connection. */
void __fastcall online_presence_add(long task_index, DWORD group_id, DWORD user_count, XUID *users);

/* Sends the request for all added groups to the online service. Submit both lists together. */
void __fastcall online_presence_submit(long task_index);

/* Reads the latest presence information for a group of users. Clears count entries first, even when
   disconnected or still waiting for results. On a successful read, replaces each dwUserState with
   the game's friend flags. Use the same group_id as in online_presence_add. */
void __fastcall online_presence_get_latest(
	long task_index, DWORD group_id, DWORD count, XONLINE_PRESENCE *presences);

/* Tells whether a title ID, the number of an Xbox game, stands for this game. */
bool __fastcall online_title_is_this_title(DWORD title_id);

/* Stops watching all groups on this task. */
void __fastcall online_presence_task_clear(long task_index);

#endif
