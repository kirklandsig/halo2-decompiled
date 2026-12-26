// @flags /O2 /Ob1 /arch:SSE /Gr
/* A connection exchanges sequence numbers with another machine, then shares each packet
   among its streams and simulation clients. The owner controls when to send and how much
   data fits. A timeout or a client request can close the connection. */

#include "base_definitions.h"
#include "x87_round.h"
#include "globals.h"
#include "link_connection.h"
#include "network_streams.h"
#include "network_lifecycle.h"
#include <xtl.h>
#include <string.h>
#include "out_of_band_packets.h"
#include "bitstream_reading_and_writing.h"
#include "bitstream_vectors.h"
#include "link_endpoints_and_routes.h"

/* The pool starts with free slots. Each slot acquires its streams and clients on initialization
   and its address when it connects. */
// @retail 0x81390
s_link_connection::s_link_connection()
{
	sent_to_all_clients = false;
	read_by_all_clients = false;
	packet_link = 0;
	out_of_band_gateway = 0;
	handler = 0;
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

/* The network clock stays fixed during an update so all connections see the same time. */
static inline long network_time_now(void)
{
	if (g_network_time_is_fixed)
		return g_network_time_fixed_value;
	return GetTickCount();
}

static inline long network_ticks_since(long time)
{
	return network_time_now() - time;
}

static inline long network_stream_window_space(s_network_stream_header *stream)
{
	s_network_stream_window *window = &stream->window;
	return (window->end - stream->window.next + k_stream_window_size) << k_stream_fragment_size_shift;
}

static inline c_network_acknowledgement_stream *link_connection_acknowledgement_stream(s_link_connection *connection)
{
	return (c_network_acknowledgement_stream *)network_acknowledgement_stream_get(connection->acknowledgement_stream_index);
}

/* Both stream allocators return the first free slot, or NONE if the pool is full or inactive. */
// @retail 0x820f0
long network_acknowledgement_stream_allocate(long owner)
{
	long result = NONE;

	if (g_network_subsystems_running && g_link_connection_capacity > 0)
	{
		for (long i = 0; i < g_link_connection_capacity; i++)
		{
			if (!network_acknowledgement_stream_get(i)->active)
			{
				s_network_stream_header *stream = network_acknowledgement_stream_get(i);
				acknowledgement_stream_reset(stream);
				stream->owner = owner;
				stream->active = true;
				result = i;
				break;
			}
		}
	}
	return result;
}

/* The message stream uses the shared message table to encode and decode session messages. */
// @retail 0x82150
long network_message_stream_allocate(long owner)
{
	long result = NONE;

	if (g_network_subsystems_running && g_link_connection_capacity > 0)
	{
		for (long i = 0; i < g_link_connection_capacity; i++)
		{
			if (!network_message_stream_get(i)->active)
			{
				s_network_stream_header *stream = network_message_stream_get(i);
				message_stream_reset(stream);
				stream->owner = owner;
				stream->active = true;
				stream->codec_table = &g_network_runtime_objects.collection;
				result = i;
				break;
			}
		}
	}
	return result;
}

/* The message stream needs the acknowledgement stream's delivery reports. The connection's
   own client needs both streams. Only one end of a loopback pair can be selected at a time. */
// @retail 0x880b0
bool link_connection_flags_valid(dword flags)
{
	bool valid = !(flags & 0xffffff00) &&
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

/* Only an established connection tells the peer why it closed. One that gives
   way to a new handshake closes in silence. */
// @retail 0x88650
void link_connection_close(s_link_connection *connection, long reason)
{
	if (connection->state == _link_connection_state_established && reason != _link_connection_close_reason_replaced)
	{
		struct
		{
			long remote_sequence;
			long local_sequence;
			long reason;
		} message;

		message.local_sequence = connection->local_sequence;
		message.remote_sequence = connection->remote_sequence;
		message.reason = reason;
		network_message_of_band_queue(connection->out_of_band_gateway, (long)&connection->address,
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

/* Disposal releases queued fragments before returning the streams and connection to their pools. */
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
		stream->active = false;
		stream->owner = 0;
		connection->message_stream_index = NONE;
	}
	if (connection->acknowledgement_stream_index != NONE)
	{
		s_network_stream_header *stream = network_acknowledgement_stream_get(connection->acknowledgement_stream_index);
		stream->active = false;
		stream->owner = 0;
		connection->acknowledgement_stream_index = NONE;
	}
	connection->state = _link_connection_state_free;
}

// @retail 0x88d20
void link_connection_reset_timers(s_link_connection *connection)
{
	for (long i = 0; i < k_link_connection_timer_count; i++)
	{
		connection->timers[i].time = network_time_now();
		connection->timers[i].counter = g_main_time_last_frame_vblank_count;
	}
}

// @retail 0x88d70
void link_connection_reset_timer(s_link_connection *connection, long index)
{
	connection->timers[index].time = network_time_now();
	connection->timers[index].counter = g_main_time_last_frame_vblank_count;
}

/* The observer uses the bytes still outstanding to limit bursts. A packet leaves this total
   when the acknowledgement stream reports its outcome in send order. */
// @retail 0x88fd0
long link_connection_get_reliable_bytes(s_link_connection *connection)
{
	long result = 0;

	if (connection->state == _link_connection_state_established && (connection->flags & _link_connection_acknowledgement_stream_flag))
		result = link_connection_acknowledgement_stream(connection)->m_bytes;
	return result;
}

/* The pending count includes packets acknowledged ahead of a gap until their turn in send order. */
// @retail 0x89000
long link_connection_get_reliable_pending(s_link_connection *connection)
{
	long result = 0;

	if (connection->state == _link_connection_state_established && (connection->flags & _link_connection_acknowledgement_stream_flag))
	{
		c_network_acknowledgement_stream *stream = link_connection_acknowledgement_stream(connection);
		result = stream->m_message_window.newest - stream->m_next_sequence;
	}
	return result;
}

/* The observer limits the send rate as the 128-packet window fills. This count measures
   space from the highest acknowledged sequence, even if earlier packets are still pending. */
// @retail 0x89030
long link_connection_get_reliable_window(s_link_connection *connection)
{
	long result = 0;

	if (connection->state == _link_connection_state_established && (connection->flags & _link_connection_acknowledgement_stream_flag))
	{
		c_network_acknowledgement_stream *stream = link_connection_acknowledgement_stream(connection);
		result = stream->m_last_sequence - stream->m_message_window.newest + k_sent_packet_window_size;
	}
	return result;
}

/* Each free slot in the message stream's 512-slot window contributes 32 bytes of capacity. */
// @retail 0x89070
long link_connection_send_capacity(s_link_connection *connection)
{
	long result = 0;

	if (connection->state == _link_connection_state_established && (connection->flags & _link_connection_message_stream_flag))
	{
		s_network_stream_window *window = &network_message_stream_get(connection->message_stream_index)->window;
		result = (window->end - window->next + k_stream_window_size) << k_stream_fragment_size_shift;
	}
	return result;
}

/* The initiator retries the connection request at the configured interval until the handshake
   times out. The retry test checks handshake_count, but sending a request never increments it. */
// @retail 0x890b0
void link_connection_update_handshake(s_link_connection *connection)
{
	if (network_ticks_since(connection->handshake_time) >= connection->config->connect_timeout)
	{
		link_connection_close(connection, _link_connection_close_reason_connect_timeout);
		return;
	}
	if (network_ticks_since(connection->handshake_next_time) >= 0 && connection->handshake_count < connection->config->retry_count)
	{
		struct
		{
			long sequence;
			dword flags;
		} message;

		message.flags = connection->flags;
		message.sequence = connection->local_sequence;
		network_message_of_band_queue(connection->out_of_band_gateway, (long)&connection->address,
			_network_message_type_connect_request, sizeof(message), &message);
		connection->handshake_next_time = network_time_now() + connection->config->retry_interval;
	}
}

/* A connection with a message stream queues the reply only on the first handshake.
   Without that stream, it answers every request out of band. */
// @retail 0x89180
void link_connection_send_acknowledge(s_link_connection *connection, bool reliable)
{
	struct
	{
		long remote_sequence;
		long local_sequence;
	} message;

	message.local_sequence = connection->local_sequence;
	message.remote_sequence = connection->remote_sequence;
	if (connection->flags & _link_connection_message_stream_flag)
	{
		if (reliable)
			message_stream_queue_message(network_message_stream_get(connection->message_stream_index),
				_network_message_type_connect_establish, sizeof(message), &message);
	}
	else
	{
		network_message_of_band_queue(connection->out_of_band_gateway, (long)&connection->address,
			_network_message_type_connect_establish, sizeof(message), &message);
	}
}

/* After receiving the peer's sequence number, a connection with a message stream waits for
   a packet acknowledgement before becoming established. Other connections are ready immediately. */
// @retail 0x88360
void link_connection_establish(s_link_connection *connection, long remote_sequence)
{
	bool established = false;

	if (connection->state == _link_connection_state_connecting)
	{
		connection->state = _link_connection_state_establishing;
		connection->establish_time = network_time_now();
		connection->remote_sequence = remote_sequence;
		established = true;
		link_connection_reset_timers(connection);
		if (!(connection->flags & _link_connection_message_stream_flag))
			connection->state = _link_connection_state_established;
	}
	link_connection_send_acknowledge(connection, established);
}

#include "bitstream.h"
#include "network_configuration_records.h"

/* Each client reserves space before any client writes. The receiver visits the clients
   in the same order, with the acknowledgement stream supplying the sequence number to later clients. */
class c_connection_client
{
public:
	virtual void v0() {}
	virtual bool should_close(long *reason) { return false; }
	virtual bool has_data(bool *reliable) { return false; }
	virtual long reserve_bits(long capacity, long available) { return 0; }
	virtual bool write_packet(long sequence, s_bitstream *stream, long bits, long remaining) { return false; }
	virtual long read_packet(long *sequence, s_bitstream *stream) { return 0; }
	virtual void message_delivered(long sequence) {}
	virtual void message_retired(long sequence, bool delivered) {}
};

class c_session_message_dispatcher
{
public:
	void dispatch_connection_message(long channel_index, long message_type, long message_size, const void *message);
};

/* The length of a packet's padding, in bits. */
enum { k_padding_count_bits = 14 };

/* As in bitstream_begin_reading, a leading debug marker sets the error flag.
   Otherwise the first client starts at bit zero. */
static inline void stream_begin_reading(s_bitstream *stream)
{
	stream->mode = _bitstream_mode_reading;
	stream->bit_position = 0;
	stream->checkpoint_count = 0;
	stream->error = false;
	if (bitstream_read_number(stream, 32) == k_debug_marker)
	{
		stream->error = true;
		return;
	}
	stream->bit_position = 0;
	stream->error = false;
}

#define k_callback_client_flag 0x80000000
#define k_client_index_mask 0x7fffffff

/* The top bit of index selects the callback's handlers after the connection's own handlers.
   The absolute index counts across both lists so each client has its own packet reservation. */
struct s_connection_client_iterator
{
	dword type;
	long index;
	long absolute_index;
	dword client_type;
	c_connection_client *client;
};

static inline void connection_client_iterator_new(s_connection_client_iterator *iterator, dword type)
{
	iterator->type = type;
	iterator->index = NONE;
	iterator->absolute_index = NONE;
	iterator->client_type = 0;
	iterator->client = NULL;
}

/* A client must match every requested bit. A mask of zero includes all clients. */
// @retail 0x891e0
bool link_connection_next_client(s_link_connection *connection, s_connection_client_iterator *iterator)
{
	long index = iterator->index;
	long absolute_index = iterator->absolute_index;
	s_connection_handler *handler;
	do
	{
		bool started = false;
		handler = NULL;
		if (index == NONE)
		{
			index = 0;
			absolute_index = 0;
			started = true;
		}
		if (!(index & k_callback_client_flag))
		{
			long local_index = index & k_client_index_mask;
			if (!started)
			{
				local_index++;
				started = true;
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
				started = true;
			}
		}
		if (!handler && (index & k_callback_client_flag))
		{
			s_connection_handler *handlers = NULL;
			long count = 0;
			long local_index = index & k_client_index_mask;
			if (!started)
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
	} while (index != NONE && (handler->type & iterator->type) != iterator->type);
	iterator->index = index;
	iterator->absolute_index = absolute_index;
	if (index == NONE)
	{
		iterator->client = NULL;
		iterator->client_type = 0;
	}
	else
	{
		iterator->client = handler->client;
		iterator->client_type = handler->type;
	}
	return iterator->index != NONE;
}

/* A delivery confirms the connection, in its turn or early. The clients and the owner hear of each packet
   once more when it retires. */
// @retail 0x88db0
void link_connection_update_acknowledgement_stream(s_link_connection *connection)
{
	if (connection->flags & _link_connection_acknowledgement_stream_flag)
	{
		c_network_acknowledgement_stream *stream = (c_network_acknowledgement_stream *)network_acknowledgement_stream_get(connection->acknowledgement_stream_index);
		{
			long type;
			long sequence;
			while (acknowledgement_stream_retire_oldest(stream, false, &type, &sequence))
				;
		}
		long message_sequence;
		long size;
		long time;
		long event;
		for (event = stream->get_next_event(&message_sequence, &size, &time); event;
			event = stream->get_next_event(&message_sequence, &size, &time))
		{
			if (event == _packet_event_delivered_early || event == _packet_event_delivered)
			{
				connection->timers[_link_connection_timer_acknowledged].time = network_time_now();
				connection->timers[_link_connection_timer_acknowledged].counter = g_main_time_last_frame_vblank_count;
				if (connection->state == _link_connection_state_establishing)
					connection->state = _link_connection_state_established;
				if (connection->owner)
					connection->owner->packet_acknowledged(connection->id, size, time);
			}
			/* Only early delivery calls message_delivered. */
			if (event == _packet_event_delivered_early)
			{
				s_connection_client_iterator iterator;
				connection_client_iterator_new(&iterator, _connection_client_delivered_flag);
				while (link_connection_next_client(connection, &iterator))
					iterator.client->message_delivered(message_sequence);
			}
			else if (event == _packet_event_delivered || event == _packet_event_early_turn || event == _packet_event_lost)
			{
				bool delivered = event != _packet_event_lost;
				s_connection_client_iterator iterator;
				connection_client_iterator_new(&iterator, _connection_client_lost_flag);
				while (link_connection_next_client(connection, &iterator))
					iterator.client->message_retired(message_sequence, delivered);
				if (connection->owner)
				{
					bool late = false;
					if (delivered)
					{
						/* A reply must reach both limits to count as late.
						   A lost packet always counts as late. */
						long scaled = real_to_long((real)stream->m_round_trip_minimum * g_network_configuration.late_message_rtt_multiplier);
						long padded = stream->m_round_trip_minimum + g_network_configuration.late_message_padding_time;
						if (scaled > padded)
							padded = scaled;
						if (time >= padded)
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

/* Clients read the packet first. Only accepted in-band packets reset the receive timer
   and pass complete messages from the message stream to the session. */
// @retail 0x88750
bool link_connection_read_packet(s_link_connection *connection, s_bitstream *stream, long packet_size, bool out_of_band)
{
	long sequence = NONE;
	bool result = false;
	long status = _packet_read_done;
	long message_type;
	long message_size;
	s_connection_client_iterator iterator;
	byte data[k_packet_payload_buffer_bytes];
	byte message[0x10000];

	if (!out_of_band)
		stream_begin_reading(stream);
	dword type;
	if (connection->callback && connection->callback->include_all_clients)
	{
		type = 0;
		connection->read_by_all_clients = true;
	}
	else
	{
		type = _connection_client_packets_flag;
		connection->read_by_all_clients = false;
	}
	connection_client_iterator_new(&iterator, type);
	while (link_connection_next_client(connection, &iterator))
	{
		status = iterator.client->read_packet(&sequence, stream);
		if (status)
			break;
	}
	/* The optional padding starts with a count of the bits to skip. */
	if (!status && bitstream_read_flag(stream))
	{
		long size = bitstream_read_number(stream, k_padding_count_bits);
		if (size > 0 && size <= (long)sizeof(data) * 8)
		{
			bitstream_read_buffer(stream, data, size);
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
	switch (status)
	{
	case _packet_read_rejected:
		break;
	case _packet_read_malformed:
		break;
	case _packet_read_discard_rest:
		stream->bit_position = 8 * stream->size_in_bytes;
	case _packet_read_done:
		stream->mode = _bitstream_mode_read;
		result = true;
		if (!out_of_band)
		{
			link_connection_reset_timer(connection, _link_connection_timer_packet_received);
			link_connection_update_acknowledgement_stream(connection);
			if (connection->flags & _link_connection_acknowledgement_stream_flag)
				((c_network_acknowledgement_stream *)network_acknowledgement_stream_get(connection->acknowledgement_stream_index))->mark_received(sequence);
			if (connection->flags & _link_connection_message_stream_flag)
			{
				s_network_stream_header *message_stream = network_message_stream_get(connection->message_stream_index);
				while (message_stream_read_message(message_stream, &message_type, &message_size, message))
					connection->handler->dispatch_connection_message(connection->id, message_type, message_size, message);
			}
		}
		break;
	default:
		__assume(0);
	}
	if (connection->owner && !out_of_band)
		connection->owner->packet_arrived(connection->id, packet_size);
	return result;
}

static inline bool transport_address_is_loopback_inline(s_network_address_and_port const *address)
{
	bool result = false;
	if (address->address_length == k_ipv4_address_length)
		result = address->ipv4_address == k_ipv4_loopback_address;
	return result;
}

/* Sequence numbers skip NONE because it marks a peer whose sequence is still unknown. */
static inline long link_next_sequence(s_link *link)
{
	long sequence = link->sequence;
	link->sequence = sequence + 1;
	if (link->sequence == NONE)
		link->sequence = 0;
	return sequence;
}

/* Both ends install a route and reset their streams. Only the initiator starts sending requests.
   Without a free route the connection closes again. */
// @retail 0x88220
void link_connection_connect(s_network_address_and_port const *address, s_link_connection *connection, bool initiator)
{
	connection->address = *address;
	connection->state = _link_connection_state_connecting;
	connection->initiator = initiator;
	if (!transport_address_is_loopback_inline(address))
		connection->flags &= ~_link_connection_loopback_flags;
	long sequence = link_next_sequence(connection->packet_link);
	connection->local_sequence = sequence;
	connection->remote_sequence = NONE;
	if (network_link_add_route((c_packet_link *)connection->packet_link, connection->id, sequence, &connection->address))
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

static inline void connection_add_handler(s_link_connection *connection, dword type, c_connection_client *client)
{
	s_connection_handler *handler = &connection->handlers[connection->handler_count];
	handler->type = type;
	handler->client = client;
	connection->handler_count++;
}

/* The requested streams handle packets first, followed by the connection's own client.
   If a stream is unavailable, disposal returns any slots already claimed. */
// @retail 0x88110
bool link_connection_initialize(s_link_connection *connection, long id, dword flags, s_link *packet_link, void *out_of_band_gateway,
	c_session_message_dispatcher *handler, s_connection_config const *config)
{
	bool result = false;
	connection->state = _link_connection_state_initialized;
	connection->close_reason = _link_connection_close_reason_none;
	memset(&connection->previous_address, 0, sizeof(connection->previous_address));
	connection->id = id;
	connection->flags = flags;
	connection->packet_link = packet_link;
	connection->out_of_band_gateway = out_of_band_gateway;
	connection->handler = handler;
	connection->local_sequence = NONE;
	connection->remote_sequence = NONE;
	connection->config = config;
	connection->handler_count = 0;
	memset(connection->handlers, 0, sizeof(connection->handlers));
	connection->callback = 0;
	connection->owner = 0;
	result = true;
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
				_connection_client_packets_flag | _connection_client_lost_flag | _connection_client_can_close_flag,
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

/* Only the first free slot is tried. Allocation returns NONE if setup fails or no slot is free. */
// @retail 0x82060
long link_connection_allocate(long unused_owner, dword flags)
{
	long result = NONE;
	/* These references match the original's code. */
	dword const *flags_reference = &flags;
	long const *owner_reference = &unused_owner;
	if (g_network_subsystems_running && g_link_connection_capacity > 0)
	{
		for (long i = 0; i < g_link_connection_capacity; i++)
		{
			if (link_connection_get(i)->state == _link_connection_state_free)
			{
				if (link_connection_initialize(link_connection_get(i), i, flags, (s_link *)&g_network_runtime_objects.link,
					&g_network_runtime_objects.gateway, (c_session_message_dispatcher *)&g_network_runtime_objects.handler, &g_network_configuration.connection))
					result = i;
				break;
			}
		}
	}
	return result;
}

typedef void (__stdcall *connection_callback_function)(void *context);

/* In the original, simulation_view_open_channel keeps the callback in a saved register across this call. */
__declspec(noinline) void link_connection_callback_initialize(s_connection_callback *callback,
	c_connection_client *const *clients, void *context, connection_callback_function function, long count,
	const dword *types, bool active);

/* The view supplies the clients and their flags. Initially only clients with the packet
   flag take part in packet reads and writes. */
// @retail 0x892f0
inline void link_connection_callback_initialize(s_connection_callback *callback, c_connection_client *const *clients,
	void *context, connection_callback_function function, long count, const dword *types, bool active)
{
	callback->active = active;
	callback->context = context;
	callback->initialized = true;
	callback->function = function;
	callback->handler_count = count;
	for (long i = 0; i < count; i++)
	{
		s_connection_handler *handler = &callback->handlers[i];
		handler->type = types[i];
		handler->client = clients[i];
	}
	callback->include_all_clients = false;
}

/* The repeated mode tests match the original's code. */
static __forceinline void packet_stream_begin_writing(s_bitstream *stream)
{
	stream->mode = _bitstream_mode_writing;
	stream->byte_alignment = 8;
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
		if (bitstream_read_number(stream, 32) == k_debug_marker)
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

static __forceinline void packet_stream_write_bit(s_bitstream *stream, bool value)
{
	if ((stream->size_in_bytes << 3) - stream->bit_position >= 1 && value)
		stream->data[stream->bit_position / 8] |= (byte)(1 << (stream->bit_position % 8));
	stream->bit_position++;
}

static __forceinline void packet_stream_write_value(s_bitstream *stream, dword value, long bits)
{
	if (bits < 32 && value >= (dword)(1 << bits))
	{
		char message[256];
		message[0] = 0;
		csprintf_256(message, "%u exceeds max value of %u", value, 1 << bits);
	}
	bitstream_write_number(stream, value, bits);
}

/* Each client reserves bits before writing. The outputs give the estimated wire size including
   overhead, the aligned payload size and the extra data size in bytes. A failed send can still
   return nonzero sizes because the link reports the size of the packet it built. */
// @retail 0x88980
void link_connection_send_packet(bool reliable, s_link_connection *connection, s_bitstream *stream, bool pad,
	long extra_size, const void *extra, long *packet_size, long *stream_size, long *sent_extra_size)
{
	long sequence = NONE;
	bool wrote = false;
	long sent = 0;
	long bytes = 0;
	long extra_bytes = 0;
	bool ready = true;
	if (reliable)
	{
		c_network_acknowledgement_stream *acknowledgement_stream =
			(c_network_acknowledgement_stream *)network_acknowledgement_stream_get(connection->acknowledgement_stream_index);
		sequence = acknowledgement_stream->allocate_sequence(network_time_now());
		ready = sequence != NONE;
	}
	if (ready)
	{
		long total = 0;
		packet_stream_begin_writing(stream);
		long capacity = (stream->size_in_bytes << 3) - stream->bit_position;
		dword type;
		if (connection->callback && connection->callback->include_all_clients)
		{
			type = 0;
			connection->sent_to_all_clients = true;
		}
		else
		{
			type = _connection_client_packets_flag;
			connection->sent_to_all_clients = false;
		}
		long reserved[7];
		s_connection_client_iterator iterator;
		connection_client_iterator_new(&iterator, type);
		memset(reserved, 0, sizeof(reserved));
		while (link_connection_next_client(connection, &iterator))
		{
			long bits = iterator.client->reserve_bits(capacity, capacity - total);
			total += bits;
			reserved[iterator.absolute_index] = bits;
		}
		/* Even an unpadded packet needs one bit to say whether padding follows. */
		total++;
		if (total > capacity)
			goto done;
		connection_client_iterator_new(&iterator, type);
		while (link_connection_next_client(connection, &iterator))
		{
			long bits = reserved[iterator.absolute_index];
			total -= bits;
			if (iterator.client->write_packet(sequence, stream, bits, total))
				wrote = true;
			if ((stream->size_in_bytes << 3) - stream->bit_position < total)
				goto done;
		}
		/* Padding fills the space left after its flag and its length. */
		if (pad && (stream->size_in_bytes << 3) - stream->bit_position > 1 + k_padding_count_bits)
		{
			long bits = (stream->size_in_bytes << 3) - stream->bit_position - (1 + k_padding_count_bits);
			long count = (bits + 7) / 8;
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
		long size = (stream->bit_position + 7) / 8;
		long alignment = stream->byte_alignment;
		stream->size_in_bytes = size;
		if (size % alignment)
			stream->size_in_bytes = size + alignment - size % alignment;
		stream->mode = _bitstream_mode_written;
		network_link_send_connection_packet((c_packet_link *)connection->packet_link, connection->id, stream, extra_size, extra, &sent);
		if (sent > 0)
		{
			bytes = stream->size_in_bytes;
			extra_bytes = extra_size;
		}
		if (sequence != NONE)
			acknowledgement_stream_set_message_size(
				(c_network_acknowledgement_stream *)network_acknowledgement_stream_get(connection->acknowledgement_stream_index),
				sequence, sent);
		if (connection->owner)
			connection->owner->packet_sent(connection->id, sent, wrote);
	}
done:
	if (packet_size)
		*packet_size = sent;
	if (stream_size)
		*stream_size = bytes;
	if (sent_extra_size)
		*sent_extra_size = extra_bytes;
}

/* The connection checks handshake deadlines and client requests to close before polling for data.
   The owner can schedule a packet even when no client requests one. Without an owner,
   the connection sends only when a client has data. */
// @retail 0x883c0
void __stdcall link_connection_update(s_link_connection *connection)
{
	if (connection->state == _link_connection_state_connecting && connection->initiator)
		link_connection_update_handshake(connection);
	if (connection->state == _link_connection_state_establishing && network_ticks_since(connection->establish_time) > connection->config->establish_timeout)
		link_connection_close(connection, _link_connection_close_reason_establish_timeout);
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
	if (connection->state >= _link_connection_state_establishing)
	{
		bool ordinary = false;
		bool priority = false;
		bool reliable = false;
		s_connection_client_iterator iterator;
		dword type = connection->callback && connection->callback->include_all_clients ? 0 : 1;
		connection_client_iterator_new(&iterator, type);
		while (link_connection_next_client(connection, &iterator))
		{
			bool client_reliable = false;
			if (iterator.client->has_data(&client_reliable))
			{
				if (iterator.client_type & _connection_client_priority_flag)
					priority = true;
				else
					ordinary = true;
				if (client_reliable)
					reliable = true;
			}
		}
		if (!(connection->flags & _link_connection_acknowledgement_stream_flag) && reliable)
			reliable = false;
		bool send_reliable;
		bool pad;
		long capacity;
		long extra_size;
		byte extra[k_packet_voice_buffer_bytes];
		bool send;
		if (connection->owner)
			send = connection->owner->build_packet(connection->id, ordinary, priority, reliable,
				&send_reliable, &pad, &capacity, &extra_size, sizeof(extra), extra);
		else
		{
			send = ordinary || priority;
			send_reliable = reliable;
			pad = false;
			capacity = k_packet_payload_buffer_bytes;
			extra_size = 0;
		}
		if (send)
		{
			byte payload[k_packet_payload_buffer_bytes];
			s_bitstream stream;
			stream.data = payload;
			stream.size_in_bytes = capacity;
			stream.byte_alignment = 1;
			stream.mode = _bitstream_mode_none;
			stream.bit_position = 0;
			stream.checkpoint_count = 0;
			stream.error = false;
			long packet_size;
			long stream_size;
			long sent_extra_size;
			link_connection_send_packet(send_reliable, connection, &stream, pad, extra_size,
				extra_size > 0 ? extra : 0, &packet_size, &stream_size, &sent_extra_size);
			/* The send timers restart even if the packet builder reports zero bytes. */
			link_connection_reset_timer(connection, _link_connection_timer_packet_sent);
			if (send_reliable)
				link_connection_reset_timer(connection, _link_connection_timer_reliable_sent);
			if (extra_size > 0)
				link_connection_reset_timer(connection, _link_connection_timer_extra_sent);
		}
	}
	if (connection->state >= _link_connection_state_establishing)
		link_connection_update_acknowledgement_stream(connection);
}
