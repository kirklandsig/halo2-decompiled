// @flags /O2 /arch:SSE /Gr
/* The transport checks whether addresses are set, compares endpoints and extracts
   IPv4 addresses for secure connections. */

#include "network_address_checks.h"
#include <string.h>

#ifndef MIN
#define MIN(first, second) ((first) > (second) ? (second) : (first))
#endif

/* The conversion writes a nonzero IPv4 address in network byte order before testing the low byte
   of the result. This byte is the first octet of the address and must be zero for success. */
// @retail 0x7aec0
bool transport_address_to_secure_xnet_ip(s_network_address_and_port const *address, dword *ipv4_address)
{
	bool result = false;

	if (transport_address_is_set(address) && address->address_length == k_ipv4_address_length)
	{
		*ipv4_address = (((address->ipv4_address & 0xff0000) | (address->ipv4_address >> 16)) >> 8) |
			(((address->ipv4_address << 16) | (address->ipv4_address & 0xff00)) << 8);
		// The separate byte copy matches the original's code.
		byte const &first_octet = (byte)*ipv4_address;
		if (!first_octet)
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
			for (long word_index = 0; word_index < k_ipv6_address_word_count; word_index++)
			{
				if (address->ipv6_address[word_index])
					return true;
			}
			break;
		}
	}
	return result;
}

// Only matching positive lengths qualify. The caller can ignore the ports when comparing hosts.
// @retail 0x7af80
bool transport_address_is_equal(s_network_address_and_port const *first, s_network_address_and_port const *second,
	bool compare_ports)
{
	short length = MIN(first->address_length, second->address_length);

	if (first->address_length > 0 && first->address_length == second->address_length &&
		memcmp(first, second, length) == 0 &&
		(!compare_ports || first->port == second->port))
		return true;
	return false;
}
