// @flags /O2 /Ob1 /arch:SSE /Gr
#include "base_definitions.h"
#include "network_session_records.h"
#include "network_voice.h"

bool network_session_manager_get_party(c_network_game_session **arg_0);
bool network_session_manager_get_match(c_network_game_session **arg_0);
bool voice_is_enabled(void);
long __stdcall voice_write_packet(long arg_0, byte *arg_1, long arg_2);

// Writes the voice waiting for a channel's member into a buffer and returns its size.
// @retail 0x765c0
long __stdcall network_observer_channel_write_voice(long arg_0, long arg_1, byte *arg_2)
{
	long local_0 = 0;
	c_network_game_session *local_1 = NULL;
	if (voice_is_enabled())
	{
		bool local_2 = false;
		switch (g_voice_globals.session_kind)
		{
		case 1: local_2 = network_session_manager_get_party(&local_1); break;
		case 2: local_2 = network_session_manager_get_match(&local_1); break;
		}
		if (local_2)
		{
			long local_3 = local_1->find_member_by_channel(arg_0);
			if (local_3 != NONE)
				local_0 = voice_write_packet(local_3, arg_2, arg_1);
		}
	}
	return local_0;
}
