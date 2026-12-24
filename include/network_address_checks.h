/* NETWORK_ADDRESS_CHECKS.H: the network address (src/network_address_checks.cpp holds
   transport_address_to_secure_xnet_ip, transport_address_is_set and transport_address_is_equal;
   src/network_address_checks.cpp keeps its own copy of the structure, which it predates). An IPv4 address is a
   dword, an IPv6 one eight words; the length (4 or 16) sits at +0x12. */

#ifndef NETWORK_ADDRESS_CHECKS_H
#define NETWORK_ADDRESS_CHECKS_H

#include "base_definitions.h"

enum
{
	k_ipv4_address_length = 4,
	k_ipv6_address_length = 16
};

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
