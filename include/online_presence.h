/* ONLINE_PRESENCE.H: the presence an account publishes (online_logon.cpp)
   and what it is built from */

#ifndef ONLINE_PRESENCE_H
#define ONLINE_PRESENCE_H

#include "base_definitions.h"

/* the presence an account publishes, packed into a dword */
struct s_online_presence_source
{
	long state;
	long lobby_privacy;
	long multiplayer_mode;
	short minutes_a;
	short minutes_b;
};

union s_online_presence
{
	struct
	{
		dword magic : 16;
		dword time : 8;
		dword state : 8;
	};
	struct
	{
		dword unused : 28;
		dword lobby_privacy : 2;
		dword multiplayer_mode : 2;
	};
};

void online_presence_build(s_online_presence *presence, const s_online_presence_source *source);

#endif
