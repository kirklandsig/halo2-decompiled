/* The transport stores and compares IPv4 and IPv6 endpoints in one address format.
   Callers can compare the addresses alone or include the ports.
   For secure connections, the transport extracts an IPv4 address in network byte order
   and distinguishes the connection states listed below. */

#ifndef NETWORK_ADDRESS_CHECKS_H
#define NETWORK_ADDRESS_CHECKS_H

#include "base_definitions.h"

enum
{
	k_ipv4_address_length = 4,
	k_ipv6_address_length = 16,
	k_ipv6_address_word_count = k_ipv6_address_length / sizeof(word),
	k_ipv4_loopback_address = 0x7f000001
};

/* The ports that every machine of the game listens on. Connections use the first. Messages without a
   connection use the second, on which a machine can also broadcast. The last two are for the two ends of a
   connection within one machine. */
enum
{
	k_connection_port = 1000,
	k_message_gateway_port = 1001,
	k_loopback_first_port = 1005,
	k_loopback_second_port = 1006
};

/* How far the console's secure connection to an address is. The first four are the library's own. */
enum e_transport_connect_status
{
	_transport_connect_status_idle,
	_transport_connect_status_pending,
	_transport_connect_status_connected,
	_transport_connect_status_lost,
	_transport_connect_status_invalid       /* the address cannot be converted, or no known status */
};

/* A transport endpoint as the packet link keeps it. Address and port are in host byte order. */
struct s_network_address_and_port
{
	union
	{
		dword ipv4_address;
		word ipv6_address[k_ipv6_address_word_count];
	};
	word port;
	short address_length;  /* bytes of address only, 4 for IPv4 or 16 for IPv6 */
};

/* Write the IPv4 address in network byte order and return true if its first octet is zero.
   A null address, a zero address or a length other than k_ipv4_address_length returns false
   without writing. Other addresses reach the output even when the first octet is nonzero. */
bool transport_address_to_secure_xnet_ip(s_network_address_and_port const *address, dword *ipv4_address);

/* Return true if an IPv4 or IPv6 address has at least one nonzero address byte.
   Only this test accepts a length of NONE as IPv4. A null pointer or any other length returns false. */
bool transport_address_is_set(s_network_address_and_port const *address);

/* Return true if the addresses have equal positive lengths and matching bytes,
   and the ports match when compare_ports is set. */
bool transport_address_is_equal(s_network_address_and_port const *first, s_network_address_and_port const *second,
	bool compare_ports);

#endif
