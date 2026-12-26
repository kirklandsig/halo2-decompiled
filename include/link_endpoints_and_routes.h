/* The message gateway uses the packet link to send a bit stream without an established connection.
   The optional size includes transport overhead. */

#ifndef LINK_ENDPOINTS_AND_ROUTES_H
#define LINK_ENDPOINTS_AND_ROUTES_H

#include "base_definitions.h"
#include "network_address_checks.h"
#include "bitstream.h"

class c_packet_link;

/* What the link sends at most in one packet. */
enum { k_maximum_packet_bytes = 1304 };

void network_link_send_out_of_band(c_packet_link *link, s_bitstream const *stream, s_network_address_and_port const *address, long *size_out);

// The writer pads game data to the same boundary used to estimate the wire size.
enum
{
	k_link_payload_alignment = 8,
	k_link_byte_alignment = 1
};

static inline bool link_address_is_loopback(s_network_address_and_port const *address)
{
	bool result = false;
	if (address->address_length == k_ipv4_address_length)
		result = address->ipv4_address == k_ipv4_loopback_address;
	return result;
}

struct s_network_samples;

void __fastcall network_samples_reset(s_network_samples *samples);

/* The elapsed time is the age in milliseconds of the sample being replaced. */
void __fastcall network_samples_add(s_network_samples *samples, long sample);

void __fastcall network_link_close(c_packet_link *link);

/* All four endpoints must open together. Only the message gateway on port 1001 can broadcast. */
bool __fastcall network_link_open(c_packet_link *link);

/* The link starts a two-second traffic window in each direction. Initialization returns true even if the
   endpoints fail to open. Only m_open records that result. */
bool __fastcall network_link_initialize(c_packet_link *link);

long __fastcall network_link_find_connection(
	c_packet_link *link, long endpoint_index, s_network_address_and_port const *address);

/* Adding the same connection twice succeeds. A different connection can replace one at the same address
   and loopback end only if its local sequence number differs. */
bool __fastcall network_link_add_route(
	c_packet_link *link, long connection_index, long local_sequence, s_network_address_and_port const *address);

/* Closing a connection moves the last route into its slot. The loop skips that replacement, so some
   connections can stay open even though the final count discards all routes. */
void __fastcall network_link_close_connections(c_packet_link *link);

/* After each update, a route to a machine that cannot be reached closes its open connection. */
void __fastcall network_link_update_connections(c_packet_link *link);

/* Each end of a loopback connection sends to the other end's receiving port. A packet can carry voice data
   even when there is no game data. */
void __fastcall network_link_send_connection_packet(
	c_packet_link *link, long connection_index, s_bitstream const *stream, long extra_size,
	void const *extra, long *size_out);

/* After each packet the search starts again at endpoint zero. A full pass without a packet from a valid
   address ends the receive loop. */
void __fastcall network_link_receive(c_packet_link *link);

#endif
