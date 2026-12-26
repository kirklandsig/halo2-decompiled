/* The game updates network services and sends pending messages each frame, including during loading. */

#ifndef NETWORK_FRAME_H
#define NETWORK_FRAME_H

class c_packet_link;
struct s_network_observer;
struct s_network_message_gateway;
class c_network_game_session;

extern c_packet_link *g_network_packet_transport;
extern s_network_observer *g_network_channel_monitor;
extern s_network_message_gateway *g_network_out_of_band_sender;
extern c_network_game_session *g_network_game_sessions;

/* Reopen the packet link if the network is running and the link exists. */
void __stdcall network_link_on_transport_startup(long unused);

/* The connections close before the link. The observer stops controlling bandwidth. */
void __stdcall network_link_on_transport_shutdown(long unused);

/* All three sessions and the observer use the same timestamp while preparing outgoing traffic. The
   distributed host flushes changed entities before the connections send their packets. */
void __fastcall network_send_frame_updates(void);

/* The transport runs even while the other services are stopped. Once active, searches, voice and online
   tasks share a fixed network time for this update. */
void __fastcall network_update_services(void);

#endif
