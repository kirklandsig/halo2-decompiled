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
#include "system_link_globals.h"
#include "network_lifecycle.h"
#include "session_message_dispatch.h"
#include "network_session_host_and_peers.h"
#include "out_of_band_packets.h"
#include "network_session_player_add.h"
#include "session_search_lists.h"
#include "session_channel_observer.h"
#include "link_endpoints_and_routes.h"
#include "party_and_match_sessions.h"
#include "network_session_browser_summary.h"
#include "network_session_codecs.h"
#include "network_session_leave_query.h"
#include "network_message_types.h"
#include "network_session_messages.h"
#include "simulation_world_and_updates.h"

// The dispatcher calls the connection address lookup out of line to match the original's code.
inline __declspec(noinline) bool link_connection_get_address(s_link_connection *connection, s_network_address_and_port *address);

/* While a system link search is active, session_id holds the random ID of this machine's search. */
s_network_link_globals g_network_link_globals;

// Endpoint zero carries connections to other machines (e_link_endpoint).
enum { _link_endpoint_connection = 0 };

// Network startup fills these fields through s_network_dispatch_context.
class c_session_message_dispatcher
{
public:
	void remove_leaving_member(const s_session_id *message, const s_network_address_and_port *address);
	void handle_session_disband(const s_session_id *message, const s_network_address_and_port *address);
	void handle_session_boot(const s_session_id *message, const s_network_address_and_port *address);
	void handle_host_handoff(const s_network_message_handoff *message, long remote_index);
	void handle_host_handoff_acknowledge(const s_network_message_handoff *message, long remote_index);
	void handle_host_decline(const s_session_id *message, long remote_index);
	void handle_peer_ready(const s_session_id *message, long remote_index);
	void handle_election_refuse(const s_session_id *message, const s_network_address_and_port *address);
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
	void handle_membership_update(const s_session_id *message, long remote_index);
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
	void handle_join_data(long channel_index, const struct s_network_message_join_data *message, long payload_size, const byte *payload);
	void handle_game_results(const struct s_network_message_game_results *message, long channel_index);

	bool initialized;
	byte pad_01[3];
	c_packet_link *packet_link;
	c_network_message_type_table *messages;
	s_network_message_gateway *gateway;
	s_network_observer *observer;
	s_network_session_list *session_manager;
};

// Search the party, the match and the session being joined. Only sessions with a key can match.
// @retail 0x75800
c_network_game_session *network_session_manager_find_session(s_network_session_list *manager, const s_session_id *session_id)
{
	c_network_game_session *found_session = NULL;
	for (dword i = 0; i < NUMBEROF(manager->sessions); i++)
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

// The pong repeats the identifier and the time of the ping.
// @retail 0x93f60
void network_message_reply_to_ping(const s_network_message_ping *request, c_session_message_dispatcher *handler, long address)
{
	s_network_message_pong reply;
	reply.identifier = request->identifier;
	reply.timestamp = request->timestamp;
	reply.state = k_pong_state;
	network_message_out_of_band_queue(handler->gateway, address, _network_message_type_pong, sizeof(reply), &reply);
}

// The echoed search ID lets the browser discard replies to earlier searches.
// @retail 0x940b0
void __stdcall network_message_handle_search_reply(const s_network_message_search_reply *message, const s_network_address_and_port *address)
{
	// Taking its address keeps the unused argument on the stack, as in the original. The browser reads the host
	// address from the description.
	const s_network_address_and_port *const *address_reference = &address;
	(void)*address_reference;
	if (message->version == k_session_query_version && g_network_link_globals.system_link.active)
	{
		s_session_id id = g_network_link_globals.system_link.session_id;
		if (memcmp(&message->search_id, &id, sizeof(s_session_id)) == 0)
			system_link_search_store_reply(message);
	}
}

// A host ignores its own search and broadcasts the party description for other searches.
// The reply echoes the search ID so the requesting browser can recognize it.
// @retail 0x93fa0
void __stdcall network_message_answer_search(c_session_message_dispatcher *handler, void const *message)
{
	s_network_message_session_query const *query = (s_network_message_session_query const *)message;
	if (query->version == k_session_query_version)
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
			// The browser summary uses whole 64-bit words on the stack to match the original's code.
			__int64 summary[(sizeof(s_session_description) + sizeof(__int64) - 1) / sizeof(__int64)];
			if (network_session_build_browser_summary((s_session_description *)summary))
			{
				if (g_transport_globals.initialized && g_transport_globals.started)
					transport_title_address_update();
				if (g_transport_and_bandwidth_globals.has_own_address)
				{
					s_network_message_search_reply reply;
					memset(&reply, 0, sizeof(reply));
					reply.search_id = query->session_id;
					void *gateway = handler->gateway;
					reply.version = k_session_query_version;
					memcpy(&reply.description, summary, sizeof(reply.description));
					s_network_address_and_port broadcast;
					broadcast.address_length = k_ipv4_address_length;
					broadcast.ipv4_address = NONE;
					broadcast.port = k_message_gateway_port;
					network_message_out_of_band_queue(gateway, (long)&broadcast, _network_message_type_broadcast_reply, sizeof(reply), &reply);
				}
			}
		}
	}
}

// Only the host processes join requests for its session.
// @retail 0x94100
void c_session_message_dispatcher::receive_session_join_request(const s_network_message_session_query *message, const s_network_address_and_port *address)
{
	if (message->version == k_session_query_version)
	{
		c_network_game_session *session = network_session_manager_find_session(session_manager, &message->session_id);
		if (session && session->is_session_host())
			network_session_handle_join_request(session, message, address);
	}
}

PRIVATE __forceinline void network_message_abort_reply_fill(s_network_message_join_refuse *reply, const s_session_id *message, long reason)
{
	memset(reply, 0, sizeof(*reply));
	reply->session_id = *message;
	reply->reason = reason;
}

/* The host identifies the joining machine by its address. The join-abort nonce goes unused here.
   The refusal reports whether removal succeeded. An unknown or local address counts as success. */
// @retail 0x94150
void network_message_handle_join_abort(c_session_message_dispatcher *handler, long address, const s_session_id *message)
{
	c_network_game_session *session = network_session_manager_find_session(handler->session_manager, message);
	if (session && network_session_is_established(session) && session->is_session_host())
	{
		long member_index = network_session_find_member_by_address(session, (const s_network_address_and_port *)address);
		bool success = true;
		if (member_index != NONE && member_index != session->local_member_index)
			success = network_session_member_leave(session, member_index);
		long reason;
		if (success)
			reason = _join_refusal_canceled;
		else
			reason = _join_refusal_cancel_failed;
		s_network_message_join_refuse reply;
		network_message_abort_reply_fill(&reply, message, reason);
		network_message_out_of_band_queue(handler->gateway, address, _network_message_type_join_refuse, sizeof(reply), &reply);
	}
}

// While joining or canceling a join, a refusal from the saved host address closes the session.
// Neither path examines the refusal reason.
// @retail 0x94220
void __stdcall network_message_end_refused_join(c_session_message_dispatcher *handler, const s_network_address_and_port *address,
	const s_session_id *message)
{
	c_network_game_session *session = network_session_manager_find_session(handler->session_manager, message);
	if (session)
	{
		if (network_session_channel_is_host_address(session, address))
		{
			// The original asks twice.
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
		if (member_index != NONE && member_index != session->local_member_index)
			network_session_member_leave(session, member_index);
	}
}

// The departing machine waits for the host to confirm the departure before closing.
// @retail 0x942d0
void __stdcall network_message_finish_leaving(c_session_message_dispatcher *handler, const s_session_id *message,
	const s_network_address_and_port *address)
{
	c_network_game_session *session = network_session_manager_find_session(handler->session_manager, message);
	if (session && network_session_has_begun_leaving(session) && session->state == _network_session_state_leaving &&
		network_session_find_member_by_address(session, address) == session->host_member_index)
	{
		network_session_close(session);
	}
}

// @retail 0x94350
void c_session_message_dispatcher::handle_host_handoff(const s_network_message_handoff *message, long remote_index)
{
	c_network_game_session *session = network_session_manager_find_session(session_manager, &message->session_id);
	if (session && network_session_channel_is_host(session, remote_index))
		network_session_handle_host_handoff(session, message);
}

// @retail 0x94380
void c_session_message_dispatcher::handle_host_handoff_acknowledge(const s_network_message_handoff *message, long remote_index)
{
	c_network_game_session *session = network_session_manager_find_session(session_manager, &message->session_id);
	if (session && network_session_is_established(session) && session->is_session_host())
		network_session_handle_host_handoff_acknowledge(session, remote_index, (const byte *)message);
}

// Only the chosen successor takes over when the current host confirms the handoff.
// @retail 0x943d0
void c_session_message_dispatcher::handle_host_transition(const s_session_id *message, long remote_index)
{
	c_network_game_session *session = network_session_manager_find_session(session_manager, message);
	if (session && network_session_channel_is_host(session, remote_index) &&
		session->pending_host_index == session->local_member_index)
		network_session_become_host(session, session->session_mode == _network_session_mode_in_game);
}

// @retail 0x94420
void c_session_message_dispatcher::handle_host_reestablish(const s_session_id *message, const s_network_address_and_port *address)
{
	c_network_game_session *session = network_session_manager_find_session(session_manager, message);
	if (session)
		network_session_handle_host_reestablish(session, address);
}

// @retail 0x94440
void c_session_message_dispatcher::handle_host_decline(const s_session_id *message, long remote_index)
{
	c_network_game_session *session = network_session_manager_find_session(session_manager, message);
	if (session)
		network_session_handle_host_decline(session, remote_index);
}

// @retail 0x94460
void c_session_message_dispatcher::handle_peer_ready(const s_session_id *message, long remote_index)
{
	c_network_game_session *session = network_session_manager_find_session(session_manager, message);
	if (session && session->is_session_host())
		network_session_handle_peer_ready(session, remote_index);
}

// A peer sends its own decline and can name the host. If no session handles the request,
// the dispatcher sends a decline with only the session ID filled in.
// @retail 0x944a0
void c_session_message_dispatcher::handle_peer_establish(const s_session_id *message, long remote_index)
{
	c_network_game_session *session = network_session_manager_find_session(session_manager, message);
	if (!session || !network_session_handle_peer_establish(session, remote_index))
	{
		s_network_message_host_decline reply;
		memset(&reply, 0, sizeof(reply));
		reply.session_id = *message;
		message_stream_queue_message(network_message_stream_get(link_connection_get(remote_index)->message_stream_index),
			_network_message_type_host_decline, sizeof(reply), &reply);
	}
}

// A true result suppresses the refusal. The session may have accepted the proposal,
// ignored it or sent a host-reestablish message of its own.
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
		reason = _election_refusal_no_session;
	if (skip_reply)
		return;
	s_network_message_election_refuse reply;
	memset(&reply, 0, sizeof(reply));
	reply.session_id = *message;
	reply.reason = reason;
	reply.has_identity = has_identity;
	if (has_identity)
		reply.identity = identity;
	network_message_out_of_band_queue(gateway, (long)address, _network_message_type_election_refuse, sizeof(reply), &reply);
}

// @retail 0x945d0
void c_session_message_dispatcher::handle_election_refuse(const s_session_id *message, const s_network_address_and_port *address)
{
	c_network_game_session *session = network_session_manager_find_session(session_manager, message);
	if (session)
		network_session_handle_election_refuse(session, address);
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
void c_session_message_dispatcher::handle_membership_update(const s_session_id *message, long remote_index)
{
	c_network_game_session *session = network_session_manager_find_session(session_manager, message);
	if (session && network_session_channel_is_host(session, remote_index))
		network_session_handle_membership_update(session, message);
}

// @retail 0x94640
void c_session_message_dispatcher::handle_peer_properties(const s_network_message_peer_properties *message, long remote_index)
{
	c_network_game_session *session = network_session_manager_find_session(session_manager, &message->session_id);
	if (session && session->is_session_host())
		network_session_handle_peer_properties(session, remote_index, message);
}

// @retail 0x94680
void c_session_message_dispatcher::handle_delegate_leader(const s_network_message_peer_identity *message, long remote_index)
{
	c_network_game_session *session = network_session_manager_find_session(session_manager, &message->session_id);
	if (session && session->is_session_host())
		network_session_handle_delegate_leader(session, remote_index, message);
}

// @retail 0x946c0
void c_session_message_dispatcher::handle_boot_machine(const s_network_message_peer_identity *message, long remote_index)
{
	c_network_game_session *session = network_session_manager_find_session(session_manager, &message->session_id);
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
	c_network_game_session *session = network_session_manager_find_session(session_manager, &message->session_id);
	if (session && network_session_channel_is_host(session, remote_index))
		network_session_handle_player_refuse(session, message, remote_index);
}

// @retail 0x94780
void c_session_message_dispatcher::handle_player_remove(const s_network_message_player_remove *message, long remote_index)
{
	c_network_game_session *session = network_session_manager_find_session(session_manager, &message->session_id);
	if (session && session->is_session_host())
		network_session_handle_player_remove(session, remote_index, message);
}

// @retail 0x947c0
void c_session_message_dispatcher::handle_player_properties(const s_network_message_player_properties *message, long remote_index)
{
	c_network_game_session *session = network_session_manager_find_session(session_manager, &message->session_id);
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
	c_network_game_session *session = network_session_manager_find_session(session_manager, &message->session_id);
	if (session && session->is_session_host())
		network_session_handle_parameters_request(message, session, remote_index);
}

// @retail 0x94870
void c_session_message_dispatcher::handle_countdown_timer(const s_network_message_countdown_timer *message, long remote_index)
{
	c_network_game_session *session = network_session_manager_find_session(session_manager, &message->session_id);
	if (session && session->is_session_host())
		network_session_handle_countdown_timer(message, session, remote_index);
}

// @retail 0x948c0
void c_session_message_dispatcher::handle_mode_acknowledge(const s_network_message_mode_acknowledge *message, long remote_index)
{
	c_network_game_session *session = network_session_manager_find_session(session_manager, &message->session_id);
	if (session && network_session_is_established(session) && session->is_session_host())
		network_session_handle_mode_acknowledge(session, message, remote_index);
}

/* Each simulation channel has a view of the remote machine. */
c_simulation_view *simulation_world_find_view_by_connection(c_simulation_world_state *world, long channel_index);

#define SIMULATION_WORLD ((c_simulation_world_state *)g_simulation_shared_game)

struct s_view_establishment_state
{
	long state;
	long state_id;
};

struct s_view_player_masks
{
	dword player_mask;
	dword valid_mask;
	t_player_key keys[MAXIMUM_PLAYERS_PER_SESSION];
};

/* A client's actions for one tick. It also tells which update of the host it has last carried out. */
struct s_network_message_player_update
{
	long action_sequence;
	long acknowledged_update;
	bool is_out_of_sync;
	byte unknown09[3];
	dword controller_mask;
	s_simulation_player_state states[MAXIMUM_PLAYERS_PER_MACHINE];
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

struct s_network_message_game_results
{
	long view_id;
	long sequence;
	byte update[1];
};

/* Outside an active simulation the dispatcher ignores messages for every view. */
static inline c_simulation_view *simulation_get_view_by_channel(long channel_index)
{
	c_simulation_view *view = NULL;
	if (g_simulation_initialized && SIMULATION_WORLD->state)
		view = simulation_world_find_view_by_connection(SIMULATION_WORLD, channel_index);
	return view;
}

// @retail 0x94910
void c_session_message_dispatcher::handle_view_establishment(const s_view_establishment_state *message, long channel_index)
{
	c_simulation_view *view = simulation_get_view_by_channel(channel_index);
	if (view)
		view->handle_establishment(message->state, message->state_id);
}

// @retail 0x94940
void c_session_message_dispatcher::handle_player_acknowledge(const s_view_player_masks *message, long channel_index)
{
	c_simulation_view *view = simulation_get_view_by_channel(channel_index);
	if (view && ((1 << view->type) & (1 << _view_synchronous_client | 1 << _view_distributed_client)))
		view->update_player_mask(message->player_mask, message->valid_mask, message->keys);
}

// @retail 0x94990
void c_session_message_dispatcher::handle_synchronous_update(const s_simulation_block_data *message, long channel_index)
{
	c_simulation_view *view = simulation_get_view_by_channel(channel_index);
	if (view && view->type == _view_synchronous_authority)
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
	if (view && view->type == _view_synchronous_client)
		view->handle_player_update(message->is_out_of_sync, message->action_sequence, message->acknowledged_update,
			message->controller_mask, message->states);
}

// @retail 0x94a10
void c_session_message_dispatcher::handle_join_data_begin(const s_network_message_join_data_begin *message, long channel_index)
{
	c_simulation_view *view = simulation_get_view_by_channel(channel_index);
	if (view && view->type == _view_synchronous_authority)
		view->join_data_begin(message->starting_update_number);
}

// Check the payload length against the size in the eight-byte header. A zero size ends the
// transfer, with the total compressed size in offset.
// @retail 0x94a50
void c_session_message_dispatcher::handle_join_data(long channel_index, const s_network_message_join_data *message, long payload_size, const byte *payload)
{
	c_simulation_view *view = simulation_get_view_by_channel(channel_index);
	if (payload_size == message->size && view && view->type == _view_synchronous_authority)
		view->join_data_receive(message->offset, payload, message->size);
}

// @retail 0x94aa0
void c_session_message_dispatcher::handle_game_results(const s_network_message_game_results *message, long channel_index)
{
	c_simulation_view *view = simulation_get_view_by_channel(channel_index);
	if (view && view->type == _view_distributed_authority)
		view->baseline_update(message->view_id, message->sequence, (const s_game_results_update *)message->update);
}

#define CONNECTION(index) (&((s_link_connection *)g_link_connections)[index])
// Some refusals leave the connection open so the handshake can continue. No machine gives the reasons 0, 2, 5, 6 and 7.
static __forceinline void link_connection_close_refused(s_link_connection *connection, long reason)
{
	switch (reason)
	{
	case _connect_refusal_close_0:
	case _connect_refusal_invalid_request:
	case _connect_refusal_close_2:
	case _connect_refusal_close_5:
	case _connect_refusal_close_6:
		link_connection_close(connection, _link_connection_close_reason_refused);
		break;
	case _connect_refusal_unknown_machine:
	case _connect_refusal_address_not_ready:
	case _connect_refusal_keep_open_7:
		break;
	default:
		__assume(0);
	}
}

// An established connection ignores refusals even when the sequence number matches.
// @retail 0x94ae0
void network_message_handle_connect_refuse(long connection_index, const s_network_message_connect_refuse *message)
{
	s_link_connection *connection = CONNECTION(connection_index);
	long state = connection->state;
	if (state > _link_connection_state_closed && state != _link_connection_state_established)
	{
		// Reuse the state local for the sequence and refusal reason as in the original.
		state = connection->local_sequence;
		if (state == message->receiver_sequence)
		{
			state = message->reason;
			link_connection_close_refused(connection, state);
		}
	}
}

// A new sequence from the peer restarts our connection at the same address.
// @retail 0x94b40
void network_message_handle_connect_establish(long connection_index, const s_network_message_connect_establish *message)
{
	s_link_connection *connection = CONNECTION(connection_index);
	long state = connection->state;
	if (state > _link_connection_state_closed && connection->local_sequence == message->receiver_sequence)
	{
		if (state >= _link_connection_state_establishing && connection->remote_sequence != message->sender_sequence)
		{
			s_network_address_and_port address;
			link_connection_get_address(connection, &address);
			link_connection_close(connection, _link_connection_close_reason_replaced);
			link_connection_connect(&address, connection, false);
		}
		link_connection_establish(connection, message->sender_sequence);
	}
}

// @retail 0x94bb0
void network_message_handle_connect_closed(long connection_index, const s_network_message_connect_closed *message)
{
	s_link_connection *connection = CONNECTION(connection_index);
	if (connection->state > _link_connection_state_closed && connection->local_sequence == message->receiver_sequence)
		link_connection_close(connection, _link_connection_close_reason_closed_by_peer);
}

/* channel_index is the link connection ID. Session handlers receive it as remote_index
   and the observer maps it to a channel of that session.
   Only connect-establish is handled before the connection is established. */
// @retail 0x93aa0
void c_session_message_dispatcher::dispatch_connection_message(
	long channel_index, long message_type, long message_size, const void *message)
{
	s_link_connection *connection = CONNECTION(channel_index);
	s_network_address_and_port address;
	switch (message_type)
	{
	// Leaving and closing a session. A departure, disband or boot identifies the sender by address.
	case _network_message_type_leave_session:
		if (connection->state == _link_connection_state_established && link_connection_get_address(connection, &address))
			remove_leaving_member((const s_session_id *)message, &address);
		return;
	case _network_message_type_session_disband:
		if (connection->state == _link_connection_state_established && link_connection_get_address(connection, &address))
			handle_session_disband((const s_session_id *)message, &address);
		return;
	case _network_message_type_session_boot:
		if (connection->state == _link_connection_state_established && link_connection_get_address(connection, &address))
			handle_session_boot((const s_session_id *)message, &address);
		return;

	// Transfer the host role and establish channels to the new host.
	case _network_message_type_host_handoff:
		if (connection->state == _link_connection_state_established)
			handle_host_handoff((const s_network_message_handoff *)message, channel_index);
		return;
	case _network_message_type_peer_handoff:
		if (connection->state == _link_connection_state_established)
			handle_host_handoff_acknowledge((const s_network_message_handoff *)message, channel_index);
		return;
	case _network_message_type_host_transition:
		if (connection->state == _link_connection_state_established)
			handle_host_transition((const s_session_id *)message, channel_index);
		return;
	case _network_message_type_host_reestablish:
		if (connection->state == _link_connection_state_established && link_connection_get_address(connection, &address))
			handle_host_reestablish((const s_session_id *)message, &address);
		return;
	case _network_message_type_host_decline:
		if (connection->state == _link_connection_state_established)
			handle_host_decline((const s_session_id *)message, channel_index);
		return;
	case _network_message_type_peer_reestablish:
		if (connection->state == _link_connection_state_established)
			handle_peer_ready((const s_session_id *)message, channel_index);
		return;
	case _network_message_type_peer_establish:
		if (connection->state == _link_connection_state_established)
			handle_peer_establish((const s_session_id *)message, channel_index);
		return;

	// Peers can also elect a replacement after losing contact with the host.
	case _network_message_type_election:
		if (connection->state == _link_connection_state_established && link_connection_get_address(connection, &address))
			handle_election((const s_session_id *)message, &address);
		return;
	case _network_message_type_election_refuse:
		if (connection->state == _link_connection_state_established && link_connection_get_address(connection, &address))
			handle_election_refuse((const s_session_id *)message, &address);
		return;
	// The members and players of the session. The host coordinates changes to the roster and the leader.
	case _network_message_type_membership_update:
		if (connection->state == _link_connection_state_established)
			handle_membership_update((const s_session_id *)message, channel_index);
		return;
	case _network_message_type_peer_properties:
		if (connection->state == _link_connection_state_established)
			handle_peer_properties((const s_network_message_peer_properties *)message, channel_index);
		return;
	case _network_message_type_delegate_leader:
		if (connection->state == _link_connection_state_established)
			handle_delegate_leader((const s_network_message_peer_identity *)message, channel_index);
		return;
	case _network_message_type_boot_machine:
		if (connection->state == _link_connection_state_established)
			handle_boot_machine((const s_network_message_peer_identity *)message, channel_index);
		return;
	case _network_message_type_player_add:
		if (connection->state == _link_connection_state_established)
			handle_player_add((const s_session_id *)message, channel_index);
		return;
	case _network_message_type_player_refuse:
		if (connection->state == _link_connection_state_established)
			handle_player_refuse((const s_network_message_player_refuse *)message, channel_index);
		return;
	case _network_message_type_player_remove:
		if (connection->state == _link_connection_state_established)
			handle_player_remove((const s_network_message_player_remove *)message, channel_index);
		return;
	case _network_message_type_player_properties:
		if (connection->state == _link_connection_state_established)
			handle_player_properties((const s_network_message_player_properties *)message, channel_index);
		return;

	// Exchange lobby settings and countdown decisions.
	case _network_message_type_parameters_update:
		if (connection->state == _link_connection_state_established)
			handle_parameters_update((const s_session_id *)message, channel_index);
		return;
	case _network_message_type_parameters_request:
		if (connection->state == _link_connection_state_established)
			handle_parameters_request((const s_network_message_parameters_request *)message, channel_index);
		return;
	case _network_message_type_countdown_timer:
		if (connection->state == _link_connection_state_established)
			handle_countdown_timer((const s_network_message_countdown_timer *)message, channel_index);
		return;
	case _network_message_type_mode_acknowledge:
		if (connection->state == _link_connection_state_established)
			handle_mode_acknowledge((const s_network_message_mode_acknowledge *)message, channel_index);
		return;
	// The simulation of the game. It identifies each remote view by its channel.
	case _network_message_type_view_establishment:
		if (connection->state == _link_connection_state_established)
			handle_view_establishment((const s_view_establishment_state *)message, channel_index);
		return;
	case _network_message_type_player_acknowledge:
		if (connection->state == _link_connection_state_established)
			handle_player_acknowledge((const s_view_player_masks *)message, channel_index);
		return;
	case _network_message_type_synchronous_update:
		if (connection->state == _link_connection_state_established)
			handle_synchronous_update((const s_simulation_block_data *)message, channel_index);
		return;
	case _network_message_type_synchronous_actions:
		if (connection->state == _link_connection_state_established)
			handle_player_update((const s_network_message_player_update *)message, channel_index);
		return;
	case _network_message_type_synchronous_join:
		if (connection->state == _link_connection_state_established)
			handle_join_data_begin((const s_network_message_join_data_begin *)message, channel_index);
		return;
	case _network_message_type_game_results:
		if (connection->state == _link_connection_state_established)
			handle_game_results((const s_network_message_game_results *)message, channel_index);
		return;
	// The connection itself. The handshake can finish before the channel accepts session traffic.
	case _network_message_type_connect_establish:
		network_message_handle_connect_establish(channel_index, (const s_network_message_connect_establish *)message);
		return;

	// Separate the join fragment from its header before checking its size.
	case _network_message_type_synchronous_gamestate:
		if (connection->state == _link_connection_state_established)
			handle_join_data(channel_index, (const s_network_message_join_data *)message,
				message_size - sizeof(s_network_message_join_data),
				(const byte *)message + sizeof(s_network_message_join_data));
		return;
	case _network_message_type_test:
		return;
	}
}

/* Out-of-band messages arrive with a sender address. Discovery and join requests need no channel.
   Connection replies and close notices use the address to find the corresponding connection. */
// @retail 0x938e0
void c_session_message_dispatcher::dispatch_message_from_address(
	const s_network_address_and_port *address, long message_type, const void *message)
{
	long connection_index;
	switch (message_type)
	{
	// Discovery can start before either machine has a session.
	case _network_message_type_ping:
		network_message_reply_to_ping((const s_network_message_ping *)message, this, (long)address);
		return;
	case _network_message_type_broadcast_search:
		network_message_answer_search(this, message);
		return;
	case _network_message_type_broadcast_reply:
		network_message_handle_search_reply((const s_network_message_search_reply *)message, address);
		return;

	// The observer decides whether to accept a new connection.
	case _network_message_type_connect_request:
		network_observer_answer_connect_request(observer, address, message);
		return;

	// Join and leave messages use the address to identify the peer.
	case _network_message_type_join_request:
		receive_session_join_request((const s_network_message_session_query *)message, address);
		return;
	case _network_message_type_join_abort:
		network_message_handle_join_abort(this, (long)address, (const s_session_id *)message);
		return;
	case _network_message_type_join_refuse:
		network_message_end_refused_join(this, address, (const s_session_id *)message);
		return;
	case _network_message_type_leave_acknowledge:
		network_message_finish_leaving(this, (const s_session_id *)message, address);
		return;
	case _network_message_type_session_disband:
		handle_session_disband((const s_session_id *)message, address);
		return;
	case _network_message_type_session_boot:
		handle_session_boot((const s_session_id *)message, address);
		return;
	case _network_message_type_election:
		handle_election((const s_session_id *)message, address);
		return;
	case _network_message_type_election_refuse:
		handle_election_refuse((const s_session_id *)message, address);
		return;
	case _network_message_type_time_synchronize:
		handle_time_synchronize((const s_session_id *)message, address);
		return;
	case _network_message_type_host_reestablish:
		handle_host_reestablish((const s_session_id *)message, address);
		return;
	case _network_message_type_leave_session:
		remove_leaving_member((const s_session_id *)message, address);
		return;

	// Look up the existing connection before acting on a reply.
	case _network_message_type_connect_refuse:
		connection_index = network_link_find_connection(packet_link, _link_endpoint_connection, address);
		if (connection_index != NONE)
			network_message_handle_connect_refuse(connection_index, (const s_network_message_connect_refuse *)message);
		return;
	case _network_message_type_connect_establish:
		connection_index = network_link_find_connection(packet_link, _link_endpoint_connection, address);
		if (connection_index != NONE)
			network_message_handle_connect_establish(connection_index, (const s_network_message_connect_establish *)message);
		return;
	case _network_message_type_connect_closed:
		connection_index = network_link_find_connection(packet_link, _link_endpoint_connection, address);
		if (connection_index != NONE)
			network_message_handle_connect_closed(connection_index, (const s_network_message_connect_closed *)message);
		return;
	default:
		break;
	}
}
