// @flags /O2 /Gr /arch:SSE
/* The host handles a peer's request to add a player to one of the four player slots of the peer's machine.
   A refusal echoes the slot and player identity so the peer can match it to the request. */

#include "base_definitions.h"
#include <xtl.h>
#include <xonline.h>
#include <string.h>
#include "network_session_records.h"
#include "session_channel_observer.h"
#include "network_message_types.h"
#include "network_session_messages.h"
#include "session_states.h"
#include "network_session_player_add.h"
#include "network_session_channel.h"
#include "network_session_host_and_peers.h"

// As the host, adds a player to the slot that a peer asks for on its own machine, or sends the peer a refusal.
// Returns true if the request was handled, even with a refusal. A different occupant loses the slot even if the host
// refuses the new player. connection_index is the connection of the packet link that brought the request.
// @retail 0x5efd0 standard
bool __stdcall network_session_handle_player_add(
	c_network_game_session *session, long connection_index, const void *message_data)
{
	bool result = false;

	if (session_state_is_live(session) && session->is_session_host())
	{
		long channel_index = network_observer_find_channel(session->observer, session->owner_index, connection_index);
		long member_index = network_session_find_member_by_channel(session, channel_index);
		if (member_index != NONE && member_index != session->local_member_index)
		{
			const s_network_message_player_add *message = (const s_network_message_player_add *)message_data;
			const dword *identity = message->identity;
			long player_index = network_session_add_local_player(
				session, member_index, message->slot, (const XUID *)identity);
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
				refuse.identity[_xuid_low] = identity[_xuid_low];
				refuse.identity[_xuid_high] = identity[_xuid_high];
				refuse.identity[_xuid_flags] = identity[_xuid_flags];
				s_network_session_member_state *member_state = &session->member_states[member_index];
				if (member_state->has_channel)
					network_observer_send_message(session->observer, session->owner_index,
						member_state->channel_index, false, _network_message_type_player_refuse, sizeof(refuse), &refuse);
			}
			result = true;
		}
	}
	return result;
}
