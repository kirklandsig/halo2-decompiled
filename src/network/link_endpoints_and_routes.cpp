// @flags /O2 /Ob1 /arch:SSE /Gr
/* The packet link routes game data to connections and voice to the voice channels. It sends and receives through
   four endpoints, each a socket with its own port. One carries connections to other machines. Two are for the ends of
   a connection within this machine. The message gateway uses the last one for out-of-band packets, which belong to no
   connection.
   The link tracks payload bytes and estimates wire traffic in both directions.
   The network observer uses network_samples_reset and network_samples_add to keep a history of packet
   loss and congestion.
   Start at network_link_receive, at the end. */

#include "base_definitions.h"
#include "globals.h"
#include "link_connection.h"
#include "bitstream.h"
#include "link_endpoints_and_routes.h"
#include "network_lifecycle.h"
#include "network_socket.h"
#include <string.h>
#include "transport_endpoint_allocate.h"

#define k_milliseconds_per_second 1000.0f

/* Returns the network time in milliseconds. A fixed time gives each packet in a batch the same timestamp. */
static inline dword network_time_now(void)
{
	if (g_network_time_is_fixed)
		return g_network_time_fixed_value;
	return GetTickCount();
}

/* Frees the memory of a closed endpoint. Nothing uses the error code. */
static inline void transport_endpoint_free(s_transport_endpoint *endpoint)
{
	if (!VirtualFree(endpoint, 0, MEM_RELEASE))
		GetLastError();
}

enum
{
	k_traffic_window_time = 2000,           /* milliseconds */
	k_packet_buffer_bytes = 0x1000,
	k_udp_overhead_bytes = 44,
	k_tcp_overhead_bytes = 56
};

/* A packet before it is packed or after it is unpacked. The bytes on the wire hold only part of this
   (flatten_link_packet). */
struct s_link_packet
{
	long endpoint_index;            /* an e_link_endpoint */
	bool unused_flag;               /* Connection packets clear this flag. Nothing reads it. */
	byte unused_bytes[3];
	s_network_address_and_port address;
	long payload_size;
	byte payload[k_packet_payload_buffer_bytes];
	long voice_size;
	byte voice[k_packet_voice_buffer_bytes];
};

/* Takes the packets that belong to no connection. The gateway installs itself as the consumer. This virtual slot calls
   s_network_message_gateway::read_packet. */
class c_out_of_band_packet_consumer
{
public:
	virtual void take_unconnected_packet(s_network_address_and_port const *address, s_bitstream *packet)
	{
	}
};

CHECK_LAYOUT(k_link_endpoint_count == NUMBEROF(((c_packet_link *)0)->m_endpoints));

// Starts with no routes and no open endpoints.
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

// Clears the counts and keeps the interval.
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

// Prepares traffic counts for one direction. The interval must span at least 20 milliseconds.
// Division into 20 periods drops the remainder. rate_scale converts the full interval's total to a rate per second.
// @retail 0x92870
void network_statistics_initialize(s_network_statistics *statistics, long interval)
{
	statistics->interval = interval;
	statistics->period = interval / NUMBER_OF_STATISTICS_SAMPLES;
	statistics->rate_scale = k_milliseconds_per_second / interval;
	network_statistics_reset(statistics);
}

// Moves the completed periods into the history. The running total covers those. If more than 20 whole periods have
// passed, it drops the history but keeps the current sample.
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

// Clears the samples and starts them all at the current network time.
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

// Replaces the oldest sample and updates the total. The elapsed time is the age in milliseconds of the sample being
// replaced.
// @retail 0x92a30
void network_samples_add(s_network_samples *samples, long sample)
{
	dword now = network_time_now();
	samples->elapsed = now - samples->entries[samples->index].time;
	samples->total -= samples->entries[samples->index].value;
	samples->entries[samples->index].time = now;
	samples->entries[samples->index].value = sample;
	samples->total += sample;
	samples->index = (samples->index + 1) % samples->count;
}

/* Opens a nonblocking socket on all local IPv4 addresses, with broadcast if requested.
   Returns true and sets endpoint_out on success. Failure frees the endpoint and leaves endpoint_out untouched. */
// @retail 0x92ae0
bool network_link_open_endpoint(long protocol, word port, bool broadcast, s_transport_endpoint **endpoint_out)
{
	s_transport_endpoint *endpoint = (s_transport_endpoint *)transport_endpoint_allocate((word)protocol);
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

// Closes and frees the endpoints. The connections and routes remain.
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

// Opens the endpoints and returns whether the link is open. All four must open together. Only the one for messages
// without a connection can broadcast.
// @retail 0x92bf0
bool network_link_open(c_packet_link *link)
{
	if (network_link_open_endpoint(_transport_endpoint_vdp, k_connection_port, false,
			&link->m_endpoints[_link_endpoint_connection]) &&
		network_link_open_endpoint(_transport_endpoint_udp, k_message_gateway_port, true,
			&link->m_endpoints[_link_endpoint_out_of_band]) &&
		network_link_open_endpoint(_transport_endpoint_vdp, k_loopback_first_port, false,
			&link->m_endpoints[_link_endpoint_loopback_first]) &&
		network_link_open_endpoint(_transport_endpoint_vdp, k_loopback_second_port, false,
			&link->m_endpoints[_link_endpoint_loopback_second]))
	{
		link->m_open = true;
	}
	else
		network_link_close(link);
	return link->m_open;
}

// Initializes two-second traffic statistics in both directions and tries to open the endpoints.
// Always returns true. Only m_open records whether the endpoints opened.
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

/* Returns true if both addresses have the same positive length and the same address bytes.
   The comparison ignores the port because the endpoint determines it. */
static inline bool link_address_match(s_network_address_and_port const *first,
	s_network_address_and_port const *second)
{
	short length = first->address_length > second->address_length ? second->address_length : first->address_length;
	return first->address_length > 0 && first->address_length == second->address_length &&
		memcmp(first, second, length) == 0;
}

// Returns the first matching route index or NONE. Address comparisons ignore the port.
// Loopback peers share an address, so the receiving endpoint tells them apart. network_link_send_to uses the
// endpoint's own port, so a loopback packet arrives on the endpoint that sent it. It belongs to the open connection
// that sends through the other.
// @retail 0x92e50
long network_link_find_route(c_packet_link *link, long endpoint_index, s_network_address_and_port const *address)
{
	long result = NONE;
	for (long i = 0; i < link->m_route_count; i++)
	{
		s_link_route *route = &link->m_routes[i];
		if (link_address_match(address, &route->address))
		{
			s_link_connection *connection = link_connection_get(route->connection_index);
			bool found;
			switch (endpoint_index)
			{
			case _link_endpoint_loopback_first:
				found = connection->state > _link_connection_state_closed &&
					(connection->flags & _link_connection_loopback_second_flag);
				break;
			case _link_endpoint_loopback_second:
				found = connection->state > _link_connection_state_closed &&
					(connection->flags & _link_connection_loopback_first_flag);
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

// Returns the connection of the first matching route, or NONE.
// @retail 0x92ef0
inline long network_link_find_connection(c_packet_link *link, long endpoint_index,
	s_network_address_and_port const *address)
{
	long result = NONE;
	long index = network_link_find_route(link, endpoint_index, address);
	if (index != NONE)
		result = link->m_routes[index].connection_index;
	return result;
}

// Installs a route and returns true if it is new or already belongs to this connection.
// The local sequence is the number of a connection's handshake. A different connection on the same route is
// disposed of only if its number differs. Equal numbers on different connections or a lack of space return false.
// @retail 0x92d10
bool network_link_add_route(c_packet_link *link, long connection_index, long local_sequence,
	s_network_address_and_port const *address)
{
	bool result = true;
	s_link_connection *connection = link_connection_get(connection_index);
	long existing;

	// Look up the receiving end of this route before claiming a slot.
	if (connection->state > _link_connection_state_closed && (connection->flags & _link_connection_loopback_second_flag))
		existing = network_link_find_connection(link, _link_endpoint_loopback_first, address);
	else if (connection->state > _link_connection_state_closed && (connection->flags & _link_connection_loopback_first_flag))
		existing = network_link_find_connection(link, _link_endpoint_loopback_second, address);
	else
		existing = network_link_find_connection(link, _link_endpoint_connection, address);

	if (existing != connection_index)
	{
		// A different sequence supersedes the old connection to that address.
		if (existing != NONE)
		{
			if (connection->local_sequence - link_connection_get(existing)->local_sequence == 0)
				result = false;
			else
				link_connection_dispose(link_connection_get(existing));
		}
		if (result)
		{
			if (link->m_route_count < (long)NUMBEROF(link->m_routes))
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

// Discards all routes and closes the connections the loop visits.
// Closing a connection moves the last route into its slot unless the removed route is already last.
// The loop skips that replacement, so some connections can stay open.
// @retail 0x92f10
void network_link_close_connections(c_packet_link *link)
{
	for (long i = 0; i < link->m_route_count; i++)
		link_connection_close(link_connection_get(link->m_routes[i].connection_index), _link_connection_close_reason_link_closed);
	link->m_route_count = 0;
}

// Updates the connection of each route, in route order, and closes it if a send has found its host unreachable.
// The loop reads that flag from the route's slot after the update and closes only the connection it updated, if still
// open. An update or close can move the last route into the slot. The loop skips the replacement's update and can
// clear its host_unreachable flag.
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

// Writes a link packet to the buffer and returns its length through size. The writer ignores buffer_size.
// Connection packets contain the payload length, the payload and any voice data, in that order.
// Out-of-band packets carry just the payload.
// @retail 0x93590
void c_packet_link::flatten_link_packet(s_link_packet const *packet, long *size, byte *buffer, long buffer_size) const
{
	if (packet->endpoint_index != _link_endpoint_out_of_band)
	{
		*(word *)buffer = (word)packet->payload_size;
		memcpy(buffer + sizeof(word), packet->payload, packet->payload_size);
		memcpy(buffer + sizeof(word) + packet->payload_size, packet->voice, packet->voice_size);
		*size = packet->voice_size + packet->payload_size + sizeof(word);
	}
	else
	{
		memcpy(buffer, packet->payload, packet->payload_size);
		*size = packet->payload_size;
	}
}

// Unpacks a packet and returns true if complete and within buffer limits.
// The caller sets packet->endpoint_index to select the format. Bytes after a connection payload
// are voice. Out-of-band packets leave the voice fields unchanged.
// @retail 0x93610
bool c_packet_link::split_link_packet(long size, byte const *buffer, s_link_packet *packet) const
{
	bool result = true;
	if (packet->endpoint_index != _link_endpoint_out_of_band)
	{
		if (size >= (long)sizeof(word))
		{
			packet->payload_size = *(word const *)buffer;
			packet->voice_size = size - packet->payload_size - sizeof(word);
			if (packet->payload_size >= 0 && packet->payload_size <= sizeof(packet->payload) &&
				packet->voice_size >= 0 && packet->voice_size <= sizeof(packet->voice))
			{
				memcpy(packet->payload, buffer + sizeof(word), packet->payload_size);
				memcpy(packet->voice, buffer + packet->payload_size + sizeof(word), packet->voice_size);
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

// Returns the protocol of an endpoint. The message gateway uses UDP.
// The other endpoints use VDP, the console's protocol for carrying game data and voice together.
static inline long link_packet_protocol(long endpoint_index)
{
	return endpoint_index != _link_endpoint_out_of_band ? _transport_endpoint_vdp : _transport_endpoint_udp;
}

// Returns the estimated number of bytes that a protocol adds to each packet, or zero for an unknown one.
// k_vdp_overhead_bytes is in session_channel_observer.h, since the observer uses it too.
static inline long transport_protocol_overhead(long protocol)
{
	long overhead = 0;
	switch (protocol)
	{
	case _transport_endpoint_udp:
		overhead = k_udp_overhead_bytes;
		break;
	case _transport_endpoint_vdp:
		overhead = k_vdp_overhead_bytes;
		break;
	case _transport_endpoint_tcp:
		overhead = k_tcp_overhead_bytes;
		break;
	}
	return overhead;
}

// Estimates the size of a packet on the wire in bytes. The estimate includes transport overhead and rounds only the
// payload up to a multiple of eight bytes. The link counts the voice bytes at their actual length.
// @retail 0x936c0
long network_link_packet_size(s_link_packet const *packet)
{
	long endpoint_index = packet->endpoint_index;
	long payload_size = packet->payload_size;
	long protocol = link_packet_protocol(endpoint_index);
	if (payload_size % k_link_payload_alignment > 0)
		payload_size += k_link_payload_alignment - payload_size % k_link_payload_alignment;
	return transport_protocol_overhead(protocol) + packet->voice_size + payload_size;
}

// Tries to send the buffer to the local endpoint's port on the destination machine.
// An unreachable host marks the first matching route even for an out-of-band send.
// @retail 0x93730
void network_link_send_to(c_packet_link *link, long endpoint_index, s_network_address_and_port const *address,
	long size, byte const *buffer)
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

// Packs a packet and tries to send it if nonempty and within the size limit.
// Traffic counts exclude loopback but include empty packets, oversized packets and failed sends.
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
		network_link_send_to(link, packet->endpoint_index, &packet->address, size, buffer);
}

// Copies the stream into the payload and returns whether it fits.
static inline bool network_link_packet_set_payload(s_link_packet *packet, s_bitstream const *stream)
{
	packet->payload_size = stream->size_in_bytes;
	if (stream->size_in_bytes > sizeof(packet->payload))
		return false;
	memcpy(packet->payload, stream->data, stream->size_in_bytes);
	return true;
}

// Tries to send a packet without a connection. The gateway can put several messages in the stream.
// The optional size_out receives the estimated wire size even if the send fails.
// A stream too large for the packet's payload buffer gives zero.
// @retail 0x93100
void network_link_send_out_of_band(c_packet_link *link, s_bitstream const *stream,
	s_network_address_and_port const *address, long *size_out)
{
	long result = 0;
	s_link_packet packet;
	memset(&packet, 0, sizeof(packet));
	packet.endpoint_index = _link_endpoint_out_of_band;
	packet.address = *address;
	if (network_link_packet_set_payload(&packet, stream))
	{
		network_link_send_packet(link, &packet);
		result = network_link_packet_size(&packet);
	}
	if (size_out)
		*size_out = result;
}

// Tries to send game data, voice or both to the peer. Free and initialized slots cannot send.
// Remote connections can send during the handshake and after closing.
// Loopback requires an open connection with a flag identifying its end.
// size_out gives estimated wire bytes even on failure, or zero if sending is disallowed or either buffer is too small.
// @retail 0x931a0
void network_link_send_connection_packet(c_packet_link *link, long connection_index, s_bitstream const *stream,
	long voice_size, void const *voice, long *size_out)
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
			if (connection->state > _link_connection_state_closed &&
				(connection->flags & _link_connection_loopback_first_flag))
				packet.endpoint_index = _link_endpoint_loopback_first;
			else if (connection->state > _link_connection_state_closed &&
				(connection->flags & _link_connection_loopback_second_flag))
				packet.endpoint_index = _link_endpoint_loopback_second;
			else
				goto done;
		}
		else
			packet.endpoint_index = _link_endpoint_connection;
		packet.unused_flag = false;
		if (stream)
		{
			packet.payload_size = stream->size_in_bytes;
			if (stream->size_in_bytes > sizeof(packet.payload))
				goto done;
			memcpy(packet.payload, stream->data, stream->size_in_bytes);
		}
		if (voice_size > 0)
		{
			packet.voice_size = voice_size;
			if (voice_size > sizeof(packet.voice))
				goto done;
			memcpy(packet.voice, voice, voice_size);
		}
		network_link_send_packet(link, &packet);
		result = network_link_packet_size(&packet);
	}
done:
	if (size_out)
		*size_out = result;
}

void __stdcall voice_receive_packet(void const *voice, long size);

// Points a stream at the payload of a received packet.
static inline void stream_set_data(s_bitstream *stream, void const *payload, long size)
{
	stream->byte_alignment = k_link_byte_alignment;
	stream_set_buffer(stream, payload, size);
}

// Hands a received packet to its readers. Out-of-band packets go to the gateway. In other packets, game data goes to
// the connection and voice to the voice channels. Both need a route to a connection and are dropped without one.
// Traffic counts exclude loopback.
// @retail 0x933f0
void network_link_receive_packet(c_packet_link *link, s_link_packet const *packet)
{
	long packet_size = network_link_packet_size(packet);
	if (!link_address_is_loopback(&packet->address))
	{
		network_statistics_add(&link->m_payload_received, packet->payload_size);
		network_statistics_add(&link->m_wire_received, packet_size);
	}
	if (packet->endpoint_index > _link_endpoint_loopback_second)
	{
		s_bitstream stream;
		stream_set_data(&stream, packet->payload, packet->payload_size);
		if (link->m_out_of_band_consumer)
			link->m_out_of_band_consumer->take_unconnected_packet(&packet->address, &stream);
	}
	else
	{
		long route_index = network_link_find_route(link, packet->endpoint_index, &packet->address);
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

				// Voice can arrive without an accepted game payload. Its timer resets even when voice is disabled.
				if (packet->voice_size > 0)
				{
					voice_receive_packet(packet->voice, packet->voice_size);
					link_connection_reset_timer(connection, _link_connection_timer_voice_received);
				}
			}
		}
	}
}

// Receives waiting packets from the endpoints. A nonempty packet from a nonzero address restarts the search
// at the first endpoint, even if malformed. A full pass without such a packet ends the loop.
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
				long bytes_read = transport_endpoint_receive_from(endpoint, buffer, sizeof(buffer), &incoming.address);
				if (bytes_read > 0 && transport_address_is_set(&incoming.address))
				{
					incoming.size = bytes_read;
					incoming.endpoint_index = i;
					received = true;
				}
			}
		}
		if (received)
		{
			s_link_packet packet;
			memset(&packet, 0, sizeof(packet));
			packet.endpoint_index = incoming.endpoint_index;
			packet.address = incoming.address;
			if (link->split_link_packet(incoming.size, buffer, &packet))
				network_link_receive_packet(link, &packet);
		}
	} while (received);
}
