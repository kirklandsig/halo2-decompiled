// @flags /O2 /Gr
/* The dispatcher receives messages from a network address or a connection's channel.
   It routes session messages by session ID and simulation updates by the channel they arrive on. */

#include "transport_and_player_cache.h"
#include "base_definitions.h"
#include <string.h>
#include "globals.h"
#include "network_session_records.h"
#include "link_connection.h"
#include "network_address_checks.h"
#include "session_states.h"
#include "simulation_view_records.h"

struct s_network_message_handoff;
struct s_network_message_peer_properties;
struct s_network_message_peer_identity;
struct s_network_message_player_refuse;
struct s_network_message_player_remove;
struct s_network_message_player_properties;
struct s_network_message_parameters_request;
struct s_network_message_countdown_timer;
struct s_network_message_mode_acknowledge;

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

bool __stdcall network_message_of_band_queue(void *x, long a, long ten, long twelve, void *local);

void link_connection_close(s_link_connection *connection, long reason);

void __stdcall network_session_become_host(c_network_game_session *session, bool flag);
bool __stdcall network_session_handle_host_reestablish(c_network_game_session *session, const s_network_address_and_port *address);
bool __stdcall network_session_handle_membership_update(c_network_game_session *session, const void *message);
bool __stdcall network_session_handle_player_add(c_network_game_session *session, long remote_index, const void *message);
bool __stdcall network_session_handle_parameters_update(c_network_game_session *session, const void *message);
bool network_session_handle_peer_establish(c_network_game_session *session, long remote_index);
bool __stdcall network_session_handle_election(c_network_game_session *session, const s_network_address_and_port *address, const void *message, long *reason, bool *has_identity, s_session_member_identity *identity);

class c_session_message_dispatcher;

inline __declspec(noinline) bool link_connection_get_address(s_link_connection *connection, s_network_address_and_port *address);
void link_connection_establish(s_link_connection *connection, long remote_sequence);

void link_connection_connect(const s_network_address_and_port *address, s_link_connection *connection, bool initiator);

struct s_connection_identifier_pair
{
	long identifier;
	long remote_identifier;
};

void network_message_handle_connect_establish(long connection_index, const s_connection_identifier_pair *message);

/* While a system link search is active, session_id holds the random ID of this machine's search. */
struct s_system_link_globals
{
	bool active;
	byte unknown01[7];
	s_session_id session_id;
};
#include "system_link_globals.h"
s_network_link_globals g_network_link_globals;

/* Version 2 uses the same header for searches and joins. The ID identifies the search in a
   broadcast and the destination session in a join request. */
struct s_network_message_session_query
{
	word identifier;
	byte unknown02[2];
	s_session_id session_id;
};

void __stdcall system_link_search_store_reply(const s_network_message_session_query *message);
bool __stdcall network_session_handle_join_request(c_network_game_session *session, const s_network_message_session_query *message, const s_network_address_and_port *address);
bool __stdcall network_session_handle_time_synchronize(const s_session_id *message, c_network_game_session *session, const s_network_address_and_port *address);
void __stdcall network_observer_answer_connect_request(void *unknown10, const s_network_address_and_port *address, const void *message);
class c_session_message_dispatcher;
void __stdcall network_message_handler_answer_search(c_session_message_dispatcher *handler, const void *message);
void __stdcall network_message_handler_handle_join_refuse(c_session_message_dispatcher *handler, const s_network_address_and_port *address, const s_session_id *message);
void __stdcall network_message_handler_handle_leave_acknowledge(c_session_message_dispatcher *handler, const s_session_id *message, const s_network_address_and_port *address);

class c_packet_link;
long network_link_find_connection(c_packet_link *link, long kind, const s_network_address_and_port *address);

bool network_session_manager_get_hosted_session(c_network_game_session **session);
struct s_session_browser_summary;
bool __stdcall network_session_build_browser_summary(s_session_browser_summary *output);
bool transport_title_address_update(void);

/* The manager can hold the party, the match and a session being joined at the same time. */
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

/* Only sessions that supply an ID through network_session_get_key can match.
   If the active round loses its session, network_session_manager_update flags it to end early. */
// @retail 0x75800
c_network_game_session *network_session_manager_find_session(s_network_session_list *manager, const s_session_id *session_id)
{
	c_network_game_session *found_session = NULL;
	for (dword i = 0; i < sizeof(manager->sessions) / sizeof(manager->sessions[0]); i++)
	{
		c_network_game_session *session = manager->sessions[i];
		s_session_id id;
		if (session && network_session_get_key(session, &id, NULL, NULL, NULL))
		{
			if (memcmp(&id, session_id, sizeof(s_session_id)) == 0)
			{
				found_session = manager->sessions[i];
				break;
			}
		}
	}
	return found_session;
}

/* In a ping and its reply, sequence carries the sender's timestamp. */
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

// Message type 0 is a ping. The pong echoes the ID and timestamp and reports state 2.
// @retail 0x93f60
void network_message_handler_refuse_connect(const s_connect_request *request, c_session_message_dispatcher *handler, long address)
{
	s_network_message_connect_reply reply;
	reply.identifier = request->identifier;
	reply.sequence = request->sequence;
	reply.reason = 2;
	network_message_of_band_queue(handler->link, address, 1, sizeof(reply), &reply);
}

// The echoed search ID lets the browser discard replies to earlier searches.
// @retail 0x940b0
void __stdcall network_message_handler_handle_session_query(const s_network_message_session_query *message, const s_network_address_and_port *address)
{
	// The extra reference to the address matches the original's code.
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

// A host ignores its own search and broadcasts the party description on port 1001 for other searches.
// The reply echoes the search ID so the requesting browser can recognize it.
// @retail 0x93fa0
void __stdcall network_message_handler_answer_search(c_session_message_dispatcher *handler, void const *message)
{
	s_network_message_session_query const *query = (s_network_message_session_query const *)message;
	if (query->identifier == 2)
	{
		bool own_query = false;
		if (g_network_link_globals.system_link.active)
		{
			s_session_id active_nonce = g_network_link_globals.system_link.session_id;
			own_query = memcmp(&query->session_id, &active_nonce, sizeof(active_nonce)) == 0;
		}
		c_network_game_session *hosted_session;
		if (!own_query && network_session_manager_get_hosted_session(&hosted_session))
		{
			__int64 summary[0xe3];
			if (network_session_build_browser_summary((s_session_browser_summary *)summary))
			{
				if (g_transport_globals.initialized && g_transport_globals.started)
					transport_title_address_update();
				if (g_transport_and_bandwidth_globals.has_own_address)
				{
					s_system_link_search_reply reply;
					memset(&reply, 0, sizeof(reply));
					reply.search_nonce = query->session_id;
					void *gateway = handler->link;
					reply.query_identifier = 2;
					memcpy(reply.browser_summary, summary, sizeof(reply.browser_summary));
					s_network_address_and_port broadcast;
					broadcast.address_length = 4;
					broadcast.ipv4_address = NONE;
					broadcast.port = 1001;
					network_message_of_band_queue(gateway, (long)&broadcast, 3, sizeof(reply), &reply);
				}
			}
		}
	}
}

// Only the host processes join requests for its session.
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

/* The host answers a cancelled join with a join refusal that carries the outcome. */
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

/* A cancelled join gets reason 8 if the member leaves or the address is unknown or local.
   Reason 9 means the host could not remove the member. */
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

// A host refusal closes a pending join in state 1 or confirms its cancellation in state 2.
// @retail 0x94220
void __stdcall network_message_handler_handle_join_refuse(c_session_message_dispatcher *handler, const s_network_address_and_port *address, const s_session_id *message)
{
	c_network_game_session *session = network_session_manager_find_session(handler->session_manager, message);
	if (session)
	{
		if (network_session_channel_is_host_address(session, address))
		{
			// The repeated host address check matches the original's code.
			if (network_session_channel_is_host_address(session, address))
				network_session_close(session);
		}
		else if (network_session_address_is_leaving_host(session, address))
		{
			network_session_handle_join_abort_reply(session, address);
		}
	}
}

// The host uses the sender's address to identify the departing machine and ignores its own address.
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

// In state 4 the departing machine waits for the host to confirm the departure before closing.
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

// Only the chosen successor takes over when the current host confirms the handoff.
// @retail 0x943d0
void c_session_message_dispatcher::handle_host_transition(const s_session_id *message, long remote_index)
{
	c_network_game_session *session = network_session_manager_find_session(session_manager, message);
	if (session && network_session_channel_is_host(session, remote_index) && session->pending_host_index == session->current_member)
		network_session_become_host(session, session->type == 4);
}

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

/* A 0x30-byte decline can identify the current host. The dispatcher leaves that part empty. */
struct s_peer_decline_message
{
	s_session_id session_id;
	byte unknown08[0x30 - 8];
};

// If the session is missing or cannot accept the channel, the dispatcher sends a decline on it.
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

struct s_member_identity_bytes
{
	byte bytes[0x24];
};

/* The 0x34-byte election refusal can include the identity of the host this machine recognizes. */
struct s_network_message_peer_reply
{
	s_session_id session_id;
	long reason;
	bool has_identity;
	s_member_identity_bytes identity;
};

// The session can handle an election without a reply. An unknown session always returns reason 1.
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

// @retail 0x945f0
void c_session_message_dispatcher::handle_time_synchronize(const s_session_id *message, const s_network_address_and_port *address)
{
	c_network_game_session *session = network_session_manager_find_session(session_manager, message);
	if (session)
		network_session_handle_time_synchronize(message, session, address);
}

// Peers accept changes to the roster only on the host's channel.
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

// The host publishes settings to peers. Peers send requests for changes in the opposite direction.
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

/* Each simulation channel has a view of the remote machine. Types 1 and 3 face the host and
   types 2 and 4 face a client. Types 1 and 2 exchange updates for every simulation tick. */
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

/* Outside an active simulation the dispatcher ignores messages for every view. */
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

// @retail 0x94a10
void c_session_message_dispatcher::handle_join_data_begin(const s_network_message_join_data_begin *message, long channel_index)
{
	c_simulation_view *view = simulation_get_view_by_channel(channel_index);
	if (view && view->type == 1)
		view->join_data_begin(message->starting_update_number);
}

// The channel supplies the payload length separately from the size in the eight-byte join header.
// @retail 0x94a50
void c_session_message_dispatcher::handle_join_data(long channel_index, const s_network_message_join_data *message, long data_size, const byte *data)
{
	c_simulation_view *view = simulation_get_view_by_channel(channel_index);
	if (data_size == message->size && view && view->type == 1)
		view->join_data_receive(message->offset, data, message->size);
}

// @retail 0x94aa0
void c_session_message_dispatcher::handle_baseline_update(const s_network_message_baseline_update *message, long channel_index)
{
	c_simulation_view *view = simulation_get_view_by_channel(channel_index);
	if (view && view->type == 3)
		view->baseline_update(message->id, message->sequence, (const s_input_update *)message->data);
}

/* A refusal or close notice applies only to the connection with the matching local sequence number. */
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

/* Refusal reasons 3, 4 and 7 leave the connection open. The others close it with reason 5. */
static __forceinline void connect_refusal_close_connection(s_connection_refusal const *refusal, s_link_connection *connection)
{
	switch (refusal->reason)
	{
	case 0:
	case 1:
	case 2:
	case 5:
	case 6:
		link_connection_close(connection, 5);
		break;
	case 3:
	case 4:
	case 7:
		break;
	default:
		__assume(0);
	}
}

// Reasons 3, 4 and 7 let the handshake continue. The other refusals close the connection with reason 5.
static __forceinline void link_connection_close_when_refused(s_link_connection *connection, long reason)
{
	switch (reason)
	{
	case 0:
	case 1:
	case 2:
	case 5:
	case 6:
		link_connection_close(connection, 5);
		break;
	case 3:
	case 4:
	case 7:
		break;
	default:
		__assume(0);
	}
}

// An established connection ignores refusals even when the sequence number matches.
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

// In state 4 or later, a changed remote sequence restarts the handshake at the same address.
// Close reason 6 suppresses the close notice for an established connection.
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

/* Session and simulation messages require an established connection (state 5).
   The handshake itself can arrive on the channel before it reaches that state. */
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

/* Out-of-band messages arrive with a sender address. Discovery and join requests need no channel.
   Connection replies and close notices use the address to find the corresponding connection. */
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
