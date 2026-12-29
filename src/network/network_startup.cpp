// @flags /O2 /Gr
/* Creates the network at startup: connects the network objects to one another and to the sessions used for parties,
   joining and matchmaking. Start at network_create_subsystems. The objects and the globals that hold them are
     the packet link, which sends and receives the packets (g_network_packet_transport),
     the table of message types (g_network_message_registry),
     the gateway, for messages outside a connection (g_network_out_of_band_sender),
     the dispatcher, which passes received messages on (g_session_message_dispatcher),
     the observer, which manages a channel to each remote machine (g_network_channel_monitor),
     the three sessions (g_network_game_sessions), and
     the list in which they register (g_network_session_list). */

#include "base_definitions.h"
#include "globals.h"
#include "session_channel_observer.h"
#include "network_session_records.h"
#include "network_configuration_records.h"
#include "network_message_types.h"
#include "online_attributes.h"
#include <xtl.h>
#include <string.h>
#include "online_result_cache.h"
#include "network_lifecycle.h"
#include "session_search_results.h"

#include "network_startup.h"
#include "link_connection.h"
#include "network_frame.h"
#include "network_shutdown.h"
#include "session_message_dispatch.h"
#include "session_search_lists.h"
#include "recent_players_cache.h"
#include "link_endpoints_and_routes.h"
#include "network_session_host_and_peers.h"
#include "party_and_match_sessions.h"
#include "session_local_users.h"
#include "network_bandwidth_estimate.h"
#include "network_session_client.h"
#include "online_tasks.h"
#include "pending_message_queue.h"

#include "system_link_globals.h"
#include "xnet_key_registry.h"

/* The gateway as startup finds it: its memory is there, but nothing is connected. */
struct s_network_gateway_setup : public s_network_message_gateway
{
	// Connect the gateway to the link for packets sent outside a connection and always return true.
	bool initialize(c_packet_link *link_to_use, c_network_message_type_table *messages)
	{
		link = link_to_use;
		// The link calls the gateway through its first virtual method, read_packet.
		link->m_out_of_band_consumer = (c_out_of_band_packet_consumer *)this;
		codec_table = messages;
		dispatcher = NULL;
		outgoing_packet_pending = false;
		is_initialized[0] = true;
		return true;
	}
};

s_network_session_list *g_network_session_list;
#include "online_round_state.h"

void transport_register_transition_functions(transport_transition_function startup, transport_transition_function shutdown,
	transport_transition_function reset, void *context);
void voice_reset_globals(void);

// Give the subsystems pointers to the network objects and always return true.
// The objects already have storage in g_network_runtime_objects. The caller passes the globals that the rest of the
// game uses.
static bool network_memory_base_initialize(
	c_packet_link **link,
	c_network_message_type_table **known_message_types,
	s_network_message_gateway **gateway,
	c_session_message_dispatcher **dispatcher,
	s_network_observer **observer,
	c_network_game_session **sessions,
	s_network_session_list **session_list)
{
	*link = &g_network_runtime_objects.link;
	*known_message_types = &g_network_runtime_objects.known_message_types;
	*gateway = &g_network_runtime_objects.gateway;
	// The runtime block stores the dispatcher as an s_network_dispatch_context with the same fields.
	*dispatcher = (c_session_message_dispatcher *)&g_network_runtime_objects.dispatcher;
	*observer = &g_network_runtime_objects.observer;
	*sessions = g_network_runtime_objects.sessions;
	*session_list = &g_network_runtime_objects.session_list;
	return true;
}

// Connect the dispatcher to the gateway and always return true.
// Startup connects the observer and session list to the dispatcher later.
static bool network_message_dispatcher_initialize(
	c_session_message_dispatcher *dispatcher,
	c_packet_link *link,
	c_network_message_type_table *messages,
	s_network_gateway_setup *gateway)
{
	dispatcher->packet_link = link;
	dispatcher->messages = messages;
	dispatcher->gateway = gateway;
	gateway->dispatcher = dispatcher;
	dispatcher->observer = NULL;
	dispatcher->session_list = NULL;
	dispatcher->initialized = true;
	return true;
}

// Clear the session list and always return true. The three sessions register later.
static bool network_session_list_initialize(s_network_session_list *session_list)
{
	memset(session_list->sessions, 0, sizeof(session_list->sessions));
	return true;
}

/* Sets up the packet link, gateway, dispatcher, observer and sessions for parties, joining and matchmaking.
   Startup marks the subsystems running even if the packet link fails to open: network_link_initialize returns
   true all the same and notes the result only in the link's m_open. If the recent players cache fails to load,
   startup resets it and continues. Every initialization check that guards the rest of startup returns true,
   so startup always clears startup_pending before it reaches the shutdown check. */
// @retail 0x8d9f0
void network_create_subsystems(void)
{
	bool startup_pending = (g_network_subsystems_running == false);
	if (startup_pending)
	{
		network_configuration_initialize();
		bool link_initialized = network_memory_base_initialize(&g_network_packet_transport, &g_network_message_registry,
				&g_network_out_of_band_sender, &g_session_message_dispatcher, &g_network_channel_monitor,
				&g_network_game_sessions, &g_network_session_list) &&
			network_link_initialize(g_network_packet_transport);

		/* every kind of message, by the subject it belongs to */
		memset(g_network_message_registry, 0, (long)sizeof(*g_network_message_registry));
		network_message_types_register_discovery(g_network_message_registry);
		network_message_types_register_connection(g_network_message_registry);
		network_message_types_register_join_and_host(g_network_message_registry);
		network_message_types_register_session_membership(g_network_message_registry);
		network_message_types_register_session_parameters(g_network_message_registry);
		network_message_types_register_view_establishment(g_network_message_registry);
		network_message_types_register_synchronous(g_network_message_registry);
		network_message_types_register_game_results(g_network_message_registry);
		network_message_types_register_test(g_network_message_registry);

		// The setup view adds initialization to the gateway without adding any fields.
		bool observer_ready = link_initialized &&
			((s_network_gateway_setup *)g_network_out_of_band_sender)->initialize(g_network_packet_transport, g_network_message_registry) &&
			network_message_dispatcher_initialize(g_session_message_dispatcher, g_network_packet_transport,
				g_network_message_registry, (s_network_gateway_setup *)g_network_out_of_band_sender) &&
			network_observer_initialize(g_network_channel_monitor, g_network_packet_transport,
				&g_network_configuration.observer, g_network_message_registry, g_network_out_of_band_sender);
		g_session_message_dispatcher->observer = g_network_channel_monitor;
		bool session_list_ready = observer_ready && network_session_list_initialize(g_network_session_list);
		g_session_channel_session_list = g_network_session_list;
		g_session_message_dispatcher->session_list = g_network_session_list;

		/* the sessions, and then all that works with them */
		if (session_list_ready &&
			network_session_initialize(g_network_game_sessions + _network_session_slot_party, _network_session_slot_party, g_network_channel_monitor, g_network_session_list,
				_network_session_kind_party, _session_key_party, g_network_out_of_band_sender) &&
			network_session_initialize(g_network_game_sessions + _network_session_slot_joining, _network_session_slot_joining, g_network_channel_monitor, g_network_session_list,
				_network_session_kind_party, _session_key_joining, g_network_out_of_band_sender) &&
			network_session_initialize(g_network_game_sessions + _network_session_slot_match, _network_session_slot_match, g_network_channel_monitor, g_network_session_list,
				_network_session_kind_match, _session_key_match, g_network_out_of_band_sender))
		{
			// System Link and online searches share one results list.
			g_network_link_globals.link = g_network_packet_transport;
			memset(&g_online_search_globals, 0, (long)sizeof(g_online_search_globals));
			memset(&g_session_search_globals, 0, sizeof(g_session_search_globals));
			g_network_link_globals.gateway = g_network_out_of_band_sender;
			g_network_link_globals.initialized = true;
			g_online_search_globals.task_index = NONE;
			g_online_search_globals.qos_handle = NONE;

			// The session manager takes the gateway and the observer as numbers.
			if (network_session_manager_initialize((long)g_network_out_of_band_sender,
				(long)g_network_channel_monitor, g_network_session_list,
				g_network_game_sessions + _network_session_slot_party, g_network_game_sessions + _network_session_slot_joining,
				g_network_game_sessions + _network_session_slot_match) &&
				network_session_interface_initialize(g_network_session_list))
			{
				memset(&g_matchmaking_statistics, 0, k_matchmaking_statistics_size);
				// Sets the first field, s_hopper_statistics_globals::initialized, which nothing reads. The cast stands
				// because the record is defined only in online_session_and_ratings.cpp.
				*(bool *)&g_matchmaking_statistics = true;
				// The round at the end of the statistics has no registration or report in progress.
				ONLINE_ROUND->task = NONE;
				// The estimator settings start at the sample trim fraction.
				if (bandwidth_estimate_initialize(g_network_channel_monitor,
					(s_estimate_configuration *)&g_network_configuration.sample_trim_fraction))
				{
					// When the Ethernet link goes down, the packet link closes and the sessions handle the loss
					// before the transport stops. When the transport starts again, it tries to reopen the packet link.
					transport_register_transition_functions((transport_transition_function)network_link_on_transport_startup,
						(transport_transition_function)network_link_on_transport_shutdown, NULL, NULL);
					online_tasks_initialize();
					transport_register_transition_functions(NULL, (transport_transition_function)network_sessions_on_link_lost, NULL, NULL);
					// The recent players list starts empty if loading fails.
					if (!player_configuration_cache_load())
						player_configuration_cache_reset();
					g_player_configuration_cache_save_time = GetTickCount();
					g_player_configuration_cache_save_enabled = true;
					pending_messages_reset();
					voice_reset_globals();
					// valid is the first field, so this clears the whole cache.
					memset(&g_online_result_cache.valid, 0, (long)sizeof(g_online_result_cache));
					g_online_result_cache.server_list_task = NONE;
					g_online_result_cache.list.registered_index = NONE;
					g_network_subsystems_running = true;
					startup_pending = false;
				}
			}
		}
	}
	if (startup_pending)
		network_shut_down_subsystems();
}
