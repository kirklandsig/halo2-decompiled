/* The transport uses one address format for IPv4 and IPv6 endpoints.
   Callers can compare the addresses alone or include the ports. */

#ifndef NETWORK_ADDRESS_CHECKS_H
#define NETWORK_ADDRESS_CHECKS_H

#include "base_definitions.h"

enum
{
	k_ipv4_address_length = 4,
	k_ipv6_address_length = 16,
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

/* The length at offset 0x12 counts only the address bytes, four for IPv4 or sixteen for IPv6.
   The checks in network_address_checks.cpp use a separate copy of this layout. */
struct s_network_address_and_port
{
	union
	{
		dword ipv4_address;
		word ipv6_address[8];
	};
	word port;
	short address_length;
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

bool transport_address_to_secure_xnet_ip(s_network_address_and_port const *address, dword *ipv4_address);
bool transport_address_is_set(s_network_address_and_port const *address);
bool transport_address_is_equal(s_network_address_and_port const *a, s_network_address_and_port const *b, bool compare_ports);

#endif
