// @flags /O2 /Ob1 /arch:SSE /Gr
/* A connection carries packets between this machine and one peer. The peer is another machine or,
   over loopback, this one. Several parts of the game, the connection's clients, share each packet:
   - the acknowledgement stream numbers packets and learns which ones arrive
   - the message stream carries messages in fragments
   - the connection's own client checks whether both ends expect all clients to take part
   - a distributed simulation view attaches its client when it opens the channel, and that client
     takes part once the view is established
   If the session observer owns the connection, it decides when to send and how large a packet can be.

   Start at link_connection_update, at the end. It runs the handshake, closes the connection on a
   timeout or at a client's request, sends at most one packet and reports deliveries and losses.
   link_connection_read_packet takes in the peer's packets. Other functions take connections and streams
   from their pools, start and close connections, and count the data still under way for the observer.

   Two kinds of sequence number appear here. local_sequence and remote_sequence each identify one
   end's handshake. A packet's sequence is its number in the acknowledgement stream. A packet with
   such a number is called reliable: the connection never sends it again, but tells the clients
   whether it arrived so they can send lost data in a later packet. */

#include "base_definitions.h"
#include "x87_round.h"
#include "globals.h"
#include "link_connection.h"
#include "network_streams.h"
#include "network_lifecycle.h"
#include "session_message_dispatch.h"
#include <xtl.h>
#include <string.h>
#include "out_of_band_packets.h"
#include "bitstream.h"
#include "network_connection_messages.h"
#include "bitstream_vectors.h"
#include "link_endpoints_and_routes.h"

// A connect request carries only the low byte of the flags.
#define k_invalid_connection_flags 0xffffff00
// In a walk over the clients, this bit of the index says that the rest is a place in the simulation view's list.
#define k_callback_client_flag 0x80000000
#define k_client_index_mask 0x7fffffff

enum
{
	k_padding_count_bits = 14, /* enough to count every bit of a full payload buffer */
	k_decoded_message_bytes = 0x10000,
	k_connection_client_limit = k_connection_handler_capacity + k_connection_callback_handler_capacity,
	k_all_connection_clients = 0 /* a walk that requires no flags visits every client */
};

/* Marks a connection slot as free, with no streams, clients or sequence numbers.
   link_connection_initialize adds the requested streams and clients. link_connection_connect sets the address. */
// @retail 0x81390
s_link_connection::s_link_connection()
{
	sent_to_all_clients = false;
	read_by_all_clients = false;
	packet_link = 0;
	out_of_band_gateway = 0;
	message_dispatcher = 0;
	handler_count = 0;
	acknowledgement_stream_index = NONE;
	message_stream_index = NONE;
	memset(handlers, 0, sizeof(handlers));
	local_sequence = NONE;
	remote_sequence = NONE;
	callback = 0;
	owner = 0;
	flags = 0;
	state = _link_connection_state_free;
	close_reason = _link_connection_close_reason_none;
	memset(&address, 0, sizeof(address));
	handshake_next_time = 0;
	link_connection_reset_timers(this);
}

/* Connections and streams can be allocated only while the network subsystems are running. */
bool g_network_subsystems_running;

/* The frame clock: the vertical blank of the display on which the last frame is due to end.
   main_frame_timing.cpp advances it. The connection timers record it beside the network time. */
s_vertical_blank_count g_main_time_last_frame_target_vblank;

/* Returns the network time in milliseconds. It stays fixed during an update so all connections see the same time. */
static inline long network_time_now(void)
{
	if (g_network_time_is_fixed)
		return g_network_time_fixed_value;
	return GetTickCount();
}

/* Returns the milliseconds of network time since time. */
static inline long network_ticks_since(long time)
{
	return network_time_now() - time;
}

/* Returns the connection's acknowledgement stream. The connection must have one.
   The pool lookup gives the header that both kinds of stream begin with, hence the cast. */
static inline c_network_acknowledgement_stream *link_connection_acknowledgement_stream(s_link_connection *connection)
{
	return (c_network_acknowledgement_stream *)network_acknowledgement_stream_get(connection->acknowledgement_stream_index);
}

/* Takes the first free acknowledgement stream and returns its index, or NONE if the pool is full or inactive.
   The stream only records owner, and connections pass zero. network_message_stream_allocate does the same
   for message streams. */
// @retail 0x820f0
long network_acknowledgement_stream_allocate(long owner)
{
	long result = NONE;

	if (g_network_subsystems_running && g_link_connection_capacity > 0)
	{
		for (long i = 0; i < g_link_connection_capacity; i++)
		{
			if (!network_acknowledgement_stream_get(i)->m_active)
			{
				s_network_stream_header *stream = network_acknowledgement_stream_get(i);
				acknowledgement_stream_reset(stream);
				stream->m_owner = owner;
				stream->m_active = true;
				result = i;
				break;
			}
		}
	}
	return result;
}

/* Takes the first free message stream and returns its index, or NONE if the pool is full or inactive.
   The stream uses the shared message table to encode and decode session messages. */
// @retail 0x82150
long network_message_stream_allocate(long owner)
{
	long result = NONE;

	if (g_network_subsystems_running && g_link_connection_capacity > 0)
	{
		for (long i = 0; i < g_link_connection_capacity; i++)
		{
			if (!network_message_stream_get(i)->m_active)
			{
				s_network_stream_header *stream = network_message_stream_get(i);
				message_stream_reset(stream);
				stream->m_owner = owner;
				stream->m_active = true;
				stream->codec_table = &g_network_runtime_objects.known_message_types;
				result = i;
				break;
			}
		}
	}
	return result;
}

/* Returns whether the flags can stand together. The message stream needs the acknowledgement stream's delivery
   reports. The connection's own client needs both streams. A connection can be marked as the near or the far
   end, never both. The receiver of a connect request swaps the two, because the sender's near end is its far
   end. The observer sets neither on the connections it allocates. The two ends of a loopback pair, a connection
   within this machine, exclude each other too. */
// @retail 0x880b0
bool link_connection_flags_valid(dword flags)
{
	bool valid = !(flags & k_invalid_connection_flags) &&
		(!(flags & _link_connection_near_end_flag) || !(flags & _link_connection_far_end_flag)) &&
		(!(flags & _link_connection_loopback_first_flag) || !(flags & _link_connection_loopback_second_flag));
	if (flags & _link_connection_unacknowledged_flag)
		valid = valid && !(flags & _link_connection_acknowledgement_stream_flag);
	if (!(flags & _link_connection_acknowledgement_stream_flag))
		valid = valid && !(flags & (_link_connection_message_stream_flag | _link_connection_own_client_flag));
	if (!(flags & _link_connection_message_stream_flag))
		valid = valid && !(flags & _link_connection_own_client_flag);
	return valid;
}

/* Closes the connection, removes its route if present and records the reason. An attached simulation view
   learns of it through its callback. Only an established connection queues a notice of the reason for the peer.
   The reason _link_connection_close_reason_replaced suppresses that notice. */
// @retail 0x88650
void link_connection_close(s_link_connection *connection, long reason)
{
	if (connection->state == _link_connection_state_established && reason != _link_connection_close_reason_replaced)
	{
		s_network_message_connect_closed message;

		message.sender_sequence = connection->local_sequence;
		message.receiver_sequence = connection->remote_sequence;
		message.reason = reason;
		// The queue takes the pointer to the destination as a long, here and in the handshake below.
		network_message_out_of_band_queue(connection->out_of_band_gateway, (long)&connection->address,
			_network_message_type_connect_closed, sizeof(message), &message);
	}
	if (connection->callback)
		connection->callback->function(connection->callback->context);
	network_link_remove_route(connection->packet_link, connection->id);
	connection->previous_address = connection->address;
	connection->state = _link_connection_state_closed;
	connection->close_reason = reason;
	connection->local_sequence = NONE;
	connection->remote_sequence = NONE;
}

/* Closes the connection if it is open and gives it up for good. The queued fragments are released before the streams
   and the connection return to their pools. */
// @retail 0x886e0
void link_connection_dispose(s_link_connection *connection)
{
	if (connection->state > _link_connection_state_closed)
		link_connection_close(connection, _link_connection_close_reason_disposed);
	connection->owner = 0;
	if (connection->message_stream_index != NONE)
	{
		s_network_stream_header *stream = network_message_stream_get(connection->message_stream_index);
		message_stream_reset(stream);
		stream->m_active = false;
		stream->m_owner = 0;
		connection->message_stream_index = NONE;
	}
	if (connection->acknowledgement_stream_index != NONE)
	{
		s_network_stream_header *stream = network_acknowledgement_stream_get(connection->acknowledgement_stream_index);
		stream->m_active = false;
		stream->m_owner = 0;
		connection->acknowledgement_stream_index = NONE;
	}
	connection->state = _link_connection_state_free;
}

/* Stamps all timers with the network time and the frame clock. */
// @retail 0x88d20
void link_connection_reset_timers(s_link_connection *connection)
{
	for (long i = 0; i < k_link_connection_timer_count; i++)
	{
		connection->timers[i].time = network_time_now();
		connection->timers[i].counter = g_main_time_last_frame_target_vblank;
	}
}

/* Stamps one e_link_connection_timer with the network time and the frame clock. */
// @retail 0x88d70
void link_connection_reset_timer(s_link_connection *connection, long index)
{
	connection->timers[index].time = network_time_now();
	connection->timers[index].counter = g_main_time_last_frame_target_vblank;
}

/* Returns the estimated wire bytes of the numbered packets whose delivery or loss is still to be reported in
   send order. The observer uses this total to limit bursts. This and the next two counts return zero unless
   the connection is established and has an acknowledgement stream. */
// @retail 0x88fd0
long link_connection_get_reliable_bytes(s_link_connection *connection)
{
	long result = 0;

	if (connection->state == _link_connection_state_established &&
		(connection->flags & _link_connection_acknowledgement_stream_flag))
		result = link_connection_acknowledgement_stream(connection)->m_outstanding_bytes;
	return result;
}

/* Returns the number of packets that link_connection_get_reliable_bytes adds up. A packet acknowledged ahead
   of a gap still counts until its turn in send order. */
// @retail 0x89000
long link_connection_get_reliable_pending(s_link_connection *connection)
{
	long result = 0;

	if (connection->state == _link_connection_state_established &&
		(connection->flags & _link_connection_acknowledgement_stream_flag))
	{
		c_network_acknowledgement_stream *stream = link_connection_acknowledgement_stream(connection);
		result = stream->m_send_window.newest - stream->m_last_processed_sequence;
	}
	return result;
}

/* Returns the allowance for numbered packets before the peer has to acknowledge a newer one. It is 128 minus
   the gap between the newest send and the highest acknowledged sequence. The count starts at 127, because a reset
   leaves the highest acknowledged sequence one below the newest. The observer slows its sends as it falls.
   The stream has a second limit: a new packet can be at most 127 ahead of the last one reported in send order.
   It can therefore refuse a packet while this count is above zero. */
// @retail 0x89030
long link_connection_get_reliable_window(s_link_connection *connection)
{
	long result = 0;

	if (connection->state == _link_connection_state_established &&
		(connection->flags & _link_connection_acknowledgement_stream_flag))
	{
		c_network_acknowledgement_stream *stream = link_connection_acknowledgement_stream(connection);
		result = stream->m_highest_acknowledged_sequence - stream->m_send_window.newest + k_sent_packet_window_size;
	}
	return result;
}

/* Returns the free space in the outgoing fragment window in bytes.
   Returns zero if the connection is not established or has no message stream.
   Each free slot in the message stream's 512-slot window contributes 32 bytes.
   The checksum and message header also take up space in these slots. */
// @retail 0x89070
long link_connection_send_capacity(s_link_connection *connection)
{
	long result = 0;

	if (connection->state == _link_connection_state_established &&
		(connection->flags & _link_connection_message_stream_flag))
	{
		s_sequence_window *window = &network_message_stream_get(connection->message_stream_index)->m_outgoing_window;
		result = (window->last_retired - window->newest + k_stream_window_size) << k_stream_fragment_size_shift;
	}
	return result;
}

/* Queues the initiator's connection request when it is due or closes the connection if the
   handshake times out. The configured interval sets the next retry time. The test against
   retry_count never ends the retries, because sending a request does not increment handshake_count. */
// @retail 0x890b0
void link_connection_update_handshake(s_link_connection *connection)
{
	if (network_ticks_since(connection->handshake_time) >= connection->config->connect_timeout)
	{
		link_connection_close(connection, _link_connection_close_reason_connect_timeout);
		return;
	}
	if (network_ticks_since(connection->handshake_next_time) >= 0 &&
		connection->handshake_count < connection->config->retry_count)
	{
		// The request stores the local sequence as a signed long to match the original's code.
		// The request codec reads the same bits as a dword.
		struct
		{
			long sequence;
			dword flags;
		} message;

		message.flags = connection->flags;
		message.sequence = connection->local_sequence;
		network_message_out_of_band_queue(connection->out_of_band_gateway, (long)&connection->address,
			_network_message_type_connect_request, sizeof(message), &message);
		connection->handshake_next_time = network_time_now() + connection->config->retry_interval;
	}
}

/* Replies to the peer's handshake with both sequence numbers. A message stream queues
   only the first reply. Without one, every call queues a reply outside the connection,
   even when the peer's message is itself a reply. */
// @retail 0x89180
void link_connection_send_acknowledge(s_link_connection *connection, bool first_handshake)
{
	s_network_message_connection_established message;

	message.sender_sequence = connection->local_sequence;
	message.receiver_sequence = connection->remote_sequence;
	if (connection->flags & _link_connection_message_stream_flag)
	{
		if (first_handshake)
			message_stream_queue_message(network_message_stream_get(connection->message_stream_index),
				_network_message_type_connect_establish, sizeof(message), &message);
	}
	else
	{
		network_message_out_of_band_queue(connection->out_of_band_gateway, (long)&connection->address,
			_network_message_type_connect_establish, sizeof(message), &message);
	}
}

// Accepts the peer's handshake and replies to it. The first one arrives while the connection is connecting.
// It supplies the peer's sequence number and resets the timers. With a message stream, only the first gets
// a reply, and the connection stays in the establishing state until the peer acknowledges a packet.
// Without one, the connection is established at once and every handshake gets a reply.
// @retail 0x88360
void link_connection_establish(s_link_connection *connection, long remote_sequence)
{
	bool first_handshake = false;

	if (connection->state == _link_connection_state_connecting)
	{
		connection->state = _link_connection_state_establishing;
		connection->establish_time = network_time_now();
		connection->remote_sequence = remote_sequence;
		first_handshake = true;
		link_connection_reset_timers(connection);
		if (!(connection->flags & _link_connection_message_stream_flag))
			connection->state = _link_connection_state_established;
	}
	link_connection_send_acknowledge(connection, first_handshake);
}

/* A client is a part of the game that puts data into the connection's packets. It writes its part of a packet
   and reads the part that its counterpart at the other end wrote. Clients write and read in the same order.
   Until the view is established, only clients with the packet flag take part. All that take part reserve space
   before any of them writes.
   The two streams, the connection's own client and the view's client declare these methods in the same order
   in classes of their own. The connection casts them to this class to call them. */
class c_connection_client
{
public:
	/* The connection never calls this. */
	virtual long unused_slot()
	{
		return 0;
	}
	/* Returns true to have the connection closed and gives an e_link_connection_close_reason. */
	virtual bool should_close(long *reason)
	{
		return false;
	}
	/* Returns true to request a packet and sets reliable if that packet needs a sequence number, so its
	   delivery can be tracked. The caller starts reliable at false. The acknowledgement stream requests
	   packets but never a number. */
	virtual bool has_data(bool *reliable)
	{
		return false;
	}
	/* Returns the number of bits to set aside for this client. capacity is the size of the packet in bits
	   and available is what the clients before this one have left of it. */
	virtual long reserve_bits(long capacity, long available)
	{
		return 0;
	}
	/* Writes this client's part of the packet and returns true if the client has to defer data.
	   bits is this client's reservation. remaining is reserved for later clients and the padding flag.
	   sequence is the packet's number, or NONE if it has none. */
	virtual bool write_packet(long sequence, s_bitstream *stream, long bits, long remaining)
	{
		return false;
	}
	/* Reads this client's part and returns an e_packet_read_result. Any result but _packet_read_done stops
	   the clients after it from reading. sequence is NONE until the acknowledgement stream, which reads
	   first, fills in the packet's number. */
	virtual long read_packet(long *sequence, s_bitstream *stream)
	{
		return _packet_read_done;
	}
	/* Reports that a packet arrived while an older one still waits. packet_retired follows in its turn.
	   No client in the game has the flag that asks for this early report. */
	virtual void packet_delivered(long sequence)
	{
	}
	/* Reports in send order whether a packet arrived or was lost. */
	virtual void packet_retired(long sequence, bool delivered)
	{
	}
};

/* Starts reading a received packet at bit zero. As in bitstream_begin_reading, a stream that begins with
   k_debug_marker, a reserved value, is refused by setting its error flag. */
static inline void stream_begin_reading(s_bitstream *stream)
{
	stream->mode = _bitstream_mode_reading;
	stream->bit_position = 0;
	stream->checkpoint_count = 0;
	stream->error = false;
	if (bitstream_read_number(stream, k_stream_dword_bits) == k_debug_marker)
	{
		stream->error = true;
		return;
	}
	stream->bit_position = 0;
	stream->error = false;
}

/* A walk over the clients of a connection. A handler is a client with its flags. The connection's own handlers
   come first, then those of the attached simulation view, which connection->callback holds. */
struct s_connection_client_iterator
{
	dword required_flags; /* e_connection_client_flags that a client must have, all of them */
	long index;           /* place in the current list, with k_callback_client_flag set in the view's list */
	long absolute_index;  /* place counted across both lists, so each client has its own packet reservation */
	dword client_flags;
	c_connection_client *client;
};

/* Starts a walk over the clients that have all the required flags. */
static inline void connection_client_iterator_new(s_connection_client_iterator *iterator, dword required_flags)
{
	iterator->required_flags = required_flags;
	iterator->index = NONE;
	iterator->absolute_index = NONE;
	iterator->client_flags = 0;
	iterator->client = NULL;
}

/* Returns true if the iterator finds the next client with all the requested flags.
   The iterator then holds that client and its flags. A mask of zero includes all clients.
   Returns false at the end of the walk. */
// @retail 0x891e0
bool link_connection_next_client(s_link_connection *connection, s_connection_client_iterator *iterator)
{
	long index = iterator->index;
	long absolute_index = iterator->absolute_index;
	s_connection_handler *handler;
	do
	{
		bool advanced = false;
		handler = NULL;
		if (index == NONE)
		{
			index = 0;
			absolute_index = 0;
			advanced = true;
		}

		// Exhaust the connection's own handlers before switching to the callback.
		if (!(index & k_callback_client_flag))
		{
			long local_index = index & k_client_index_mask;
			if (!advanced)
			{
				local_index++;
				advanced = true;
				index = local_index & k_client_index_mask;
				absolute_index = local_index;
			}
			if (local_index >= 0 && local_index < connection->handler_count)
			{
				handler = &connection->handlers[local_index];
			}
			else
			{
				absolute_index = connection->handler_count;
				index = k_callback_client_flag;
				advanced = true;
			}
		}

		// On the first callback visit the index already points at its first handler.
		if (!handler && (index & k_callback_client_flag))
		{
			s_connection_handler *handlers = NULL;
			long count = 0;
			long local_index = index & k_client_index_mask;
			if (!advanced)
			{
				absolute_index = connection->handler_count;
				local_index++;
				index = local_index | k_callback_client_flag;
				absolute_index += local_index;
			}
			if (connection->callback)
			{
				handlers = connection->callback->handlers;
				count = connection->callback->handler_count;
			}
			if (local_index >= 0 && local_index < count)
			{
				handler = &handlers[local_index];
			}
			else
			{
				index = NONE;
				absolute_index = NONE;
			}
		}
	} while (index != NONE && (handler->client_flags & iterator->required_flags) != iterator->required_flags);

	// The absolute index counts skipped clients so each packet writer can find its reserved bits.
	iterator->index = index;
	iterator->absolute_index = absolute_index;
	if (index == NONE)
	{
		iterator->client = NULL;
		iterator->client_flags = 0;
	}
	else
	{
		iterator->client = handler->client;
		iterator->client_flags = handler->client_flags;
	}
	return iterator->index != NONE;
}

// Reports the delivery and loss of numbered packets to the clients and the owner, if there is one.
// A packet acknowledged while an older one still waits can get an early report. The scan skips the newest packet.
// Clients with the delivered flag get early reports. Clients with the retired flag hear of every packet in
// send order, delivered or lost.
// The owner gets packet_acknowledged once, at the first report of a delivery, and packet_retired in send order.
// Any delivery also turns an establishing connection into an established one.
// @retail 0x88db0
void link_connection_update_acknowledgement_stream(s_link_connection *connection)
{
	if (connection->flags & _link_connection_acknowledgement_stream_flag)
	{
		// The pool lookup returns the header that both kinds of stream begin with.
		c_network_acknowledgement_stream *stream = (c_network_acknowledgement_stream *)
			network_acknowledgement_stream_get(connection->acknowledgement_stream_index);

		// Free old entries that no longer need to wait for a late acknowledgement.
		{
			long retired_event;
			long sequence;
			while (acknowledgement_stream_retire_oldest(stream, false, &retired_event, &sequence))
				;
		}

		long packet_sequence;
		long size;
		// Milliseconds from sending until acknowledgement or loss.
		long elapsed_time;
		long event;
		for (event = stream->get_next_event(&packet_sequence, &size, &elapsed_time); event != _packet_event_none;
			event = stream->get_next_event(&packet_sequence, &size, &elapsed_time))
		{
			if (event == _packet_event_delivered_early || event == _packet_event_delivered)
			{
				connection->timers[_link_connection_timer_acknowledged].time = network_time_now();
				connection->timers[_link_connection_timer_acknowledged].counter = g_main_time_last_frame_target_vblank;
				if (connection->state == _link_connection_state_establishing)
					connection->state = _link_connection_state_established;
				if (connection->owner)
					connection->owner->packet_acknowledged(connection->id, size, elapsed_time);
			}

			// An early report leaves the packet in the window until its turn.
			if (event == _packet_event_delivered_early)
			{
				s_connection_client_iterator iterator;
				connection_client_iterator_new(&iterator, _connection_client_delivered_flag);
				while (link_connection_next_client(connection, &iterator))
					iterator.client->packet_delivered(packet_sequence);
			}
			else if (event == _packet_event_delivered || event == _packet_event_early_turn || event == _packet_event_lost)
			{
				bool delivered = event != _packet_event_lost;
				s_connection_client_iterator iterator;
				// This reports the outcome but keeps the packet in the window, where a lost one can still get
				// a late acknowledgement. The loop at the top can free it later. A full window can force it out.
				connection_client_iterator_new(&iterator, _connection_client_retired_flag);
				while (link_connection_next_client(connection, &iterator))
					iterator.client->packet_retired(packet_sequence, delivered);
				if (connection->owner)
				{
					bool late = false;
					if (delivered)
					{
						/* A reply is late if it reaches both limits: a multiple of the shortest round trip,
						   and that round trip plus a fixed time. A lost packet always counts as late. */
						long scaled_limit = real_to_long((real)stream->m_round_trip_minimum *
							g_network_configuration.late_message_rtt_multiplier);
						long late_threshold = stream->m_round_trip_minimum +
							g_network_configuration.late_message_padding_time;
						if (scaled_limit > late_threshold)
							late_threshold = scaled_limit;
						if (elapsed_time >= late_threshold)
							late = true;
					}
					else
					{
						late = true;
					}
					connection->owner->packet_retired(connection->id, delivered, late);
				}
			}
		}
	}
}

/* Passes a received packet to the clients and returns true if they accept it. A client that discards the rest
   of the packet still accepts it. Rejection does not undo what clients have done by then, such as an advance of
   the receive window or fragments already stored.
   Only an accepted packet resets the receive timer and passes complete messages to the session.
   packet_size counts bytes on the wire and only goes into the report to the owner. out_of_band leaves
   out these steps and that report, but the only caller passes false. */
// @retail 0x88750
bool link_connection_read_packet(s_link_connection *connection, s_bitstream *stream, long packet_size, bool out_of_band)
{
	long sequence = NONE;
	bool result = false;
	long status = _packet_read_done;
	long message_type;
	long message_size;
	s_connection_client_iterator iterator;
	byte padding[k_packet_payload_buffer_bytes];
	byte message[k_decoded_message_bytes];

	// An out-of-band read starts at the caller's current bit position.
	if (!out_of_band)
		stream_begin_reading(stream);

	// Once the view is established every client takes part. The connection's own client compares this choice
	// with the sender's, which it finds in the packet.
	dword required_flags;
	if (connection->callback && connection->callback->is_established)
	{
		required_flags = k_all_connection_clients;
		connection->read_by_all_clients = true;
	}
	else
	{
		required_flags = _connection_client_packets_flag;
		connection->read_by_all_clients = false;
	}

	// The first client to stop ends the walk and decides the result, unless the stream has overflowed.
	connection_client_iterator_new(&iterator, required_flags);
	while (link_connection_next_client(connection, &iterator))
	{
		status = iterator.client->read_packet(&sequence, stream);
		if (status != _packet_read_done)
			break;
	}

	// A flag says whether padding follows. If so, a count of its bits comes first. The bits are read to skip them.
	if (status == _packet_read_done && bitstream_read_flag(stream))
	{
		long padding_bits = bitstream_read_number(stream, k_padding_count_bits);
		if (padding_bits > 0 && padding_bits <= (long)sizeof(padding) * k_stream_bits_per_byte)
		{
			bitstream_read_buffer(stream, padding, padding_bits);
			if (bitstream_has_failed(stream))
				status = _packet_read_malformed;
		}
		else
		{
			status = _packet_read_malformed;
		}
	}
	if (stream_overflowed(stream))
		status = _packet_read_malformed;

	// A discarded tail still counts as an accepted packet.
	switch (status)
	{
	case _packet_read_rejected:
		break;
	case _packet_read_malformed:
		break;
	case _packet_read_discard_rest:
		stream->bit_position = k_stream_bits_per_byte * stream->size_in_bytes;
		// Fall through to accept the packet despite the discarded tail.
	case _packet_read_done:
		stream->mode = _bitstream_mode_read;
		result = true;
		if (!out_of_band)
		{
			link_connection_reset_timer(connection, _link_connection_timer_packet_received);
			link_connection_update_acknowledgement_stream(connection);
			// The packet reader spells out the stream lookup to match the original's code.
			if (connection->flags & _link_connection_acknowledgement_stream_flag)
				((c_network_acknowledgement_stream *)network_acknowledgement_stream_get(
					connection->acknowledgement_stream_index))->mark_received(sequence);

			// Dispatch complete messages in order until a gap or decoding error.
			if (connection->flags & _link_connection_message_stream_flag)
			{
				s_network_stream_header *message_stream = network_message_stream_get(connection->message_stream_index);
				while (message_stream_read_message(message_stream, &message_type, &message_size, message))
					connection->message_dispatcher->dispatch_connection_message(
						connection->id, message_type, message_size, message);
			}
		}
		break;
	default:
		__assume(0);
	}

	// An owner hears even of rejected in-band packets. The observer only looks up its channel.
	if (connection->owner && !out_of_band)
		connection->owner->packet_arrived(connection->id, packet_size);
	return result;
}

/* Returns the number for a new handshake. The numbers skip NONE because it marks a peer whose sequence is still
   unknown. */
static inline long link_next_sequence(c_packet_link *link)
{
	long sequence = link->m_sequence;
	link->m_sequence = sequence + 1;
	if (link->m_sequence == NONE)
		link->m_sequence = 0;
	return sequence;
}

/* Starts a handshake with the peer at address. Both ends call this to install a route and reset their streams,
   but only the initiator sends requests.
   Installing the route can dispose another connection. If installation fails, this connection closes again. */
// @retail 0x88220
void link_connection_connect(s_network_address_and_port const *address, s_link_connection *connection, bool initiator)
{
	connection->address = *address;
	connection->state = _link_connection_state_connecting;
	connection->initiator = initiator;
	if (!link_address_is_loopback(address))
		connection->flags &= ~_link_connection_loopback_flags;
	long sequence = link_next_sequence(connection->packet_link);
	connection->local_sequence = sequence;
	connection->remote_sequence = NONE;
	if (network_link_add_route(connection->packet_link, connection->id, sequence, &connection->address))
	{
		if (connection->initiator)
		{
			connection->handshake_time = network_time_now();
			connection->handshake_next_time = network_time_now();
			connection->handshake_count = 0;
			link_connection_update_handshake(connection);
		}
		link_connection_reset_timers(connection);
		if (connection->acknowledgement_stream_index != NONE)
			acknowledgement_stream_reset(network_acknowledgement_stream_get(connection->acknowledgement_stream_index));
		if (connection->message_stream_index != NONE)
			message_stream_reset(network_message_stream_get(connection->message_stream_index));
	}
	else
	{
		link_connection_close(connection, _link_connection_close_reason_no_route);
	}
}

/* Adds a client behind the connection's other clients. */
static inline void connection_add_handler(s_link_connection *connection, dword client_flags, c_connection_client *client)
{
	s_connection_handler *handler = &connection->handlers[connection->handler_count];
	handler->client_flags = client_flags;
	handler->client = client;
	connection->handler_count++;
}

/* Prepares a free connection slot and returns true if it acquires all requested streams.
   Failure releases any slots already claimed. The requested streams and then the connection's own client
   become its handlers. A simulation view can attach later, and its clients follow these. */
// @retail 0x88110
bool link_connection_initialize(s_link_connection *connection, long id, dword flags, c_packet_link *packet_link,
	void *out_of_band_gateway, c_session_message_dispatcher *message_dispatcher, s_connection_config const *config)
{
	bool result = false;
	connection->state = _link_connection_state_initialized;
	connection->close_reason = _link_connection_close_reason_none;
	memset(&connection->previous_address, 0, sizeof(connection->previous_address));
	connection->id = id;
	connection->flags = flags;
	connection->packet_link = packet_link;
	connection->out_of_band_gateway = out_of_band_gateway;
	connection->message_dispatcher = message_dispatcher;
	connection->local_sequence = NONE;
	connection->remote_sequence = NONE;
	connection->config = config;
	connection->handler_count = 0;
	memset(connection->handlers, 0, sizeof(connection->handlers));
	connection->callback = 0;
	connection->owner = 0;
	result = true;

	// Install the acknowledgement stream first so later clients can use its sequence number.
	if (connection->flags & _link_connection_acknowledgement_stream_flag)
	{
		connection->acknowledgement_stream_index = network_acknowledgement_stream_allocate(0);
		if (connection->acknowledgement_stream_index == NONE)
			result = false;
		else
			connection_add_handler(connection,
				_connection_client_packets_flag | _connection_client_can_close_flag | _connection_client_priority_flag,
				(c_connection_client *)network_acknowledgement_stream_get(connection->acknowledgement_stream_index));
	}
	if (result && (connection->flags & _link_connection_message_stream_flag))
	{
		connection->message_stream_index = network_message_stream_allocate(0);
		if (connection->message_stream_index == NONE)
			result = false;
		else
			connection_add_handler(connection,
				_connection_client_packets_flag | _connection_client_retired_flag | _connection_client_can_close_flag,
				(c_connection_client *)network_message_stream_get(connection->message_stream_index));
	}
	if (result && (connection->flags & _link_connection_own_client_flag))
	{
		connection_add_handler(connection, _connection_client_packets_flag, (c_connection_client *)&connection->own_client);
	}
	if (!result)
		link_connection_dispose(connection);
	return result;
}

/* Initializes the first free connection slot and returns its index. Returns NONE if the network subsystems
   are not running, no slot is free or setup fails. */
// @retail 0x82060
long link_connection_allocate(long unused_connection_name, dword flags)
{
	long result = NONE;
	/* These references match the original's code. The observer passes a formatted address and sets owner after
	   allocation. */
	dword const *flags_reference = &flags;
	long const *name_reference = &unused_connection_name;
	if (g_network_subsystems_running && g_link_connection_capacity > 0)
	{
		for (long i = 0; i < g_link_connection_capacity; i++)
		{
			if (link_connection_get(i)->state == _link_connection_state_free)
			{
				if (link_connection_initialize(link_connection_get(i), i, flags, &g_network_runtime_objects.link,
					&g_network_runtime_objects.gateway, (c_session_message_dispatcher *)&g_network_runtime_objects.dispatcher,
					&g_network_configuration.connection))
					result = i;
				break;
			}
		}
	}
	return result;
}

typedef void (__stdcall *connection_callback_function)(void *context);

/* Sets up the simulation view's close callback and packet clients.
   In the original, simulation_view_open_channel keeps the callback in a saved register across this call. */
__declspec(noinline) void link_connection_callback_initialize(s_connection_callback *callback,
	c_connection_client *const *clients, void *context, connection_callback_function function, long count,
	const dword *client_flags, bool active);

/* Fills in the callback by which a simulation view takes part in a connection: the function to call when the
   connection closes, and the view's clients with their flags. A distributed view supplies one client, any other
   view none. Until the view is established, only clients with the packet flag read and write packets.
   active marks the machine that runs the authoritative simulation. */
// @retail 0x892f0
inline void link_connection_callback_initialize(s_connection_callback *callback, c_connection_client *const *clients,
	void *context, connection_callback_function function, long count, const dword *client_flags, bool active)
{
	callback->active = active;
	callback->context = context;
	callback->initialized = true;
	callback->function = function;
	callback->handler_count = count;
	for (long i = 0; i < count; i++)
	{
		s_connection_handler *handler = &callback->handlers[i];
		handler->client_flags = client_flags[i];
		handler->client = clients[i];
	}
	// This byte also serves as c_simulation_view::is_established and enables a distributed view's packet client.
	callback->is_established = false;
}

/* Clears the buffer and starts writing a packet. The repeated mode tests match the original's code. */
static __forceinline void packet_stream_begin_writing(s_bitstream *stream)
{
	stream->mode = _bitstream_mode_writing;
	stream->byte_alignment = k_link_payload_alignment;
	memset(stream->data, 0, stream->size_in_bytes);
	stream->bit_position = 0;
	stream->checkpoint_count = 0;
	stream->error = false;
	if (stream->mode == _bitstream_mode_writing)
	{
		stream->discarded_bit_count = 0;
		stream->rollback_count = 0;
	}
	else if (stream->mode == _bitstream_mode_reading || stream->mode == _bitstream_mode_skipping)
	{
		if (bitstream_read_number(stream, k_stream_dword_bits) == k_debug_marker)
		{
			stream->error = true;
		}
		else
		{
			stream->bit_position = 0;
			stream->error = false;
		}
	}
}

// Writes one bit. link_connection_send_packet needs this writer and the next inline; the shared ones of
// bitstream.h change its code.
static __forceinline void packet_stream_write_bit(s_bitstream *stream, bool value)
{
	if ((stream->size_in_bytes << k_bits_per_byte_shift) - stream->bit_position >= 1 && value)
		stream->data[stream->bit_position / k_stream_bits_per_byte] |=
			(byte)(1 << (stream->bit_position % k_stream_bits_per_byte));
	stream->bit_position++;
}

// Writes a value in the given number of bits. For one that does not fit, a warning is formatted but never shown.
static __forceinline void packet_stream_write_value(s_bitstream *stream, dword value, long bits)
{
	if (bits < k_stream_dword_bits && value >= (dword)(1 << bits))
	{
		char message[k_stream_warning_buffer_bytes];
		message[0] = 0;
		csprintf_256(message, "%u exceeds max value of %u", value, 1 << bits);
	}
	bitstream_write_number(stream, value, bits);
}

/* Builds a packet from the clients' data and asks the link to send it with any voice data.
   On entry, stream->size_in_bytes is the most that the packet can hold. pad fills the space that the clients
   leave with zero bits. The observer asks for this to measure what the connection can carry, even when there
   is little to send.
   Nothing is sent if a reliable packet gets no sequence number, if the clients reserve more than the packet
   holds or if one of them writes into the space reserved for those after it.
   The optional outputs give the estimated wire bytes including overhead, the aligned payload bytes and the
   voice bytes. All three are zero if nothing is sent, but they stand even if the network then fails to send. */
// @retail 0x88980
void link_connection_send_packet(bool reliable, s_link_connection *connection, s_bitstream *stream, bool pad,
	long voice_size, const void *voice, long *packet_size, long *stream_size, long *sent_voice_size)
{
	long sequence = NONE;
	bool client_deferred_data = false;
	long estimated_wire_bytes = 0;
	long aligned_payload_bytes = 0;
	long voice_bytes = 0;
	bool ready = true;

	// A reliable packet needs a sequence number before any client can write.
	if (reliable)
	{
		c_network_acknowledgement_stream *acknowledgement_stream =
			(c_network_acknowledgement_stream *)network_acknowledgement_stream_get(connection->acknowledgement_stream_index);
		sequence = acknowledgement_stream->allocate_sequence(network_time_now());
		ready = sequence != NONE;
	}
	if (ready)
	{
		long reserved_bits = 0;
		packet_stream_begin_writing(stream);
		long capacity = (stream->size_in_bytes << k_bits_per_byte_shift) - stream->bit_position;

		// Once the view is established every client takes part. The connection's own client writes this choice
		// into the packet.
		dword required_flags;
		if (connection->callback && connection->callback->is_established)
		{
			required_flags = k_all_connection_clients;
			connection->sent_to_all_clients = true;
		}
		else
		{
			required_flags = _connection_client_packets_flag;
			connection->sent_to_all_clients = false;
		}

		// Give each client a share of the available bits in handler order.
		long reserved[k_connection_client_limit];
		s_connection_client_iterator iterator;
		connection_client_iterator_new(&iterator, required_flags);
		memset(reserved, 0, sizeof(reserved));
		while (link_connection_next_client(connection, &iterator))
		{
			long bits = iterator.client->reserve_bits(capacity, capacity - reserved_bits);
			reserved_bits += bits;
			reserved[iterator.absolute_index] = bits;
		}
		/* Even an unpadded packet needs one bit to say whether padding follows. */
		reserved_bits++;
		if (reserved_bits > capacity)
			goto done;

		// Each writer must leave enough room for the later clients and the padding flag.
		connection_client_iterator_new(&iterator, required_flags);
		while (link_connection_next_client(connection, &iterator))
		{
			long bits = reserved[iterator.absolute_index];
			reserved_bits -= bits;
			if (iterator.client->write_packet(sequence, stream, bits, reserved_bits))
				client_deferred_data = true;
			if ((stream->size_in_bytes << k_bits_per_byte_shift) - stream->bit_position < reserved_bits)
				goto done;
		}

		// Padding fills the space left after its flag and length.
		if (pad && (stream->size_in_bytes << k_bits_per_byte_shift) - stream->bit_position > 1 + k_padding_count_bits)
		{
			long bits = (stream->size_in_bytes << k_bits_per_byte_shift) - stream->bit_position - (1 + k_padding_count_bits);
			long count = (bits + (k_stream_bits_per_byte - 1)) / k_stream_bits_per_byte;
			byte padding[k_packet_payload_buffer_bytes];
			packet_stream_write_bit(stream, true);
			packet_stream_write_value(stream, bits, k_padding_count_bits);
			memset(padding, 0, count);
			bitstream_write_buffer(stream, padding, bits);
		}
		else
		{
			packet_stream_write_bit(stream, false);
		}

		// Round up to whole bytes, then to the payload alignment used on the wire.
		long size = (stream->bit_position + (k_stream_bits_per_byte - 1)) / k_stream_bits_per_byte;
		long alignment = stream->byte_alignment;
		stream->size_in_bytes = size;
		if (size % alignment)
			stream->size_in_bytes = size + alignment - size % alignment;
		stream->mode = _bitstream_mode_written;
		network_link_send_connection_packet(connection->packet_link, connection->id,
			stream, voice_size, voice, &estimated_wire_bytes);
		if (estimated_wire_bytes > 0)
		{
			aligned_payload_bytes = stream->size_in_bytes;
			voice_bytes = voice_size;
		}

		// The send window counts the wire bytes of numbered packets only. An owner counts every packet.
		if (sequence != NONE)
			acknowledgement_stream_set_packet_size(
				(c_network_acknowledgement_stream *)network_acknowledgement_stream_get(connection->acknowledgement_stream_index),
				sequence, estimated_wire_bytes);
		if (connection->owner)
			connection->owner->packet_sent(connection->id, estimated_wire_bytes, client_deferred_data);
	}
done:
	if (packet_size)
		*packet_size = estimated_wire_bytes;
	if (stream_size)
		*stream_size = aligned_payload_bytes;
	if (sent_voice_size)
		*sent_voice_size = voice_bytes;
}

/* Runs one update of the connection. It continues the handshake, closes the connection if a deadline has passed
   or a client asks for it, sends at most one packet and reports deliveries and losses.
   Without an owner, the connection tries to send whenever a client has data. An owner makes that decision and can
   also send a packet that no client requested. */
// @retail 0x883c0
void __stdcall link_connection_update(s_link_connection *connection)
{
	// The initiator repeats its request until the peer replies or connect_timeout runs out. A connection with
	// a message stream then has establish_timeout to get a packet acknowledged. Without that stream it is
	// established as soon as the peer replies.
	if (connection->state == _link_connection_state_connecting && connection->initiator)
		link_connection_update_handshake(connection);
	if (connection->state == _link_connection_state_establishing &&
		network_ticks_since(connection->establish_time) > connection->config->establish_timeout)
		link_connection_close(connection, _link_connection_close_reason_establish_timeout);

	// Let clients close the connection before any packet is scheduled.
	if (connection->state >= _link_connection_state_establishing)
	{
		s_connection_client_iterator iterator;
		connection_client_iterator_new(&iterator, _connection_client_can_close_flag);
		while (link_connection_next_client(connection, &iterator))
		{
			long reason = _link_connection_close_reason_none;
			if (iterator.client->should_close(&reason))
			{
				link_connection_close(connection, reason);
				break;
			}
		}
	}

	// Ask the clients whether they have data and whether any of them wants a numbered packet. A client with the
	// priority flag makes a priority request, any other an ordinary one. Priority does not mean urgent. Without
	// a budget, the observer usually sends at most four packets a second for a priority request alone, while
	// ordinary data skips that limit.
	// The loop lets a priority client ask for a number too, but the acknowledgement stream, the only one with
	// the priority flag, never does.
	if (connection->state >= _link_connection_state_establishing)
	{
		bool ordinary = false;
		bool priority = false;
		bool reliable = false;
		s_connection_client_iterator iterator;
		dword required_flags = connection->callback && connection->callback->is_established ?
			k_all_connection_clients : _connection_client_packets_flag;
		connection_client_iterator_new(&iterator, required_flags);
		while (link_connection_next_client(connection, &iterator))
		{
			bool client_reliable = false;
			if (iterator.client->has_data(&client_reliable))
			{
				if (iterator.client_flags & _connection_client_priority_flag)
					priority = true;
				else
					ordinary = true;
				if (client_reliable)
					reliable = true;
			}
		}
		// Only an acknowledgement stream can number a packet.
		if (!(connection->flags & _link_connection_acknowledgement_stream_flag) && reliable)
			reliable = false;

		// The owner chooses the packet budget and can add voice or padding.
		bool send_reliable;
		bool pad;
		long capacity;
		long voice_size;
		byte voice[k_packet_voice_buffer_bytes];
		bool send;
		if (connection->owner)
			send = connection->owner->build_packet(connection->id, ordinary, priority, reliable,
				&send_reliable, &pad, &capacity, &voice_size, sizeof(voice), voice);
		else
		{
			send = ordinary || priority;
			send_reliable = reliable;
			pad = false;
			capacity = k_packet_payload_buffer_bytes;
			voice_size = 0;
		}

		// Build one packet with the selected capacity.
		if (send)
		{
			byte payload[k_packet_payload_buffer_bytes];
			s_bitstream stream;
			stream.data = payload;
			stream.size_in_bytes = capacity;
			stream.byte_alignment = k_link_byte_alignment;
			stream.mode = _bitstream_mode_none;
			stream.bit_position = 0;
			stream.checkpoint_count = 0;
			stream.error = false;
			long packet_size;
			long stream_size;
			long sent_voice_size;
			link_connection_send_packet(send_reliable, connection, &stream, pad, voice_size,
				voice_size > 0 ? voice : 0, &packet_size, &stream_size, &sent_voice_size);
			/* The send timers restart even if the packet builder reports zero bytes. */
			link_connection_reset_timer(connection, _link_connection_timer_packet_sent);
			if (send_reliable)
				link_connection_reset_timer(connection, _link_connection_timer_reliable_sent);
			if (voice_size > 0)
				link_connection_reset_timer(connection, _link_connection_timer_voice_sent);
		}
	}

	// A packet can time out even on a tick with no outgoing traffic.
	if (connection->state >= _link_connection_state_establishing)
		link_connection_update_acknowledgement_stream(connection);
}
