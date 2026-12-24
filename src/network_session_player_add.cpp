// @flags /O2 /Gr /arch:SSE
/* The host handles a peer's request to add a player to one of its four local slots.
   A refusal echoes the slot and player identity so the peer can match it to the request. */

#include "base_definitions.h"
#include <xtl.h>
#include <xonline.h>
#include <string.h>
#include "globals.h"
#include "network_session_records.h"
#include "session_channel_observer.h"
#include "network_message_types.h"
#include "session_states.h"
#include "network_configuration_records.h"

struct s_network_message_player_add
{
	s_session_id session_id;
	long slot;
	dword identity[3];
	long controller_index;
	byte properties[0x90];
	long voice_flags;
};

struct s_network_message_player_refuse
{
	s_session_id session_id;
	long slot;
	dword identity[3];
};

long network_session_find_member_by_channel(c_network_game_session *session, long channel_index);
long network_session_add_local_player(c_network_game_session *session, long member_index, long slot, const dword *identity);

// A true result means the host handled the request, even if it refused the player.
// The only caller, handle_player_add, passes all three arguments on the stack to match the original's code.
// @retail 0x5efd0 standard
bool __stdcall network_session_handle_player_add(c_network_game_session *session, long remote_index, const void *data)
{
	bool result = false;

	if (session_state_is_live(session) && session->is_session_host())
	{
		long channel_index = network_observer_find_channel(session->observer, session->owner_index, remote_index);
		long member_index = network_session_find_member_by_channel(session, channel_index);
		if (member_index != NONE && member_index != session->current_member)
		{
			const s_network_message_player_add *message = (const s_network_message_player_add *)data;
			const dword *identity = message->identity;
			long player_index = network_session_add_local_player(session, member_index, message->slot, identity);
			if (player_index != NONE)
			{
				s_network_session_player *player = &session->players[player_index];
				player->controller_index = message->controller_index;
				memcpy(player->requested_properties, message->properties, sizeof(player->requested_properties));
				player->voice_flags = message->voice_flags;
			}
			else
			{
			s_network_message_player_refuse refuse;
			memset(&refuse, 0, sizeof(refuse));
			refuse.session_id = *(s_session_id *)&session->session_id_low;
			refuse.slot = message->slot;
			refuse.identity[0] = identity[0];
			refuse.identity[1] = identity[1];
			refuse.identity[2] = identity[2];
			s_network_session_member_state *state = &session->member_states[member_index];
			if (state->has_channel)
				network_observer_send_message(session->observer, session->owner_index, state->channel_index, false, _network_message_type_player_refuse, sizeof(refuse), &refuse);
			}
			result = true;
		}
	}
	return result;
}
