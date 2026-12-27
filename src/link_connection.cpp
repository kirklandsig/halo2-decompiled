// @flags /O2 /Ob1 /arch:SSE /Gr
/* A connection exchanges sequence numbers with another machine and shares packets among its clients.
   Start at link_connection_update, at the end.
   The acknowledgement stream tracks packet delivery. The message stream carries messages in fragments.
   The connection's own client checks whether both ends expect all clients to take part in the packet.
   An established simulation view can add its own packet clients.
   The session observer owns the connection and controls when to send and how much data fits.
   A timeout or a client request can close the connection. */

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
#define k_callback_client_flag 0x80000000
#define k_client_index_mask 0x7fffffff

enum
{
	k_padding_count_bits = 14,
	k_decoded_message_bytes = 0x10000,
	k_connection_client_limit = NUMBEROF(((s_link_connection *)0)->handlers) +
		NUMBEROF(((s_connection_callback *)0)->handlers),
	k_all_connection_clients = 0
};

/* Clears a free slot of the pool. The slot acquires its streams and clients on initialization and its address
   when it connects. */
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
s_connection_counter g_main_time_last_frame_vblank_count;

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

/* Returns the connection's acknowledgement stream. The connection must have one. */
static inline c_network_acknowledgement_stream *link_connection_acknowledgement_stream(s_link_connection *connection)
{
	return (c_network_acknowledgement_stream *)network_acknowledgement_stream_get(connection->acknowledgement_stream_index);
}

/* Takes the first free acknowledgement stream for owner and returns its index, or NONE if the pool is full or
   inactive. network_message_stream_allocate does the same for message streams. */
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

/* Takes the first free message stream for owner and returns its index, or NONE if the pool is full or inactive.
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
				stream->codec_table = &g_network_runtime_objects.collection;
				result = i;
				break;
			}
		}
	}
	return result;
}

/* Returns whether the flags can stand together. The message stream needs the acknowledgement stream's delivery
   reports. The connection's own client needs both streams. Only one end of a loopback pair, a connection within
   this machine, can be selected at a time. */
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

/* Closes the connection, removes its route and records the reason.
   Only an established connection queues a notice of the reason for the peer. The reason
   _link_connection_close_reason_replaced suppresses that notice. */
// @retail 0x88650
void link_connection_close(s_link_connection *connection, long reason)
{
	if (connection->state == _link_connection_state_established && reason != _link_connection_close_reason_replaced)
	{
		s_network_message_connect_closed message;

		message.sender_sequence = connection->local_sequence;
		message.receiver_sequence = connection->remote_sequence;
		message.reason = reason;
		network_message_out_of_band_queue(connection->out_of_band_gateway, (long)&connection->address,
			_network_message_type_connect_closed, sizeof(message), &message);
	}
	if (connection->callback)
		connection->callback->function(connection->callback->context);
	link_remove_entry(connection->packet_link, connection->id);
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
		connection->timers[i].counter = g_main_time_last_frame_vblank_count;
	}
}

/* Stamps one e_link_connection_timer with the network time and the frame clock. */
// @retail 0x88d70
void link_connection_reset_timer(s_link_connection *connection, long index)
{
	connection->timers[index].time = network_time_now();
	connection->timers[index].counter = g_main_time_last_frame_vblank_count;
}

/* Returns the number of outstanding bytes, which the observer uses to limit bursts.
   A packet leaves this total when the acknowledgement stream reports its outcome in send order.
   This and the next two counts return zero unless the connection is established and has an
   acknowledgement stream. */
// @retail 0x88fd0
long link_connection_get_reliable_bytes(s_link_connection *connection)
{
	long result = 0;

	if (connection->state == _link_connection_state_established &&
		(connection->flags & _link_connection_acknowledgement_stream_flag))
		result = link_connection_acknowledgement_stream(connection)->m_bytes;
	return result;
}

/* Returns the number of packets still pending. It includes packets acknowledged ahead of a gap until their turn
   in send order. */
// @retail 0x89000
long link_connection_get_reliable_pending(s_link_connection *connection)
{
	long result = 0;

	if (connection->state == _link_connection_state_established &&
		(connection->flags & _link_connection_acknowledgement_stream_flag))
	{
		c_network_acknowledgement_stream *stream = link_connection_acknowledgement_stream(connection);
		result = stream->m_message_window.newest - stream->m_last_processed_sequence;
	}
	return result;
}

/* Returns 128 minus the gap between the newest send and the highest acknowledged sequence.
   The observer uses this count to limit the send rate. Earlier packets can still be pending,
   so the stream can run out of slots before this count reaches zero. */
// @retail 0x89030
long link_connection_get_reliable_window(s_link_connection *connection)
{
	long result = 0;

	if (connection->state == _link_connection_state_established &&
		(connection->flags & _link_connection_acknowledgement_stream_flag))
	{
		c_network_acknowledgement_stream *stream = link_connection_acknowledgement_stream(connection);
		result = stream->m_last_sequence - stream->m_message_window.newest + k_sent_packet_window_size;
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
		s_sequence_window *window = &network_message_stream_get(connection->message_stream_index)->m_message_window;
		result = (window->last_retired - window->newest + k_stream_window_size) << k_stream_fragment_size_shift;
	}
	return result;
}

/* Queues the initiator's connection request when it is due or closes the connection if the
   handshake times out. The configured interval sets the next retry time. The retry test checks
   handshake_count, but sending a request never increments it. */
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

/* Replies to the peer's handshake with both sequence numbers. A connection with a message stream queues the reply
   only on the first handshake. Without that stream, it answers every request out of band, in a packet that belongs to
   no connection. */
// @retail 0x89180
void link_connection_send_acknowledge(s_link_connection *connection, bool first_handshake)
{
	s_network_message_connect_establish message;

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

// Records the peer's sequence number on the first handshake and queues a reply.
// A connection with a message stream queues the reply only on the first handshake
// and waits for a packet acknowledgement before becoming established.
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

/* A client writes its own part of each packet and reads the part that its counterpart at the other end wrote.
   Each client reserves space before any client writes. The receiver visits the clients in the same order, with the
   acknowledgement stream supplying the sequence number to later clients. */
class c_connection_client
{
public:
	virtual long unused_slot()
	{
		return 0;
	}
	virtual bool should_close(long *reason)
	{
		return false;
	}
	virtual bool has_data(bool *reliable)
	{
		return false;
	}
	virtual long reserve_bits(long capacity, long available)
	{
		return 0;
	}
	/* Writes this client's part of the packet and returns true if the client has to defer data.
	   bits is this client's reservation. remaining is reserved for later clients and the padding flag. */
	virtual bool write_packet(long sequence, s_bitstream *stream, long bits, long remaining)
	{
		return false;
	}
	virtual long read_packet(long *sequence, s_bitstream *stream)
	{
		return _packet_read_done;
	}
	virtual void message_delivered(long sequence)
	{
	}
	virtual void message_retired(long sequence, bool delivered)
	{
	}
};

/* Starts reading a received packet. As in bitstream_begin_reading, a leading debug marker sets the error flag.
   Otherwise the first client starts at bit zero. */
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

/* A walk over the clients of a connection. The top bit of index selects the callback's handlers after the
   connection's own handlers.
   The absolute index counts across both lists so each client has its own packet reservation. */
struct s_connection_client_iterator
{
	dword required_flags;
	long index;
	long absolute_index;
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

// Reports packet delivery and loss to the connection's clients and owner.
// Delivery confirms the connection. An early delivery gets a second notification in send order.
// @retail 0x88db0
void link_connection_update_acknowledgement_stream(s_link_connection *connection)
{
	if (connection->flags & _link_connection_acknowledgement_stream_flag)
	{
		// The pool lookup returns the common stream header. The acknowledgement stream starts there.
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
				connection->timers[_link_connection_timer_acknowledged].counter = g_main_time_last_frame_vblank_count;
				if (connection->state == _link_connection_state_establishing)
					connection->state = _link_connection_state_established;
				if (connection->owner)
					connection->owner->packet_acknowledged(connection->id, size, elapsed_time);
			}

			// An early notification leaves the packet in the window until its turn.
			if (event == _packet_event_delivered_early)
			{
				s_connection_client_iterator iterator;
				connection_client_iterator_new(&iterator, _connection_client_delivered_flag);
				while (link_connection_next_client(connection, &iterator))
					iterator.client->message_delivered(packet_sequence);
			}
			else if (event == _packet_event_delivered || event == _packet_event_early_turn || event == _packet_event_lost)
			{
				bool delivered = event != _packet_event_lost;
				s_connection_client_iterator iterator;
				// Clients receive delivery and loss reports in send order when packets retire.
				connection_client_iterator_new(&iterator, _connection_client_retired_flag);
				while (link_connection_next_client(connection, &iterator))
					iterator.client->message_retired(packet_sequence, delivered);
				if (connection->owner)
				{
					bool late = false;
					if (delivered)
					{
						/* A reply must reach both limits to count as late.
						   A lost packet always counts as late. */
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

/* Reads a packet from the peer and returns whether it was accepted. The clients read it first. Rejection leaves
   earlier acknowledgements and fragments intact.
   Only accepted in-band packets reset the receive timer and pass complete messages to the session. */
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

	// The first client to stop reading decides the fate of the rest of the packet.
	connection_client_iterator_new(&iterator, required_flags);
	while (link_connection_next_client(connection, &iterator))
	{
		status = iterator.client->read_packet(&sequence, stream);
		if (status != _packet_read_done)
			break;
	}

	// Padding starts with a count of the bits to skip.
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

	// Even a rejected in-band packet reaches packet_arrived. The observer only looks up its channel.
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

/* Starts a handshake with the machine at address. Both ends install a route and reset their streams. Only the
   initiator starts sending requests.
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

/* Prepares a free connection slot and returns true if it acquires all the requested streams.
   If a stream is unavailable, disposal returns any slots already claimed before the function returns false.
   The requested streams handle packets first, followed by the connection's own client. */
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

/* Prepares a free connection and returns its index. Only the first free slot is tried. Returns NONE if setup fails or
   no slot is free. */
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
					&g_network_runtime_objects.gateway, (c_session_message_dispatcher *)&g_network_runtime_objects.handler,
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

/* Fills in the callback by which a simulation view takes part in a connection. The view supplies the clients and
   their flags. Initially only clients with the packet flag take part in packet reads and writes. */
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
	// This byte is also c_simulation_view::is_established. Establishing the view enables its packet client.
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

// Writes a value that should fit in the given number of bits. The message about one that does not goes nowhere.
static __forceinline void packet_stream_write_value(s_bitstream *stream, dword value, long bits)
{
	if (bits < k_stream_dword_bits && value >= (dword)(1 << bits))
	{
		char message[k_stream_message_capacity];
		message[0] = 0;
		csprintf_256(message, "%u exceeds max value of %u", value, 1 << bits);
	}
	bitstream_write_number(stream, value, bits);
}

/* Builds one packet from the parts of the clients and sends it with the voice data. Each client reserves bits
   before writing. The outputs give the estimated wire size including overhead, the aligned payload size and the
   voice data size in bytes. A failed send can still return nonzero sizes because the link reports the size of the
   packet it built. */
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

	// Reliable packets need a free sequence number before any client can write.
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

		// Charge the estimated wire size to the send window and the owner.
		if (sequence != NONE)
			acknowledgement_stream_set_message_size(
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

/* Runs one update of the connection. It checks handshake deadlines and client requests to close before polling for
   data. The owner can schedule a packet even when no client requests one. Without an owner, the connection sends
   only when a client has data. */
// @retail 0x883c0
void __stdcall link_connection_update(s_link_connection *connection)
{
	// Retry requests until the peer replies, then wait for confirmation.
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

	// Collect ordinary and priority requests to send a packet.
	// Either kind can also request a sequence number to track delivery.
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
