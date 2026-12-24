/* The presence of a user: the four bytes that the user's friends receive and that tell what the user is
   doing. online_presence_build packs them and online_friend_get_presence_status reads them back. */

#ifndef ONLINE_PRESENCE_H
#define ONLINE_PRESENCE_H

#include "base_definitions.h"

struct s_online_presence_source
{
	long state;  /* 1 in a menu, 5 in a campaign, 6 in a multiplayer game */
	long lobby_privacy;  /* 0 without a session, else the choice of session_lobby_get_privacy plus one */
	long multiplayer_mode;
	short minutes_a;  /* the minutes spent in this state */
	short minutes_b;  /* Session minutes apply only if minutes_b > 0 and minutes_a <= 0. */
};

/* The signature is 0xfcf1. The time byte uses larger steps for longer durations. Session minutes add
   127 to the encoded time. The low four bits of the last byte encode the activity, and the high four
   hold lobby privacy and multiplayer mode. */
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
