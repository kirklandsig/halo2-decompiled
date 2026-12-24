// @flags /O2 /Gr
/* The packet link, message handlers and channel observer share one set of network objects.
   Startup connects them to the sessions used for parties, joining and matchmaking. */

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

class c_packet_link;
class c_session_message_dispatcher;
struct s_network_message_gateway;
struct s_system_link_globals
{
	bool active;
	byte unknown01[7];
	s_session_id session_id;
};
#include "system_link_globals.h"
struct s_online_search_globals
{
	bool active;
	byte unknown01[3];
	s_range_input input;
	long task_index;
	long qos_handle;
	long capacity;
	void *entries;
	long start_time;
};
struct s_search_value_globals;
struct s_session_search_result;
struct s_network_link_consumer_view
{
	byte unknown00[0x1c];
	void *consumer;
};
struct s_network_gateway_setup
{
	void *vtable;
	bool initialized;
	byte unknown05[3];
	s_network_link_consumer_view *link;
	c_network_message_type_table *messages;
	c_session_message_dispatcher *handler;
	bool outgoing_packet_pending;

	bool initialize(s_network_link_consumer_view *link_ptr, c_network_message_type_table *messages_ptr)
	{
		link = link_ptr;
		link->consumer = this;
		messages = messages_ptr;
		handler = NULL;
		outgoing_packet_pending = false;
		initialized = true;
		return true;
	}
};

extern bool g_network_subsystems_running;
extern c_packet_link *g_network_packet_transport;
extern c_network_message_type_table *g_network_message_registry;
extern s_network_message_gateway *g_network_out_of_band_sender;
extern c_session_message_dispatcher *g_session_message_dispatcher;
extern s_network_observer *g_network_channel_monitor;
extern c_network_game_session *g_network_game_sessions;
s_network_session_list *g_network_session_list;
extern s_network_session_list *g_session_channel_session_list;
extern s_online_search_globals g_online_search_globals;
extern s_search_value_globals g_matchmaking_statistics;
#include "online_round_state.h"
extern bool g_player_configuration_cache_save_enabled;
extern dword g_player_configuration_cache_save_time;

bool network_link_initialize(c_packet_link *link);
bool network_observer_initialize(s_network_observer *observer, void *unknown04,
	s_network_observer_configuration *configuration, void *unknown0c, void *link);
bool network_session_initialize(c_network_game_session *session, long owner_index, s_network_observer *observer,
	c_network_game_session **sessions, long value14, long value38, void *unknown04);
bool network_session_manager_initialize(long unknown40, long unknown44, void *unknown2c,
	c_network_game_session *session_a, c_network_game_session *session_c, c_network_game_session *session_b);
bool network_session_interface_initialize(void *session_manager);
bool bandwidth_estimate_initialize(s_network_observer *observer, real *trim);
void __stdcall network_link_on_transport_startup(long unused);
void __stdcall network_link_on_transport_shutdown(long unused);
void __stdcall network_sessions_on_link_lost(long unused);
void transport_register_transition_functions(transport_transition_function startup, transport_transition_function shutdown,
	transport_transition_function reset, void *context);
void online_tasks_initialize(void);
bool player_configuration_cache_load(void);
void player_configuration_cache_reset(void);
void pending_messages_reset(void);
void voice_reset_globals(void);
void network_shut_down_subsystems(void);

// The network objects already have storage. Startup gives the subsystems pointers into it.
static bool network_memory_base_initialize(
	c_packet_link **link,
	c_network_message_type_table **collection,
	s_network_message_gateway **gateway,
	c_session_message_dispatcher **handler,
	s_network_observer **observer,
	c_network_game_session **sessions,
	s_network_session_list **session_list)
{
	*link = &g_network_runtime_objects.link;
	*collection = &g_network_runtime_objects.collection;
	*gateway = &g_network_runtime_objects.gateway;
	*handler = (c_session_message_dispatcher *)&g_network_runtime_objects.handler;
	*observer = &g_network_runtime_objects.observer;
	*sessions = g_network_runtime_objects.sessions;
	*session_list = &g_network_runtime_objects.session_list;
	return true;
}

static bool network_message_handler_initialize(
	s_network_dispatch_context *handler,
	c_packet_link *link,
	c_network_message_type_table *messages,
	s_network_gateway_setup *gateway)
{
	handler->link = link;
	handler->messages = messages;
	handler->gateway = (s_network_message_gateway *)gateway;
	gateway->handler = (c_session_message_dispatcher *)handler;
	handler->observer = NULL;
	handler->sessions = NULL;
	handler->initialized = true;
	return true;
}

static bool network_session_list_initialize(s_network_session_list *session_list)
{
	memset(session_list->sessions, 0, sizeof(session_list->sessions));
	return true;
}

/* A failed startup calls network_shut_down_subsystems with the running flag still clear.
   Shutdown skips its cleanup in that case. */
// @retail 0x8d9f0
void network_create_subsystems(void)
{
	bool initialize = (g_network_subsystems_running == false);
	if (initialize)
	{
		network_configuration_initialize();
		bool link_ready = network_memory_base_initialize(&g_network_packet_transport, &g_network_message_registry, &g_network_out_of_band_sender, &g_session_message_dispatcher, &g_network_channel_monitor, &g_network_game_sessions, &g_network_session_list) &&
			network_link_initialize(g_network_packet_transport);
		memset(g_network_message_registry, 0, 0x5a0);
		network_message_types_register_discovery(g_network_message_registry);
		network_message_types_register_connection(g_network_message_registry);
		network_message_join_and_host_messages(g_network_message_registry);
		network_message_types_register_session_membership(g_network_message_registry);
		network_message_types_register_session_parameters(g_network_message_registry);
		network_message_types_register_view_establishment(g_network_message_registry);
		network_message_types_register_synchronous(g_network_message_registry);
		network_message_types_register_game_results(g_network_message_registry);
		network_message_types_register_test(g_network_message_registry);
		bool observer_ready = link_ready &&
			((s_network_gateway_setup *)g_network_out_of_band_sender)->initialize((s_network_link_consumer_view *)g_network_packet_transport, g_network_message_registry) &&
			network_message_handler_initialize((s_network_dispatch_context *)g_session_message_dispatcher, g_network_packet_transport, g_network_message_registry, (s_network_gateway_setup *)g_network_out_of_band_sender) &&
			network_observer_initialize(g_network_channel_monitor, g_network_packet_transport,
				(s_network_observer_configuration *)((byte *)&g_network_configuration + 0x14a0), g_network_message_registry, g_network_out_of_band_sender);
		((s_network_dispatch_context *)g_session_message_dispatcher)->observer = g_network_channel_monitor;
		bool sessions_ready = observer_ready && network_session_list_initialize(g_network_session_list);
		g_session_channel_session_list = g_network_session_list;
		((s_network_dispatch_context *)g_session_message_dispatcher)->sessions = g_network_session_list;
		// The slots start as the current party, the party being joined and the match, in that order.
		// When the new party is ready, the session owner swaps the first two pointers.
		if (sessions_ready &&
			network_session_initialize(g_network_game_sessions, 0, g_network_channel_monitor, g_network_session_list->sessions, 1, 0, g_network_out_of_band_sender) &&
			network_session_initialize(g_network_game_sessions + 1, 1, g_network_channel_monitor, g_network_session_list->sessions, 1, 1, g_network_out_of_band_sender) &&
			network_session_initialize(g_network_game_sessions + 2, 2, g_network_channel_monitor, g_network_session_list->sessions, 2, 2, g_network_out_of_band_sender))
		{
			g_network_link_globals.link = g_network_packet_transport;
			memset(&g_online_search_globals, 0, 0x38);
			memset(&g_session_search_globals, 0, sizeof(g_session_search_globals));
			g_network_link_globals.gateway = g_network_out_of_band_sender;
			g_network_link_globals.initialized = true;
			g_online_search_globals.task_index = NONE;
			g_online_search_globals.qos_handle = NONE;
			if (network_session_manager_initialize((long)g_network_out_of_band_sender, (long)g_network_channel_monitor, g_network_session_list,
				g_network_game_sessions, g_network_game_sessions + 1, g_network_game_sessions + 2) &&
				network_session_interface_initialize(g_network_session_list))
			{
				memset(&g_matchmaking_statistics, 0, 0x70f8);
				*(bool *)&g_matchmaking_statistics = true;
				((s_online_round_state *)((byte *)&g_matchmaking_statistics + 0x70c4))->task = NONE;
				if (bandwidth_estimate_initialize(g_network_channel_monitor, &g_network_configuration.sample_trim_fraction))
				{
					transport_register_transition_functions((transport_transition_function)network_link_on_transport_startup, (transport_transition_function)network_link_on_transport_shutdown, NULL, NULL);
					online_tasks_initialize();
					transport_register_transition_functions(NULL, (transport_transition_function)network_sessions_on_link_lost, NULL, NULL);
					if (!player_configuration_cache_load())
						player_configuration_cache_reset();
					g_player_configuration_cache_save_time = GetTickCount();
					g_player_configuration_cache_save_enabled = true;
					pending_messages_reset();
					voice_reset_globals();
					memset(&g_online_result_cache.valid, 0, 0x268);
					g_online_result_cache.server_list_task = NONE;
					g_online_result_cache.list.registered_index = NONE;
					g_network_subsystems_running = true;
					initialize = false;
				}
			}
		}
	}
	if (initialize)
		network_shut_down_subsystems();
}
