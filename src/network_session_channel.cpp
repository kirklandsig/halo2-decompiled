// @flags /O2 /Ob1 /Gr
/* The session identifies the sender of a message by its observer channel.
   The lookup returns the first matching initialized member index, or NONE if no channel matches. */

#include "base_definitions.h"
#include "network_session_records.h"
#include "network_session_channel.h"

// @retail 0x5f670
long network_session_find_member_by_channel(c_network_game_session *session, long channel_index)
{
	long result = NONE;

	if (channel_index != NONE)
	{
		for (long i = 0; i < MAXIMUM_PLAYERS_PER_SESSION; i++)
		{
			if (session->member_states[i].is_initialized && session->member_states[i].channel_index == channel_index)
			{
				result = i;
				break;
			}
		}
	}
	return result;
}
