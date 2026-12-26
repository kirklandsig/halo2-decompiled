// @flags /O2 /Ob1 /arch:SSE /Gr
/* The registry of the session keys, eight at most. A session registers its key here, and with a registered
   key a console's network address turns into a secure address that the game can send to. */

#include "transport_and_player_cache.h"
#include "base_definitions.h"
#include "network_address_checks.h"
#include <xtl.h>
#include "xnet_key_registry.h"

/* Keeps the low four bits of kid.ab[0] when setting the key type flags in the upper bits. */
#define k_xnkid_low_bits_mask 0xf
#define BYTE_SWAP_LONG(v) ((((v) & 0xff0000) | ((v) >> 16)) >> 8 | ((((v) << 16) | ((v) & 0xff00)) << 8))

// Unregister the old key first. If registration fails, the entry stays invalid. Sessions using local addresses fill a
// valid entry without calling XNetRegisterKey. The repeated tests and the references match the original's code.
// @retail 0x7a920
bool transport_security_register_key(long index, long uses_local_addresses, bool host, const XNKID *kid, const XNKEY *key)
{
	bool entry_valid = false;
	const volatile long *local_reference = &uses_local_addresses;
	const XNKID *const *kid_reference = &kid;
	const XNKID *key_id = *kid_reference;
	s_xnet_registry_entry *entry = SESSION_KEY_ENTRY(index);

	if (entry->valid && SESSION_KEY_ENTRY(index)->valid)
	{
		XNetUnregisterKey(&entry->kid);
		entry->valid = entry_valid;
	}
	if (*local_reference || XNetRegisterKey(key_id, key) == 0)
	{
		entry_valid = true;
		entry->kid = *key_id;
		entry->key = *key;
		entry->host = host;
		entry->local = *local_reference;
		entry->valid = entry_valid;
	}
	return entry_valid;
}

// Creates a host key and marks its identifier for online play or system link. Local sessions use zeros.
// Even if key creation fails, the function tries to register the key and returns the registration result.
// @retail 0x7a8a0
bool transport_security_create_key(long uses_local_addresses, long index, bool online)
{
	XNKID kid;
	XNKEY key;

	if (uses_local_addresses)
	{
		memset(&kid, 0, sizeof(kid));
		memset(&key, 0, sizeof(key));
	}
	else if (XNetCreateKey(&kid, &key) == 0)
	{
		kid.ab[0] = (kid.ab[0] & k_xnkid_low_bits_mask) | (online ? XNET_XNKID_ONLINE_PEER : XNET_XNKID_SYSTEM_LINK);
	}
	if (transport_security_register_key(index, uses_local_addresses, true, &kid, &key))
	{
		return true;
	}
	return false;
}

// Only a valid entry and a session that both use secure addresses qualify.
// The converted IPv4 address must be nonzero. The caller supplies the port.
// @retail 0x7adf0
bool transport_security_get_address(long key_index, long uses_local_addresses, const XNADDR *xnaddr, word port,
	s_network_address_and_port *address)
{
	s_xnet_registry_entry *entry = SESSION_KEY_ENTRY(key_index);
	bool result = false;

	if (!uses_local_addresses && entry->valid && !entry->local)
	{
		IN_ADDR in_addr;
		result = XNetXnAddrToInAddr(xnaddr, &entry->kid, &in_addr) == 0;
		if (result)
		{
			address->ipv4_address = BYTE_SWAP_LONG(in_addr.s_addr);
			address->port = port;
			address->address_length = k_ipv4_address_length;
			result = transport_address_is_set(address);
		}
	}
	return result;
}

// A key index of NONE tries the registry in order until an address conversion succeeds.
// Any other index selects just that entry.
// @retail 0x7ab10
bool transport_security_find_address(long key_index, long uses_local_addresses, word port, const XNADDR *xnaddr,
	s_network_address_and_port *address)
{
	if (key_index == NONE)
	{
		for (long i = 0; i < k_session_key_count; i++)
		{
			if (transport_security_get_address(i, uses_local_addresses, xnaddr, port, address))
			{
				return true;
			}
		}
		return false;
	}
	return transport_security_get_address(key_index, uses_local_addresses, xnaddr, port, address);
}
