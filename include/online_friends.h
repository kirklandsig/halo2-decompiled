/* A friend of an online account as the game keeps it, and the function that makes one from the friend that
   the online service gives. */

#ifndef ONLINE_FRIENDS_H
#define ONLINE_FRIENDS_H

#include "base_definitions.h"
#include <xtl.h>
#include <xonline.h>

/* flags are the friend flags explained at online_friend_state_get_flags. online_friend_copy does not fill
   unknown1d. */
#pragma pack(push, 1)
struct s_online_friend
{
	XUID xuid;
	dword flags;
	XNKID session_id;
	DWORD title_id;
	bool unknown1c;
	byte unknown1d[0x40 - 0x1d];
};
#pragma pack(pop)

void online_friend_copy(const XONLINE_FRIEND *friend_, s_online_friend *result);

#endif
