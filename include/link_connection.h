/* A link routes packets to connections by address. Each connection can use an acknowledgement stream
   to track packet delivery and a message stream to carry message fragments.
   The simulation can attach more clients to share the same packets. */

#ifndef LINK_CONNECTION_H
#define LINK_CONNECTION_H

#include "base_definitions.h"
#include "network_configuration_records.h"
#include "network_address_checks.h"
#include "simulation_event_dispatch_and_controls.h"
#include "layout_checks.h"

/* Each route stores a connection ID. Removing a route moves the last entry into its place. */
struct s_link_entry
{
	long id;
	byte unknown04[0x1c];
};

struct s_link
{
	byte unknown00[4];
	long sequence;
	byte unknown08[0x18];
	long entry_count;
	s_link_entry entries[1];
};

class c_connection_client;
class c_connection_owner;

/* Each handler's type selects the operations its client takes part in. A priority client
   can request a priority packet even when the other clients have no data. */
enum e_connection_client_flags
{
	_connection_client_packets_flag = 0x1,
	_connection_client_delivered_flag = 0x4,
	_connection_client_lost_flag = 0x8,
	_connection_client_can_close_flag = 0x10,
	_connection_client_priority_flag = 0x20
};

/* The session observer requests both streams and the connection's own client with 0x38.
   The two loopback bits distinguish opposite ends of a connection on the same machine. */
enum e_link_connection_flags
{
	_link_connection_acknowledgement_stream_flag = 0x8,
	_link_connection_message_stream_flag = 0x10,
	_link_connection_own_client_flag = 0x20,
	_link_connection_loopback_flags = 0xc0
};

/* Closing a connection leaves its slot and streams available for reconnection.
   Only disposal returns them to the free pools. */
enum e_link_connection_state
{
	_link_connection_state_free,
	_link_connection_state_initialized,
	_link_connection_state_closed,
	_link_connection_state_connecting,
	_link_connection_state_establishing,
	_link_connection_state_established
};

/* Timer 5 restarts when the link receives voice data, even in a packet with no game payload. */
enum e_link_connection_timer
{
	_link_connection_timer_packet_sent,
	_link_connection_timer_reliable_sent,
	_link_connection_timer_extra_sent,
	_link_connection_timer_packet_received,
	_link_connection_timer_acknowledged,
	_link_connection_timer_voice_received,

	k_link_connection_timer_count
};

struct s_connection_handler
{
	dword type;
	c_connection_client *client;
};

/* A simulation view supplies a close callback and up to four handlers. These clients
   follow the connection's own clients when reading and writing packets. */
struct s_connection_callback
{
	bool initialized;
	byte unknown01[3];
	void *context;
	void (__stdcall *function)(void *context);
	long handler_count;
	s_connection_handler handlers[4];
	bool active;
	/* When set, even clients without the packet flag take part in reading and writing. */
	bool include_all_clients;
};

struct s_connection_counter
{
	long low;
	long high;
};

/* Each timer records network time in milliseconds and the last frame's vertical blank count. */
struct s_connection_timer
{
	long time;
	long unknown04;
	s_connection_counter counter;
};

/* The packet link holds routes and the gateway sends out-of-band messages.
   The local and remote sequence numbers identify this handshake at each end. */
struct s_link_connection
{
	s_link_connection();
	s_link *packet_link;
	void *out_of_band_gateway;
	class c_session_message_dispatcher *handler;
	s_connection_config const *config;
	long acknowledgement_stream_index;
	long message_stream_index;
	/* The connection's own client sends one bit so the receiver can check whether both
	   ends expect all clients to take part in this packet. */
	c_link_connection_own_client own_client;
	bool sent_to_all_clients;
	bool read_by_all_clients;
	byte unknown1e[2];
	long handler_count;
	s_connection_handler handlers[3];
	s_connection_callback *callback;
	c_connection_owner *owner;
	long id;
	dword flags;
	long local_sequence;
	long remote_sequence;
	long state;
	long close_reason;
	s_network_address_and_port previous_address;
	s_network_address_and_port address;
	bool initiator;
	byte unknown85[3];
	long handshake_time;
	long handshake_next_time;
	long handshake_count;
	long establish_time;
	s_connection_timer timers[k_link_connection_timer_count];
};

CHECK_SIZE(s_link_connection, 0xf8);

/* In the outgoing fragment window, next is the newest sequence and end is the sequence
   just before the oldest fragment. Their difference gives the number of occupied slots. */
struct s_network_stream_window
{
	long unknown00;
	long unknown04;
	long next;
	long end;
};

/* Both streams share the fields through owner. Only the message stream has the codec
   table and outgoing window at the offsets shown here. */
struct s_network_stream_header
{
	byte unknown00[4];
	bool active;
	byte unknown05[3];
	long owner;
	void *codec_table;
	s_network_stream_window window;
};

/* The three pools have the same capacity. Each connection takes 0xf8 bytes, each acknowledgement
   stream takes 0x97c bytes and each message stream takes 0x2850 bytes. */
extern void *g_link_connections;
extern void *g_network_acknowledgement_streams;
extern void *g_network_message_streams;
extern long g_link_connection_capacity;

bool link_remove_entry(s_link *link, long id);

void __stdcall message_stream_queue_message(void *stream, long message_type, long message_size, const void *message);

long network_acknowledgement_stream_allocate(long owner);
long network_message_stream_allocate(long owner);
bool link_connection_flags_valid(dword flags);
void link_connection_close(s_link_connection *connection, long reason);
void link_connection_dispose(s_link_connection *connection);
void link_connection_reset_timers(s_link_connection *connection);
void link_connection_reset_timer(s_link_connection *connection, long index);
long link_connection_send_capacity(s_link_connection *connection);
void link_connection_update_handshake(s_link_connection *connection);
void link_connection_send_acknowledge(s_link_connection *connection, bool reliable);

static inline s_link_connection *link_connection_get(long index)
{
	return &((s_link_connection *)g_link_connections)[index];
}

static inline s_network_stream_header *network_acknowledgement_stream_get(long index)
{
	return (s_network_stream_header *)((byte *)g_network_acknowledgement_streams + index * 0x97c);
}

static inline s_network_stream_header *network_message_stream_get(long index)
{
	return (s_network_stream_header *)((byte *)g_network_message_streams + index * 0x2850);
}

/* The observer uses the bytes still outstanding to limit bursts. A packet leaves this total when the
   acknowledgement stream reports its outcome in send order. */
long __fastcall link_connection_get_reliable_bytes(s_link_connection *connection);

/* The pending count includes packets acknowledged ahead of a gap until their turn in send order. */
long __fastcall link_connection_get_reliable_pending(s_link_connection *connection);

/* The observer limits the send rate as the 128-packet window fills. This count measures space from the
   highest acknowledged sequence, even if earlier packets are still pending. */
long __fastcall link_connection_get_reliable_window(s_link_connection *connection);

/* After receiving the peer's sequence number, a connection with a message stream waits for a packet
   acknowledgement before becoming established. Other connections are ready immediately. */
void __fastcall link_connection_establish(s_link_connection *connection, long remote_sequence);

/* Clients read the packet first. Only accepted in-band packets reset the receive timer and pass complete
   messages from the message stream to the session. */
bool __fastcall link_connection_read_packet(
	s_link_connection *connection, s_bitstream *stream, long packet_size, bool out_of_band);

/* Both ends install a route and reset their streams. Only the initiator starts sending requests. A route
   failure closes the connection with reason 2. */
void __fastcall link_connection_connect(
	s_network_address_and_port const *address, s_link_connection *connection, bool initiator);

/* Only the first free slot is tried. Allocation returns NONE if setup fails or no slot is free. */
long __fastcall link_connection_allocate(long unused_owner, dword flags);

/* The connection checks handshake deadlines and client requests to close before polling for data. */
void __stdcall link_connection_update(s_link_connection *connection);

extern bool g_network_subsystems_running;
extern s_connection_counter g_main_time_last_frame_vblank_count;

#endif
