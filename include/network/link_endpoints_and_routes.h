/* The packet link opens the game, message and loopback endpoints, routes packets to connections and counts
   traffic. The network observer uses the sample functions to track packet loss and congestion. */

#ifndef LINK_ENDPOINTS_AND_ROUTES_H
#define LINK_ENDPOINTS_AND_ROUTES_H

#include "base_definitions.h"
#include "network_address_checks.h"
#include "bitstream.h"

/* What the link sends at most in one packet. */
enum { k_maximum_packet_bytes = 1304 };

/* The endpoints of the link, each a socket with its own port. */
enum e_link_endpoint
{
	_link_endpoint_connection, /* connections to other machines */
	_link_endpoint_loopback_first, /* the two ends of a connection within this machine */
	_link_endpoint_loopback_second,
	_link_endpoint_out_of_band, /* the message gateway's, for packets that belong to no connection */

	k_link_endpoint_count
};

/* Values for s_bitstream::byte_alignment, in bytes. The size of a written stream is rounded up to a multiple of it.
   Connection packets are written with the payload alignment. The wire size estimate rounds the payload in the same
   way and counts voice bytes as they are. An alignment of one leaves the size unchanged. */
enum
{
	k_link_payload_alignment = 8,
	k_link_byte_alignment = 1
};

class c_packet_link;
struct s_network_samples;

/* Zeros the running total and starts every sample at the current network time. */
void __fastcall network_samples_reset(s_network_samples *samples);

/* Replaces the oldest sample, updates the total and records the age of the replaced sample in milliseconds. */
void __fastcall network_samples_add(s_network_samples *samples, long sample);

/* Closes and frees the endpoints and clears m_open. The connections and routes remain. */
void __fastcall network_link_close(c_packet_link *link);

/* Opens the sockets of the link and returns whether it is open. All four endpoints must open together. Only the
   message gateway on port 1001 can broadcast. */
bool __fastcall network_link_open(c_packet_link *link);

/* Initializes the link and always returns true. Check m_open to see whether the endpoints opened.
   Each direction's two-second traffic window starts on its first statistics update. */
bool __fastcall network_link_initialize(c_packet_link *link);

/* Returns the first matching connection index or NONE. All endpoints compare addresses without ports.
   Pass the receiving endpoint as endpoint_index. Use _link_endpoint_connection for an ordinary lookup.
   Each of the two loopback endpoints selects an open connection that sends through the other one.
   Any other endpoint accepts the first connection with this address. */
long __fastcall network_link_find_connection(
	c_packet_link *link, long endpoint_index, s_network_address_and_port const *address);

/* Returns true if the route is added or already belongs to this connection.
   Open loopback connections match by address and receiving end, others by address alone.
   Equal local sequence numbers on different connections return false. Otherwise the link disposes
   of the old connection before checking for space. No space returns false.
   The local_sequence argument only supplies the new route's sequence number. */
bool __fastcall network_link_add_route(
	c_packet_link *link, long connection_index, long local_sequence, s_network_address_and_port const *address);

/* Discards all routes and closes the connections the loop visits.
   Closing a connection moves the last route into its slot unless the removed route is already last.
   The loop skips that replacement, so some connections can stay open. */
void __fastcall network_link_close_connections(c_packet_link *link);

/* Updates the connection of each route, in route order, and closes it if a send has found its host
   unreachable. The loop reads that flag from the route's slot after the update and closes only the
   connection it updated, if still open. An update or close can move the last route into the slot. The loop
   skips the replacement's update and can clear its host_unreachable flag without closing it. */
void __fastcall network_link_update_connections(c_packet_link *link);

/* Tries to send the gateway's packet without a connection. The packet can hold several messages.
   Optional size_out gives estimated wire bytes including overhead even on failure, or zero if the payload
   exceeds its buffer.
   Empty packets and packets over k_maximum_packet_bytes get no send attempt. */
void network_link_send_out_of_band(
	c_packet_link *link, s_bitstream const *stream, s_network_address_and_port const *address, long *size_out);

/* Tries to send game data and voice_size bytes of voice. A null stream omits game data.
   The two-byte payload length is always present, even without game data or voice.
   Free and initialized slots cannot send. Handshakes and closed remote connections can.
   Loopback requires an open connection with an end flag. Each end sends to the other's receiving port.
   Optional size_out gives zero if the connection cannot send or either part exceeds its buffer.
   Otherwise it gives estimated wire bytes even on failure or when the packed size exceeds
   k_maximum_packet_bytes and prevents the send. */
void __fastcall network_link_send_connection_packet(
	c_packet_link *link, long connection_index, s_bitstream const *stream, long voice_size,
	void const *voice, long *size_out);

/* Receives packets and passes on those with a nonzero sender address and valid format.
   Any nonempty packet from a nonzero address, ignoring the port, restarts the search at the first endpoint
   even if malformed. A full pass without such a packet ends the loop. */
void __fastcall network_link_receive(c_packet_link *link);

/* Returns true if the address is the IPv4 loopback address, 127.0.0.1. */
static inline bool link_address_is_loopback(s_network_address_and_port const *address)
{
	bool result = false;
	if (address->address_length == k_ipv4_address_length)
		result = address->ipv4_address == k_ipv4_loopback_address;
	return result;
}

#endif
