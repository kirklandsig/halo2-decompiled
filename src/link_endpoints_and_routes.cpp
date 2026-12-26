// @flags /O2 /Ob1 /arch:SSE /Gr
/* The packet link routes game data and voice to connections. The message gateway
   uses a separate endpoint for out-of-band packets. The link tracks payload bytes
   and estimates wire traffic in both directions. */

#include "base_definitions.h"
#include "globals.h"
#include "link_connection.h"
#include "bitstream.h"
#include "link_endpoints_and_routes.h"
#include "network_traffic_samples.h"
#include "network_socket.h"
#include <xtl.h>
#include <string.h>
#include "transport_endpoint_allocate.h"

#define MAXIMUM_LINK_ROUTES 16

/* A fixed network time gives each packet in a batch the same timestamp in milliseconds. */
static inline dword network_time_now(void)
{
	if (g_network_time_is_fixed)
		return g_network_time_fixed_value;
	return GetTickCount();
}

struct s_block_header;

static inline void transport_endpoint_free(s_transport_endpoint *endpoint)
{
	if (!VirtualFree(endpoint, 0, MEM_RELEASE))
		GetLastError();
}

/* The update loop closes a connection when its route reports an unreachable host. */
struct s_link_route
{
	long connection_index;
	long local_sequence;
	bool host_unreachable;
	byte unknown09[3];
	s_network_address_and_port address;
};

enum
{
	k_traffic_window_time = 2000,           /* milliseconds */
	k_packet_buffer_bytes = 0x1000
};

/* The link's sockets. A packet has the number of the one that it goes through. */
enum e_link_endpoint
{
	_link_endpoint_connection,
	_link_endpoint_loopback_first,          /* for a connection within this machine */
	_link_endpoint_loopback_second,
	_link_endpoint_out_of_band,

	k_link_endpoint_count
};

struct s_link_packet
{
	long type;                      /* an e_link_endpoint */
	bool unknown04;
	byte unknown05[3];
	s_network_address_and_port address;
	long payload_size;
	byte payload[k_packet_payload_buffer_bytes];
	long extra_size;
	byte extra[k_packet_voice_buffer_bytes];
};

/* The message gateway reads packets that arrive without a connection. */
class c_out_of_band_packet_consumer
{
public:
	virtual void take_unconnected_packet(s_network_address_and_port const *address, s_bitstream *packet) {}
};

class c_packet_link
{
public:
	c_packet_link();
	void flatten_link_packet(s_link_packet const *packet, long *size, byte *buffer, long buffer_size) const;
	bool split_link_packet(long size, byte const *buffer, s_link_packet *packet) const;

	bool m_initialized;
	long m_sequence;
	bool m_open;
	s_transport_endpoint *m_endpoints[4];
	c_out_of_band_packet_consumer *m_out_of_band_consumer;
	long m_route_count;
	s_link_route m_routes[MAXIMUM_LINK_ROUTES];
	long m_unknown224;
	s_network_statistics m_payload_sent;
	s_network_statistics m_payload_received;
	s_network_statistics m_wire_sent;
	s_network_statistics m_wire_received;
};

// @retail 0x81310
c_packet_link::c_packet_link()
{
	m_initialized = false;
	m_sequence = 0;
	m_open = false;
	memset(m_endpoints, 0, sizeof(m_endpoints));
	m_route_count = 0;
	m_out_of_band_consumer = 0;
}

static inline void network_statistics_reset(s_network_statistics *statistics)
{
	statistics->packets = 0;
	statistics->bytes = 0;
	statistics->period_start = 0;
	memset(&statistics->current, 0, sizeof(statistics->current));
	statistics->sample_index = 0;
	memset(statistics->samples, 0, sizeof(statistics->samples));
	memset(&statistics->total, 0, sizeof(statistics->total));
}

// The link divides the interval in milliseconds into 20 periods and scales totals to rates per second.
// @retail 0x92870
void network_statistics_initialize(s_network_statistics *statistics, long interval)
{
	statistics->interval = interval;
	statistics->period = interval / NUMBER_OF_STATISTICS_SAMPLES;
	statistics->rate_scale = 1000.0f / interval;
	network_statistics_reset(statistics);
}

// The running total covers completed periods. If more than 20 whole periods have passed,
// the link drops the history but keeps the current sample.
// @retail 0x928e0
void network_statistics_update(s_network_statistics *statistics)
{
	dword now = network_time_now();
	if (statistics->period_start == 0)
		statistics->period_start = now;
	if (now >= statistics->period_start + statistics->period)
	{
		if ((long)((now - statistics->period_start) / statistics->period) > NUMBER_OF_STATISTICS_SAMPLES)
		{
			statistics->total.packets = 0;
			statistics->total.bytes = 0;
			memset(statistics->samples, 0, sizeof(statistics->samples));
			statistics->period_start = now;
			return;
		}
	}
	while (now >= statistics->period_start + statistics->period)
	{
		statistics->total.packets -= statistics->samples[statistics->sample_index].packets;
		statistics->total.bytes -= statistics->samples[statistics->sample_index].bytes;
		statistics->total.packets += statistics->current.packets;
		statistics->total.bytes += statistics->current.bytes;
		statistics->samples[statistics->sample_index] = statistics->current;
		statistics->sample_index = (statistics->sample_index + 1) % NUMBER_OF_STATISTICS_SAMPLES;
		statistics->current.packets = 0;
		statistics->current.bytes = 0;
		statistics->period_start += statistics->period;
	}
}

// @retail 0x929d0
void network_samples_reset(s_network_samples *samples)
{
	dword now = network_time_now();
	for (long i = 0; i < samples->count; i++)
	{
		samples->entries[i].time = now;
		samples->entries[i].value = 0;
	}
	samples->index = 0;
	samples->total = 0;
	samples->elapsed = 0;
}

// The elapsed time is the age in milliseconds of the sample being replaced.
// @retail 0x92a30
void network_samples_add(s_network_samples *samples, long value)
{
	dword now = network_time_now();
	samples->elapsed = now - samples->entries[samples->index].time;
	samples->total -= samples->entries[samples->index].value;
	samples->entries[samples->index].time = now;
	samples->entries[samples->index].value = value;
	samples->total += value;
	samples->index = (samples->index + 1) % samples->count;
}

/* The endpoint binds to all local IPv4 addresses in nonblocking mode.
   A failed setup releases the endpoint and leaves endpoint_out untouched. */
// @retail 0x92ae0
bool network_link_open_endpoint(long type, word port, bool broadcast, s_transport_endpoint **endpoint_out)
{
	s_transport_endpoint *endpoint = (s_transport_endpoint *)transport_endpoint_allocate((word)type);
	bool success;
	if (endpoint)
	{
		s_network_address_and_port address;
		address.address_length = k_ipv4_address_length;
		address.ipv4_address = 0;
		address.port = port;
		success = transport_endpoint_open_at_local_address(endpoint, &address) && transport_endpoint_set_nonblocking(endpoint);
		if (broadcast)
			success = success && transport_endpoint_set_option(endpoint, _transport_endpoint_option_broadcast, true);
	}
	/* The original tests the endpoint a second time. */
	if (endpoint)
	{
		if (success)
			*endpoint_out = endpoint;
		else
		{
			transport_endpoint_close(endpoint);
			transport_endpoint_free(endpoint);
		}
	}
	else
		success = false;
	return success;
}

// @retail 0x92c70
void network_link_close(c_packet_link *link)
{
	for (long i = 0; i < k_link_endpoint_count; i++)
	{
		s_transport_endpoint *endpoint = link->m_endpoints[i];
		if (endpoint)
		{
			transport_endpoint_close(endpoint);
			transport_endpoint_free(endpoint);
			link->m_endpoints[i] = 0;
		}
	}
	link->m_open = false;
}

// All four endpoints must open together. Only the one for messages without a connection can broadcast.
// @retail 0x92bf0
bool network_link_open(c_packet_link *link)
{
	if (network_link_open_endpoint(_transport_endpoint_vdp, k_connection_port, false, &link->m_endpoints[_link_endpoint_connection]) &&
		network_link_open_endpoint(_transport_endpoint_udp, k_message_gateway_port, true, &link->m_endpoints[_link_endpoint_out_of_band]) &&
		network_link_open_endpoint(_transport_endpoint_vdp, k_loopback_first_port, false, &link->m_endpoints[_link_endpoint_loopback_first]) &&
		network_link_open_endpoint(_transport_endpoint_vdp, k_loopback_second_port, false, &link->m_endpoints[_link_endpoint_loopback_second]))
	{
		link->m_open = true;
	}
	else
		network_link_close(link);
	return link->m_open;
}

// The link starts a two-second traffic window in each direction. Initialization returns true
// even if the endpoints fail to open. Only m_open records that result.
// @retail 0x92a90
bool network_link_initialize(c_packet_link *link)
{
	network_statistics_initialize(&link->m_payload_sent, k_traffic_window_time);
	network_statistics_initialize(&link->m_payload_received, k_traffic_window_time);
	network_statistics_initialize(&link->m_wire_sent, k_traffic_window_time);
	network_statistics_initialize(&link->m_wire_received, k_traffic_window_time);
	network_link_open(link);
	link->m_initialized = true;
	return true;
}

/* Routes match the address bytes alone. The endpoint determines the port. */
static inline bool link_address_match(s_network_address_and_port const *a, s_network_address_and_port const *b)
{
	short length = a->address_length > b->address_length ? b->address_length : a->address_length;
	return a->address_length > 0 && a->address_length == b->address_length && memcmp(a, b, length) == 0;
}

// Both ends of a loopback connection have the same address. Endpoint 1 receives packets
// for the end with flag 0x80 and endpoint 2 for the end with flag 0x40.
// @retail 0x92e50
long network_link_find_route(c_packet_link *link, long kind, s_network_address_and_port const *address)
{
	long result = NONE;
	for (long i = 0; i < link->m_route_count; i++)
	{
		s_link_route *route = &link->m_routes[i];
		if (link_address_match(address, &route->address))
		{
			s_link_connection *connection = link_connection_get(route->connection_index);
			bool found;
			switch (kind)
			{
			case _link_endpoint_loopback_first:
				found = connection->state > _link_connection_state_closed && (connection->flags & _link_connection_loopback_second_flag);
				break;
			case _link_endpoint_loopback_second:
				found = connection->state > _link_connection_state_closed && (connection->flags & _link_connection_loopback_first_flag);
				break;
			default:
				found = true;
				break;
			}
			if (found)
			{
				result = i;
				break;
			}
		}
	}
	return result;
}

// @retail 0x92ef0
inline long network_link_find_connection(c_packet_link *link, long kind, s_network_address_and_port const *address)
{
	long result = NONE;
	long index = network_link_find_route(link, kind, address);
	if (index != NONE)
		result = link->m_routes[index].connection_index;
	return result;
}

// Adding the same connection twice succeeds. A different connection can replace one at
// the same address and loopback end only if its local sequence number differs.
// @retail 0x92d10
bool network_link_add_route(c_packet_link *link, long connection_index, long local_sequence, s_network_address_and_port const *address)
{
	bool result = true;
	s_link_connection *connection = link_connection_get(connection_index);
	long existing;
	if (connection->state > _link_connection_state_closed && (connection->flags & _link_connection_loopback_second_flag))
		existing = network_link_find_connection(link, _link_endpoint_loopback_first, address);
	else if (connection->state > _link_connection_state_closed && (connection->flags & _link_connection_loopback_first_flag))
		existing = network_link_find_connection(link, _link_endpoint_loopback_second, address);
	else
		existing = network_link_find_connection(link, _link_endpoint_connection, address);
	if (existing != connection_index)
	{
		if (existing != NONE)
		{
			if (connection->local_sequence - link_connection_get(existing)->local_sequence == 0)
				result = false;
			else
				link_connection_dispose(link_connection_get(existing));
		}
		if (result)
		{
			if (link->m_route_count < MAXIMUM_LINK_ROUTES)
			{
				link->m_routes[link->m_route_count].connection_index = connection_index;
				link->m_routes[link->m_route_count].local_sequence = local_sequence;
				link->m_routes[link->m_route_count].host_unreachable = false;
				link->m_routes[link->m_route_count].address = *address;
				link->m_route_count++;
			}
			else
				result = false;
		}
	}
	return result;
}

// Closing a connection moves the last route into its slot. The loop skips that replacement,
// so some connections can stay open even though the final count discards all routes.
// @retail 0x92f10
void network_link_close_connections(c_packet_link *link)
{
	for (long i = 0; i < link->m_route_count; i++)
		link_connection_close(link_connection_get(link->m_routes[i].connection_index), _link_connection_close_reason_link_closed);
	link->m_route_count = 0;
}

/* After each update, a route to a machine that cannot be reached closes its open connection.
   If the update itself closes the connection, the pending check reads the same slot,
   which may now hold the last route. The loop then skips that replacement. */
// @retail 0x93090
void network_link_update_connections(c_packet_link *link)
{
	for (long i = 0; i < link->m_route_count; i++)
	{
		s_link_route *route = &link->m_routes[i];
		s_link_connection *connection = link_connection_get(route->connection_index);
		link_connection_update(connection);
		if (route->host_unreachable)
		{
			if (connection->state > _link_connection_state_closed)
				link_connection_close(connection, _link_connection_close_reason_host_unreachable);
			route->host_unreachable = false;
		}
	}
}

// Connection packets start with a two-byte payload length. Voice data follows the payload.
// Out-of-band packets carry just the payload.
// @retail 0x93590
void c_packet_link::flatten_link_packet(s_link_packet const *packet, long *size, byte *buffer, long buffer_size) const
{
	if (packet->type != _link_endpoint_out_of_band)
	{
		*(word *)buffer = (word)packet->payload_size;
		memcpy(buffer + sizeof(word), packet->payload, packet->payload_size);
		memcpy(buffer + sizeof(word) + packet->payload_size, packet->extra, packet->extra_size);
		*size = packet->extra_size + packet->payload_size + sizeof(word);
	}
	else
	{
		memcpy(buffer, packet->payload, packet->payload_size);
		*size = packet->payload_size;
	}
}

// The receiving endpoint determines the format. A missing length or a part too large for
// its buffer makes the packet invalid.
// @retail 0x93610
bool c_packet_link::split_link_packet(long size, byte const *buffer, s_link_packet *packet) const
{
	bool result = true;
	if (packet->type != _link_endpoint_out_of_band)
	{
		if (size >= (long)sizeof(word))
		{
			packet->payload_size = *(word const *)buffer;
			packet->extra_size = size - packet->payload_size - sizeof(word);
			if (packet->payload_size >= 0 && packet->payload_size <= sizeof(packet->payload) &&
				packet->extra_size >= 0 && packet->extra_size <= sizeof(packet->extra))
			{
				memcpy(packet->payload, buffer + sizeof(word), packet->payload_size);
				memcpy(packet->extra, buffer + packet->payload_size + sizeof(word), packet->extra_size);
			}
			else
				result = false;
		}
		else
			result = false;
	}
	else
	{
		if (size <= sizeof(packet->payload))
		{
			packet->payload_size = size;
			memcpy(packet->payload, buffer, size);
		}
		else
			result = false;
	}
	return result;
}

static inline long link_packet_protocol(long type)
{
	return type != _link_endpoint_out_of_band ? _transport_endpoint_vdp : _transport_endpoint_udp;
}

static inline long transport_protocol_overhead(long protocol)
{
	long overhead = 0;
	switch (protocol)
	{
	case _transport_endpoint_udp:
		overhead = 44;
		break;
	case _transport_endpoint_vdp:
		overhead = 45;
		break;
	case _transport_endpoint_tcp:
		overhead = 56;
		break;
	}
	return overhead;
}

// The wire size estimate includes transport overhead and rounds only the payload up to
// a multiple of eight bytes. The link counts the voice bytes at their actual length.
// @retail 0x936c0
long network_link_packet_size(s_link_packet const *packet)
{
	long type = packet->type;
	long payload_size = packet->payload_size;
	long protocol = link_packet_protocol(type);
	if (payload_size % 8 > 0)
		payload_size += 8 - payload_size % 8;
	return transport_protocol_overhead(protocol) + packet->extra_size + payload_size;
}

static inline bool link_address_is_loopback(s_network_address_and_port const *address)
{
	bool result = false;
	if (address->address_length == k_ipv4_address_length)
		result = address->ipv4_address == k_ipv4_loopback_address;
	return result;
}

// The destination port always matches the local endpoint's port. If the host is
// unreachable, the link marks the route for network_link_update_connections.
// @retail 0x93730
void network_link_send_to(c_packet_link *link, long endpoint_index, s_network_address_and_port const *address, long size, byte const *buffer)
{
	s_network_address_and_port send_address = *address;
	switch (endpoint_index)
	{
	case _link_endpoint_connection:
		send_address.port = k_connection_port;
		break;
	case _link_endpoint_loopback_first:
		send_address.port = k_loopback_first_port;
		break;
	case _link_endpoint_loopback_second:
		send_address.port = k_loopback_second_port;
		break;
	case _link_endpoint_out_of_band:
		send_address.port = k_message_gateway_port;
		break;
	default:
		__assume(0);
	}
	s_transport_endpoint *endpoint = link->m_endpoints[endpoint_index];
	if (endpoint)
	{
		long written = transport_endpoint_send_to(endpoint, buffer, (short)size, &send_address);
		if (written != size && written == _transport_result_host_unreachable)
		{
			long route_index = network_link_find_route(link, endpoint_index, address);
			if (route_index != NONE)
				link->m_routes[route_index].host_unreachable = true;
		}
	}
}

// Traffic counts exclude loopback. The link counts outgoing packets before applying the
// limit on the size, so even an oversized packet can contribute to the totals.
// @retail 0x932f0
void network_link_send_packet(c_packet_link *link, s_link_packet const *packet)
{
	long size;
	byte buffer[k_packet_buffer_bytes];
	link->flatten_link_packet(packet, &size, buffer, sizeof(buffer));
	if (!link_address_is_loopback(&packet->address))
	{
		network_statistics_add(&link->m_payload_sent, packet->payload_size);
		network_statistics_add(&link->m_wire_sent, network_link_packet_size(packet));
	}
	if (size <= k_maximum_packet_bytes && size > 0)
		network_link_send_to(link, packet->type, &packet->address, size, buffer);
}

static inline bool network_link_packet_set_payload(s_link_packet *packet, s_bitstream const *stream)
{
	packet->payload_size = stream->size_in_bytes;
	if (stream->size_in_bytes > sizeof(packet->payload))
		return false;
	memcpy(packet->payload, stream->data, stream->size_in_bytes);
	return true;
}

// The optional size_out receives the estimated wire size even if the send fails.
// A stream too large for the packet's payload buffer gives zero.
// @retail 0x93100
void network_link_send_out_of_band(c_packet_link *link, s_bitstream const *stream, s_network_address_and_port const *address, long *size_out)
{
	long result = 0;
	s_link_packet packet;
	memset(&packet, 0, sizeof(packet));
	packet.type = _link_endpoint_out_of_band;
	packet.address = *address;
	if (network_link_packet_set_payload(&packet, stream))
	{
		network_link_send_packet(link, &packet);
		result = network_link_packet_size(&packet);
	}
	if (size_out)
		*size_out = result;
}

// Each end of a loopback connection sends to the other end's receiving port.
// A packet can carry voice data even when there is no game data.
// @retail 0x931a0
void network_link_send_connection_packet(c_packet_link *link, long connection_index, s_bitstream const *stream, long extra_size, void const *extra, long *size_out)
{
	long result = 0;
	s_link_connection *connection = link_connection_get(connection_index);
	s_link_packet packet;
	memset(&packet, 0, sizeof(packet));
	if (connection->state != _link_connection_state_free && connection->state != _link_connection_state_initialized)
	{
		packet.address = connection->address;
		if (link_address_is_loopback(&packet.address))
		{
			if (connection->state > _link_connection_state_closed && (connection->flags & _link_connection_loopback_first_flag))
				packet.type = _link_endpoint_loopback_first;
			else if (connection->state > _link_connection_state_closed && (connection->flags & _link_connection_loopback_second_flag))
				packet.type = _link_endpoint_loopback_second;
			else
				goto done;
		}
		else
			packet.type = _link_endpoint_connection;
		packet.unknown04 = false;
		if (stream)
		{
			packet.payload_size = stream->size_in_bytes;
			if (stream->size_in_bytes > sizeof(packet.payload))
				goto done;
			memcpy(packet.payload, stream->data, stream->size_in_bytes);
		}
		if (extra_size > 0)
		{
			packet.extra_size = extra_size;
			if (extra_size > sizeof(packet.extra))
				goto done;
			memcpy(packet.extra, extra, extra_size);
		}
		network_link_send_packet(link, &packet);
		result = network_link_packet_size(&packet);
	}
done:
	if (size_out)
		*size_out = result;
}

void __stdcall voice_receive_packet(void const *data, long size);

static inline void stream_set_data(s_bitstream *stream, void const *data, long size)
{
	stream->byte_alignment = 1;
	stream->data = (byte *)data;
	stream->size_in_bytes = size;
	stream->mode = _bitstream_mode_none;
	stream->bit_position = 0;
	stream->checkpoint_count = 0;
	stream->error = false;
}

// Out-of-band packets go straight to the gateway. A connection needs a matching route
// before it can receive either the game payload or the voice data that follows it.
// @retail 0x933f0
void network_link_receive_packet(c_packet_link *link, s_link_packet const *packet)
{
	long packet_size = network_link_packet_size(packet);
	if (!link_address_is_loopback(&packet->address))
	{
		network_statistics_add(&link->m_payload_received, packet->payload_size);
		network_statistics_add(&link->m_wire_received, packet_size);
	}
	if (packet->type > _link_endpoint_loopback_second)
	{
		s_bitstream stream;
		stream_set_data(&stream, packet->payload, packet->payload_size);
		if (link->m_out_of_band_consumer)
			link->m_out_of_band_consumer->take_unconnected_packet(&packet->address, &stream);
	}
	else
	{
		long route_index = network_link_find_route(link, packet->type, &packet->address);
		if (route_index != NONE)
		{
			long connection_index = link->m_routes[route_index].connection_index;
			if (connection_index != NONE)
			{
				s_link_connection *connection = link_connection_get(connection_index);
				if (packet->payload_size > 0)
				{
					s_bitstream stream;
					stream_set_data(&stream, packet->payload, packet->payload_size);
					link_connection_read_packet(connection, &stream, packet_size, false);
				}
				if (packet->extra_size > 0)
				{
					voice_receive_packet(packet->extra, packet->extra_size);
					link_connection_reset_timer(connection, _link_connection_timer_voice_received);
				}
			}
		}
	}
}

// After each packet the search starts again at endpoint zero. A full pass without a packet
// from a valid address ends the receive loop.
// @retail 0x92f80
void network_link_receive(c_packet_link *link)
{
	bool received;
	do
	{
		received = false;
		struct
		{
			s_network_address_and_port address;
			long endpoint_index;
			long size;
		} incoming;
		byte buffer[k_packet_buffer_bytes];
		for (long i = 0; !received && i < k_link_endpoint_count; i++)
		{
			s_transport_endpoint *endpoint = link->m_endpoints[i];
			if (endpoint)
			{
				long read = transport_endpoint_receive_from(endpoint, buffer, sizeof(buffer), &incoming.address);
				if (read > 0 && transport_address_is_set(&incoming.address))
				{
					incoming.size = read;
					incoming.endpoint_index = i;
					received = true;
				}
			}
		}
		if (received)
		{
			s_link_packet packet;
			memset(&packet, 0, sizeof(packet));
			packet.type = incoming.endpoint_index;
			packet.address = incoming.address;
			if (link->split_link_packet(incoming.size, buffer, &packet))
				network_link_receive_packet(link, &packet);
		}
	} while (received);
}
