// @flags /O2 /Gr
/* The dispatcher handles discovery and connection requests and routes session messages by session ID
   and simulation updates by the connection they arrive on.
   Start at dispatch_message_from_address and dispatch_connection_message at the end. */

#include "transport_and_bandwidth.h"
#include "base_definitions.h"
#include <string.h>
#include "globals.h"
#include "network_session_records.h"
#include "link_connection.h"
#include "network_address_checks.h"
#include "session_states.h"
#include "simulation_message_records.h"
#include "simulation_message_codecs.h"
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
#include "network_session_state_queries.h"

// Copies the connection's address and returns true if the slot has an address.
// A closed connection keeps its last address. A free or newly allocated slot returns false.
// The dispatcher calls the connection address lookup out of line to match the original's code.
inline __declspec(noinline) bool link_connection_get_address(s_link_connection *connection, s_network_address_and_port *address);

/* While a search over System Link, the local network, is active, system_link.search_id holds its random ID. */
s_network_link_globals g_network_link_globals;

// Endpoint zero carries connections to other machines (e_link_endpoint in link_endpoints_and_routes.cpp).
enum { _link_endpoint_connection = 0 };

// Looks up a session by ID among the party, the match and the session being joined.
// Only sessions with a key can match.
// @retail 0x75800
c_network_game_session *network_session_manager_find_session(s_network_session_list *session_list, const s_session_id *session_id)
{
	c_network_game_session *found_session = NULL;
	for (dword i = 0; i < NUMBEROF(session_list->sessions); i++)
	{
		c_network_game_session *session = session_list->sessions[i];
		s_session_id id;
		if (session && network_session_get_key(session, &id, NULL, NULL, NULL))
		{
			if (memcmp(&id, session_id, sizeof(s_session_id)) == 0)
			{
				found_session = session_list->sessions[i];
				break;
			}
		}
	}
	return found_session;
}

// Answers a ping with a pong that repeats its identifier and time.
// @retail 0x93f60
void network_message_reply_to_ping(const s_network_message_ping *request, c_session_message_dispatcher *handler, long address)
{
	s_network_message_pong reply;
	reply.identifier = request->identifier;
	reply.timestamp = request->timestamp;
	reply.state = k_pong_state;
	network_message_out_of_band_queue(handler->gateway, address, _network_message_type_pong, sizeof(reply), &reply);
}

// Stores a host's reply to a System Link search for the session browser. The reply must have this version and the ID
// of the active search, which the host echoes. This discards replies to earlier searches.
// @retail 0x940b0
void __stdcall network_message_handle_search_reply(const s_network_message_search_reply *message, const s_network_address_and_port *address)
{
	// Taking its address keeps the unused argument on the stack, as in the original. The browser reads the host
	// address from the description.
	const s_network_address_and_port *const *address_reference = &address;
	(void)*address_reference;
	if (message->version == k_session_query_version && g_network_link_globals.system_link.active)
	{
		s_session_id id = g_network_link_globals.system_link.search_id;
		if (memcmp(&message->search_id, &id, sizeof(s_session_id)) == 0)
			system_link_search_store_reply(message);
	}
}

// Answers a System Link search if this machine hosts a party there. The party's description goes out as a broadcast.
// The reply echoes the search ID so the requesting browser can recognize it. A host ignores its own search.
// @retail 0x93fa0
void __stdcall network_message_answer_search(c_session_message_dispatcher *handler, void const *message)
{
	s_network_message_session_query const *query = (s_network_message_session_query const *)message;
	if (query->version == k_session_query_version)
	{
		bool own_query = false;
		if (g_network_link_globals.system_link.active)
		{
			s_session_id active_nonce = g_network_link_globals.system_link.search_id;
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
					broadcast.ipv4_address = NONE;	/* every machine */
					broadcast.port = k_message_gateway_port;
					network_message_out_of_band_queue(gateway, (long)&broadcast, _network_message_type_broadcast_reply, sizeof(reply), &reply);
				}
			}
		}
	}
}

// Passes a join request to the session it names if this machine is the host. message points to the header of
// a full s_network_message_join_request.
// @retail 0x94100
void c_session_message_dispatcher::receive_session_join_request(const s_network_message_session_query *message, const s_network_address_and_port *address)
{
	if (message->version == k_session_query_version)
	{
		c_network_game_session *session = network_session_manager_find_session(session_list, &message->session_id);
		if (session && session->is_session_host())
			network_session_handle_join_request(session, message, address);
	}
}

// Fills in the session ID and the outcome of a canceled join for the reply.
PRIVATE __forceinline void network_message_abort_reply_fill(s_network_message_join_refuse *reply, const s_session_id *message, long reason)
{
	memset(reply, 0, sizeof(*reply));
	reply->session_id = *message;
	reply->reason = reason;
}

/* Tries to remove a machine that cancels its join and reports the result in a join refusal.
   Only the host of an established session replies. It identifies the machine by address and ignores
   the nonce, the join's random number that the message repeats. An unknown or local address counts as success. */
// @retail 0x94150
void network_message_handle_join_abort(c_session_message_dispatcher *handler, long address, const s_session_id *message)
{
	c_network_game_session *session = network_session_manager_find_session(handler->session_list, message);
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

// Closes the session when the host refuses this machine's join or answers its request to cancel the join.
// The reply must come from the host address saved when the join began.
// Neither path examines the refusal reason. Even a failed cancellation ends the local session.
// @retail 0x94220
void __stdcall network_message_end_refused_join(c_session_message_dispatcher *handler, const s_network_address_and_port *address,
	const s_session_id *message)
{
	c_network_game_session *session = network_session_manager_find_session(handler->session_list, message);
	if (session)
	{
		if (network_session_address_is_joining_host(session, address))
		{
			// The original asks twice.
			if (network_session_address_is_joining_host(session, address))
				network_session_close(session);
		}
		else if (network_session_address_is_leaving_host(session, address))
		{
			network_session_handle_join_abort_reply(session, address);
		}
	}
}

// Handles a machine's request to leave a session this machine hosts. The sender's address identifies it.
// The host ignores its own address. During a host handoff the machine can stay on the roster.
// @retail 0x94270
void c_session_message_dispatcher::remove_leaving_member(const s_session_id *message, const s_network_address_and_port *address)
{
	c_network_game_session *session = network_session_manager_find_session(session_list, message);
	if (session && session->is_session_host())
	{
		long member_index = network_session_find_member_by_address(session, address);
		if (member_index != NONE && member_index != session->local_member_index)
			network_session_member_leave(session, member_index);
	}
}

// Closes a session that this machine is leaving when the host confirms the departure. Without an answer
// network_session_update_leaving_timeout closes it after a wait.
// @retail 0x942d0
void __stdcall network_message_finish_leaving(c_session_message_dispatcher *handler, const s_session_id *message,
	const s_network_address_and_port *address)
{
	c_network_game_session *session = network_session_manager_find_session(handler->session_list, message);
	if (session && network_session_has_begun_leaving(session) && session->state == _network_session_state_leaving &&
		network_session_find_member_by_address(session, address) == session->host_member_index)
	{
		network_session_close(session);
	}
}

// Most of the handlers from here on find the session named in the message and check who sent it.
// The session does the work. Handlers that check the host by connection require the host's connection.
// Others, such as the clock exchange handler, pass the sender's address to the session for the check.
// A message to the host is ignored elsewhere.
// Some messages contain only a session ID. For elections, clock exchanges, roster updates,
// player additions and settings updates, the caller must supply the full message.
// The dispatcher passes a pointer to its first field, the session ID, on to the session.

// Passes the proposed successor to the session only if the message arrives on the host's connection.
// The machines answer the proposal before the host gives up control.
// @retail 0x94350
void c_session_message_dispatcher::handle_host_handoff(const s_network_message_handoff *message, long connection_index)
{
	c_network_game_session *session = network_session_manager_find_session(session_list, &message->session_id);
	if (session && network_session_channel_is_host(session, connection_index))
		network_session_handle_host_handoff(session, message);
}

// Passes a peer's agreement to the proposed successor to the host's session.
// @retail 0x94380
void c_session_message_dispatcher::handle_host_handoff_acknowledge(const s_network_message_handoff *message, long connection_index)
{
	c_network_game_session *session = network_session_manager_find_session(session_list, &message->session_id);
	if (session && network_session_is_established(session) && session->is_session_host())
		network_session_handle_host_handoff_acknowledge(session, connection_index, (const byte *)message);
}

// Makes this machine the host when the current host confirms the handoff and this machine is the chosen successor.
// @retail 0x943d0
void c_session_message_dispatcher::handle_host_transition(const s_session_id *message, long connection_index)
{
	c_network_game_session *session = network_session_manager_find_session(session_list, message);
	if (session && network_session_channel_is_host(session, connection_index) &&
		session->pending_host_index == session->local_member_index)
		network_session_become_host(session, session->session_mode == _network_session_mode_in_game);
}

// Passes on a machine's announcement that it is the host.
// A new host announces the change. The current host can also answer an election this way.
// @retail 0x94420
void c_session_message_dispatcher::handle_host_reestablish(const s_session_id *message, const s_network_address_and_port *address)
{
	c_network_game_session *session = network_session_manager_find_session(session_list, message);
	if (session)
		network_session_handle_host_reestablish(session, address);
}

// Tells the session that the sender declines to act as host.
// A machine can decline a request to establish a channel. An outgoing host can also name its successor.
// @retail 0x94440
void c_session_message_dispatcher::handle_host_decline(const s_session_id *message, long connection_index)
{
	c_network_game_session *session = network_session_manager_find_session(session_list, message);
	if (session)
		network_session_handle_host_decline(session, connection_index);
}

// Tells the new host that a peer has connected to it again after a change of host.
// @retail 0x94460
void c_session_message_dispatcher::handle_peer_ready(const s_session_id *message, long connection_index)
{
	c_network_game_session *session = network_session_manager_find_session(session_list, message);
	if (session && session->is_session_host())
		network_session_handle_peer_ready(session, connection_index);
}

// Passes a peer's request to establish a channel to the session.
// A peer queues its own decline and can name the host. If no session handles the request,
// the dispatcher queues a decline with only the session ID filled in.
// @retail 0x944a0
void c_session_message_dispatcher::handle_peer_establish(const s_session_id *message, long connection_index)
{
	c_network_game_session *session = network_session_manager_find_session(session_list, message);
	if (!session || !network_session_handle_peer_establish(session, connection_index))
	{
		s_network_message_host_decline reply;
		memset(&reply, 0, sizeof(reply));
		reply.session_id = *message;
		message_stream_queue_message(network_message_stream_get(link_connection_get(connection_index)->message_stream_index),
			_network_message_type_host_decline, sizeof(reply), &reply);
	}
}

// Passes a host election proposal to the session and queues a refusal if the session is missing or returns false.
// A true result can mean the session accepted the proposal, ignored it or queued its own host-reestablish message.
// @retail 0x94520
void c_session_message_dispatcher::handle_election(const s_session_id *message, const s_network_address_and_port *address)
{
	s_member_identity_bytes identity;
	c_network_game_session *session = network_session_manager_find_session(session_list, message);
	long reason = 0;
	bool has_identity = false;
	bool skip_refusal = false;
	if (session)
	{
		if (network_session_handle_election(session, address, message, &reason, &has_identity, (s_session_member_identity *)&identity))
			skip_refusal = true;
	}
	else
		reason = _election_refusal_no_session;
	if (skip_refusal)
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

// Tells the session which machine refused the election, using the sender's address.
// @retail 0x945d0
void c_session_message_dispatcher::handle_election_refuse(const s_session_id *message, const s_network_address_and_port *address)
{
	c_network_game_session *session = network_session_manager_find_session(session_list, message);
	if (session)
		network_session_handle_election_refuse(session, address);
}

// Passes on either half of a clock exchange between the host and a member.
// @retail 0x945f0
void c_session_message_dispatcher::handle_time_synchronize(const s_session_id *message, const s_network_address_and_port *address)
{
	c_network_game_session *session = network_session_manager_find_session(session_list, message);
	if (session)
		network_session_handle_time_synchronize(message, session, address);
}

// Passes the host's changes to the roster to the session. Peers accept them only on the host's connection.
// @retail 0x94610
void c_session_message_dispatcher::handle_membership_update(const s_session_id *message, long connection_index)
{
	c_network_game_session *session = network_session_manager_find_session(session_list, message);
	if (session && network_session_channel_is_host(session, connection_index))
		network_session_handle_membership_update(session, message);
}

// Passes a machine's settings to the host's session. Here and in the next three handlers,
// the connection identifies the sender.
// @retail 0x94640
void c_session_message_dispatcher::handle_peer_properties(const s_network_message_peer_properties *message, long connection_index)
{
	c_network_game_session *session = network_session_manager_find_session(session_list, &message->session_id);
	if (session && session->is_session_host())
		network_session_handle_peer_properties(session, connection_index, message);
}

// Passes a request for a new session leader to the host.
// @retail 0x94680
void c_session_message_dispatcher::handle_delegate_leader(const s_network_message_peer_identity *message, long connection_index)
{
	c_network_game_session *session = network_session_manager_find_session(session_list, &message->session_id);
	if (session && session->is_session_host())
		network_session_handle_delegate_leader(session, connection_index, message);
}

// Passes a request to remove a machine from the session to the host.
// @retail 0x946c0
void c_session_message_dispatcher::handle_boot_machine(const s_network_message_peer_identity *message, long connection_index)
{
	c_network_game_session *session = network_session_manager_find_session(session_list, &message->session_id);
	if (session && session->is_session_host())
		network_session_handle_boot_machine(session, connection_index, message);
}

// Passes a request for a player slot to the host.
// @retail 0x94700
void c_session_message_dispatcher::handle_player_add(const s_session_id *message, long connection_index)
{
	c_network_game_session *session = network_session_manager_find_session(session_list, message);
	if (session && session->is_session_host())
		network_session_handle_player_add(session, connection_index, message);
}

// Passes the host's refusal to add a player to the local session. Refusals from other machines are ignored.
// @retail 0x94740
void c_session_message_dispatcher::handle_player_refuse(const s_network_message_player_refuse *message, long connection_index)
{
	c_network_game_session *session = network_session_manager_find_session(session_list, &message->session_id);
	if (session && network_session_channel_is_host(session, connection_index))
		network_session_handle_player_refuse(session, message, connection_index);
}

// Passes a request to remove a player to the host's session.
// @retail 0x94780
void c_session_message_dispatcher::handle_player_remove(const s_network_message_player_remove *message, long connection_index)
{
	c_network_game_session *session = network_session_manager_find_session(session_list, &message->session_id);
	if (session && session->is_session_host())
		network_session_handle_player_remove(session, connection_index, message);
}

// Passes a player's proposed settings to the host.
// @retail 0x947c0
void c_session_message_dispatcher::handle_player_properties(const s_network_message_player_properties *message, long connection_index)
{
	c_network_game_session *session = network_session_manager_find_session(session_list, &message->session_id);
	if (session && session->is_session_host())
		network_session_handle_player_properties(session, connection_index, message);
}

// Passes the settings that the host publishes to the session. Peers send requests for changes in the opposite direction.
// @retail 0x94800
void c_session_message_dispatcher::handle_parameters_update(const s_session_id *message, long connection_index)
{
	c_network_game_session *session = network_session_manager_find_session(session_list, message);
	if (session && network_session_channel_is_host(session, connection_index))
		network_session_handle_parameters_update(session, message);
}

// Passes a request to change session settings to the host's session.
// @retail 0x94830
void c_session_message_dispatcher::handle_parameters_request(const s_network_message_parameters_request *message, long connection_index)
{
	c_network_game_session *session = network_session_manager_find_session(session_list, &message->session_id);
	if (session && session->is_session_host())
		network_session_handle_parameters_request(message, session, connection_index);
}

// Passes a request to change the countdown to the host.
// @retail 0x94870
void c_session_message_dispatcher::handle_countdown_timer(const s_network_message_countdown_timer *message, long connection_index)
{
	c_network_game_session *session = network_session_manager_find_session(session_list, &message->session_id);
	if (session && session->is_session_host())
		network_session_handle_countdown_timer(message, session, connection_index);
}

// Passes a peer's confirmation of a new session mode to the host's session.
// @retail 0x948c0
void c_session_message_dispatcher::handle_mode_acknowledge(const s_network_message_mode_acknowledge *message, long connection_index)
{
	c_network_game_session *session = network_session_manager_find_session(session_list, &message->session_id);
	if (session && network_session_is_established(session) && session->is_session_host())
		network_session_handle_mode_acknowledge(session, message, connection_index);
}

/* Finds the simulation view for a remote machine by its link connection index.
   A view connects the simulation to one remote machine. The observer uses separate indices
   for the channels over a connection. */
c_simulation_view *simulation_world_find_view_by_connection(c_simulation_world_state *world, long connection_index);

#define SIMULATION_WORLD ((c_simulation_world_state *)g_simulation_shared_game)

// The host numbers updates from zero each time it establishes the view.
// The dispatcher and host use signed IDs and sequences. The codec's s_game_results_message
// carries the same bits as unsigned words.
struct s_network_message_game_results
{
	long view_id;
	long sequence;
	s_game_results_update update;
};
CHECK_SIZE(s_network_message_game_results, k_game_results_message_size);

/* Returns the view of the machine at the other end of a connection, or NULL. Without a running simulation there is
   none, and the dispatcher ignores the message. */
static inline c_simulation_view *simulation_get_view_by_connection(long connection_index)
{
	c_simulation_view *view = NULL;
	if (g_simulation_initialized && SIMULATION_WORLD->state)
		view = simulation_world_find_view_by_connection(SIMULATION_WORLD, connection_index);
	return view;
}

// Most handlers for the simulation pass a message on only if the view has the right type, the role of the remote
// machine. An authority view stands for the host and a client view for one of its clients. In a synchronous game
// every machine runs the whole game in step with the host. In a distributed one the host decides and the others predict.

// Passes on the state and ID with which the other machine sets up its end of the view.
// @retail 0x94910
void c_session_message_dispatcher::handle_view_establishment(const s_simulation_view_establishment *message, long connection_index)
{
	c_simulation_view *view = simulation_get_view_by_connection(connection_index);
	if (view)
		view->handle_establishment(message->state, message->id);
}

// Passes on which players a client has in its copy of the game.
// @retail 0x94940
void c_session_message_dispatcher::handle_player_acknowledge(const s_player_acknowledge_message *message, long connection_index)
{
	c_simulation_view *view = simulation_get_view_by_connection(connection_index);
	if (view && ((1 << view->type) & (1 << _view_synchronous_client | 1 << _view_distributed_client)))
		view->update_player_mask(message->player_mask, message->valid_mask, message->keys);
}

// Queues a tick that the host of a synchronous game sent, while the world can run ticks.
// @retail 0x94990
void c_session_message_dispatcher::handle_synchronous_update(const s_simulation_block_data *message, long connection_index)
{
	c_simulation_view *view = simulation_get_view_by_connection(connection_index);
	if (view && view->type == _view_synchronous_authority)
	{
		c_simulation_world_state *world = view->world;
		if (world->can_run_ticks)
			simulation_world_queue_block(world, message);
	}
}

// Passes on the actions of a client's players in a synchronous game.
// @retail 0x949d0
void c_session_message_dispatcher::handle_player_update(const s_synchronous_actions_message *message, long connection_index)
{
	c_simulation_view *view = simulation_get_view_by_connection(connection_index);
	if (view && view->type == _view_synchronous_client)
		view->handle_player_update(message->is_out_of_sync, message->action_sequence, message->acknowledged_update,
			message->user_mask, (s_simulation_player_state const *)message->actions);
}

// Starts to receive the saved game with which this machine joins a synchronous game in progress.
// @retail 0x94a10
void c_session_message_dispatcher::handle_join_data_begin(const s_synchronous_join_message *message, long connection_index)
{
	c_simulation_view *view = simulation_get_view_by_connection(connection_index);
	if (view && view->type == _view_synchronous_authority)
		view->join_data_begin(message->starting_update_number);
}

// Passes a fragment of the game state to the synchronous authority view if its length agrees with the header.
// A zero size ends the transfer, with the total compressed size in offset.
// @retail 0x94a50
void c_session_message_dispatcher::handle_join_data(long connection_index, const s_synchronous_gamestate_message *message,
	long payload_size, const byte *payload)
{
	c_simulation_view *view = simulation_get_view_by_connection(connection_index);
	if (payload_size == message->size && view && view->type == _view_synchronous_authority)
		view->join_data_receive(message->offset, payload, message->size);
}

// Passes on changes to the results of a distributed game from its host.
// @retail 0x94aa0
void c_session_message_dispatcher::handle_game_results(const s_network_message_game_results *message, long connection_index)
{
	c_simulation_view *view = simulation_get_view_by_connection(connection_index);
	if (view && view->type == _view_distributed_authority)
		view->baseline_update(message->view_id, message->sequence, &message->update);
}

#define CONNECTION(index) (&((s_link_connection *)g_link_connections)[index])
// Closes the connection unless the refusal (e_connect_refusal) leaves it open so the handshake can continue.
// No machine gives the reasons 0, 2, 5, 6 and 7.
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

// Closes a connection being opened if the refusal names its current local sequence and gives a reason
// that ends the handshake. Other refusal reasons leave the connection open. An established connection
// ignores refusals even when the sequence number matches.
// @retail 0x94ae0
void network_message_handle_connect_refuse(long connection_index, const s_network_message_connect_refuse *message)
{
	s_link_connection *connection = CONNECTION(connection_index);
	long state_or_sequence_or_reason = connection->state;
	if (state_or_sequence_or_reason > _link_connection_state_closed &&
		state_or_sequence_or_reason != _link_connection_state_established)
	{
		// Reuse the state local for the sequence and refusal reason as in the original.
		state_or_sequence_or_reason = connection->local_sequence;
		if (state_or_sequence_or_reason == message->receiver_sequence)
		{
			state_or_sequence_or_reason = message->reason;
			link_connection_close_refused(connection, state_or_sequence_or_reason);
		}
	}
}

// Handles the peer's connection handshake if the reply names the current local sequence.
// A change in the peer's sequence during or after establishment restarts the connection at the same address.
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

// Closes the connection when the peer says it has closed its end, if the notice names the current local sequence.
// @retail 0x94bb0
void network_message_handle_connect_closed(long connection_index, const s_network_message_connect_closed *message)
{
	s_link_connection *connection = CONNECTION(connection_index);
	if (connection->state > _link_connection_state_closed && connection->local_sequence == message->receiver_sequence)
		link_connection_close(connection, _link_connection_close_reason_closed_by_peer);
}

/* Routes messages from a connection to the handshake, session and simulation handlers.
   Session handlers receive the sender's address or the connection ID, which the observer maps to a session channel.
   Only connect-establish is handled before the connection is established. */
// @retail 0x93aa0
void c_session_message_dispatcher::dispatch_connection_message(
	long connection_index, long message_type, long message_size, const void *message)
{
	s_link_connection *connection = CONNECTION(connection_index);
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
			handle_host_handoff((const s_network_message_handoff *)message, connection_index);
		return;
	case _network_message_type_peer_handoff:
		if (connection->state == _link_connection_state_established)
			handle_host_handoff_acknowledge((const s_network_message_handoff *)message, connection_index);
		return;
	case _network_message_type_host_transition:
		if (connection->state == _link_connection_state_established)
			handle_host_transition((const s_session_id *)message, connection_index);
		return;
	case _network_message_type_host_reestablish:
		if (connection->state == _link_connection_state_established && link_connection_get_address(connection, &address))
			handle_host_reestablish((const s_session_id *)message, &address);
		return;
	case _network_message_type_host_decline:
		if (connection->state == _link_connection_state_established)
			handle_host_decline((const s_session_id *)message, connection_index);
		return;
	case _network_message_type_peer_reestablish:
		if (connection->state == _link_connection_state_established)
			handle_peer_ready((const s_session_id *)message, connection_index);
		return;
	case _network_message_type_peer_establish:
		if (connection->state == _link_connection_state_established)
			handle_peer_establish((const s_session_id *)message, connection_index);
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
			handle_membership_update((const s_session_id *)message, connection_index);
		return;
	case _network_message_type_peer_properties:
		if (connection->state == _link_connection_state_established)
			handle_peer_properties((const s_network_message_peer_properties *)message, connection_index);
		return;
	case _network_message_type_delegate_leader:
		if (connection->state == _link_connection_state_established)
			handle_delegate_leader((const s_network_message_peer_identity *)message, connection_index);
		return;
	case _network_message_type_boot_machine:
		if (connection->state == _link_connection_state_established)
			handle_boot_machine((const s_network_message_peer_identity *)message, connection_index);
		return;
	case _network_message_type_player_add:
		if (connection->state == _link_connection_state_established)
			handle_player_add((const s_session_id *)message, connection_index);
		return;
	case _network_message_type_player_refuse:
		if (connection->state == _link_connection_state_established)
			handle_player_refuse((const s_network_message_player_refuse *)message, connection_index);
		return;
	case _network_message_type_player_remove:
		if (connection->state == _link_connection_state_established)
			handle_player_remove((const s_network_message_player_remove *)message, connection_index);
		return;
	case _network_message_type_player_properties:
		if (connection->state == _link_connection_state_established)
			handle_player_properties((const s_network_message_player_properties *)message, connection_index);
		return;

	// Exchange lobby settings and countdown decisions.
	case _network_message_type_parameters_update:
		if (connection->state == _link_connection_state_established)
			handle_parameters_update((const s_session_id *)message, connection_index);
		return;
	case _network_message_type_parameters_request:
		if (connection->state == _link_connection_state_established)
			handle_parameters_request((const s_network_message_parameters_request *)message, connection_index);
		return;
	case _network_message_type_countdown_timer:
		if (connection->state == _link_connection_state_established)
			handle_countdown_timer((const s_network_message_countdown_timer *)message, connection_index);
		return;
	case _network_message_type_mode_acknowledge:
		if (connection->state == _link_connection_state_established)
			handle_mode_acknowledge((const s_network_message_mode_acknowledge *)message, connection_index);
		return;
	// The simulation of the game. It identifies the view of each remote machine by its connection.
	case _network_message_type_view_establishment:
		if (connection->state == _link_connection_state_established)
			handle_view_establishment((const s_simulation_view_establishment *)message, connection_index);
		return;
	case _network_message_type_player_acknowledge:
		if (connection->state == _link_connection_state_established)
			handle_player_acknowledge((const s_player_acknowledge_message *)message, connection_index);
		return;
	case _network_message_type_synchronous_update:
		if (connection->state == _link_connection_state_established)
			handle_synchronous_update((const s_simulation_block_data *)message, connection_index);
		return;
	case _network_message_type_synchronous_actions:
		if (connection->state == _link_connection_state_established)
			handle_player_update((const s_synchronous_actions_message *)message, connection_index);
		return;
	case _network_message_type_synchronous_join:
		if (connection->state == _link_connection_state_established)
			handle_join_data_begin((const s_synchronous_join_message *)message, connection_index);
		return;
	case _network_message_type_game_results:
		if (connection->state == _link_connection_state_established)
			handle_game_results((const s_network_message_game_results *)message, connection_index);
		return;
	// The connection itself. The handshake can finish before the channel accepts session traffic.
	case _network_message_type_connect_establish:
		network_message_handle_connect_establish(connection_index, (const s_network_message_connect_establish *)message);
		return;

	// Separate the join fragment from its header before checking its size.
	case _network_message_type_synchronous_gamestate:
		if (connection->state == _link_connection_state_established)
			handle_join_data(connection_index, (const s_synchronous_gamestate_message *)message,
				message_size - offsetof(s_synchronous_gamestate_message, payload),
				((const s_synchronous_gamestate_message *)message)->payload);
		return;
	case _network_message_type_test:
		return;
	}
}

/* Routes out-of-band messages, which arrive with a sender address and not over a connection. Discovery and
   join requests need no channel. Connection replies and close notices use the address to find the
   corresponding connection. */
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
