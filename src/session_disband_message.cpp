// @flags /O2 /Gr
/* The dispatcher ignores disband notices for unknown sessions. A matching session
   checks the sender's address before acting on the notice. */

#include "base_definitions.h"
#include "globals.h"
#include "network_session_records.h"
#include "link_connection.h"

struct s_network_session_list;
class c_session_message_dispatcher
{
public:
	void handle_session_disband(const s_session_id *message, const s_network_address_and_port *address);

	byte unknown00[0x14];
	s_network_session_list *session_manager;
};

c_network_game_session *network_session_manager_find_session(s_network_session_list *manager, const s_session_id *session_id);
bool network_session_handle_session_disband(c_network_game_session *session, const s_network_address_and_port *address);

// @retail 0x94310
void c_session_message_dispatcher::handle_session_disband(const s_session_id *message, const s_network_address_and_port *address)
{
	c_network_game_session *session = network_session_manager_find_session(session_manager, message);
	if (session)
		network_session_handle_session_disband(session, address);
}
