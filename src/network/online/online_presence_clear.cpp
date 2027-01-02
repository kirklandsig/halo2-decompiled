// @flags /O2 /arch:SSE /Gr
/* Resets each signed-in non-guest user's online presence to "in a menu, without a session".
   online_logon_finish calls this both after a new logon and after a change of users. */

#include "online_presence_clear.h"
#include "online_tasks.h"
#include "online_presence.h"
#include "online_player_status_texts.h"

enum
{
	k_longest_session_minutes = 0x7fff
};

/* While connected, sends no state flags and an empty session ID for each signed-in non-guest.
   The accompanying record puts the user in the menus. */
// @retail 0x6c1d0
void online_presence_clear(XONLINE_USER *users)
{
	/* The original keeps this parameter on the stack because its address is taken. */
	XONLINE_USER *const *users_reference = &users;
	for (long controller_index = 0; controller_index != NONE; controller_index = controller_index_next(controller_index))
	{
		XONLINE_USER *user = &(*users_reference)[controller_index];
		if (user->xuid.qwUserID != 0 && user->szGamertag[0] && SUCCEEDED(user->hr))
		{
			XUID *xuid = online_user_get_xuid(&(*users_reference)[controller_index]);
			if (!XOnlineIsUserGuest(xuid->dwUserFlags))
			{
				s_online_presence presence;
				XNKID session_id = { 0 };
				s_online_presence_source source;

				source.state = _friend_presence_in_menus;
				source.state_minutes = 0;
				// Time code 253 means 600 session minutes, but the reader requires the online flag.
				source.session_minutes = k_longest_session_minutes;
				source.lobby_privacy = _friend_lobby_none;
				source.multiplayer_mode = _friend_not_in_multiplayer;
				online_presence_build(&presence, &source);
				// The 0 stands for no state flags (XONLINE_FRIENDSTATE_FLAG_...): the user is not marked as online,
				// playing, joinable or able to talk. player_slot_update_friends_status sends the flags that apply.
				if (online_logon_connected())
					XOnlineNotificationSetState(controller_index, 0, session_id, sizeof(presence), (BYTE *)&presence);
			}
		}
	}
}
