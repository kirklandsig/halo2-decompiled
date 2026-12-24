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

/* The pool starts with free slots. Each slot acquires its streams and clients on initialization
   and its address when it connects. */
// @retail 0x81390
s_link_connection::s_link_connection()
{
	sent_to_all_clients = false;
	read_by_all_clients = false;
	link_list = 0;
	link = 0;
	handler = 0;
	handler_count = 0;
	reliable_stream_index = NONE;
	stream_index = NONE;
	memset(handlers, 0, sizeof(handlers));
	local_sequence = NONE;
	remote_sequence = NONE;
	callback = 0;
	owner = 0;
	flags = 0;
	state = _link_connection_state_free;
	close_reason = 0;
	memset(&address, 0, sizeof(address));
	handshake_next_time = 0;
	link_connection_reset_timers(this);
}

/* Connections and streams can be allocated only while the network subsystems are running. */
bool g_network_subsystems_running;
s_connection_counter g_main_time_last_frame_vblank_count;

void unreliable_stream_reset(s_network_stream_header *stream);
void reliable_stream_reset(s_network_stream_header *stream);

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
	return (window->end - stream->window.next + 0x200) << 5;
}

static inline c_network_reliable_stream *link_connection_reliable_stream(s_link_connection *connection)
{
	return (c_network_reliable_stream *)network_reliable_stream_get(connection->reliable_stream_index);
}

/* Both stream allocators return the first free slot, or NONE if the pool is full or inactive. */
// @retail 0x820f0
long network_reliable_stream_allocate(long owner)
{
	long result = NONE;

	if (g_network_subsystems_running && g_link_connection_capacity > 0)
	{
		for (long i = 0; i < g_link_connection_capacity; i++)
		{
			if (!network_reliable_stream_get(i)->active)
			{
				s_network_stream_header *stream = network_reliable_stream_get(i);
				reliable_stream_reset(stream);
				stream->owner = owner;
				stream->active = true;
				result = i;
				break;
			}
		}
	}
	return result;
}

/* The unreliable stream uses the shared message table to encode and decode session messages. */
// @retail 0x82150
long network_stream_allocate(long owner)
{
	long result = NONE;

	if (g_network_subsystems_running && g_link_connection_capacity > 0)
	{
		for (long i = 0; i < g_link_connection_capacity; i++)
		{
			if (!network_stream_get(i)->active)
			{
				s_network_stream_header *stream = network_stream_get(i);
				unreliable_stream_reset(stream);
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

/* The unreliable stream needs the reliable stream's delivery reports. The connection's
   own client needs both streams. Only one end of a loopback pair can be selected at a time. */
// @retail 0x880b0
bool link_connection_flags_valid(dword flags)
{
	bool valid = !(flags & 0xffffff00) && (!(flags & 1) || !(flags & 2)) && (!(flags & 0x40) || !(flags & 0x80));
	if (flags & 4)
		valid = valid && !(flags & 8);
	if (!(flags & 8))
		valid = valid && !(flags & 0x30);
	if (!(flags & 0x10))
		valid = valid && !(flags & 0x20);
	return valid;
}

/* Only an established connection tells the peer why it closed. Reason 6 replaces an old
   connection during a new handshake, so the peer gets no close message. */
// @retail 0x88650
void link_connection_close(s_link_connection *connection, long reason)
{
	if (connection->state == _link_connection_state_established && reason != 6)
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
		network_message_of_band_queue(connection->link, (long)&connection->address, 7, sizeof(message), &message);
	}
	if (connection->callback)
		connection->callback->function(connection->callback->context);
	link_remove_entry(connection->link_list, connection->id);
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
		link_connection_close(connection, 3);
	connection->owner = 0;
	if (connection->stream_index != NONE)
	{
		s_network_stream_header *stream = network_stream_get(connection->stream_index);
		unreliable_stream_reset(stream);
		stream->active = false;
		stream->owner = 0;
		connection->stream_index = NONE;
	}
	if (connection->reliable_stream_index != NONE)
	{
		s_network_stream_header *stream = network_reliable_stream_get(connection->reliable_stream_index);
		stream->active = false;
		stream->owner = 0;
		connection->reliable_stream_index = NONE;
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
   when the reliable stream reports its outcome in send order. */
// @retail 0x88fd0
long link_connection_get_reliable_bytes(s_link_connection *connection)
{
	long result = 0;

	if (connection->state == _link_connection_state_established && (connection->flags & _link_connection_reliable_stream_flag))
		result = link_connection_reliable_stream(connection)->m_bytes;
	return result;
}

/* The pending count includes packets acknowledged ahead of a gap until their turn in send order. */
// @retail 0x89000
long link_connection_get_reliable_pending(s_link_connection *connection)
{
	long result = 0;

	if (connection->state == _link_connection_state_established && (connection->flags & _link_connection_reliable_stream_flag))
	{
		c_network_reliable_stream *stream = link_connection_reliable_stream(connection);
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

	if (connection->state == _link_connection_state_established && (connection->flags & _link_connection_reliable_stream_flag))
	{
		c_network_reliable_stream *stream = link_connection_reliable_stream(connection);
		result = stream->m_last_sequence - stream->m_message_window.newest + 0x80;
	}
	return result;
}

/* Each free slot in the unreliable stream's 512-slot window contributes 32 bytes of capacity. */
// @retail 0x89070
long link_connection_send_capacity(s_link_connection *connection)
{
	long result = 0;

	if (connection->state == _link_connection_state_established && (connection->flags & _link_connection_unreliable_stream_flag))
	{
		s_network_stream_window *window = &network_stream_get(connection->stream_index)->window;
		result = (window->end - window->next + 0x200) << 5;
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
		link_connection_close(connection, 4);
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
		network_message_of_band_queue(connection->link, (long)&connection->address, 4, sizeof(message), &message);
		connection->handshake_next_time = network_time_now() + connection->config->retry_interval;
	}
}

/* A connection with an unreliable stream queues the reply only on the first handshake.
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
	if (connection->flags & _link_connection_unreliable_stream_flag)
	{
		if (reliable)
			unreliable_stream_queue_message(network_stream_get(connection->stream_index), 6, sizeof(message), &message);
	}
	else
	{
		network_message_of_band_queue(connection->link, (long)&connection->address, 6, sizeof(message), &message);
	}
}

/* After receiving the peer's sequence number, a connection with an unreliable stream waits for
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
		if (!(connection->flags & _link_connection_unreliable_stream_flag))
			connection->state = _link_connection_state_established;
	}
	link_connection_send_acknowledge(connection, established);
}

#include "bitstream.h"
#include "network_configuration_records.h"

/* Each client reserves space before any client writes. The receiver visits the clients
   in the same order, with the reliable stream supplying the sequence number to later clients. */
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
	virtual void message_lost(long sequence, bool resent) {}
};

/* The owner sets the packet budget and receives traffic and delivery reports for the whole connection. */
class c_connection_owner
{
public:
	virtual void packet_sent(long connection_id, long size, bool wrote) {}
	virtual void packet_received(long connection_id, long packet_size) {}
	virtual void message_acknowledged(long connection_id, long size, long time) {}
	virtual void message_lost(long connection_id, bool resent, bool late) {}
	virtual void v4() {}
	virtual bool build_packet(long connection_id, bool ordinary, bool priority, bool reliable,
		bool *send_reliable, bool *pad, long *capacity, long *extra_size, long maximum_extra, void *extra) { return false; }
};

bool __stdcall reliable_stream_retire_oldest(c_network_reliable_stream *stream, bool force, long *type, long *sequence);
bool __stdcall unreliable_stream_read_message(s_network_stream_header *stream, long *message_type, long *message_size, void *message);

class c_session_message_dispatcher
{
public:
	void dispatch_connection_message(long channel_index, long message_type, long message_size, const void *message);
};

bool bitstream_has_failed(s_bitstream *stream);

/* As in bitstream_begin_reading, a leading debug marker sets the error flag.
   Otherwise the first client starts at bit zero. */
static inline void stream_begin_reading(s_bitstream *stream)
{
	stream->mode = 3;
	stream->bit_position = 0;
	stream->checkpoint_count = 0;
	stream->error = false;
	if (bitstream_read_number(stream, 32) == 0x64656267)
	{
		stream->error = true;
		return;
	}
	stream->bit_position = 0;
	stream->error = false;
}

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
		if (!(index & 0x80000000))
		{
			long local_index = index & 0x7fffffff;
			if (!started)
			{
				local_index++;
				started = true;
				index = local_index & 0x7fffffff;
				absolute_index = local_index;
			}
			if (local_index >= 0 && local_index < connection->handler_count)
			{
				handler = &connection->handlers[local_index];
			}
			else
			{
				absolute_index = connection->handler_count;
				index = 0x80000000;
				started = true;
			}
		}
		if (!handler && (index & 0x80000000))
		{
			s_connection_handler *handlers = NULL;
			long count = 0;
			long local_index = index & 0x7fffffff;
			if (!started)
			{
				absolute_index = connection->handler_count;
				local_index++;
				index = local_index | 0x80000000;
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

/* Delivery in order (event 1) and early delivery (event 4) both confirm the connection.
   A packet reported early produces event 2 when its turn comes. Event 3 means loss. */
// @retail 0x88db0
void link_connection_update_reliable_stream(s_link_connection *connection)
{
	if (connection->flags & _link_connection_reliable_stream_flag)
	{
		c_network_reliable_stream *stream = (c_network_reliable_stream *)network_reliable_stream_get(connection->reliable_stream_index);
		{
			long type;
			long sequence;
			while (reliable_stream_retire_oldest(stream, false, &type, &sequence))
				;
		}
		long message_sequence;
		long size;
		long time;
		long event;
		for (event = stream->get_next_event(&message_sequence, &size, &time); event; event = stream->get_next_event(&message_sequence, &size, &time))
		{
			if (event == 4 || event == 1)
			{
				connection->timers[_link_connection_timer_acknowledged].time = network_time_now();
				connection->timers[_link_connection_timer_acknowledged].counter = g_main_time_last_frame_vblank_count;
				if (connection->state == _link_connection_state_establishing)
					connection->state = _link_connection_state_established;
				if (connection->owner)
					connection->owner->message_acknowledged(connection->id, size, time);
			}
			/* Only early delivery calls message_delivered. For message_lost, the fragment
			   stream treats a true second argument as delivery. */
			if (event == 4)
			{
				s_connection_client_iterator iterator;
				connection_client_iterator_new(&iterator, _connection_client_delivered_flag);
				while (link_connection_next_client(connection, &iterator))
					iterator.client->message_delivered(message_sequence);
			}
			else if (event == 1 || event == 2 || event == 3)
			{
				bool resent = event != 3;
				s_connection_client_iterator iterator;
				connection_client_iterator_new(&iterator, _connection_client_lost_flag);
				while (link_connection_next_client(connection, &iterator))
					iterator.client->message_lost(message_sequence, resent);
				if (connection->owner)
				{
					bool late = false;
					if (resent)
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
					connection->owner->message_lost(connection->id, resent, late);
				}
			}
		}
	}
}

/* Clients read the packet first. Only accepted in-band packets reset the receive timer
   and pass complete messages from the unreliable stream to the session. */
// @retail 0x88750
bool link_connection_read_packet(s_link_connection *connection, s_bitstream *stream, long packet_size, bool out_of_band)
{
	long sequence = NONE;
	bool result = false;
	long status = 0;
	long message_type;
	long message_size;
	s_connection_client_iterator iterator;
	byte data[0x600];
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
		type = 1;
		connection->read_by_all_clients = false;
	}
	connection_client_iterator_new(&iterator, type);
	while (link_connection_next_client(connection, &iterator))
	{
		status = iterator.client->read_packet(&sequence, stream);
		if (status)
			break;
	}
	/* The optional padding starts with a 14-bit count of the bits to skip. */
	if (!status && bitstream_read_flag(stream))
	{
		long size = bitstream_read_number(stream, 14);
		if (size > 0 && size <= 0x3000)
		{
			bitstream_read_buffer(stream, data, size);
			if (bitstream_has_failed(stream))
				status = 3;
		}
		else
		{
			status = 3;
		}
	}
	if (stream_overflowed(stream))
		status = 3;
	/* Status 1 accepts the packet but discards the unread tail. Statuses 2 and 3 reject it. */
	switch (status)
	{
	case 2:
		break;
	case 3:
		break;
	case 1:
		stream->bit_position = 8 * stream->size_in_bytes;
	case 0:
		stream->mode = 5;
		result = true;
		if (!out_of_band)
		{
			link_connection_reset_timer(connection, _link_connection_timer_packet_received);
			link_connection_update_reliable_stream(connection);
			if (connection->flags & _link_connection_reliable_stream_flag)
				((c_network_reliable_stream *)network_reliable_stream_get(connection->reliable_stream_index))->mark_received(sequence);
			if (connection->flags & _link_connection_unreliable_stream_flag)
			{
				s_network_stream_header *unreliable = network_stream_get(connection->stream_index);
				while (unreliable_stream_read_message(unreliable, &message_type, &message_size, message))
					connection->handler->dispatch_connection_message(connection->id, message_type, message_size, message);
			}
		}
		break;
	default:
		__assume(0);
	}
	if (connection->owner && !out_of_band)
		connection->owner->packet_received(connection->id, packet_size);
	return result;
}

class c_packet_link;
bool network_link_add_route(c_packet_link *link, long connection_index, long kind, s_network_address_and_port const *address);

static inline bool transport_address_is_loopback_inline(s_network_address_and_port const *address)
{
	bool result = false;
	if (address->address_length == k_ipv4_address_length)
		result = address->ipv4_address == 0x7f000001;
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
   A route failure closes the connection with reason 2. */
// @retail 0x88220
void link_connection_connect(s_network_address_and_port const *address, s_link_connection *connection, bool initiator)
{
	connection->address = *address;
	connection->state = _link_connection_state_connecting;
	connection->initiator = initiator;
	if (!transport_address_is_loopback_inline(address))
		connection->flags &= ~_link_connection_loopback_flags;
	long sequence = link_next_sequence(connection->link_list);
	connection->local_sequence = sequence;
	connection->remote_sequence = NONE;
	if (network_link_add_route((c_packet_link *)connection->link_list, connection->id, sequence, &connection->address))
	{
		if (connection->initiator)
		{
			connection->handshake_time = network_time_now();
			connection->handshake_next_time = network_time_now();
			connection->handshake_count = 0;
			link_connection_update_handshake(connection);
		}
		link_connection_reset_timers(connection);
		if (connection->reliable_stream_index != NONE)
			reliable_stream_reset(network_reliable_stream_get(connection->reliable_stream_index));
		if (connection->stream_index != NONE)
			unreliable_stream_reset(network_stream_get(connection->stream_index));
	}
	else
	{
		link_connection_close(connection, 2);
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
bool link_connection_initialize(s_link_connection *connection, long id, dword flags, s_link *link_list, void *link, c_session_message_dispatcher *handler, s_connection_config const *config)
{
	bool result = false;
	connection->state = _link_connection_state_initialized;
	connection->close_reason = 0;
	memset(&connection->previous_address, 0, sizeof(connection->previous_address));
	connection->id = id;
	connection->flags = flags;
	connection->link_list = link_list;
	connection->link = link;
	connection->handler = handler;
	connection->local_sequence = NONE;
	connection->remote_sequence = NONE;
	connection->config = config;
	connection->handler_count = 0;
	memset(connection->handlers, 0, sizeof(connection->handlers));
	connection->callback = 0;
	connection->owner = 0;
	result = true;
	if (connection->flags & _link_connection_reliable_stream_flag)
	{
		connection->reliable_stream_index = network_reliable_stream_allocate(0);
		if (connection->reliable_stream_index == NONE)
			result = false;
		else
			connection_add_handler(connection, _connection_client_packets_flag | _connection_client_can_close_flag | _connection_client_priority_flag, (c_connection_client *)network_reliable_stream_get(connection->reliable_stream_index));
	}
	if (result && (connection->flags & _link_connection_unreliable_stream_flag))
	{
		connection->stream_index = network_stream_allocate(0);
		if (connection->stream_index == NONE)
			result = false;
		else
			connection_add_handler(connection, _connection_client_packets_flag | _connection_client_lost_flag | _connection_client_can_close_flag, (c_connection_client *)network_stream_get(connection->stream_index));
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

class c_packet_link;
void network_link_send_connection_packet(c_packet_link *link, long connection_index, const s_bitstream *stream,
	long extra_size, const void *extra, long *size_out);
void reliable_stream_set_message_size(c_network_reliable_stream *stream, long sequence, long size);

/* The repeated mode tests match the original's code. */
static __forceinline void packet_stream_begin_writing(s_bitstream *stream)
{
	stream->mode = 1;
	stream->byte_alignment = 8;
	memset(stream->data, 0, stream->size_in_bytes);
	stream->bit_position = 0;
	stream->checkpoint_count = 0;
	stream->error = false;
	if (stream->mode == 1)
	{
		stream->discarded_bit_count = 0;
		stream->rollback_count = 0;
	}
	else if (stream->mode == 3 || stream->mode == 4)
	{
		if (bitstream_read_number(stream, 32) == 0x64656267)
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
		c_network_reliable_stream *reliable_stream = (c_network_reliable_stream *)network_reliable_stream_get(connection->reliable_stream_index);
		sequence = reliable_stream->allocate_sequence(network_time_now());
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
			type = 1;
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
		/* Padding fills the space left after a one-bit flag and a 14-bit length. */
		if (pad && (stream->size_in_bytes << 3) - stream->bit_position > 15)
		{
			long bits = (stream->size_in_bytes << 3) - stream->bit_position - 15;
			long count = (bits + 7) / 8;
			byte padding[0x600];
			packet_stream_write_bit(stream, true);
			packet_stream_write_value(stream, bits, 14);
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
		stream->mode = 2;
		network_link_send_connection_packet((c_packet_link *)connection->link_list, connection->id, stream, extra_size, extra, &sent);
		if (sent > 0)
		{
			bytes = stream->size_in_bytes;
			extra_bytes = extra_size;
		}
		if (sequence != NONE)
			reliable_stream_set_message_size((c_network_reliable_stream *)network_reliable_stream_get(connection->reliable_stream_index), sequence, sent);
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
  link_connection_close(connection, 7);
 if (connection->state >= _link_connection_state_establishing)
 {
  s_connection_client_iterator iterator;
  connection_client_iterator_new(&iterator, _connection_client_can_close_flag);
  while (link_connection_next_client(connection, &iterator))
  {
   long reason = 0;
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
  if (!(connection->flags & _link_connection_reliable_stream_flag) && reliable)
   reliable = false;
  bool send_reliable;
  bool pad;
  long capacity;
  long extra_size;
  byte extra[0x200];
  bool send;
  if (connection->owner)
   send = connection->owner->build_packet(connection->id, ordinary, priority, reliable,
    &send_reliable, &pad, &capacity, &extra_size, sizeof(extra), extra);
  else
  {
   send = ordinary || priority;
   send_reliable = reliable;
   pad = false;
   capacity = 0x600;
   extra_size = 0;
  }
  if (send)
  {
   byte payload[0x600];
   s_bitstream stream;
   stream.data = payload;
   stream.size_in_bytes = capacity;
   stream.byte_alignment = 1;
   stream.mode = 0;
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
  link_connection_update_reliable_stream(connection);
}
