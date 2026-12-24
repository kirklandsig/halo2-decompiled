// @flags /O1 /Ob1 /Gr
/* SESSION_LOBBY_HOSTING.CPP: leaving both sessions, and hosting a new one. Retail
   calls both out of line from every caller (LTCG would otherwise inline
   session_lobby_host_new_game into callers that pass constants), so they sit in their own /Ob1
   file */

#include "base_definitions.h"
#include <xtl.h>

void network_session_manager_leave_session_a(bool close);
void network_session_manager_leave_session_b(bool close);
bool __stdcall network_session_manager_host_session(long mode, const XNKID *kid, const XNKEY *key);
bool network_session_manager_host_offline(void);
bool network_session_manager_host_online(void);
void session_lobby_leave_both(bool close);

/* leaves the sessions and hosts a new one */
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

/* leaves both sessions */
// @retail 0x199e2e
void session_lobby_leave_both(bool close)
{
	network_session_manager_leave_session_a(close);
	network_session_manager_leave_session_b(close);
}
