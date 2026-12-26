// @flags /O2 /Gr
/* The game updates network services and sends pending messages each frame, including during loading.
   Transport callbacks open and close the link as connectivity changes. */

#include "base_definitions.h"
#include "session_channel_observer.h"

#include "network_frame.h"
#include "link_connection.h"
#include "link_endpoints_and_routes.h"
#include "network_session_host_and_peers.h"
#include "simulation_entity_table.h"
#include "out_of_band_packets.h"
#include "transport.h"
#include "network_bandwidth_estimate.h"
#include "session_search_lists.h"
#include "session_local_users.h"
#include "online_tasks.h"
#include "online_session_and_ratings.h"
#include "recent_players_cache.h"
#include "pending_message_queue.h"
#include "online_storage.h"

class c_packet_link;

c_packet_link *g_network_packet_transport;
s_network_observer *g_network_channel_monitor;

/* network_create_subsystems registers both transport callbacks. Each takes an unused context
   argument to match the original calling convention. */
// @retail 0x8e090 standard
void __stdcall network_link_on_transport_startup(long unused)
{
	if (g_network_subsystems_running)
	{
		c_packet_link *link = g_network_packet_transport;
		if (link)
			network_link_open(link);
	}
}

// The connections close before the link. The observer stops controlling bandwidth.
// @retail 0x8e0b0 standard
void __stdcall network_link_on_transport_shutdown(long unused)
{
	if (g_network_subsystems_running)
	{
		if (g_network_packet_transport)
		{
			network_link_close_connections(g_network_packet_transport);
			network_link_close(g_network_packet_transport);
		}
		if (g_network_channel_monitor)
			g_network_channel_monitor->bandwidth_control_enabled = false;
	}
}

#include <xtl.h>
#include "globals.h"
#include "network_session_records.h"
#include "simulation_view_records.h"

struct s_network_message_gateway;
struct c_simulation_entity_database;
s_network_message_gateway *g_network_out_of_band_sender;
c_network_game_session *g_network_game_sessions;

/* The party's session, the one being joined and that of the match. */
enum { k_network_session_count = 3 };

// All three sessions and the observer use the same timestamp while preparing outgoing traffic.
// The distributed host flushes changed entities before the connections send their packets.
// @retail 0x8dfc0
void network_send_frame_updates(void)
{
	if (g_network_subsystems_running)
	{
		g_network_time_is_fixed = true;
		g_network_time_fixed_value = GetTickCount();
		for (long offset = 0; offset < k_network_session_count * (long)sizeof(c_network_game_session); offset += sizeof(c_network_game_session))
			network_session_run_state((c_network_game_session *)((byte *)g_network_game_sessions + offset));
		network_observer_update(g_network_channel_monitor);
		if (!g_simulation_halted)
		{
			c_simulation_world_state *world = (c_simulation_world_state *)g_simulation_shared_game;
			long state = world->state;
			// Only the authority of a distributed game gets through, whose world is in state 4. The tests overlap as in
			// the original.
			if (state && g_current_game && g_current_game->is_running && (state == 4 || state == 5) && state != 3 && state != 5)
				entry_table_flush_updates((c_simulation_entity_database *)&world->distribution->replicated_entries);
		}
		network_link_update_connections(g_network_packet_transport);
		network_message_gateway_send_pending_messages(g_network_out_of_band_sender);
		g_network_time_is_fixed = false;
		g_network_time_fixed_value = GetTickCount();
	}
}

void voice_run_frame(void);

// The transport runs even while the other services are stopped. Once active, searches, voice
// and online tasks share a fixed network time for this update.
// @retail 0x8df50
void network_update_services(void)
{
	transport_update();
	if (g_network_subsystems_running)
	{
		g_network_time_is_fixed = true;
		g_network_time_fixed_value = GetTickCount();
		bandwidth_estimate_update();
		system_link_search_update();
		online_search_update();
		network_session_interface_update();
		online_tasks_update();
		voice_run_frame();
		matchmaking_statistics_update();
		online_round_update();
		player_configuration_cache_update();
		pending_messages_start_transfers();
		online_result_upload_update();
		g_network_time_is_fixed = false;
		g_network_time_fixed_value = GetTickCount();
	}
}
