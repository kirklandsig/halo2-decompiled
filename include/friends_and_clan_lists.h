/* The player data behind the online menus (src/friends_and_clan_lists.cpp): the friends list, the clan
   members list and the tasks that fill them. All of it is one structure to match the original's code. */

#ifndef FRIENDS_AND_CLAN_LISTS_H
#define FRIENDS_AND_CLAN_LISTS_H

#include "base_definitions.h"
#include <xtl.h>
#include <xonline.h>

struct s_record_pool;

/* The clan of the user, as player_slot_get_identity copies it from the user's slot. It starts with the clan's
   id. In spite of the name it has nothing to do with friend requests. */
struct s_friend_request_data
{
	byte data[0x6a2];
};

/* When valid is set, request holds the user's clan. is_clan_list_ready marks a completed listing. */
struct s_friend_request_globals
{
	s_friend_request_data request;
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
	/* This records the network time of the last clan list request. It starts at zero without a clan. */
	long clan_members_time;
	/* friends_list_reset closes these three tasks, but nothing starts them. */
	long task_index_e0;
	long task_index_e4;
	long task_index_e8;
	/* Presence updates keep the first nonzero ID from each list. The clan list can include senders
	   of invitations. The recent player is the newest eligible online user with a name, excluding
	   guests. Only friends_and_clan_lists.cpp uses these IDs. */
	XUID xuid_ec;
	XUID xuid_f8;
	XUID recent_player_xuid;
	/* List creation records the window manager's time in milliseconds. */
	dword start_time;
	s_friend_request_globals friend_request;
};

extern s_online_player_data_globals g_online_player_data;

#endif
