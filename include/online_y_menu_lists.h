/* The data behind the online Y menu's friends and recent players lists, and the request that selects the
   player the online screens act on. */

#ifndef ONLINE_Y_MENU_LISTS_H
#define ONLINE_Y_MENU_LISTS_H

#include "base_definitions.h"
#include <xtl.h>
#include <xonline.h>
#include "online_y_menu.h"

/* The start of a friend of the friends list (s_friend in friends_and_clan_lists.cpp). The list's empty
   item, which asks for a gamertag to send a friend request to, has the id 0. */
#pragma pack(push, 4)
struct s_friend_list_entry
{
	word salt;
	short unknown02;
	unsigned __int64 xuid;
};
#pragma pack(pop)
typedef char assert_friend_list_entry_xuid[(offsetof(s_friend_list_entry, xuid) == 4) ? 1 : -1];

/* One entry of the recent players list's data. */
struct s_recent_player_datum
{
	word salt;
	word unknown02;
	s_recent_player player;
};
typedef char assert_recent_player_datum_size[(sizeof(s_recent_player_datum) == 0x5c) ? 1 : -1];

/* A player's id (the XUID and its flags) and gamertag in ASCII, as a name request holds them. */
struct s_player_name_request
{
	dword id[3];
	char name[16];
	byte unknown1c[0x70 - 0x1c];
};
typedef char assert_player_name_request_size[(sizeof(s_player_name_request) == 0x70) ? 1 : -1];

/* What window_manager_set_target_player takes to select the player the online screens act on: a player
   (type 1) or a friend (type 2). friend_xuid is the start of friend_. */
#pragma pack(push, 4)
struct s_name_request
{
	long type;
	union
	{
		s_player_name_request player;
		XONLINE_FRIEND friend_;
		unsigned __int64 friend_xuid;
	};
	byte unknown74[4];
};
#pragma pack(pop)
typedef char assert_name_request_size[(sizeof(s_name_request) == 0x78) ? 1 : -1];
typedef char assert_name_request_friend[(offsetof(s_name_request, friend_) == 4) ? 1 : -1];

/* Flag 2 keeps the previous clan details and lookups. Flags 1 and 0 clear them. Flag 0 also starts
   a lookup for a non-guest player with a valid ID if a signed-in controller is available. */
void __stdcall window_manager_set_target_player(s_name_request *request, long flag);

/* Gets the game's flags of the friend with this id (see online_friend_state_get_flags), or 0 for anyone
   else. */
dword friend_get_flags(XUID const *xuid);

#endif
