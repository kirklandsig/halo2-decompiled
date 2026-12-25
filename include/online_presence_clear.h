#ifndef ONLINE_PRESENCE_CLEAR_H
#define ONLINE_PRESENCE_CLEAR_H
/* Helpers for walking over the users of the four controllers. */
#include "base_definitions.h"
#include <xtl.h>
#include <xonline.h>

/* a user's id, or null for no user */
static inline XUID *online_user_get_xuid(XONLINE_USER *user)
{
	XUID *xuid = 0;
	if (user)
		xuid = &user->xuid;
	return xuid;
}

/* the controller after this one, or NONE after the last */
static inline long controller_index_next(long index)
{
	long next = NONE;
	if (index >= 0 && index < XONLINE_MAX_LOGON_USERS - 1)
		next = index + 1;
	return next;
}

/* Publishes the presence "in a menu, without a session" for every signed-in user who is not a guest. */
void __fastcall online_presence_clear(XONLINE_USER *users);

#endif
