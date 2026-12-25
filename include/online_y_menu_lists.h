/* The data behind the online Y menu's friends and recent players lists, and the request that selects the
   player the online screens act on. */

#ifndef ONLINE_Y_MENU_LISTS_H
#define ONLINE_Y_MENU_LISTS_H

#include "base_definitions.h"
#include <xtl.h>
#include <xonline.h>
#include "online_y_menu.h"
#include "layout_checks.h"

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
CHECK_OFFSET(s_friend_list_entry, xuid, 4);

/* One entry of the recent players list's data. */
struct s_recent_player_datum
{
	word salt;
	word unknown02;
	s_recent_player player;
};
CHECK_SIZE(s_recent_player_datum, 0x5c);

/* Gets the game's flags of the friend with this id (see online_friend_state_get_flags), or 0 for anyone
   else. */
dword friend_get_flags(XUID const *xuid);

#endif
