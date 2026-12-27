/* The online menus keep friends, clan members and invitations for one controller.
   Background tasks refresh the lists. The wait screen polls a task and reports failures. */

#ifndef FRIENDS_AND_CLAN_LISTS_H
#define FRIENDS_AND_CLAN_LISTS_H

#include "base_definitions.h"
#include <xtl.h>
#include <xonline.h>

#include "local_clan_info.h"
#include "online_tasks.h"

enum { k_friend_name_length = 48 };

/* When valid is set, info holds the user's clan. The first results can set is_clan_list_ready
   while the task is still running and the list contains only invitation senders. */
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
	long controller_index; /* NONE after friends_list_reset */
	s_record_pool *friends_list;
	s_record_pool *clan_members_list;
	s_record_pool *clan_member_reference_data;
	s_record_pool *player_clan_map;
	s_record_pool *clan_display_names;
	/* Each task index is NONE when the task is absent. */
	long presence_task_index;
	long friends_task_index;
	long clan_members_task_index;
	/* Network time in milliseconds when the last clan member lookup started. Zero initially without a clan. */
	long clan_members_time;
	/* friends_list_reset closes these three tasks, but nothing starts them. */
	long unused_task_indices[3];
	/* Presence updates keep the first nonzero ID from each list. The clan list can include senders
	   of invitations. Each XUID is an online user ID. The recent player is the newest eligible online user
	   with a name, excluding guests. Only friends_and_clan_lists.cpp uses these IDs. */
	XUID first_friend_id;
	XUID first_clan_list_user_id;
	XUID recent_player_xuid;
	/* List creation records the window manager's time in milliseconds. */
	dword start_time;
	s_local_clan_cache local_clan;
};

/* The clan menu sorts these references instead of moving the members in the list. */
struct s_friend_player_reference
{
	/* The first two bytes hold the salt that the pool uses to check whether the slot has been reused.
	   Sorting keeps the salt with the slot even when the slot refers to a different player. */
	byte slot_header[4];
	long player_index;
};

/* The lists store a clan XUID as three 32-bit words. All zero means no known clan. */
struct s_friend_clan_id
{
	dword user_id_low;
	dword user_id_high;
	dword user_flags;
};

/* Both lists end with an empty entry whose ID is zero. The menu shows the gamertag and may add a clan
   name or rank. status_flags uses the bits of e_friend_flag_bit. Friends start with the flags from
   online_friend_state_get_flags. Clan entries start with the invitation flags from the roster or inbox.
   Presence updates add flags to both lists. */
struct s_friend
{
	byte salt[2];
	/* Friends use their position in the service results. Invitation senders use the order in which
	   the list adds them. Roster entries use their roster position plus the number of senders added.
	   Skipping the local user can leave a gap. Sorting moves the references and leaves this index alone. */
	short list_index;
	union
	{
		XUID xuid;
		struct
		{
			dword user_id_low;
			dword user_id_high;
			dword user_flags;
		};
	};
	union
	{
		char gamertag[XONLINE_GAMERTAG_SIZE];
		bool has_gamertag; /* Clearing this byte empties the gamertag. */
	};
	union
	{
		dword status_flags;
		struct
		{
			byte status_flags_low_byte;
			byte : 2;
			byte has_incoming_clan_invite : 1;
			byte has_outgoing_clan_invite : 1;
			byte : 4;
		};
	};
	XNKID session_id;
	DWORD title_id;
	s_friend_clan_id clan_id;
	word name[k_friend_name_length];
	byte state_data_size; /* Friends keep the reported byte count. Clan entries cap it at sizeof(state_data). */
	byte state_data[k_online_notification_state_size];
	byte unknowna1[0xa4 - 0xa1];
};

class c_online_task_screen;

extern s_online_player_data_globals g_online_player_data;

/* Closes the screen's task. Before that it calls online_task_continue once more, even if the task has
   ended, and keeps that result for the error dialog, or E_FAIL if the task no longer exists. */
void __fastcall online_task_screen_dispose_task(c_online_task_screen *screen);

/* Closes the task and removes the callback. The next update starts the closing animation
   unless the screen is already closing. */
void __fastcall online_task_screen_finish(c_online_task_screen *screen);

/* Waits while the task runs, then finishes the screen and shows a dialog on failure. */
void __stdcall online_task_screen_end_with_error(c_online_task_screen *screen);

/* Ends the wait for a clan change and refreshes the controller's clan.
   Once the task ends, it refreshes the clan, clears the cache and sends the session record
   even if the task fails. */
void __stdcall online_task_screen_end_clan_change(c_online_task_screen *screen);

/* Ends the wait for a clan edit and clears the cached clan record even if the task fails.
   The edit changes a rank, removes a member, cancels an invitation or declines or blocks one.
   A failure also opens an error dialog. */
void __stdcall online_task_screen_end_clan_edit(c_online_task_screen *screen);

/* Returns true when the friends task has results, even if it is still running. */
bool __fastcall friends_list_is_ready();

/* Returns true if the clan list is ready or there is no cached clan record.
   The first results can make the list ready with only invitation senders on it. */
bool __fastcall clan_members_list_is_ready();

/* Returns true and copies the cached clan record if it is valid.
   Otherwise it clears the output and returns false. */
bool __fastcall local_clan_get(s_local_clan_info *clan);

/* Tells whether a user is on the friends list. Both membership tests give false for a zero user ID
   or a missing list. */
bool __fastcall friends_list_contains(XUID const *xuid);

/* Tells whether a user is on the clan members list, which holds the senders of clan invitations too. */
bool __fastcall clan_members_list_contains(XUID const *xuid);

/* Returns true if the controller's user has leader rank and the clan list exists and shows no other
   leader of clan_xuid. The list leaves out the user. It can still be incomplete when this test runs. */
bool __fastcall clan_user_is_only_leader(long controller_index, XUID const *clan_xuid);

/* Writes the localized title, an empty string for a zero ID or "?" on failure.
   name_length is the capacity in wide characters. */
void __fastcall title_name_get(WCHAR *name, long name_length, DWORD title_id);

/* Closes tasks and forgets the user. If dispose is true, it frees all five pools.
   Otherwise it empties only the friends, clan members and sorted references.
   All three pools must exist in that case. */
void __fastcall friends_list_reset(bool dispose);

/* Gets the name of an e_clan_rank. */
void __fastcall clan_rank_get_name(long rank, word *buffer);

/* Fills an XONLINE_FRIEND record from a friends list or clan list entry.
   A received clan invitation counts as a received friend request in the result. */
void __fastcall friend_get_online_friend(s_friend const *player, XONLINE_FRIEND *result);

/* Reports membership in both lists. A friend supplies the title, session and optional service
   record in preference to a clan entry. Adds clan flags unless the friendship has no open request.
   in_session means the listed session ID is nonzero. Missing users leave all outputs clear. */
void __fastcall friends_lists_get_user(
	XUID const *xuid, bool *on_friends_list, bool *on_clan_members_list, dword *flags, DWORD *title_id,
	bool *in_session, XONLINE_FRIEND *friend_record);

/* Makes the lists for the user of a controller and starts the tasks that fill them. */
void __fastcall friends_lists_create(long controller_index);

/* Updates the two lists while the user of the controller is signed in online. */
void __fastcall friends_lists_update();

#endif
