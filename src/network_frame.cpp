// @flags /O2 /Gr
/* NETWORK_FRAME.CPP: opening and closing the network link and the
   observer's activity with the network. Nothing in retail calls
   these or holds their addresses. */

#include "base_definitions.h"
#include "session_channel_observer.h"

class c_packet_link;

/* link_connection.cpp */
extern bool g_network_subsystems_running;

/* the link and the observer of the network */
c_packet_link *g_network_packet_transport;
s_network_observer *g_network_channel_monitor;

/* link_endpoints_and_routes.cpp */
bool network_link_open(c_packet_link *link);
void network_link_close(c_packet_link *link);
void network_link_close_connections(c_packet_link *link);

/* network_link_on_transport_startup and network_link_on_transport_shutdown keep the standard convention (ret 4,
   the argument unused): no data or code in retail holds their addresses and nothing calls
   them. Their bodies match byte for byte with the standard marker; without
   it LTCG drops the unused argument (plain ret). */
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

// Closes the connections and the link and stops the observer when the transport shuts down.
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
struct c_entry_table;
s_network_message_gateway *g_network_out_of_band_sender;
c_network_game_session *g_network_game_sessions;
void network_session_run_state(c_network_game_session *session);
void network_observer_update(s_network_observer *observer);
void entry_table_flush_updates(c_entry_table *table);
void network_link_update_connections(c_packet_link *link);
void network_message_gateway_send_pending_messages(s_network_message_gateway *gateway);

// Updates the sessions, observer and connections after the game has run, and sends what is waiting.
// @retail 0x8dfc0
void network_send_frame_updates(void)
{
 if (g_network_subsystems_running)
 {
  g_network_time_is_fixed = true;
  g_network_time_fixed_value = GetTickCount();
  for (long offset = 0; offset < 3 * 0x78b8; offset += 0x78b8)
   network_session_run_state((c_network_game_session *)((byte *)g_network_game_sessions + offset));
  network_observer_update(g_network_channel_monitor);
  if (!g_simulation_halted)
  {
   c_simulation_world_state *world = (c_simulation_world_state *)g_simulation_shared_game;
   long state = world->state;
   if (state && g_current_game_options && g_current_game_options->is_running && (state == 4 || state == 5) && state != 3 && state != 5)
    entry_table_flush_updates((c_entry_table *)&world->distribution->replicated_entries);
  }
  network_link_update_connections(g_network_packet_transport);
  network_message_gateway_send_pending_messages(g_network_out_of_band_sender);
  g_network_time_is_fixed = false;
  g_network_time_fixed_value = GetTickCount();
 }
}


void transport_update(void);
void bandwidth_estimate_update(void);
void system_link_search_update(void);
void online_search_update(void);
void network_session_interface_update(void);
void online_tasks_update(void);
void voice_run_frame(void);
void matchmaking_statistics_update(void);
void online_round_update(void);
void player_configuration_cache_update(void);
void pending_messages_start_transfers(void);
void online_result_upload_update(void);

// Updates the transport, searches, online tasks, voice and other network services for a frame.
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
