// @flags /O2 /Gr
/* Network shutdown cancels online work and closes sessions before releasing their channels.
   The dispatcher, the gateway and the packet link stay in place until the sessions are closed. The dispatcher passes
   received messages on. The gateway (g_network_out_of_band_sender) exchanges messages with machines outside
   connections. */

#include "transport_and_bandwidth.h"
#include "base_definitions.h"
#include "session_channel_observer.h"
#include <string.h>
#include "network_lifecycle.h"
#include "network_session_records.h"
#include "network_configuration_records.h"
#include "network_shutdown.h"
#include "session_message_dispatch.h"
#include "link_connection.h"
#include "network_frame.h"
#include "pending_message_queue.h"
#include "online_tasks.h"
#include "party_and_match_sessions.h"
#include "session_search_lists.h"
#include "network_session_host_and_peers.h"
#include "network_memory_dispose.h"
#include "pending_messages.h"
#include "link_endpoints_and_routes.h"
#include "system_link_globals.h"
#include "session_interface_globals.h"
#include "online_result_cache.h"
#include "online_round_state.h"

/* The table of message types and the dispatcher. The gateway uses the same table. */
c_network_message_type_table *g_network_message_registry;
c_session_message_dispatcher *g_session_message_dispatcher;

// Cancels the online work, closes the sessions and their channels, and takes the dispatcher, the gateway and the
// packet link apart. Does nothing unless g_network_subsystems_running is set. Startup sets it last.
// All checks that guard further initialization succeed, so startup never calls this function on failure.
// @retail 0x8dd70
void network_shut_down_subsystems(void)
{
	if (g_network_subsystems_running)
	{
		// Cancel the pending file transfers to and from online storage. Each transfer's task closes before its
		// request hears of the cancellation.
		for (long index = 0; index < k_maximum_pending_messages; index++)
			pending_message_finish(index, _pending_message_result_canceled);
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
		// As in the original, closing a pending round task looks it up in the disposed pool.
		if (ONLINE_ROUND->state && ONLINE_ROUND->task != NONE)
			online_task_close(ONLINE_ROUND->task);

		// The online round occupies the end of the matchmaking statistics block.
		memset(&g_matchmaking_statistics, 0, (size_t)k_matchmaking_statistics_size);
		memset(&g_network_session_interface_globals, 0, sizeof(g_network_session_interface_globals));
		network_session_manager_dispose();
		session_search_end();
		online_search_stop();
		memset(&g_network_link_globals, 0, sizeof(g_network_link_globals));

		// Each session leaves the list before its channels close.
		// NONE means the session is not set up. A closed session has state _network_session_state_none (0).
		for (long index = 0; index < k_network_session_count; index++)
		{
			c_network_game_session *session = &g_network_game_sessions[index];
			if (session->session_list)
				session->session_list->sessions[session->owner_index] = 0;
			if (session->state != NONE)
				network_session_close(session);
			session->state = NONE;
			session->network_type = NONE;
			session->session_kind = _network_session_kind_none;
			session->out_of_band_sender = 0;
			session->observer = 0;
		}
		network_observer_dispose_channels(g_network_channel_monitor);
		network_memory_dispose();

		// The dispatcher detaches from the gateway before the gateway detaches from the link.
		/* The reads through the addresses of the global pointers match the original's code. */
		c_session_message_dispatcher *dispatcher =
			*(c_session_message_dispatcher *const *)&g_session_message_dispatcher;
		if (g_session_message_dispatcher->initialized)
		{
			if (g_session_message_dispatcher->gateway)
			{
				g_session_message_dispatcher->gateway->dispatcher = 0;
				dispatcher->gateway = 0;
			}
			dispatcher->session_list = 0;
			dispatcher->messages = 0;
			dispatcher->packet_link = 0;
			dispatcher->initialized = false;
		}
		s_network_message_gateway *gateway = *(s_network_message_gateway *const *)&g_network_out_of_band_sender;
		if (g_network_out_of_band_sender->is_initialized[0])
		{
			if (g_network_out_of_band_sender->link)
			{
				g_network_out_of_band_sender->link->m_out_of_band_consumer = 0;
				gateway->link = 0;
			}
			gateway->dispatcher = 0;
			gateway->codec_table = 0;
			gateway->is_initialized[0] = false;
		}

		// The connections close before the packet link itself.
		memset(g_network_message_registry, 0, sizeof(*g_network_message_registry));
		c_packet_link *link = *(c_packet_link *const *)&g_network_packet_transport;
		network_link_close_connections(link);
		network_link_close(link);
		link->m_out_of_band_consumer = 0;
		link->m_initialized = false;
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
