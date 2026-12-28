/* The network's work for one frame: it updates the network services and sends pending messages, during loading too.
   The transport, which runs the console's network libraries while the network cable is connected, calls two more
   functions here. They open and close the packet link as the connection comes and goes. */

#ifndef NETWORK_FRAME_H
#define NETWORK_FRAME_H

class c_packet_link;
struct s_network_observer;
struct s_network_message_gateway;
class c_network_game_session;

/* The parts of the network. network_create_subsystems sets the pointers. */
extern c_packet_link *g_network_packet_transport;               /* the packet link: sends and receives the packets */
extern s_network_observer *g_network_channel_monitor;           /* the observer: keeps a channel to each other machine */
extern s_network_message_gateway *g_network_out_of_band_sender; /* the message gateway: messages outside a connection */
extern c_network_game_session *g_network_game_sessions;         /* an array of three, by e_network_session_slot */

/* Reopen the packet link if the network is running and the link exists. */
void __stdcall network_link_on_transport_startup(long unused);

/* Close the packet link and turn off the observer's bandwidth control. Do nothing if the network is stopped.
   Connections close before the link's endpoints. The link drops all its routes, but some connections can stay
   open because the loop that closes them can skip some (see network_link_close_connections). */
void __stdcall network_link_on_transport_shutdown(long unused);

/* Run the three sessions and the observer and send their traffic at the same timestamp.
   Do nothing if the network is stopped. The distributed host flushes changed entities before
   the connections send. */
void __fastcall network_send_frame_updates(void);

/* Update the transport and, while the network is running, searches, voice and online tasks. Those share a
   fixed network time for this update. */
void __fastcall network_update_services(void);

#endif
