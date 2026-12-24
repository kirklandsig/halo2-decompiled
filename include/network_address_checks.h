/* The transport uses one address format for IPv4 and IPv6 endpoints.
   Callers can compare the addresses alone or include the ports. */

#ifndef NETWORK_ADDRESS_CHECKS_H
#define NETWORK_ADDRESS_CHECKS_H

#include "base_definitions.h"

enum
{
	k_ipv4_address_length = 4,
	k_ipv6_address_length = 16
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

bool transport_address_to_secure_xnet_ip(s_network_address_and_port const *address, dword *ipv4_address);
bool transport_address_is_set(s_network_address_and_port const *address);
bool transport_address_is_equal(s_network_address_and_port const *a, s_network_address_and_port const *b, bool compare_ports);

#endif
