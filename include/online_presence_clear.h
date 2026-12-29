/* Resets the online status of signed-in players who are not guests when sign-in changes.
   While connected, the console tells friends that these players are in the menus without a session.
   The header also has two helpers for other files that go through the users or the controllers:
   online_user_get_xuid and controller_index_next. */

#ifndef ONLINE_PRESENCE_CLEAR_H
#define ONLINE_PRESENCE_CLEAR_H

#include "base_definitions.h"
#include <xtl.h>
#include <xonline.h>

/* Returns a pointer to the user's ID in the supplied record, or null for no user. */
static inline XUID *online_user_get_xuid(XONLINE_USER *user)
{
	XUID *xuid = 0;
	if (user)
		xuid = &user->xuid;
	return xuid;
}

/* Returns the next controller, or NONE after the last or for an invalid index. */
static inline long controller_index_next(long index)
{
	long next = NONE;
	if (index >= 0 && index < XONLINE_MAX_LOGON_USERS - 1)
		next = index + 1;
	return next;
}

/* Hides the signed-in players from their friends, who see them as offline until the game reports a state of its own.
   Reads one user per controller. Skips guests, empty slots and failed sign-ins. Sends only while connected.
   The record that goes along says that the player is in the menus without a session.
   The empty session ID goes with a time code that friends read as 600 session minutes. */
void __fastcall online_presence_clear(XONLINE_USER *users);

#endif
