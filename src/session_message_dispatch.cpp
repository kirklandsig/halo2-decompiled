#include "transport_and_player_cache.h"
// @flags /O2 /Gr
/* SESSION_MESSAGE_DISPATCH.CPP: the handler the message gateway (0x93aa0)
   passes each incoming session message to. Every session message begins
   with the identifier of the session it is for; the handler looks the
   session up in the session manager and passes the message on to the
   session code (src/network_session_host_and_peers.cpp). */

#include "base_definitions.h"
#include <string.h>
#include "globals.h"
#include "network_session_records.h"
#include "link_connection.h"
#include "network_address_checks.h"
#include "session_states.h"
#include "simulation_view_records.h"

/* the messages (src/network_session_host_and_peers.cpp) */
struct s_network_message_handoff;
struct s_network_message_peer_properties;
struct s_network_message_peer_identity;
struct s_network_message_player_refuse;
struct s_network_message_player_remove;
struct s_network_message_player_properties;
struct s_network_message_parameters_request;
struct s_network_message_countdown_timer;
struct s_network_message_mode_acknowledge;

/* src/network_session_host_and_peers.cpp */
long network_session_find_member_by_address(c_network_game_session *session, const s_network_address_and_port *address);
bool network_session_channel_is_host(c_network_game_session *session, long remote_index);
bool network_session_handle_mode_acknowledge(c_network_game_session *session, const s_network_message_mode_acknowledge *message, long remote_index);
void network_session_close(c_network_game_session *session);
bool network_session_channel_is_host_address(c_network_game_session *session, const s_network_address_and_port *address);
bool network_session_address_is_leaving_host(c_network_game_session *session, const s_network_address_and_port *address);
bool network_session_handle_countdown_timer(const s_network_message_countdown_timer *message, c_network_game_session *session, long remote_index);
bool network_session_handle_session_disband(c_network_game_session *session, const s_network_address_and_port *address);
bool network_session_handle_session_boot(c_network_game_session *session, const s_network_address_and_port *address);
bool network_session_handle_channel_closed(c_network_game_session *session, long remote_index);
bool network_session_handle_peer_ready(c_network_game_session *session, long remote_index);
bool network_session_handle_player_refuse(c_network_game_session *session, const s_network_message_player_refuse *message, long remote_index);
bool network_session_handle_player_remove(c_network_game_session *session, long remote_index, const s_network_message_player_remove *message);
bool network_session_handle_peer_reestablish(c_network_game_session *session, const s_network_address_and_port *address);
bool __stdcall network_session_handle_peer_properties(c_network_game_session *session, long remote_index, const s_network_message_peer_properties *message);
bool __stdcall network_session_handle_delegate_leader(c_network_game_session *session, long remote_index, const s_network_message_peer_identity *message);
bool network_session_handle_host_handoff_acknowledge(c_network_game_session *session, long remote_index, const byte *message);
bool __stdcall network_session_handle_boot_machine(c_network_game_session *session, long remote_index, const s_network_message_peer_identity *message);
void network_session_handle_join_abort_reply(c_network_game_session *session, const s_network_address_and_port *address);
bool network_session_member_leave(c_network_game_session *session, long member_index);
bool network_session_handle_parameters_request(const s_network_message_parameters_request *message, c_network_game_session *session, long remote_index);
bool __stdcall network_session_handle_host_handoff(c_network_game_session *session, const s_network_message_handoff *message);
bool network_session_handle_player_properties(c_network_game_session *session, long remote_index, const s_network_message_player_properties *message);

/* the link's send (src/stubs/session.cpp) */
bool __stdcall network_message_of_band_queue(void *x, long a, long ten, long twelve, void *local);

/* src/link_connection.cpp */
void link_connection_close(s_link_connection *connection, long reason);

/* session handlers, not decompiled yet (src/stubs/lane_j.cpp) */
void __stdcall network_session_become_host(c_network_game_session *session, bool flag);
bool __stdcall network_session_handle_host_reestablish(c_network_game_session *session, const s_network_address_and_port *address);
bool __stdcall network_session_handle_membership_update(c_network_game_session *session, const void *message);
bool __stdcall network_session_handle_player_add(c_network_game_session *session, long remote_index, const void *message);
bool __stdcall network_session_handle_parameters_update(c_network_game_session *session, const void *message);
bool network_session_handle_peer_establish(c_network_game_session *session, long remote_index);
bool __stdcall network_session_handle_election(c_network_game_session *session, const s_network_address_and_port *address, const void *message, long *reason, bool *has_identity, s_session_member_identity *identity);

/* the session disband and boot handlers (0x94310, 0x94330) are the handler's members handle_session_disband and
   handle_session_boot, defined in src/session_disband_message.cpp and src/session_boot_message.cpp */
class c_session_message_dispatcher;

/* src/session_channel_observer.cpp, src/link_connection.cpp */
inline __declspec(noinline) bool link_connection_get_address(s_link_connection *connection, s_network_address_and_port *address);
void link_connection_establish(s_link_connection *connection, long remote_sequence);

/* region: a connection's reconnect (src/stubs/lane_j.cpp) */
void link_connection_connect(const s_network_address_and_port *address, s_link_connection *connection, bool initiator);

struct s_connection_identifier_pair
{
	long identifier;
	long remote_identifier;
};

void network_message_handle_connect_establish(long connection_index, const s_connection_identifier_pair *message);

/* the system link globals (0x4d8eb4): whether this machine advertises a
   game, and the game's session */
struct s_system_link_globals
{
	bool active;
	byte unknown01[7];
	s_session_id session_id;
};
#include "system_link_globals.h"
s_network_link_globals g_network_link_globals;

/* a broadcast query about a session: identifier 2, then the session */
struct s_network_message_session_query
{
	word identifier;
	byte unknown02[2];
	s_session_id session_id;
};

/* not decompiled yet (src/stubs/lane_j.cpp) */
void __stdcall system_link_search_store_reply(const s_network_message_session_query *message);
bool __stdcall network_session_handle_join_request(c_network_game_session *session, const s_network_message_session_query *message, const s_network_address_and_port *address);
bool __stdcall network_session_handle_time_synchronize(const s_session_id *message, c_network_game_session *session, const s_network_address_and_port *address);
void __stdcall network_observer_answer_connect_request(void *unknown10, const s_network_address_and_port *address, const void *message);
class c_session_message_dispatcher;
void __stdcall network_message_handler_answer_search(c_session_message_dispatcher *handler, const void *message);
void __stdcall network_message_handler_handle_join_refuse(c_session_message_dispatcher *handler, const s_network_address_and_port *address, const s_session_id *message);
void __stdcall network_message_handler_handle_leave_acknowledge(c_session_message_dispatcher *handler, const s_session_id *message, const s_network_address_and_port *address);

/* src/link_endpoints_and_routes.cpp */
class c_packet_link;
long network_link_find_connection(c_packet_link *link, long kind, const s_network_address_and_port *address);

bool network_session_manager_get_hosted_session(c_network_game_session **arg_0);
struct s_session_browser_summary;
bool __stdcall network_session_build_browser_summary(s_session_browser_summary *arg_0);
bool transport_title_address_update(void);


/* the sessions the session manager owns */
struct s_network_session_list
{
	c_network_game_session *sessions[3];
};

class c_session_message_dispatcher
{
public:
	void handle_join_abort(const s_session_id *message, const s_network_address_and_port *address);
	void remove_leaving_member(const s_session_id *message, const s_network_address_and_port *address);
	void function_x769765(const s_session_id *message, const s_network_address_and_port *address);
	void handle_session_disband(const s_session_id *message, const s_network_address_and_port *address);
	void handle_session_boot(const s_session_id *message, const s_network_address_and_port *address);
	void handle_host_handoff(const s_network_message_handoff *message, long remote_index);
	void handle_host_handoff_acknowledge(const byte *message, long remote_index);
	void handle_channel_closed(const s_session_id *message, long remote_index);
	void handle_peer_ready(const s_session_id *message, long remote_index);
	void handle_peer_reestablish(const s_session_id *message, const s_network_address_and_port *address);
	void handle_peer_properties(const s_network_message_peer_properties *message, long remote_index);
	void handle_delegate_leader(const s_network_message_peer_identity *message, long remote_index);
	void handle_boot_machine(const s_network_message_peer_identity *message, long remote_index);
	void handle_player_refuse(const s_network_message_player_refuse *message, long remote_index);
	void handle_player_remove(const s_network_message_player_remove *message, long remote_index);
	void handle_player_properties(const s_network_message_player_properties *message, long remote_index);
	void handle_parameters_request(const s_network_message_parameters_request *message, long remote_index);
	void handle_countdown_timer(const s_network_message_countdown_timer *message, long remote_index);
	void handle_mode_acknowledge(const s_network_message_mode_acknowledge *message, long remote_index);
	void handle_host_transition(const s_session_id *message, long remote_index);
	void handle_host_reestablish(const s_session_id *message, const s_network_address_and_port *address);
	void handle_peer_establish(const s_session_id *message, long remote_index);
	void handle_election(const s_session_id *message, const s_network_address_and_port *address);
	void receive_member_list_from_host(const s_session_id *message, long remote_index);
	void handle_player_add(const s_session_id *message, long remote_index);
	void handle_parameters_update(const s_session_id *message, long remote_index);
	void dispatch_connection_message(long channel_index, long message_type, long message_size, const void *message);
	void dispatch_message_from_address(const s_network_address_and_port *address, long message_type, const void *message);
	void receive_session_join_request(const struct s_network_message_session_query *message, const s_network_address_and_port *address);
	void handle_time_synchronize(const s_session_id *message, const s_network_address_and_port *address);
	void handle_view_establishment(const struct s_view_establishment_state *message, long channel_index);
	void handle_player_acknowledge(const struct s_view_player_masks *message, long channel_index);
	void handle_synchronous_update(const s_simulation_block_data *message, long channel_index);
	void handle_player_update(const struct s_network_message_player_update *message, long channel_index);
	void handle_join_data_begin(const struct s_network_message_join_data_begin *message, long channel_index);
	void handle_join_data(long channel_index, const struct s_network_message_join_data *message, long data_size, const byte *data);
	void handle_baseline_update(const struct s_network_message_baseline_update *message, long channel_index);

	byte unknown00[4];
	class c_packet_link *packet_link;
	byte unknown08[4];
	void *link;
	void *observer;
	s_network_session_list *session_manager;
};

/* finds the session with an id. The session's id comes through network_session_get_key (0x5a620, expanded in place
   as retail has it). Its store through the id pointer means the compiler cannot prove that this call leaves a
   caller's address-taken globals unchanged, so 0x59940 reads the round state again after it. */
// @retail 0x75800
c_network_game_session *network_session_manager_find_session(s_network_session_list *manager, const s_session_id *session_id)
{
	c_network_game_session *local_0 = NULL;
	for (dword i = 0; i < sizeof(manager->sessions) / sizeof(manager->sessions[0]); i++)
	{
		c_network_game_session *session = manager->sessions[i];
		s_session_id id;
		if (session && network_session_get_key(session, &id, NULL, NULL, NULL))
		{
			if (memcmp(&id, session_id, sizeof(s_session_id)) == 0)
			{
				local_0 = manager->sessions[i];
				break;
			}
		}
	}
	return local_0;
}

/* the reply to a connect request */
struct s_connect_request
{
	word identifier;
	byte unknown02[2];
	long sequence;
};

struct s_network_message_connect_reply
{
	word identifier;
	byte unknown02[2];
	long sequence;
	long reason;
};

// @retail 0x93f60
void network_message_handler_refuse_connect(const s_connect_request *request, c_session_message_dispatcher *handler, long address)
{
	s_network_message_connect_reply reply;
	reply.identifier = request->identifier;
	reply.sequence = request->sequence;
	reply.reason = 2;
	network_message_of_band_queue(handler->link, address, 1, sizeof(reply), &reply);
}

// @retail 0x940b0
void __stdcall network_message_handler_handle_session_query(const s_network_message_session_query *message, const s_network_address_and_port *address)
{
	const s_network_address_and_port *const *address_reference = &address;
	(void)*address_reference;
	if (message->identifier == 2 && g_network_link_globals.system_link.active)
	{
		s_session_id id = g_network_link_globals.system_link.session_id;
		if (memcmp(&message->session_id, &id, sizeof(s_session_id)) == 0)
			system_link_search_store_reply(message);
	}
}

struct s_system_link_search_reply
{
	word query_identifier;
	word field_2;
	s_session_id search_nonce;
	byte browser_summary[0x714];
};

// Answers another machine's system link search with a description of the session hosted here.
// @retail 0x93fa0
void __stdcall network_message_handler_answer_search(c_session_message_dispatcher *arg_0, void const *arg_1)
{
	s_network_message_session_query const *local_0 = (s_network_message_session_query const *)arg_1;
	if (local_0->identifier == 2)
	{
		bool local_7 = false;
		if (g_network_link_globals.system_link.active)
		{
			s_session_id local_1 = g_network_link_globals.system_link.session_id;
			local_7 = memcmp(&local_0->session_id, &local_1, sizeof(local_1)) == 0;
		}
		c_network_game_session *local_2;
		if (!local_7 && network_session_manager_get_hosted_session(&local_2))
		{
			__int64 local_3[0xe3];
			if (network_session_build_browser_summary((s_session_browser_summary *)local_3))
			{
				if (g_transport_globals.initialized && g_transport_globals.started)
					transport_title_address_update();
				if (g_transport_and_bandwidth_globals.has_own_address)
				{
					s_system_link_search_reply local_4;
					memset(&local_4, 0, sizeof(local_4));
					local_4.search_nonce = local_0->session_id;
					void *local_6 = arg_0->link;
					local_4.query_identifier = 2;
					memcpy(local_4.browser_summary, local_3, sizeof(local_4.browser_summary));
					s_network_address_and_port local_5;
					local_5.address_length = 4;
					local_5.ipv4_address = NONE;
					local_5.port = 1001;
					network_message_of_band_queue(local_6, (long)&local_5, 3, sizeof(local_4), &local_4);
				}
			}
		}
	}
}

// Passes a join request to its session when this machine hosts it.
// @retail 0x94100
void c_session_message_dispatcher::receive_session_join_request(const s_network_message_session_query *message, const s_network_address_and_port *address)
{
	if (message->identifier == 2)
	{
		c_network_game_session *session = network_session_manager_find_session(session_manager, &message->session_id);
		if (session && session->is_session_host())
			network_session_handle_join_request(session, message, address);
	}
}

/* the reply to a peer leaving a session */
struct s_join_abort_reply
{
	s_session_id session_id;
	long reason;
};

PRIVATE __forceinline void network_message_abort_reply_fill(s_join_abort_reply *reply, const s_session_id *message, long reason)
{
    memset(reply, 0, sizeof(*reply));
    reply->session_id = *message;
    reply->reason = reason;
}

/* Answers a request to leave a session: 8 when the requesting member has left
   or has nothing to leave (no member, or this machine's own), 9 when leaving failed. */
// @retail 0x94150
void network_message_handler_handle_leave_request(c_session_message_dispatcher *handler, long address, const s_session_id *message)
{
	c_network_game_session *session = network_session_manager_find_session(handler->session_manager, message);
	if (session && network_session_is_established(session) && session->is_session_host())
	{
		long member_index = network_session_find_member_by_address(session, (const s_network_address_and_port *)address);
		bool success = true;
		if (member_index != NONE && member_index != session->current_member)
			success = network_session_member_leave(session, member_index);
		long reason;
		if (success)
			reason = 8;
		else
			reason = 9;
		s_join_abort_reply reply;
		network_message_abort_reply_fill(&reply, message, reason);
		network_message_of_band_queue(handler->link, address, 10, sizeof(reply), &reply);
	}
}

// Closes the session when its host refuses the join, or confirms that the join was given up.
// @retail 0x94220
void __stdcall network_message_handler_handle_join_refuse(c_session_message_dispatcher *handler, const s_network_address_and_port *address, const s_session_id *message)
{
	c_network_game_session *session = network_session_manager_find_session(handler->session_manager, message);
	if (session)
	{
		if (network_session_channel_is_host_address(session, address))
		{
			if (network_session_channel_is_host_address(session, address))
				network_session_close(session);
		}
		else if (network_session_address_is_leaving_host(session, address))
		{
			network_session_handle_join_abort_reply(session, address);
		}
	}
}

// Removes the sender from the session when this machine hosts it.
// @retail 0x94270
void c_session_message_dispatcher::remove_leaving_member(const s_session_id *message, const s_network_address_and_port *address)
{
	c_network_game_session *session = network_session_manager_find_session(session_manager, message);
	if (session && session->is_session_host())
	{
		long member_index = network_session_find_member_by_address(session, address);
		if (member_index != NONE && member_index != session->current_member)
			network_session_member_leave(session, member_index);
	}
}

// Closes a session this machine is leaving, once its host has acknowledged that.
// @retail 0x942d0
void __stdcall network_message_handler_handle_leave_acknowledge(c_session_message_dispatcher *handler, const s_session_id *message, const s_network_address_and_port *address)
{
	c_network_game_session *session = network_session_manager_find_session(handler->session_manager, message);
	if (session && network_session_has_begun_leaving(session) && session->state == 4 &&
		network_session_find_member_by_address(session, address) == session->member_index)
	{
		network_session_close(session);
	}
}

// @retail 0x94350
void c_session_message_dispatcher::handle_host_handoff(const s_network_message_handoff *message, long remote_index)
{
	c_network_game_session *session = network_session_manager_find_session(session_manager, (const s_session_id *)message);
	if (session && network_session_channel_is_host(session, remote_index))
		network_session_handle_host_handoff(session, message);
}

// @retail 0x94380
void c_session_message_dispatcher::handle_host_handoff_acknowledge(const byte *message, long remote_index)
{
	c_network_game_session *session = network_session_manager_find_session(session_manager, (const s_session_id *)message);
	if (session && network_session_is_established(session) && session->is_session_host())
		network_session_handle_host_handoff_acknowledge(session, remote_index, message);
}

// Makes this machine the host when the old host hands over and this machine is the one chosen.
// @retail 0x943d0
void c_session_message_dispatcher::handle_host_transition(const s_session_id *message, long remote_index)
{
	c_network_game_session *session = network_session_manager_find_session(session_manager, message);
	if (session && network_session_channel_is_host(session, remote_index) && session->pending_host_index == session->current_member)
		network_session_become_host(session, session->type == 4);
}

// Tells the session that the sender has taken over as its host.
// @retail 0x94420
void c_session_message_dispatcher::handle_host_reestablish(const s_session_id *message, const s_network_address_and_port *address)
{
	c_network_game_session *session = network_session_manager_find_session(session_manager, message);
	if (session)
		network_session_handle_host_reestablish(session, address);
}

// @retail 0x94440
void c_session_message_dispatcher::handle_channel_closed(const s_session_id *message, long remote_index)
{
	c_network_game_session *session = network_session_manager_find_session(session_manager, message);
	if (session)
		network_session_handle_channel_closed(session, remote_index);
}

// @retail 0x94460
void c_session_message_dispatcher::handle_peer_ready(const s_session_id *message, long remote_index)
{
	c_network_game_session *session = network_session_manager_find_session(session_manager, message);
	if (session && session->is_session_host())
		network_session_handle_peer_ready(session, remote_index);
}

/* the refusal of a join request (0x30 bytes) */
struct s_peer_decline_message
{
	s_session_id session_id;
	byte unknown08[0x30 - 8];
};

// Establishes a peer in its session, or declines it when the session is unknown or will not have it.
// @retail 0x944a0
void c_session_message_dispatcher::handle_peer_establish(const s_session_id *message, long remote_index)
{
	c_network_game_session *session = network_session_manager_find_session(session_manager, message);
	if (!session || !network_session_handle_peer_establish(session, remote_index))
	{
		s_peer_decline_message reply;
		memset(&reply, 0, sizeof(reply));
		reply.session_id = *message;
		unreliable_stream_queue_message(network_stream_get(link_connection_get(remote_index)->stream_index), 0x13, sizeof(reply), &reply);
	}
}

/* a member's identity, copied as bytes */
struct s_member_identity_bytes
{
	byte bytes[0x24];
};

/* the reply to a peer's request (0x34 bytes) */
struct s_network_message_peer_reply
{
	s_session_id session_id;
	long reason;
	bool has_identity;
	s_member_identity_bytes identity;
};

// Passes a vote for a new host to the session, and replies with the reason when it is refused.
// @retail 0x94520
void c_session_message_dispatcher::handle_election(const s_session_id *message, const s_network_address_and_port *address)
{
	s_member_identity_bytes identity;
	c_network_game_session *session = network_session_manager_find_session(session_manager, message);
	long reason = 0;
	bool has_identity = false;
	bool skip_reply = false;
	if (session)
	{
		if (network_session_handle_election(session, address, message, &reason, &has_identity, (s_session_member_identity *)&identity))
			skip_reply = true;
	}
	else
		reason = 1;
	if (skip_reply)
		return;
	s_network_message_peer_reply reply;
	memset(&reply, 0, sizeof(reply));
	reply.session_id = *message;
	reply.reason = reason;
	reply.has_identity = has_identity;
	if (has_identity)
		reply.identity = identity;
	network_message_of_band_queue(link, (long)address, 0x17, sizeof(reply), &reply);
}

// @retail 0x945d0
void c_session_message_dispatcher::handle_peer_reestablish(const s_session_id *message, const s_network_address_and_port *address)
{
	c_network_game_session *session = network_session_manager_find_session(session_manager, message);
	if (session)
		network_session_handle_peer_reestablish(session, address);
}

// Passes a time synchronization message to its session.
// @retail 0x945f0
void c_session_message_dispatcher::handle_time_synchronize(const s_session_id *message, const s_network_address_and_port *address)
{
	c_network_game_session *session = network_session_manager_find_session(session_manager, message);
	if (session)
		network_session_handle_time_synchronize(message, session, address);
}

// Passes a change of members and players to the session when it comes from the host.
// @retail 0x94610
void c_session_message_dispatcher::receive_member_list_from_host(const s_session_id *message, long remote_index)
{
	c_network_game_session *session = network_session_manager_find_session(session_manager, message);
	if (session && network_session_channel_is_host(session, remote_index))
		network_session_handle_membership_update(session, message);
}

// @retail 0x94640
void c_session_message_dispatcher::handle_peer_properties(const s_network_message_peer_properties *message, long remote_index)
{
	c_network_game_session *session = network_session_manager_find_session(session_manager, (const s_session_id *)message);
	if (session && session->is_session_host())
		network_session_handle_peer_properties(session, remote_index, message);
}

// @retail 0x94680
void c_session_message_dispatcher::handle_delegate_leader(const s_network_message_peer_identity *message, long remote_index)
{
	c_network_game_session *session = network_session_manager_find_session(session_manager, (const s_session_id *)message);
	if (session && session->is_session_host())
		network_session_handle_delegate_leader(session, remote_index, message);
}

// @retail 0x946c0
void c_session_message_dispatcher::handle_boot_machine(const s_network_message_peer_identity *message, long remote_index)
{
	c_network_game_session *session = network_session_manager_find_session(session_manager, (const s_session_id *)message);
	if (session && session->is_session_host())
		network_session_handle_boot_machine(session, remote_index, message);
}

// Passes a peer's request to add a player to the session when this machine hosts it.
// @retail 0x94700
void c_session_message_dispatcher::handle_player_add(const s_session_id *message, long remote_index)
{
	c_network_game_session *session = network_session_manager_find_session(session_manager, message);
	if (session && session->is_session_host())
		network_session_handle_player_add(session, remote_index, message);
}

// @retail 0x94740
void c_session_message_dispatcher::handle_player_refuse(const s_network_message_player_refuse *message, long remote_index)
{
	c_network_game_session *session = network_session_manager_find_session(session_manager, (const s_session_id *)message);
	if (session && network_session_channel_is_host(session, remote_index))
		network_session_handle_player_refuse(session, message, remote_index);
}

// @retail 0x94780
void c_session_message_dispatcher::handle_player_remove(const s_network_message_player_remove *message, long remote_index)
{
	c_network_game_session *session = network_session_manager_find_session(session_manager, (const s_session_id *)message);
	if (session && session->is_session_host())
		network_session_handle_player_remove(session, remote_index, message);
}

// @retail 0x947c0
void c_session_message_dispatcher::handle_player_properties(const s_network_message_player_properties *message, long remote_index)
{
	c_network_game_session *session = network_session_manager_find_session(session_manager, (const s_session_id *)message);
	if (session && session->is_session_host())
		network_session_handle_player_properties(session, remote_index, message);
}

// Passes changed session parameters to the session when they come from the host.
// @retail 0x94800
void c_session_message_dispatcher::handle_parameters_update(const s_session_id *message, long remote_index)
{
	c_network_game_session *session = network_session_manager_find_session(session_manager, message);
	if (session && network_session_channel_is_host(session, remote_index))
		network_session_handle_parameters_update(session, message);
}

// @retail 0x94830
void c_session_message_dispatcher::handle_parameters_request(const s_network_message_parameters_request *message, long remote_index)
{
	c_network_game_session *session = network_session_manager_find_session(session_manager, (const s_session_id *)message);
	if (session && session->is_session_host())
		network_session_handle_parameters_request(message, session, remote_index);
}

// @retail 0x94870
void c_session_message_dispatcher::handle_countdown_timer(const s_network_message_countdown_timer *message, long remote_index)
{
	c_network_game_session *session = network_session_manager_find_session(session_manager, (const s_session_id *)message);
	if (session && session->is_session_host())
		network_session_handle_countdown_timer(message, session, remote_index);
}

// @retail 0x948c0
void c_session_message_dispatcher::handle_mode_acknowledge(const s_network_message_mode_acknowledge *message, long remote_index)
{
	c_network_game_session *session = network_session_manager_find_session(session_manager, (const s_session_id *)message);
	if (session && network_session_is_established(session) && session->is_session_host())
		network_session_handle_mode_acknowledge(session, message, remote_index);
}

/* the simulation messages: each goes to the world's view of the channel it
   arrived on (src/simulation_world_and_updates.cpp, src/simulation_remote_machine_view.cpp) */
c_simulation_view *simulation_world_find_view_by_channel(c_simulation_world_state *world, long value);
bool simulation_world_queue_block(c_simulation_world_state *world, const s_simulation_block_data *data);


#define SIMULATION_WORLD ((c_simulation_world_state *)g_simulation_shared_game)

struct s_view_establishment_state
{
	long state;
	long id;
};

struct s_view_player_masks
{
	dword player_mask;
	dword valid_mask;
	t_player_key keys[16];
};

struct s_network_message_player_update
{
	long a;
	long b;
	bool failed;
	byte unknown09[3];
	dword controller_mask;
	s_simulation_player_state states[4];
};

struct s_network_message_join_data_begin
{
	long starting_update_number;
};

struct s_network_message_join_data
{
	long offset;
	long size;
};

struct s_network_message_baseline_update
{
	long id;
	long sequence;
	byte data[1];
};

/* the view of the simulation world that faces a channel, or none */
static inline c_simulation_view *simulation_get_view_by_channel(long channel_index)
{
	c_simulation_view *view = 0;
	if (g_simulation_initialized && SIMULATION_WORLD->state)
		view = simulation_world_find_view_by_channel(SIMULATION_WORLD, channel_index);
	return view;
}

// @retail 0x94910
void c_session_message_dispatcher::handle_view_establishment(const s_view_establishment_state *message, long channel_index)
{
	c_simulation_view *view = simulation_get_view_by_channel(channel_index);
	if (view)
		view->handle_establishment(message->state, message->id);
}

// @retail 0x94940
void c_session_message_dispatcher::handle_player_acknowledge(const s_view_player_masks *message, long channel_index)
{
	c_simulation_view *view = simulation_get_view_by_channel(channel_index);
	if (view && ((1 << view->type) & 0x14))
		view->update_player_mask(message->player_mask, message->valid_mask, message->keys);
}

/* not matched: our simulation_world_queue_block (0x698e0) takes the
   world in another register than retail's esi */
// @retail 0x94990
void c_session_message_dispatcher::handle_synchronous_update(const s_simulation_block_data *message, long channel_index)
{
	c_simulation_view *view = simulation_get_view_by_channel(channel_index);
	if (view && view->type == 1)
	{
		c_simulation_world_state *world = view->world;
		if (world->can_run_ticks)
			simulation_world_queue_block(world, message);
	}
}

// @retail 0x949d0
void c_session_message_dispatcher::handle_player_update(const s_network_message_player_update *message, long channel_index)
{
	c_simulation_view *view = simulation_get_view_by_channel(channel_index);
	if (view && view->type == 2)
		view->handle_player_update(message->failed, message->a, message->b, message->controller_mask, message->states);
}

/* not matched: retail's join_data_begin (0x85dc0) takes the update
   number on the stack, ours in a register */
// @retail 0x94a10
void c_session_message_dispatcher::handle_join_data_begin(const s_network_message_join_data_begin *message, long channel_index)
{
	c_simulation_view *view = simulation_get_view_by_channel(channel_index);
	if (view && view->type == 1)
		view->join_data_begin(message->starting_update_number);
}

// @retail 0x94a50
void c_session_message_dispatcher::handle_join_data(long channel_index, const s_network_message_join_data *message, long data_size, const byte *data)
{
	c_simulation_view *view = simulation_get_view_by_channel(channel_index);
	if (data_size == message->size && view && view->type == 1)
		view->join_data_receive(message->offset, data, message->size);
}

/* not matched: 0x85e70 is a stub */
// @retail 0x94aa0
void c_session_message_dispatcher::handle_baseline_update(const s_network_message_baseline_update *message, long channel_index)
{
	c_simulation_view *view = simulation_get_view_by_channel(channel_index);
	if (view && view->type == 3)
		view->baseline_update(message->id, message->sequence, (const s_input_update *)message->data);
}

/* the connection messages: the identifier of the connection and, for a
   close, its reason */
struct s_connection_refusal
{
	long identifier;
	long reason;
};

struct s_connection_end_notice
{
	long identifier;
};

#define CONNECTION(index) (&((s_link_connection *)g_link_connections)[index])

static __forceinline void connect_refusal_close_connection(s_connection_refusal const *arg_0, s_link_connection *arg_1)
{
	switch (arg_0->reason)
	{
	case 0:
	case 1:
	case 2:
	case 5:
	case 6:
		link_connection_close(arg_1, 5);
		break;
	case 3:
	case 4:
	case 7:
		break;
	default:
		__assume(0);
	}
}

static __forceinline void link_connection_close_when_refused(s_link_connection *arg_0, long arg_1)
{
	switch (arg_1)
	{
	case 0:
	case 1:
	case 2:
	case 5:
	case 6:
		link_connection_close(arg_0, 5);
		break;
	case 3:
	case 4:
	case 7:
		break;
	default:
		__assume(0);
	}
}

// @retail 0x94ae0
void network_message_handle_connect_refuse(long connection_index, const s_connection_refusal *message)
{
	s_link_connection *connection = CONNECTION(connection_index);
	long state = connection->state;
	if (state > 2 && state != 5)
	{
		state = connection->local_sequence;
		if (state == message->identifier)
		{
			state = message->reason;
			link_connection_close_when_refused(connection, state);
		}
	}
}

// @retail 0x94b40
void network_message_handle_connect_establish(long connection_index, const s_connection_identifier_pair *message)
{
	s_link_connection *connection = CONNECTION(connection_index);
	long state = connection->state;
	if (state > 2 && connection->local_sequence == message->identifier)
	{
		if (state >= 4 && connection->remote_sequence != message->remote_identifier)
		{
			s_network_address_and_port address;
			link_connection_get_address(connection, &address);
			link_connection_close(connection, 6);
			link_connection_connect(&address, connection, false);
		}
		link_connection_establish(connection, message->remote_identifier);
	}
}

// @retail 0x94bb0
void network_message_handle_connect_closed(long connection_index, const s_connection_end_notice *message)
{
	s_link_connection *connection = CONNECTION(connection_index);
	if (connection->state > 2 && connection->local_sequence == message->identifier)
		link_connection_close(connection, 10);
}

/* the message types a connection's channel delivers to the handler; the
   session messages need an established connection (state 5) */
// @retail 0x93aa0
void c_session_message_dispatcher::dispatch_connection_message(long channel_index, long message_type, long message_size, const void *message)
{
	s_link_connection *connection = CONNECTION(channel_index);
	s_network_address_and_port address;
	switch (message_type)
	{
	case 11:
		if (connection->state == 5 && link_connection_get_address(connection, &address))
			remove_leaving_member((const s_session_id *)message, &address);
		return;
	case 13:
		if (connection->state == 5 && link_connection_get_address(connection, &address))
			handle_session_disband((const s_session_id *)message, &address);
		return;
	case 14:
		if (connection->state == 5 && link_connection_get_address(connection, &address))
			handle_session_boot((const s_session_id *)message, &address);
		return;
	case 15:
		if (connection->state == 5)
			handle_host_handoff((const s_network_message_handoff *)message, channel_index);
		return;
	case 16:
		if (connection->state == 5)
			handle_host_handoff_acknowledge((const byte *)message, channel_index);
		return;
	case 17:
		if (connection->state == 5)
			handle_host_transition((const s_session_id *)message, channel_index);
		return;
	case 18:
		if (connection->state == 5 && link_connection_get_address(connection, &address))
			handle_host_reestablish((const s_session_id *)message, &address);
		return;
	case 19:
		if (connection->state == 5)
			handle_channel_closed((const s_session_id *)message, channel_index);
		return;
	case 20:
		if (connection->state == 5)
			handle_peer_ready((const s_session_id *)message, channel_index);
		return;
	case 21:
		if (connection->state == 5)
			handle_peer_establish((const s_session_id *)message, channel_index);
		return;
	case 22:
		if (connection->state == 5 && link_connection_get_address(connection, &address))
			handle_election((const s_session_id *)message, &address);
		return;
	case 23:
		if (connection->state == 5 && link_connection_get_address(connection, &address))
			handle_peer_reestablish((const s_session_id *)message, &address);
		return;
	case 25:
		if (connection->state == 5)
			receive_member_list_from_host((const s_session_id *)message, channel_index);
		return;
	case 26:
		if (connection->state == 5)
			handle_peer_properties((const s_network_message_peer_properties *)message, channel_index);
		return;
	case 27:
		if (connection->state == 5)
			handle_delegate_leader((const s_network_message_peer_identity *)message, channel_index);
		return;
	case 28:
		if (connection->state == 5)
			handle_boot_machine((const s_network_message_peer_identity *)message, channel_index);
		return;
	case 29:
		if (connection->state == 5)
			handle_player_add((const s_session_id *)message, channel_index);
		return;
	case 30:
		if (connection->state == 5)
			handle_player_refuse((const s_network_message_player_refuse *)message, channel_index);
		return;
	case 31:
		if (connection->state == 5)
			handle_player_remove((const s_network_message_player_remove *)message, channel_index);
		return;
	case 32:
		if (connection->state == 5)
			handle_player_properties((const s_network_message_player_properties *)message, channel_index);
		return;
	case 33:
		if (connection->state == 5)
			handle_parameters_update((const s_session_id *)message, channel_index);
		return;
	case 34:
		if (connection->state == 5)
			handle_parameters_request((const s_network_message_parameters_request *)message, channel_index);
		return;
	case 35:
		if (connection->state == 5)
			handle_countdown_timer((const s_network_message_countdown_timer *)message, channel_index);
		return;
	case 36:
		if (connection->state == 5)
			handle_mode_acknowledge((const s_network_message_mode_acknowledge *)message, channel_index);
		return;
	case 37:
		if (connection->state == 5)
			handle_view_establishment((const s_view_establishment_state *)message, channel_index);
		return;
	case 38:
		if (connection->state == 5)
			handle_player_acknowledge((const s_view_player_masks *)message, channel_index);
		return;
	case 39:
		if (connection->state == 5)
			handle_synchronous_update((const s_simulation_block_data *)message, channel_index);
		return;
	case 40:
		if (connection->state == 5)
			handle_player_update((const s_network_message_player_update *)message, channel_index);
		return;
	case 41:
		if (connection->state == 5)
			handle_join_data_begin((const s_network_message_join_data_begin *)message, channel_index);
		return;
	case 43:
		if (connection->state == 5)
			handle_baseline_update((const s_network_message_baseline_update *)message, channel_index);
		return;
	case 6:
		network_message_handle_connect_establish(channel_index, (const s_connection_identifier_pair *)message);
		return;
	case 42:
		if (connection->state == 5)
			handle_join_data(channel_index, (const s_network_message_join_data *)message, message_size - 8, (const byte *)message + 8);
		return;
	case 44:
		return;
	}
}

/* the out-of-band messages: those that arrive from an address rather than on
   an established channel */
// @retail 0x938e0
void c_session_message_dispatcher::dispatch_message_from_address(const s_network_address_and_port *address, long message_type, const void *message)
{
	long connection_index;
	switch (message_type)
	{
	case 0:
		network_message_handler_refuse_connect((const s_connect_request *)message, this, (long)address);
		return;
	case 2:
		network_message_handler_answer_search(this, message);
		return;
	case 3:
		network_message_handler_handle_session_query((const s_network_message_session_query *)message, address);
		return;
	case 4:
		network_observer_answer_connect_request(observer, address, message);
		return;
	case 8:
		receive_session_join_request((const s_network_message_session_query *)message, address);
		return;
	case 9:
		network_message_handler_handle_leave_request(this, (long)address, (const s_session_id *)message);
		return;
	case 10:
		network_message_handler_handle_join_refuse(this, address, (const s_session_id *)message);
		return;
	case 12:
		network_message_handler_handle_leave_acknowledge(this, (const s_session_id *)message, address);
		return;
	case 13:
		handle_session_disband((const s_session_id *)message, address);
		return;
	case 14:
		handle_session_boot((const s_session_id *)message, address);
		return;
	case 22:
		handle_election((const s_session_id *)message, address);
		return;
	case 23:
		handle_peer_reestablish((const s_session_id *)message, address);
		return;
	case 24:
		handle_time_synchronize((const s_session_id *)message, address);
		return;
	case 18:
		handle_host_reestablish((const s_session_id *)message, address);
		return;
	case 11:
		remove_leaving_member((const s_session_id *)message, address);
		return;
	case 5:
		connection_index = network_link_find_connection(packet_link, 0, address);
		if (connection_index != NONE)
			network_message_handle_connect_refuse(connection_index, (const s_connection_refusal *)message);
		return;
	case 6:
		connection_index = network_link_find_connection(packet_link, 0, address);
		if (connection_index != NONE)
			network_message_handle_connect_establish(connection_index, (const s_connection_identifier_pair *)message);
		return;
	case 7:
		connection_index = network_link_find_connection(packet_link, 0, address);
		if (connection_index != NONE)
			network_message_handle_connect_closed(connection_index, (const s_connection_end_notice *)message);
		return;
	default: break;
	}
}
