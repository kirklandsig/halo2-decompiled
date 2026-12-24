// @flags /O2 /Gr
/* A boot notice tells this machine to leave a network session. The dispatcher routes
   the notice by session ID and ignores it if the session is no longer present. */

#include "base_definitions.h"
#include "globals.h"
#include "network_session_records.h"
#include "link_connection.h"

struct s_network_session_list;
class c_session_message_dispatcher
{
public:
	void handle_session_boot(const s_session_id *message, const s_network_address_and_port *address);

	byte unknown00[0x14];
	s_network_session_list *session_manager;
};

c_network_game_session *network_session_manager_find_session(s_network_session_list *manager, const s_session_id *session_id);
bool network_session_handle_session_boot(c_network_game_session *session, const s_network_address_and_port *address);

/* Message 14 carries only the session ID. The session uses the sender's address to check
   that the notice comes from a peer before acting on it. */
// @retail 0x94330
void c_session_message_dispatcher::handle_session_boot(const s_session_id *message, const s_network_address_and_port *address)
{
	c_network_game_session *session = network_session_manager_find_session(session_manager, message);
	if (session)
		network_session_handle_session_boot(session, address);
}
