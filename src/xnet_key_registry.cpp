// @flags /O2 /Ob1 /arch:SSE /Gr
/* The registry of the session keys, eight at most. A session registers its key here, and with a registered
   key a console's network address turns into a secure address that the game can send to. */

#include "transport_and_player_cache.h"
#include "base_definitions.h"
#include "network_address_checks.h"
#include <xtl.h>
#include "xnet_key_registry.h"

struct s_xnet_registry_entry
{
	bool valid;
	bool host;
	byte unknown2[2];
	long local;
	XNKID kid;
	XNKEY key;
};

enum
{
	k_xnet_registry_entry_count = 8
};

/* Keeps the low four bits of kid.ab[0] when setting the key type flags in the upper bits. */
#define k_xnkid_low_bits_mask 0xf
#define BYTE_SWAP_LONG(v) ((((v) & 0xff0000) | ((v) >> 16)) >> 8 | ((((v) << 16) | ((v) & 0xff00)) << 8))

// Puts a session's key into an entry of the registry, in place of the key it held. A session with local
// addresses needs no key, so its entry is only filled in. The repeated tests and the references match the
// original's code.
// @retail 0x7a920
bool transport_security_register_key(long index, long local, bool host, const XNKID *kid, const XNKEY *key)
{
	bool is_registered = false;
	const volatile long *local_reference = &local;
	const XNKID *const *kid_reference = &kid;
	const XNKID *key_id = *kid_reference;
	s_xnet_registry_entry *entry = &(*(s_xnet_registry_entry (*)[k_xnet_registry_entry_count])g_transport_and_bandwidth_globals.key_registry)[index];

	if (entry->valid && (*(s_xnet_registry_entry (*)[k_xnet_registry_entry_count])g_transport_and_bandwidth_globals.key_registry)[index].valid)
	{
		XNetUnregisterKey(&entry->kid);
		entry->valid = is_registered;
	}
	if (*local_reference || XNetRegisterKey(key_id, key) == 0)
	{
		is_registered = true;
		entry->kid = *key_id;
		entry->key = *key;
		entry->host = host;
		entry->local = *local_reference;
		entry->valid = is_registered;
	}
	return is_registered;
}

// Creates a host key and marks its identifier for online play or system link. Local sessions use zeros.
// Even if key creation fails, the function tries to register the key and returns the registration result.
// @retail 0x7a8a0
bool transport_security_create_key(long local, long index, bool online)
{
	XNKID kid;
	XNKEY key;

	if (local)
	{
		memset(&kid, 0, sizeof(kid));
		memset(&key, 0, sizeof(key));
	}
	else if (XNetCreateKey(&kid, &key) == 0)
	{
		kid.ab[0] = (kid.ab[0] & k_xnkid_low_bits_mask) | (online ? XNET_XNKID_ONLINE_PEER : XNET_XNKID_SYSTEM_LINK);
	}
	if (transport_security_register_key(index, local, true, &kid, &key))
	{
		return true;
	}
	return false;
}

// Turns a console's network address into a secure address with the key of one entry. Fails for local sessions
// and for an entry without a key.
// @retail 0x7adf0
bool transport_security_get_address(long key_index, long local, const XNADDR *xnaddr, word port, s_network_address_and_port *address)
{
	s_xnet_registry_entry *entry = &(*(s_xnet_registry_entry (*)[k_xnet_registry_entry_count])g_transport_and_bandwidth_globals.key_registry)[key_index];
	bool result = false;

	if (!local && entry->valid && !entry->local)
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

// Turns a console's network address into a secure address with the given key, or with the first key that
// fits.
// @retail 0x7ab10
bool transport_security_find_address(long key_index, long local, word port, const XNADDR *xnaddr, s_network_address_and_port *address)
{
	if (key_index == NONE)
	{
		for (long i = 0; i < k_xnet_registry_entry_count; i++)
		{
			if (transport_security_get_address(i, local, xnaddr, port, address))
			{
				return true;
			}
		}
		return false;
	}
	return transport_security_get_address(key_index, local, xnaddr, port, address);
}
