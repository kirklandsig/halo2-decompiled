/* The packet link opens the game, message and loopback endpoints, routes packets to connections and counts
   traffic. The network observer uses the sample functions to track packet loss and congestion. */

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

/* Opens the sockets of the link and returns whether it is open. All four endpoints must open together. Only the
   message gateway on port 1001 can broadcast. */
bool __fastcall network_link_open(c_packet_link *link);

/* Initializes the link and always returns true to indicate that initialization is complete.
   Starts a two-second traffic window in each direction and tries to open the endpoints.
   Only m_open records whether they opened. */
bool __fastcall network_link_initialize(c_packet_link *link);

/* Returns the first matching connection index or NONE. The address comparison ignores the port.
   Use endpoint 0 for an ordinary connection. Loopback endpoints 1 and 2 each select the connection
   that sends through the other endpoint. */
long __fastcall network_link_find_connection(
	c_packet_link *link, long endpoint_index, s_network_address_and_port const *address);

/* Installs a route and returns true if it adds the route or finds it already assigned to this connection.
   Another connection at the same address and loopback end is disposed of and replaced only if the
   local_sequence numbers in the two connections differ. The local_sequence argument is just stored
   in the new route. Equal numbers or a lack of space for a new route return false. */
bool __fastcall network_link_add_route(
	c_packet_link *link, long connection_index, long local_sequence, s_network_address_and_port const *address);

/* Discards all routes and closes the connections the loop visits.
   Closing a connection moves the last route into its slot unless the removed route is already last.
   The loop skips that replacement, so some connections can stay open. */
void __fastcall network_link_close_connections(c_packet_link *link);

/* Updates connections in route order and closes each one it visits if its route reports an unreachable host
   and the connection is still open. Closing a connection can move the last route into its slot.
   The loop skips the replacement's update and can clear its host_unreachable flag without closing it. */
void __fastcall network_link_update_connections(c_packet_link *link);

/* Sends the gateway's packet without a connection. The packet can contain several messages.
   If supplied, size_out receives the estimated bytes on the wire including transport overhead,
   even on send failure. A payload too large for the payload buffer gives zero.
   One that fits the buffer but exceeds k_maximum_packet_bytes gets an estimate and is never sent. */
void network_link_send_out_of_band(
	c_packet_link *link, s_bitstream const *stream, s_network_address_and_port const *address, long *size_out);

/* Sends game data, voice_size bytes of voice data or both. A null stream omits the game data.
   Free and initialized slots cannot send. A connection can send during the handshake.
   A closed connection can still send to another machine. A connection within this machine must be open
   and have a loopback end flag. Each loopback end sends to
   the other end's receiving port. The optional size_out gets zero if the connection cannot send or either part
   exceeds its buffer. Otherwise it gets the estimated wire size in bytes even if the combined packet exceeds
   k_maximum_packet_bytes and is never sent. */
void __fastcall network_link_send_connection_packet(
	c_packet_link *link, long connection_index, s_bitstream const *stream, long voice_size,
	void const *voice, long *size_out);

/* Receives nonempty packets and passes on those that have a valid address and format.
   A nonempty packet from a valid address restarts the search at endpoint zero, even if its format is invalid.
   A full pass without such a packet ends the receive loop. */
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
