/* The packet link routes packets between machines, packs and unpacks game and voice data,
   and counts the traffic of its endpoints. */

#ifndef PACKET_LINK_H
#define PACKET_LINK_H

#include "base_definitions.h"
#include "link_endpoints_and_routes.h"
#include "network_traffic_samples.h"
#include "layout_checks.h"

enum
{
	k_link_endpoint_capacity = 4, /* game, two loopback ends and the message gateway */
	k_link_route_capacity = 16
};

struct s_link_packet;
struct s_transport_endpoint;
class c_out_of_band_packet_consumer;

/* A route leads the packets from one address to their connection. The link matches the sender's
   address without the port. The receiving endpoint tells the two ends of a loopback connection apart. */
struct s_link_route
{
	long connection_index; /* slot in g_link_connections */
	long local_sequence;   /* handshake number when the link added this route */
	bool host_unreachable; /* A failed send can set this for the next connection update. */
	byte unknown09[3];
	s_network_address_and_port address;
};

/* The sessions share this link. It keeps routes, opens the endpoints and counts traffic. */
class c_packet_link
{
public:
	/* Start with no routes or open endpoints and the next handshake number at zero. */
	c_packet_link();

	/* Writes a connection packet as a two-byte payload length, payload and voice and gives the byte
	   count in *size. Out-of-band packets go through the message gateway without a connection and
	   contain only the payload. The caller must provide enough space because the writer ignores buffer_size. */
	void flatten_link_packet(s_link_packet const *packet, long *size, byte *buffer, long buffer_size) const;

	/* Unpacks size bytes and returns true on success. The caller sets packet->endpoint_index
	   to select the format. Out-of-band packets leave the voice fields unchanged.
	   Returns false for a missing length, a truncated payload or a part too large for its destination. */
	bool split_link_packet(long size, byte const *buffer, s_link_packet *packet) const;

	bool m_initialized; /* true after initialization even if the endpoints failed to open */
	long m_sequence;    /* next local handshake number, skipping NONE */
	bool m_open;        /* all endpoints opened together */
	s_transport_endpoint *m_endpoints[k_link_endpoint_capacity];
	c_out_of_band_packet_consumer *m_out_of_band_consumer;
	long m_route_count;
	s_link_route m_routes[k_link_route_capacity];
	long m_unknown224; /* No known reader or writer for this long between routes and traffic counts. */

	/* Traffic counts exclude loopback. Wire bytes include voice, alignment and protocol overhead. */
	s_network_statistics m_payload_sent;
	s_network_statistics m_payload_received;
	s_network_statistics m_wire_sent;
	s_network_statistics m_wire_received;
};

CHECK_SIZE(s_link_route, 0x20);
CHECK_OFFSET(c_packet_link, m_sequence, 4);
CHECK_OFFSET(c_packet_link, m_route_count, 0x20);
CHECK_OFFSET(c_packet_link, m_routes, 0x24);

#endif
