/* Defines the Y menu's record for a recent player and the lookup that gets a player's
   flags from the shared friends list by account ID. */

#ifndef ONLINE_Y_MENU_LISTS_H
#define ONLINE_Y_MENU_LISTS_H

#include "base_definitions.h"
#include <xtl.h>
#include <xonline.h>
#include "online_y_menu.h"
#include "layout_checks.h"

/* The recent players list stores each cached player in a record pool slot. */
struct s_recent_player_datum
{
	word salt;
	word unknown02;
	s_recent_player player;
};
CHECK_SIZE(s_recent_player_datum, 0x5c);

/* Return the player's friend flags (e_friend_flag_bit in online_player_status_texts.h), or zero
   if the player is absent from the friends list.
   Match the account ID without the guest number. The flags come from a conversion to an
   XONLINE_FRIEND and back. A received clan invitation becomes a friend request. */
dword friend_get_flags(XUID const *xuid);

#endif
