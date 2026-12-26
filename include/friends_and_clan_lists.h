/* The player data behind the online menus (src/friends_and_clan_lists.cpp): the friends list, the clan
   members list and the tasks that fill them. All of it is one structure to match the original's code. */

#ifndef FRIENDS_AND_CLAN_LISTS_H
#define FRIENDS_AND_CLAN_LISTS_H

#include "base_definitions.h"
#include <xtl.h>
#include <xonline.h>

#include "local_clan_info.h"

struct s_record_pool;

/* When valid is set, info holds the user's clan. is_clan_list_ready marks a completed listing. */
struct s_local_clan_cache
{
	s_local_clan_info info;
	bool valid;
	bool is_clan_list_ready;
};

/* The lists belong to the user of controller_index. clan_member_reference_data holds the sorted order of the
   clan members. player_clan_map (user to clan) and clan_display_names (clan to name) are made and searched,
   but nothing puts entries into them. */
struct s_online_player_data_globals
{
	long controller_index;
	s_record_pool *friends_list;
	s_record_pool *clan_members_list;
	s_record_pool *clan_member_reference_data;
	s_record_pool *player_clan_map;
	s_record_pool *clan_display_names;
	long presence_task_index;
	long friends_task_index;
	long clan_members_task_index;
	/* This records the network time of the last clan list info. It starts at zero without a clan. */
	long clan_members_time;
	/* friends_list_reset closes these three tasks, but nothing starts them. */
	long task_index_e0;
	long task_index_e4;
	long task_index_e8;
	/* Presence updates keep the first nonzero ID from each list. The clan list can include senders
	   of invitations. The recent player is the newest eligible online user with a name, excluding
	   guests. Only friends_and_clan_lists.cpp uses these IDs. */
	XUID first_friend_id;
	XUID first_clan_list_user_id;
	XUID recent_player_xuid;
	/* List creation records the window manager's time in milliseconds. */
	dword start_time;
	s_local_clan_cache local_clan;
};

extern s_online_player_data_globals g_online_player_data;

/* An element of clan_member_reference_data: the datum index of an entry of the clan list, so that the menu can sort
   the references. */
struct s_friend_player_reference
{
	byte unknown0[4];
	long player_index;
};

/* the XUID of a player's clan, all zero if the clan is not known */
struct s_friend_clan_id
{
	dword unknown0;
	dword unknown4;
	dword unknown8;
};

/* Both lists end with an empty entry whose ID is zero. The menu shows the gamertag and may add a clan
   name or rank. status_flags combines the flags from online_friend_state_get_flags and online presence
   (e_friend_flag_bit). */
struct s_friend
{
	byte unknown00[2];
	short list_index;
	union
	{
		XUID xuid;
		struct
		{
			dword user_id_low;
			dword user_id_high;
			dword unknown0c;
		};
	};
	union
	{
		char gamertag[XONLINE_GAMERTAG_SIZE];
		bool has_gamertag;
	};
	union
	{
		dword status_flags;
		struct
		{
			byte online_status;
			byte : 2;
			byte has_incoming_clan_invite : 1;
			byte has_outgoing_clan_invite : 1;
			byte : 4;
		};
	};
	XNKID session_id;
	DWORD title_id;
	s_friend_clan_id clan_id;
	word name[48];
	byte state_data_size;
	byte state_data[4];
	byte unknowna1[0xa4 - 0xa1];
};

class c_online_task_screen;

/* Closes the screen's task and keeps the result it ended with for the error dialog. */
void __fastcall online_task_screen_dispose_task(c_online_task_screen *screen);

/* Closes the task and takes the callback off, which makes the screen close at its next update. */
void __fastcall online_task_screen_finish(c_online_task_screen *screen);

void __stdcall online_task_screen_end_with_error(c_online_task_screen *screen);

/* Closes the wait screen after joining, making or leaving a clan, and forgets the user's old clan details. */
void __stdcall online_task_screen_end_clan_change(c_online_task_screen *screen);

/* Clears the cached clan record after a rank change, a member removal or a declined or blocked invitation.
   The cache is cleared even if the task fails. */
void __stdcall online_task_screen_end_clan_edit(c_online_task_screen *screen);

/* Returns true when the friends task has results, even if it is still running. */
bool __fastcall friends_list_is_ready();

/* The list counts as ready whenever there is no cached clan record. */
bool __fastcall clan_members_list_is_ready();

/* Copies the cached clan record if valid. Otherwise it clears the output and returns false. */
bool __fastcall local_clan_get(s_local_clan_info *request);

bool __fastcall friends_list_contains(XUID const *xuid);

/* This lookup includes clan invitation senders as well as members. */
bool __fastcall clan_members_list_contains(XUID const *xuid);

/* Tells whether the user leads the clan and no other listed member of it has the leader's rank. xuid is
   the id of the clan. */
bool __fastcall clan_user_is_only_leader(long index, XUID const *xuid);

void __fastcall title_name_get(WCHAR *name, long name_length, DWORD title_id);

/* Closes all tasks of the lists and forgets the user. dispose frees the lists; without it the friends and
   the clan members are only emptied. */
void __fastcall friends_list_reset(bool dispose);

/* Gets the name of an e_clan_rank. */
void __fastcall clan_rank_get_name(long rank, word *buffer);

/* Turns an entry of the friends or the clan members list back into a friend of the online service. */
void __fastcall friend_get_online_friend(s_friend const *player, XONLINE_FRIEND *result);

/* Collects what the two lists know of a user. on_clan_members_list tells that the user is on the clan members list,
   whose flags are added unless the user is a friend already, without an open friend request.
   in_session tells that the user is in a game session. friend_record may be NULL. */
void __fastcall friends_lists_get_user(
	XUID const *xuid, bool *on_friends_list, bool *on_clan_members_list, dword *flags, DWORD *title_id,
	bool *in_session, XONLINE_FRIEND *friend_record);

/* Makes the lists for the user of a controller and starts the tasks that fill them. */
void __fastcall friends_lists_create(long controller_index);

/* Updates the two lists while the user of the controller is signed in online. */
void __fastcall friends_lists_update();

#endif
