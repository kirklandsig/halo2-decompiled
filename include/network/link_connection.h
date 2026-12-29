/* Describes a connection, its packet clients and the session observer that schedules its sends.
   Start with s_link_connection for the state of one connection and link_connection_update for
   what happens on each update. The link routes packets to connections by address.
   Each connection can use an acknowledgement stream to track packet delivery and a message
   stream to carry message fragments. The simulation can attach more clients to share the same packets. */

#ifndef LINK_CONNECTION_H
#define LINK_CONNECTION_H

#include "base_definitions.h"
#include "network_configuration_records.h"
#include "network_address_checks.h"
#include "network_streams.h"
#include "simulation_event_dispatch_and_controls.h"
#include "layout_checks.h"

enum
{
	k_maximum_link_connections = 15, /* one to each other machine in a full session */
	k_connection_handler_capacity = 3, /* two streams and the connection's own client */
	k_connection_callback_handler_capacity = 4,
	k_packet_payload_buffer_bytes = 0x600,
	k_packet_voice_buffer_bytes = 0x200
};

/* The stream pools use the full record sizes checked in network_streams.h. */
#define k_acknowledgement_stream_bytes 0x97c
#define k_message_stream_bytes 0x2850

/* The connection selects clients by these flags each time it polls for work or reports delivery. */
enum e_connection_client_flags
{
	_connection_client_packets_flag = 0x1,
	_connection_client_unused_flag = 0x2,     /* set by the view but never tested */
	_connection_client_delivered_flag = 0x4, /* early delivery, while an earlier packet still waits */
	_connection_client_retired_flag = 0x8,   /* both delivery and loss, in send order */
	_connection_client_can_close_flag = 0x10,
	_connection_client_priority_flag = 0x20  /* request a priority packet when this client has data */
};

/* The flags chosen when a connection is allocated. The observer asks only for the two streams and the
   connection's own client, so it leaves the near, far and loopback flags clear.
   A connection request swaps near and far at the receiving end. At most one may be set.
   The two loopback flags distinguish the ends of a connection on the same machine. */
enum e_link_connection_flags
{
	_link_connection_near_end_flag = 0x1,
	_link_connection_far_end_flag = 0x2,
	_link_connection_unacknowledged_flag = 0x4,       /* rules out the acknowledgement stream */
	_link_connection_acknowledgement_stream_flag = 0x8,
	_link_connection_message_stream_flag = 0x10,
	_link_connection_own_client_flag = 0x20,
	_link_connection_loopback_first_flag = 0x40,
	_link_connection_loopback_second_flag = 0x80,
	_link_connection_loopback_flags = _link_connection_loopback_first_flag | _link_connection_loopback_second_flag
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

/* The observer uses the close reason to decide whether to try the connection again. */
enum e_link_connection_close_reason
{
	_link_connection_close_reason_none,
	_link_connection_close_reason_link_closed,         /* the link gave up all its connections */
	_link_connection_close_reason_no_route,            /* the link could not install the route */
	_link_connection_close_reason_disposed,
	_link_connection_close_reason_connect_timeout,
	_link_connection_close_reason_refused,
	_link_connection_close_reason_replaced,            /* a new handshake replaces this one silently */
	_link_connection_close_reason_establish_timeout,
	_link_connection_close_reason_host_unreachable = 9,
	_link_connection_close_reason_closed_by_peer,
	_link_connection_close_reason_acknowledgement_error,
	_link_connection_close_reason_message_error,

	/* The session observer closes connections for these. */
	_link_connection_close_reason_address_lost,
	_link_connection_close_reason_channel_unused,      /* no session uses the channel any more */
	_link_connection_close_reason_attempt_failed,
	_link_connection_close_reason_peer_silent,         /* sustained sending without an accepted game packet */
	_link_connection_close_reason_session_request,     /* a session is done with the machine */

	k_link_connection_close_reason_count
};

/* The events that a connection times, each with an s_connection_timer of its own.
   The send timers restart even if the packet builder reports zero bytes.
   Incoming voice restarts its own timer even if the packet has no game data or the clients reject it. */
enum e_link_connection_timer
{
	_link_connection_timer_packet_sent,
	_link_connection_timer_reliable_sent,
	_link_connection_timer_voice_sent,
	_link_connection_timer_packet_received,
	_link_connection_timer_acknowledged,
	_link_connection_timer_voice_received,

	k_link_connection_timer_count
};

class c_packet_link;
class c_connection_client;

/* The session observer schedules packets and tracks delivery. All sizes here are in bytes. */
class c_connection_owner
{
public:
	/* Charge the estimated wire size. If a client deferred data on an active channel,
	   the observer marks that channel as limited by its budget. */
	virtual void packet_sent(long connection_index, long size, bool client_deferred_data) {}

	/* Reports the arrival of an in-band packet to the observer, even if the clients reject it.
	   In-band packets travel through a connection. Out-of-band packets go through the
	   message gateway without a connection. */
	virtual void packet_arrived(long connection_index, long size) {}

	/* Reports that the other machine has acknowledged a packet of this size.
	   The delay is the round trip in milliseconds. */
	virtual void packet_acknowledged(long connection_index, long size, long delay) {}

	/* Count losses and late replies in send order. A lost packet always counts as late. */
	virtual void packet_retired(long connection_index, bool delivered, bool late) {}
	virtual void unused_slot(long connection_index) {}

	/* Decides whether to send a packet for the clients and returns true to send it now.
	   False defers transmission. The priority argument says whether a client with
	   _connection_client_priority_flag has data, and ordinary whether a client without
	   that flag has data. The reliable argument says whether a client requests a
	   sequence number to track delivery. On success, set send_reliable to say whether
	   the packet gets one. Choose whether to pad the packet, write up to voice_capacity
	   bytes of voice and report the voice size and space left for the stream. */
	virtual bool build_packet(long connection_index, bool ordinary, bool priority, bool reliable,
		bool *send_reliable, bool *pad, long *capacity, long *voice_size, long voice_capacity, void *voice_data)
	{
		return false;
	}
};

/* One client registered by a connection or by the simulation view attached to it. */
struct s_connection_handler
{
	dword client_flags; /* e_connection_client_flags */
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
	s_connection_handler handlers[k_connection_callback_handler_capacity];
	bool active; /* The machine running the authoritative simulation sets this for the observer. */
	bool is_established; /* Enables even clients without the packet flag. */
};

/* A 64-bit count of the display's vertical blanks. The connection timers keep it at a four-byte boundary. */
#pragma pack(push, 4)
struct s_vertical_blank_count
{
	union
	{
		struct
		{
			long low;
			long high;
		};
		__int64 value;
	};
};
#pragma pack(pop)
CHECK_SIZE(s_vertical_blank_count, 8);

/* Each connection event records network time in milliseconds and the last scheduled frame boundary. */
struct s_connection_timer
{
	long time;
	long unknown04;
	s_vertical_blank_count counter;
};

/* One slot in the link's connection pool. The observer can reuse it for another handshake
   after the connection closes. */
struct s_link_connection
{
	/* Start free, with no streams, sequence numbers or clients. */
	s_link_connection();

	c_packet_link *packet_link;
	void *out_of_band_gateway;
	class c_session_message_dispatcher *message_dispatcher;
	s_connection_config const *config;
	/* Each index is NONE until the connection acquires that stream. */
	long acknowledgement_stream_index;
	long message_stream_index;
	/* The connection's own client sends one bit so the receiver can check whether both
	   ends expect all clients to take part in this packet. */
	c_link_connection_own_client own_client;
	bool sent_to_all_clients;
	bool read_by_all_clients;
	byte unknown1e[2];
	long handler_count;
	s_connection_handler handlers[k_connection_handler_capacity];
	s_connection_callback *callback; /* NULL until a simulation view attaches */
	c_connection_owner *owner; /* NULL until the observer takes the connection */
	long id; /* index in g_link_connections */

	dword flags; /* e_link_connection_flags */
	long local_sequence;  /* NONE until a handshake starts */
	long remote_sequence; /* NONE until the peer supplies its number */
	long state;           /* e_link_connection_state */
	long close_reason;    /* e_link_connection_close_reason */
	s_network_address_and_port previous_address; /* saved on close */
	s_network_address_and_port address;
	bool initiator;
	byte unknown85[3];

	/* Network times in milliseconds. Only the initiator schedules requests. */
	long handshake_time;
	long handshake_next_time;
	long handshake_count; /* Checked against retry_count but never incremented on send. */
	long establish_time; /* start of the wait for a packet acknowledgement */
	s_connection_timer timers[k_link_connection_timer_count];
};

CHECK_SIZE(s_link_connection, 0xf8);

/* The connection allocates both kinds of c_network_stream through this common prefix.
   Only c_network_message_stream has the codec table and outgoing window here. The number of occupied
   fragment slots in the window is newest minus last_retired. */
struct s_network_stream_header
{
	byte vtable_bytes[sizeof(void *)];
	bool m_active; /* true while a connection holds the slot */
	bool has_error;
	byte pad_06[2];
	long m_owner; /* The connection passes zero for both streams. */
	void *codec_table;
	s_sequence_window m_outgoing_window;
};

/* The memory stage gives each pool 15 slots for distributed play or one for a single connection. */
extern void *g_link_connections;
extern void *g_network_acknowledgement_streams;
extern void *g_network_message_streams;
extern long g_link_connection_capacity;

extern bool g_network_subsystems_running;
extern s_vertical_blank_count g_main_time_last_frame_target_vblank;

/* Removes the first route for connection_index and returns true if it finds one. Otherwise it returns false.
   The last route takes its place unless the removed route is already last.
   network_link_add_route in link_endpoints_and_routes.h is the counterpart. */
bool network_link_remove_route(c_packet_link *link, long connection_index);

/* Encode message_size bytes and queue the checksum, header and body in fragments.
   A full window or an allocation that still fails after compaction sets the stream error.
   Fragments already queued stay in the window. */
void __stdcall message_stream_queue_message(
	void *message_stream, long message_type, long message_size, void const *message_data);

/* Both functions allocate the first free stream and return its pool index.
   They reset the stream and record its owner. Both return NONE if networking is off
   or the pool is full. The message stream also takes the shared message type table. */
long network_acknowledgement_stream_allocate(long owner);
long network_message_stream_allocate(long owner);

/* Returns whether e_link_connection_flags can stand together. Only the low byte is valid. An unacknowledged
   connection cannot use an acknowledgement stream.
   A message stream needs acknowledgements and the connection's own client needs both streams.
   Each pair of end flags is mutually exclusive. */
bool link_connection_flags_valid(dword flags);

/* Closes the connection for an e_link_connection_close_reason. Notifies the view, removes the route and saves the
   address. An established connection also tells the peer the reason, except _link_connection_close_reason_replaced. */
void link_connection_close(s_link_connection *connection, long reason);

/* Close an open connection, free queued fragments and return its streams and slot to their pools. */
void link_connection_dispose(s_link_connection *connection);

/* Stamp all timers, or one e_link_connection_timer, with the network and frame clocks. */
void link_connection_reset_timers(s_link_connection *connection);
void link_connection_reset_timer(s_link_connection *connection, long index);

/* Return free bytes in the outgoing fragment window, or zero without an established message stream. */
long link_connection_send_capacity(s_link_connection *connection);

/* Updates the initiator's handshake by queuing a request when the retry time and count allow it.
   A timeout closes the connection before another request can be queued. */
void link_connection_update_handshake(s_link_connection *connection);

/* Sends both sequence numbers to the peer in reply to its handshake. With a message stream, the reply is queued only
   when first_handshake is true. Without that stream, every request is answered through the gateway. */
void link_connection_send_acknowledge(s_link_connection *connection, bool first_handshake);

/* Returns the slot at a pool index from zero through g_link_connection_capacity - 1. This and the next two
   lookups do not check the index or whether the slot is in use. */
static inline s_link_connection *link_connection_get(long index)
{
	return &((s_link_connection *)g_link_connections)[index];
}

static inline s_network_stream_header *network_acknowledgement_stream_get(long index)
{
	return (s_network_stream_header *)((byte *)g_network_acknowledgement_streams +
		index * k_acknowledgement_stream_bytes);
}

static inline s_network_stream_header *network_message_stream_get(long index)
{
	return (s_network_stream_header *)((byte *)g_network_message_streams +
		index * k_message_stream_bytes);
}

/* Returns the bytes of the packets whose outcome is still open. Bytes leave the total when the stream reports
   the packet's delivery or loss in send order. This and the next two counts are zero unless the connection is
   established and tracks acknowledgements. */
long __fastcall link_connection_get_reliable_bytes(s_link_connection *connection);

/* Returns the number of packets whose outcome is still open. It includes packets acknowledged ahead of a gap until
   their turn in send order. */
long __fastcall link_connection_get_reliable_pending(s_link_connection *connection);

/* Return 128 minus the gap between the newest send and the highest acknowledged sequence.
   The count starts at 127. The observer uses it to limit the send rate even when earlier
   packets are still pending. */
long __fastcall link_connection_get_reliable_window(s_link_connection *connection);

/* Accepts the peer's handshake. The first one saves the peer's sequence number and resets the timers. With a
   message stream, the connection waits for a packet acknowledgement before it counts as established. Without one it
   is established at once. A repeat can still trigger an out-of-band reply. */
void __fastcall link_connection_establish(s_link_connection *connection, long remote_sequence);

/* Passes a received packet to the clients and returns true if they accept it, even if a client discards its tail.
   In-band reads start at bit zero and report packet_size in wire bytes. Only accepted ones reset the receive timer
   and dispatch messages. Out-of-band reads start at the current bit position. */
bool __fastcall link_connection_read_packet(
	s_link_connection *connection, s_bitstream *stream, long packet_size, bool out_of_band);

/* Starts a handshake with the machine at address. Installs a route and resets the streams.
   Only the initiator sends requests. At the same address and receiving endpoint, a different
   local sequence replaces the old connection. An equal sequence on another connection closes
   this one with the no-route reason. So does a full route table when a new slot is needed.
   A route already assigned to this connection needs no new slot. */
void __fastcall link_connection_connect(
	s_network_address_and_port const *address, s_link_connection *connection, bool initiator);

/* Allocates a connection with the streams requested by flags and returns its pool index.
   Only the first free slot is tried. Returns NONE if networking is off, no slot is free
   or setup fails. The formatted connection name is unused. */
long __fastcall link_connection_allocate(long unused_connection_name, dword flags);

/* Check handshake deadlines and client requests to close. While establishing or established,
   poll clients, send at most one data packet and check delivery even if nothing went out. */
void __stdcall link_connection_update(s_link_connection *connection);

#endif
