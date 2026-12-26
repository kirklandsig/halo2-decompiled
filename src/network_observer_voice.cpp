// @flags /O2 /Ob1 /arch:SSE /Gr
// The observer collects voice chat for the next packet to a party or match member.

#include "base_definitions.h"
#include "network_session_records.h"
#include "network_voice.h"
#include "network_observer_voice.h"
#include "party_and_match_sessions.h"

// The active voice session determines which member the channel reaches. Writing consumes
// that member's queued entries and returns the byte count. Direct packets need at least
// 15 bytes of space and relay packets need 17.
// @retail 0x765c0
long __stdcall network_observer_channel_write_voice(long channel_index, long capacity, byte *output)
{
	long bytes_written = 0;
	c_network_game_session *session = NULL;
	if (voice_is_enabled())
	{
		bool found_session = false;
		switch (g_voice_globals.session_kind)
		{
		case _network_session_kind_party:
			found_session = network_session_manager_get_party(&session);
			break;
		case _network_session_kind_match:
			found_session = network_session_manager_get_match(&session);
			break;
		}
		if (found_session)
		{
			long member_index = session->find_member_by_channel(channel_index);
			if (member_index != NONE)
				bytes_written = voice_write_packet(member_index, output, capacity);
		}
	}
	return bytes_written;
}
