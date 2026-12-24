// @flags /O1 /Ob1 /Gr
/* The lobby leaves the party and match together before hosting a new game.
   Both functions stay out of line to match the original's code. */

#include "base_definitions.h"
#include <xtl.h>

void network_session_manager_leave_session_a(bool close);
void network_session_manager_leave_session_b(bool close);
bool __stdcall network_session_manager_host_session(long mode, const XNKID *kid, const XNKEY *key);
bool network_session_manager_host_offline(void);
bool network_session_manager_host_online(void);
void session_lobby_leave_both(bool close);

/* The sign-in screen and squad browser pass true for system_link to select Xbox Live (mode 2),
   even when offline is set. With both flags clear, the browser hosts a system link game (mode 1). */
// @retail 0x199df9
bool session_lobby_host_new_game(bool offline, bool system_link)
{
	session_lobby_leave_both(true);
	if (offline && !system_link)
		return network_session_manager_host_offline();
	else if (system_link)
		return network_session_manager_host_session(2, NULL, NULL);
	else
		return network_session_manager_host_online();
}

/* A true close flag ends both sessions immediately. Otherwise each follows its normal exit process. */
// @retail 0x199e2e
void session_lobby_leave_both(bool close)
{
	network_session_manager_leave_session_a(close);
	network_session_manager_leave_session_b(close);
}
