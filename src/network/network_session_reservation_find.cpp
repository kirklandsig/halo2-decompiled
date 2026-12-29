// @flags /O2 /Gr
/* Finds the place that the host of a network session has reserved for a player. The host looks it up when checking
   room in the session and when the player joins or leaves. */

#include "base_definitions.h"
#include <string.h>
#include "network_session_records.h"
#include "network_session_reservation_find.h"

// Finds the active reservation for this user ID (XUID) and returns true if there is one. The first match wins.
// reservation_out receives it and may be NULL. A miss leaves the output untouched.
// @retail 0x62f40
bool network_session_find_reservation(
	c_network_game_session *session, const XUID *identity, s_network_session_reservation **reservation_out)
{
	s_network_session_reservation *reservation = session->reservations;
	s_network_session_reservation *end = reservation + MAXIMUM_PLAYERS_PER_SESSION;
	bool result = false;
	for (; reservation < end; reservation++)
	{
		if (reservation->active && !memcmp(identity, reservation->identity, sizeof(*identity)))
		{
			result = true;
			if (reservation_out)
			{
				*reservation_out = reservation;
			}
			break;
		}
	}
	return result;
}
