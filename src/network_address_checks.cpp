// @flags /O2 /arch:SSE /Gr
/* The transport checks whether addresses are set, compares endpoints and extracts
   IPv4 addresses for secure connections. */

#include "network_address_checks.h"
#include "value_limits.h"
#include <string.h>

/* Gives the IPv4 address in network byte order and returns true if its first octet is zero, the form of the
   addresses that the console's library hands out for secure connections. A null or zero address or a length
   other than four returns false and writes nothing. Any other address is written before the test, so it
   stands in the output even if the function returns false.
   To reverse the four bytes, the masks 0xff0000 and 0xff00 select the two middle bytes.
   Each moves one place. The outer bytes move three places. */
// @retail 0x7aec0
bool transport_address_to_secure_xnet_ip(s_network_address_and_port const *address, dword *ipv4_address)
{
	bool result = false;

	if (transport_address_is_set(address) && address->address_length == k_ipv4_address_length)
	{
		*ipv4_address = (((address->ipv4_address & 0xff0000) | (address->ipv4_address >> 16)) >> 8) |
			(((address->ipv4_address << 16) | (address->ipv4_address & 0xff00)) << 8);
		// In network byte order the low byte is the first octet. The separate byte copy matches the original's code.
		byte const &first_octet = (byte)*ipv4_address;
		if (!first_octet)
			result = true;
	}
	return result;
}

// Tells whether an address has been filled in. At least one of its bytes must be nonzero.
// This check treats a length of NONE as IPv4.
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

// Tells whether two addresses are the same. Only matching positive lengths qualify.
// The caller can ignore the ports when comparing hosts.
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
