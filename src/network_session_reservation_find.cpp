// @flags /O2 /Gr
/* The host looks up a player's reserved place when checking room in a session
   and when the player joins or leaves. */

#include "base_definitions.h"
#include <string.h>
#include "network_session_reservation_find.h"

#define MAXIMUM_RESERVATIONS 16

struct s_reservation
{
	byte active;
	byte unknown01[9];
	byte identity[12];
	byte unknown16[0x24 - 0x16];
};

struct s_reservation_session
{
	byte unknown00[0x7668];
	s_reservation reservations[MAXIMUM_RESERVATIONS];
};

// The first active match on all 12 identity bytes wins. A miss leaves the optional output untouched.
// @retail 0x62f40
bool network_session_find_reservation(s_reservation_session *session, const void *identity, s_reservation **reservation_out)
{
	s_reservation *reservation = session->reservations;
	s_reservation *end = reservation + MAXIMUM_RESERVATIONS;
	bool result = false;
	for (; reservation < end; reservation++)
	{
		if (reservation->active && !memcmp(identity, reservation->identity, 12))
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
