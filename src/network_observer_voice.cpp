// @flags /O2 /Ob1 /arch:SSE /Gr
// The observer collects voice chat for the next packet to a party or match member.

#include "base_definitions.h"
#include "network_session_records.h"
#include "network_voice.h"

bool network_session_manager_get_party(c_network_game_session **session);
bool network_session_manager_get_match(c_network_game_session **session);
bool voice_is_enabled(void);
long __stdcall voice_write_packet(long player, byte *output, long capacity);

// The active voice session determines which member the channel reaches. The result is the
// number of bytes written. The voice packet writer needs at least 15 bytes of space.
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
		case 1: found_session = network_session_manager_get_party(&session); break;
		case 2: found_session = network_session_manager_get_match(&session); break;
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
