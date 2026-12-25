/* The host looks up a player's reserved place when checking room in a session and when the player joins or
   leaves. */

#ifndef NETWORK_SESSION_RESERVATION_FIND_H
#define NETWORK_SESSION_RESERVATION_FIND_H

struct s_reservation_session;
struct s_reservation;

/* The first active match on all 12 identity bytes wins. A miss leaves the optional output untouched. */
bool __fastcall network_session_find_reservation(
	s_reservation_session *session, const void *identity, s_reservation **reservation_out);

#endif
