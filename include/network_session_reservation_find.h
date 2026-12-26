/* The host looks up a player's reserved place when checking room in a session and when the player joins or
   leaves. */

#ifndef NETWORK_SESSION_RESERVATION_FIND_H
#define NETWORK_SESSION_RESERVATION_FIND_H

#include <xtl.h>
#include <xonline.h>

class c_network_game_session;
struct s_network_session_reservation;

/* Return true if this user ID has an active reservation. The optional output receives the first
   matching reservation. A miss leaves the output untouched. */
bool __fastcall network_session_find_reservation(
	c_network_game_session *session, const XUID *identity, s_network_session_reservation **reservation_out);

#endif
