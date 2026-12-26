/* The host looks up a player's reserved place when checking room in a session and when the player joins or
   leaves. */

#ifndef NETWORK_SESSION_RESERVATION_FIND_H
#define NETWORK_SESSION_RESERVATION_FIND_H

#include <xtl.h>
#include <xonline.h>

class c_network_game_session;
struct s_network_session_reservation;

/* The first active reservation with this user ID wins. A miss leaves the optional output untouched. */
bool __fastcall network_session_find_reservation(
	c_network_game_session *session, const XUID *identity, s_network_session_reservation **reservation_out);

#endif
