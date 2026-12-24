// @flags /O2 /Gr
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
	bool unknown14;

	bool initialize(s_network_link_consumer_view *link_ptr, c_network_message_type_table *messages_ptr)
	{
		link = link_ptr;
		link->consumer = this;
		messages = messages_ptr;
		handler = NULL;
		unknown14 = false;
		initialized = true;
		return true;
	}
};

extern bool g_4d8ba0;
extern c_packet_link *g_510560;
extern c_network_message_type_table *g_510564;
extern s_network_message_gateway *g_510568;
extern c_session_message_dispatcher *g_51056c;
extern s_network_observer *g_510570;
extern c_network_game_session *g_510574;
s_network_session_list *g_510578;
extern s_network_session_list *g_510550;
extern s_online_search_globals g_4d8ecc;
extern s_search_value_globals g_509450;
#include "online_round_state.h"
extern bool g_510554;
extern dword g_510558;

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

static bool network_memory_base_initialize(
	c_packet_link **link,
	c_network_message_type_table **collection,
	s_network_message_gateway **gateway,
	c_session_message_dispatcher **handler,
	s_network_observer **observer,
	c_network_game_session **sessions,
	s_network_session_list **session_list)
{
	*link = &g_528000.link;
	*collection = &g_528000.collection;
	*gateway = &g_528000.gateway;
	*handler = (c_session_message_dispatcher *)&g_528000.handler;
	*observer = &g_528000.observer;
	*sessions = g_528000.sessions;
	*session_list = &g_528000.session_list;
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

/* initializes the network subsystems and disposes on failure */
// @retail 0x8d9f0
void network_create_subsystems(void)
{
	bool initialize = (g_4d8ba0 == false);
	if (initialize)
	{
		network_configuration_initialize();
		bool link_ready = network_memory_base_initialize(&g_510560, &g_510564, &g_510568, &g_51056c, &g_510570, &g_510574, &g_510578) &&
			network_link_initialize(g_510560);
		memset(g_510564, 0, 0x5a0);
		network_message_types_register_discovery(g_510564);
		network_message_types_register_connection(g_510564);
		network_message_join_and_host_messages(g_510564);
		network_message_types_register_session_membership(g_510564);
		network_message_types_register_session_parameters(g_510564);
		network_message_types_register_view_establishment(g_510564);
		network_message_types_register_synchronous(g_510564);
		network_message_types_register_game_results(g_510564);
		network_message_types_register_test(g_510564);
		bool observer_ready = link_ready &&
			((s_network_gateway_setup *)g_510568)->initialize((s_network_link_consumer_view *)g_510560, g_510564) &&
			network_message_handler_initialize((s_network_dispatch_context *)g_51056c, g_510560, g_510564, (s_network_gateway_setup *)g_510568) &&
			network_observer_initialize(g_510570, g_510560,
				(s_network_observer_configuration *)((byte *)&g_network_configuration + 0x14a0), g_510564, g_510568);
		((s_network_dispatch_context *)g_51056c)->observer = g_510570;
		bool sessions_ready = observer_ready && network_session_list_initialize(g_510578);
		g_510550 = g_510578;
		((s_network_dispatch_context *)g_51056c)->sessions = g_510578;
		if (sessions_ready &&
			network_session_initialize(g_510574, 0, g_510570, g_510578->sessions, 1, 0, g_510568) &&
			network_session_initialize(g_510574 + 1, 1, g_510570, g_510578->sessions, 1, 1, g_510568) &&
			network_session_initialize(g_510574 + 2, 2, g_510570, g_510578->sessions, 2, 2, g_510568))
		{
			g_4d8ea8.link = g_510560;
			memset(&g_4d8ecc, 0, 0x38);
			memset(&g_4d8f04_globals, 0, sizeof(g_4d8f04_globals));
			g_4d8ea8.gateway = g_510568;
			g_4d8ea8.initialized = true;
			g_4d8ecc.task_index = NONE;
			g_4d8ecc.qos_handle = NONE;
			if (network_session_manager_initialize((long)g_510568, (long)g_510570, g_510578,
				g_510574, g_510574 + 1, g_510574 + 2) &&
				network_session_interface_initialize(g_510578))
			{
				memset(&g_509450, 0, 0x70f8);
				*(bool *)&g_509450 = true;
				g_online_round_state.task = NONE;
				if (bandwidth_estimate_initialize(g_510570, &g_network_configuration.real10))
				{
					transport_register_transition_functions((transport_transition_function)network_link_on_transport_startup, (transport_transition_function)network_link_on_transport_shutdown, NULL, NULL);
					online_tasks_initialize();
					transport_register_transition_functions(NULL, (transport_transition_function)network_sessions_on_link_lost, NULL, NULL);
					if (!player_configuration_cache_load())
						player_configuration_cache_reset();
					g_510558 = GetTickCount();
					g_510554 = true;
					pending_messages_reset();
					voice_reset_globals();
					memset(&g_online_result_cache.valid, 0, 0x268);
					g_online_result_cache.server_list_task = NONE;
					g_online_result_cache.list.registered_index = NONE;
					g_4d8ba0 = true;
					initialize = false;
				}
			}
		}
	}
	if (initialize)
		network_shut_down_subsystems();
}
