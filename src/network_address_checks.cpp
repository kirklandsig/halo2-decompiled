// @flags /O2 /arch:SSE /Gr
/* NETWORK_ADDRESS_CHECKS.CPP: network addresses */

#include "base_definitions.h"
#include <string.h>

/* Bungie's macro, as in Halo CE's cseries.h */
#ifndef MIN
#define MIN(a,b) ((a)>(b)?(b):(a))
#endif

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

bool transport_address_is_set(s_network_address_and_port const *address);

/* an IPv4 address in host byte order whose last octet is zero; the octet is read back from the output through a
   const reference, a copy of its own (retail copies it to a register of its own before the test, 0x7af25) */
// @retail 0x7aec0
bool transport_address_to_secure_xnet_ip(s_network_address_and_port const *address, dword *ipv4_address)
{
	bool result = false;

	if (transport_address_is_set(address) && address->address_length == k_ipv4_address_length)
	{
		*ipv4_address = (((address->ipv4_address & 0xff0000) | (address->ipv4_address >> 16)) >> 8) | (((address->ipv4_address << 16) | (address->ipv4_address & 0xff00)) << 8);
		byte const &last_octet = (byte)*ipv4_address;
		if (!last_octet)
			result = true;
	}
	return result;
}

// Tells whether an address has a known length and is not all zero.
// @retail 0x7af40
bool transport_address_is_set(s_network_address_and_port const *address)
{
	bool result = false;

	if (address)
	{
		switch (address->address_length)
		{
		case NONE:
		case k_ipv4_address_length:
			result = address->ipv4_address != 0;
			break;
		case k_ipv6_address_length:
			for (long i = 0; i < 8; i++)
			{
				if (address->ipv6_address[i])
					return true;
			}
			break;
		}
	}
	return result;
}

// Tells whether two addresses are the same and, if asked, also their ports.
// @retail 0x7af80
bool transport_address_is_equal(s_network_address_and_port const *a, s_network_address_and_port const *b, bool compare_ports)
{
	short length = MIN(a->address_length, b->address_length);

	if (a->address_length > 0 && a->address_length == b->address_length && memcmp(a, b, length) == 0 &&
		(!compare_ports || a->port == b->port))
		return true;
	return false;
}
