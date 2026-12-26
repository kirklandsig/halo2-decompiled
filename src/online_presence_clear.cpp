// @flags /O2 /arch:SSE /Gr
/* Resets the presence that friends see when the users of this machine have just logged on. */
#include "transport_and_player_cache.h"
#include "online_presence_clear.h"
#include "online_tasks.h"
#include "online_presence.h"
#include "online_player_status_texts.h"

enum { k_longest_session_minutes = 0x7fff };

/* Publishes the presence "in a menu, without a session" for every signed-in user who is not a guest. */
// @retail 0x6c1d0
void online_presence_clear(XONLINE_USER *users)
{
	/* The original keeps this parameter on the stack; taking the address does that here. */
	XONLINE_USER *const *users_reference = &users;
	for (long i = 0; i != NONE; i = controller_index_next(i))
	{
		XONLINE_USER *user = &(*users_reference)[i];
		if (user->xuid.qwUserID != 0 && user->szGamertag[0] && SUCCEEDED(user->hr))
		{
			XUID *xuid = online_user_get_xuid(&(*users_reference)[i]);
			if (!XOnlineIsUserGuest(xuid->dwUserFlags))
			{
				s_online_presence presence;
				XNKID session_id = { 0 };
				s_online_presence_source source;

				source.state = _friend_presence_in_menus;
				source.state_minutes = 0;
				source.session_minutes = k_longest_session_minutes;
				source.lobby_privacy = 0;
				source.multiplayer_mode = 0;
				online_presence_build(&presence, &source);
				if (online_logon_connected())
					XOnlineNotificationSetState(i, 0, session_id, sizeof(presence), (BYTE *)&presence);
			}
		}
	}
}
