// @flags /O2 /Gr
/* Network shutdown cancels online work and closes sessions before releasing their channels.
   The message handlers and the packet link stay in place until the sessions are closed. */

#include "transport_and_player_cache.h"
#include "base_definitions.h"
#include "session_channel_observer.h"
#include <string.h>
#include <xtl.h>
#include "globals.h"
#include "network_session_records.h"
#include "network_configuration_records.h"

struct s_system_link_globals
{
	bool active;
	byte unknown01[7];
	s_session_id session_id;
};
#include "system_link_globals.h"

class c_packet_link;
class c_session_message_dispatcher;
struct s_network_message_gateway;
class c_network_message_type_table;
struct s_session_interface_globals;
struct s_search_value_globals;

extern bool g_network_subsystems_running;
#include "online_result_cache.h"

#include "online_round_state.h"
extern s_search_value_globals g_matchmaking_statistics;
extern s_session_interface_globals g_network_session_interface_globals;
extern c_packet_link *g_network_packet_transport;
extern s_network_message_gateway *g_network_out_of_band_sender;
extern s_network_observer *g_network_channel_monitor;
extern c_network_game_session *g_network_game_sessions;

/* The dispatcher and the gateway share the same message registry. */
c_network_message_type_table *g_network_message_registry;
c_session_message_dispatcher *g_session_message_dispatcher;

void __stdcall pending_message_finish(long index, long result);
void pending_messages_reset(void);
void online_result_registration_clear(void);
void online_task_close(long task_index);
void online_tasks_dispose(void);
void network_session_manager_dispose(void);
void session_search_end(void);
void online_search_stop(void);
void network_session_close(c_network_game_session *session);
void network_observer_dispose_channels(s_network_observer *observer);
void network_memory_dispose(void);
void network_link_close_connections(c_packet_link *link);
void network_link_close(c_packet_link *link);

/* Shutdown uses each session's owner index to clear its entry in the shared session list. */
struct s_session_slot
{
	byte unknown00[4];
	void *gateway;
	s_network_observer *observer;
	long *owners;
	long owner_index;
	long session_kind;
	long network_mode;
	byte unknown1c[0x741c - 0x1c];
	long state;
	byte unknown7420[0x78b8 - 0x7420];
};

struct s_link_slot
{
	bool initialized;
	byte unknown01[0x1c - 1];
	void *out_of_band_consumer;
};

struct s_gateway_slot
{
	void *vtable;
	bool initialized;
	byte unknown05[3];
	s_link_slot *link;
	void *messages;
	void *handler;
};

struct s_handler_slot
{
	bool initialized;
	byte unknown01[3];
	void *link;
	void *messages;
	s_gateway_slot *gateway;
	void *observer;
	void *sessions;
};

// The running flag guards the whole shutdown, including calls from an incomplete startup.
// @retail 0x8dd70
void network_shut_down_subsystems(void)
{
	if (g_network_subsystems_running)
	{
		// Result 13 tells each pending request that its transfer was cancelled.
		for (long index = 0; index < 32; index++)
			pending_message_finish(index, 13);
		pending_messages_reset();
		online_result_registration_clear();
		if (g_online_result_cache.server_list_task != NONE)
		{
			online_task_close(g_online_result_cache.server_list_task);
			g_online_result_cache.server_list_task = NONE;
		}
		g_online_result_cache.valid = false;
		online_tasks_dispose();
		g_transport_and_bandwidth_globals.is_estimator_initialized = false;
		if (((s_online_round_state *)((byte *)&g_matchmaking_statistics + 0x70c4))->state && ((s_online_round_state *)((byte *)&g_matchmaking_statistics + 0x70c4))->task != NONE)
			online_task_close(((s_online_round_state *)((byte *)&g_matchmaking_statistics + 0x70c4))->task);
		memset(&g_matchmaking_statistics, 0, 0x70f8);
		memset(&g_network_session_interface_globals, 0, 0x7d8);
		network_session_manager_dispose();
		session_search_end();
		online_search_stop();
		memset(&g_network_link_globals, 0, sizeof(g_network_link_globals));
		for (long index = 0; index < 3; index++)
		{
			s_session_slot *session = &((s_session_slot *)g_network_game_sessions)[index];
			if (session->owners)
				session->owners[session->owner_index] = 0;
			if (session->state != NONE)
				network_session_close((c_network_game_session *)session);
			session->state = NONE;
			session->network_mode = NONE;
			session->session_kind = 0;
			session->gateway = 0;
			session->observer = 0;
		}
		network_observer_dispose_channels(g_network_channel_monitor);
		network_memory_dispose();
		/* The reads through the addresses of the global pointers match the original's code. */
		s_handler_slot *handler = (s_handler_slot *)*(c_session_message_dispatcher *const *)&g_session_message_dispatcher;
		if (((s_handler_slot *)g_session_message_dispatcher)->initialized)
		{
			if (((s_handler_slot *)g_session_message_dispatcher)->gateway)
			{
				((s_handler_slot *)g_session_message_dispatcher)->gateway->handler = 0;
				handler->gateway = 0;
			}
			handler->sessions = 0;
			handler->messages = 0;
			handler->link = 0;
			handler->initialized = false;
		}
		s_gateway_slot *gateway = (s_gateway_slot *)*(s_network_message_gateway *const *)&g_network_out_of_band_sender;
		if (((s_gateway_slot *)g_network_out_of_band_sender)->initialized)
		{
			if (((s_gateway_slot *)g_network_out_of_band_sender)->link)
			{
				((s_gateway_slot *)g_network_out_of_band_sender)->link->out_of_band_consumer = 0;
				gateway->link = 0;
			}
			gateway->handler = 0;
			gateway->messages = 0;
			gateway->initialized = false;
		}
		memset(g_network_message_registry, 0, 0x5a0);
		c_packet_link *link = *(c_packet_link *const *)&g_network_packet_transport;
		network_link_close_connections(link);
		network_link_close(link);
		((s_link_slot *)link)->out_of_band_consumer = 0;
		((s_link_slot *)link)->initialized = false;
		memset(&g_network_configuration, 0, sizeof(g_network_configuration));
		g_network_subsystems_running = false;
		g_network_packet_transport = 0;
		g_network_message_registry = 0;
		g_network_out_of_band_sender = 0;
		g_session_message_dispatcher = 0;
		g_network_channel_monitor = 0;
		g_network_game_sessions = 0;
	}
}
