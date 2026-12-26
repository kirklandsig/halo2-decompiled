// @flags /O2 /Gr
/* The host looks up a player's reserved place when checking room in a session
   and when the player joins or leaves. */

#include "base_definitions.h"
#include <xtl.h>
#include <xonline.h>
#include <string.h>
#include "network_session_records.h"
#include "network_session_reservation_find.h"

// The first active reservation with this user ID wins. A miss leaves the optional output untouched.
// @retail 0x62f40
bool network_session_find_reservation(c_network_game_session *session, const XUID *identity, s_network_session_reservation **reservation_out)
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
