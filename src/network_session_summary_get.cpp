// @flags /O2 /Ob1 /Gr
/* NETWORK_SESSION_SUMMARY_GET.CPP: a session getter that matchmaking_update_gathering calls. It is in a file of
   its own for /Ob1: at that call the compiler's inlining cost is 64, retail's limit, and tools/build.py's limit
   of 71 would expand it. */

#include "base_definitions.h"
#include "network_session_records.h"

// @retail 0x5b080
byte *c_network_game_session::get_data_4a00()
{
	byte *result = 0;

	if (state > 2 && state <= 8)
	{
		if (has_roster_summary)
		{
			result = roster_summary;
		}
	}

	return result;
}
