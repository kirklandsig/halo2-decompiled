// @flags /O2 /arch:SSE /Gr
/* The transport checks whether addresses are set, compares endpoints and extracts
   IPv4 addresses for secure connections. */

#include "base_definitions.h"
#include <string.h>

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

/* The conversion writes a nonzero IPv4 address in host byte order before testing its last octet.
   The result is true only for addresses ending in zero, so a failed test can still change the output. */
// @retail 0x7aec0
bool transport_address_to_secure_xnet_ip(s_network_address_and_port const *address, dword *ipv4_address)
{
	bool result = false;

	if (transport_address_is_set(address) && address->address_length == k_ipv4_address_length)
	{
		*ipv4_address = (((address->ipv4_address & 0xff0000) | (address->ipv4_address >> 16)) >> 8) | (((address->ipv4_address << 16) | (address->ipv4_address & 0xff00)) << 8);
		// The separate copy of the last octet matches the original code.
		byte const &last_octet = (byte)*ipv4_address;
		if (!last_octet)
			result = true;
	}
	return result;
}

// This check treats a length of NONE as IPv4. At least one address byte must be nonzero.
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

// Only matching positive lengths qualify. The caller can ignore the ports when comparing hosts.
// @retail 0x7af80
bool transport_address_is_equal(s_network_address_and_port const *a, s_network_address_and_port const *b, bool compare_ports)
{
	short length = MIN(a->address_length, b->address_length);

	if (a->address_length > 0 && a->address_length == b->address_length && memcmp(a, b, length) == 0 &&
		(!compare_ports || a->port == b->port))
		return true;
	return false;
}
