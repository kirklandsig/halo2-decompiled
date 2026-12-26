// @flags /O2 /Gr
// A disband notice can end a join or signal the loss of the host.
// Only the matching session can check whether the sender is one of its peers.

#include "session_message_dispatch.h"
#include "network_session_host_and_peers.h"

class c_session_message_dispatcher
{
public:
	void handle_session_disband(const s_session_id *session_id, const s_network_address_and_port *sender);

	byte unknown00[0x14];
	s_network_session_list *session_manager;
};

// @retail 0x94310
void c_session_message_dispatcher::handle_session_disband(
	const s_session_id *session_id, const s_network_address_and_port *sender)
{
	c_network_game_session *session = network_session_manager_find_session(session_manager, session_id);
	if (session)
		network_session_handle_session_disband(session, sender);
}
