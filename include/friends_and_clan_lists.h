/* FRIENDS_AND_CLAN_LISTS.H: the player data of the online menus
   (src/friends_and_clan_lists.cpp): the
   friends list, the team (clan) members, and the tasks that fill them. All of
   it is one global structure (g_online_player_data, 0x700 bytes), so taking the address
   of the friend request makes every field reload after a call. */

#ifndef FRIENDS_AND_CLAN_LISTS_H
#define FRIENDS_AND_CLAN_LISTS_H

#include "base_definitions.h"
#include <xtl.h>
#include <xonline.h>

struct s_record_pool;

/* the last friend request (0x6a2 bytes, the player slot's identity) */
struct s_friend_request_data
{
	byte data[0x6a2];
};

struct s_friend_request_globals
{
	s_friend_request_data request;
	bool valid;
	bool is_clan_list_ready;
};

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
	long clan_members_time;
	long task_index_e0;
	long task_index_e4;
	long task_index_e8;
	XUID xuid_ec;
	XUID xuid_f8;
	XUID recent_player_xuid;
	dword start_time;
	s_friend_request_globals friend_request;
};

extern s_online_player_data_globals g_online_player_data;

#endif
