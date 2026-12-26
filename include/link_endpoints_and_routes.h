/* The packet link opens the game, message and loopback endpoints, routes packets to connections and keeps
   traffic samples. */

#ifndef LINK_ENDPOINTS_AND_ROUTES_H
#define LINK_ENDPOINTS_AND_ROUTES_H

#include "base_definitions.h"
#include "network_address_checks.h"
#include "bitstream.h"

/* What the link sends at most in one packet. */
enum { k_maximum_packet_bytes = 1304 };

/* The wire size estimate rounds the payload up to a multiple of eight bytes and counts voice bytes as they are. */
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

/* All four endpoints must open together. Only the message gateway on port 1001 can broadcast. */
bool __fastcall network_link_open(c_packet_link *link);

/* The link starts a two-second traffic window in each direction. Initialization returns true even if the
   endpoints fail to open. Only m_open records that result. */
bool __fastcall network_link_initialize(c_packet_link *link);

/* Returns the first matching connection index or NONE. The address comparison ignores the port.
   A loopback receiving endpoint selects the connection at the opposite end. */
long __fastcall network_link_find_connection(
	c_packet_link *link, long endpoint_index, s_network_address_and_port const *address);

/* Adding the same connection twice succeeds. A replacement at the same address and loopback end needs a
   different local sequence number. A full route table also prevents insertion. */
bool __fastcall network_link_add_route(
	c_packet_link *link, long connection_index, long local_sequence, s_network_address_and_port const *address);

/* Closing a connection moves the last route into its slot. The loop skips that replacement, so some
   connections can stay open even though the final count discards all routes. */
void __fastcall network_link_close_connections(c_packet_link *link);

/* After each update, a route to a machine that cannot be reached closes its open connection. */
void __fastcall network_link_update_connections(c_packet_link *link);

/* Sends a message without a connection. If supplied, size_out receives the estimated bytes on the wire
   including transport overhead, even on send failure. A payload too large for the payload buffer gives zero.
   One that fits the buffer but exceeds k_maximum_packet_bytes gets an estimate and is never sent. */
void network_link_send_out_of_band(
	c_packet_link *link, s_bitstream const *stream, s_network_address_and_port const *address, long *size_out);

/* Sends game data, extra_size bytes of voice data or both. A null stream omits the game data.
   Each loopback end sends to the other end's receiving port. The optional size_out gets zero if the connection
   is unusable or either part exceeds its buffer. Otherwise it gets the estimated wire size in bytes even if
   the combined packet exceeds k_maximum_packet_bytes and is never sent. */
void __fastcall network_link_send_connection_packet(
	c_packet_link *link, long connection_index, s_bitstream const *stream, long extra_size,
	void const *extra, long *size_out);

/* After each packet the search starts again at endpoint zero. A full pass without a packet from a valid
   address ends the receive loop. */
void __fastcall network_link_receive(c_packet_link *link);

static inline bool link_address_is_loopback(s_network_address_and_port const *address)
{
	bool result = false;
	if (address->address_length == k_ipv4_address_length)
		result = address->ipv4_address == k_ipv4_loopback_address;
	return result;
}

#endif
