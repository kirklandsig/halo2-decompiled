/* The friends list and the clan list that the online menus show for one controller's user.
   friends_lists_create sets them up. During menu updates, friends_lists_update refreshes them from
   background tasks while the user is signed in online. friends_list_reset closes the tasks and empties
   or frees the lists.
   The first functions below belong to the wait screen in online_task_screen.h, which polls a task and
   reports failures. */

#ifndef FRIENDS_AND_CLAN_LISTS_H
#define FRIENDS_AND_CLAN_LISTS_H

#include "base_definitions.h"
#include "layout_checks.h"
#include <xtl.h>
#include <xonline.h>

#include "local_clan_info.h"
#include "online_tasks.h"

enum { k_friend_name_length = 48 };

/* The cached clan of the lists' user. When valid is set, info holds that clan.
   The first results can set is_clan_list_ready while the task is still running and the list
   contains only invitation senders. */
struct s_local_clan_cache
{
	s_local_clan_info info;
	bool valid;
	bool is_clan_list_ready;
};

/* The friends list and the clan list of one user, with the tasks that fill them.
   The lists belong to the user of controller_index. Presence tells the menus who is online and
   what they are playing. clan_member_reference_data gives the clan list's display order,
   including invitations and the empty last row.
   The game searches player_clan_map (user to clan) and clan_display_names (clan to name)
   but never fills either table. */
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
	/* Network time in milliseconds when the last roster lookup began. It starts at zero without a clan. */
	long clan_members_time;
	/* friends_list_reset closes these three tasks, but nothing starts them. */
	long unused_task_indices[3];
	/* Each XUID holds an account ID and flags. Presence requests keep the first nonzero user ID
	   from each list until reset. The first user on the clan list can be an invitation sender.
	   List creation saves the latest named online player met, excluding guests and local players.
	   Nothing else uses these three IDs. */
	XUID first_friend_id;
	XUID first_clan_list_user_id;
	XUID recent_player_xuid;
	/* List creation records the window manager's time in milliseconds. Nothing reads it. */
	dword start_time;
	s_local_clan_cache local_clan;
};

/* One row of the clan list in display order. player_index is the index of the player's entry in
   clan_members_list. clan_members_sort sorts these references instead of moving the members in the list. */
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

/* An entry of the friends list. An entry of the clan list starts with the same fields and adds the rank
   (s_friend_player in friends_and_clan_lists.cpp).
   Both lists end with an empty entry whose ID is zero. The menu shows the gamertag (online name)
   and may add a rank. The empty row offers a menu action such as adding a friend.
   status_flags uses e_friend_flag_bit. Friends start with the flags that online_friend_state_get_flags
   derives from the service record. Clan entries start with invitation flags.
   Presence updates can hide status during a pending request or invitation.
   For a user on both lists, the two entries share the friend's flags plus the clan entry's flags that
   pass the mask k_clan_presence_flags in friends_and_clan_lists.cpp. */
struct s_friend
{
	byte salt[2];
	/* The entry's position when the list was built. Nothing reads it.
	   Friends use their service position. Clan indices start with invitation senders outside
	   the roster, then use roster positions offset by that count. Skipping the local user
	   can leave a gap. Sorting moves only the references. */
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
		bool gamertag_first_byte; /* Written only as false to empty the string. */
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
	union
	{
		s_friend_clan_id clan_id;
		XUID clan_xuid; /* Copies include the flags. Clan lookups compare the ID alone. */
	};
	word name[k_friend_name_length];
	byte state_data_size; /* Friends keep the reported byte count. Clan entries cap it at sizeof(state_data). */
	byte state_data[k_online_notification_state_size];
	byte padding_after_state_data[0xa4 - 0xa1];
};
CHECK_SIZE(s_friend, 0xa4);
CHECK_OFFSET(s_friend, gamertag_first_byte, offsetof(s_friend, gamertag));
CHECK_OFFSET(s_friend, padding_after_state_data, 0xa1);

class c_online_task_screen;

extern s_online_player_data_globals g_online_player_data;

/* Closes the task and clears its index. NONE does nothing.
   Saves one last online_task_continue result for the error dialog, even for a finished task,
   or E_FAIL if the task is gone. */
void __fastcall online_task_screen_dispose_task(c_online_task_screen *screen);

/* Closes the task and removes only the polling callback.
   The next update starts the closing animation unless it is underway. */
void __fastcall online_task_screen_finish(c_online_task_screen *screen);

/* Polls once and finishes the screen when the task stops running.
   Failed, missing or unstarted tasks get an error dialog. NONE skips it. */
void __stdcall online_task_screen_end_with_error(c_online_task_screen *screen);

/* Ends the wait after the user joins, creates, leaves or deletes a clan.
   Clears the clan records and cache even on failure.
   Cancels pending lookups, requests a new one for online nonguests and sends the session
   record for a session user. Failure also opens an error dialog. */
void __stdcall online_task_screen_end_clan_change(c_online_task_screen *screen);

/* Ends the wait for a clan edit and clears the cached clan record even if the task fails.
   The edit changes a rank, removes a member, cancels an invitation or declines or blocks one.
   A failure also opens an error dialog. */
void __stdcall online_task_screen_end_clan_edit(c_online_task_screen *screen);

/* Returns true if the friends list exists and its task has first results or finishes successfully. */
bool __fastcall friends_list_is_ready();

/* Tells whether the clan list is ready to use. True when is_clan_list_ready is set, and always true
   without a valid cached clan. The list can count as ready with only invitation senders on it.
   Clearing the clan cache or starting a new lookup leaves the flag as it is. */
bool __fastcall clan_members_list_is_ready();

/* Returns true and copies the cached clan record if it is valid.
   Otherwise it clears the output and returns false. */
bool __fastcall local_clan_get(s_local_clan_info *clan);

/* Returns true if the friends list contains the account ID.
   Both membership tests ignore guest numbers and return false for a zero ID or a missing list. */
bool __fastcall friends_list_contains(XUID const *xuid);

/* Returns true if the clan list contains the account ID, including invitation senders and recipients. */
bool __fastcall clan_members_list_contains(XUID const *xuid);

/* Returns true if the user is a leader and the clan list exists but shows no other leader
   of clan_xuid. Pass the list owner's controller and clan ID.
   The roster skips the owner and may still be incomplete. */
bool __fastcall clan_user_is_only_leader(long controller_index, XUID const *clan_xuid);

/* Writes the localized title, an empty string for ID zero or "?" on failure if it fits.
   Otherwise writes an empty string. name_length must be positive and counts wide characters. */
void __fastcall title_name_get(WCHAR *name, long name_length, DWORD title_id);

/* Closes tasks and forgets the user. If dispose is true, it frees all five pools.
   Otherwise it empties only the friends, clan members and sorted references.
   All three pools must exist in that case. */
void __fastcall friends_list_reset(bool dispose);

/* Writes the localized rank name or an empty string. The buffer must hold 256 words. */
void __fastcall clan_rank_get_name(long rank, word *buffer);

/* Fills an XONLINE_FRIEND record from a friends list or clan list entry.
   A received clan invitation counts as a received friend request in the result. */
void __fastcall friend_get_online_friend(s_friend const *player, XONLINE_FRIEND *result);

/* Reports membership by account ID, ignoring guest numbers. Missing users leave all outputs clear.
   Friends take precedence for title, session and optional friend_record. Clan flags contribute
   to flags only for nonfriends or open friend requests. in_session means a nonzero session ID. */
void __fastcall friends_lists_get_user(
	XUID const *xuid, bool *on_friends_list, bool *on_clan_members_list, dword *flags, DWORD *title_id,
	bool *in_session, XONLINE_FRIEND *friend_record);

/* Sets up the controller user's lists and starts the tasks that fill them. */
void __fastcall friends_lists_create(long controller_index);

/* Updates the two lists while the user of the controller is signed in online. */
void __fastcall friends_lists_update();

#endif
