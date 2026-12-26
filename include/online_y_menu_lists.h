/* The Y menu reads account IDs from the shared friends list and keeps a copy of recent players
   for its own rows. */

#ifndef ONLINE_Y_MENU_LISTS_H
#define ONLINE_Y_MENU_LISTS_H

#include "base_definitions.h"
#include <xtl.h>
#include <xonline.h>
#include "online_y_menu.h"
#include "layout_checks.h"

/* Prefix of s_friend in friends_and_clan_lists.h. An account ID of zero marks the row
   that asks for a gamertag to send a friend request. */
#pragma pack(push, 4)
struct s_friend_list_entry
{
	word salt;
	short list_index; /* Position in the service results. */
	unsigned __int64 xuid; /* Only the account ID of the full XUID. */
};
#pragma pack(pop)
CHECK_OFFSET(s_friend_list_entry, xuid, 4);

/* The recent players list stores each cached player in a record pool slot. */
struct s_recent_player_datum
{
	word salt;
	word unknown02;
	s_recent_player player;
};
CHECK_SIZE(s_recent_player_datum, 0x5c);

/* Match the account ID without the guest number. Return the flags after conversion to an
   XONLINE_FRIEND and back, or zero if absent. A received clan invitation becomes a friend request. */
dword friend_get_flags(XUID const *xuid);

#endif
