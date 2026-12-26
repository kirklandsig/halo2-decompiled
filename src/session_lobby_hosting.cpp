// @flags /O1 /Ob1 /Gr
/* The lobby leaves the party and match together before hosting a new game.
   Both functions stay out of line to match the original's code. */

#include "base_definitions.h"
#include <xtl.h>
#include "session_lobby_hosting.h"
#include "party_and_match_sessions.h"
#include "network_session_records.h"

/* Hosts an online game if is_online is set, whatever offline says, an offline one if only offline is set, and
   otherwise one on the system link. */
// @retail 0x199df9
bool session_lobby_host_new_game(bool offline, bool is_online)
{
	session_lobby_leave_both(true);
	if (offline && !is_online)
		return network_session_manager_host_offline();
	else if (is_online)
		return network_session_manager_host_session(_network_session_type_online, NULL, NULL);
	else
		return network_session_manager_host_system_link();
}

/* A true close flag ends both sessions immediately. Otherwise each follows its normal exit process. */
// @retail 0x199e2e
void session_lobby_leave_both(bool close)
{
	network_session_manager_leave_party(close);
	network_session_manager_leave_match(close);
}
