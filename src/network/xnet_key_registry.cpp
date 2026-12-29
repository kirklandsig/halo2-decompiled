// @flags /O2 /Ob1 /arch:SSE /Gr
// Keeps the keys of the sessions and their listings in a small registry. With a registered key, the game can
// translate a console's network address into a secure address for that session. Sessions using local addresses
// work with plain IPv4 addresses instead. They fill an entry too, but register no key with XNet.

#include "network_address_checks.h"
#include "xnet_key_registry.h"

// The upper four bits of the first byte select the key type.
#define k_xnkid_low_bits_mask 0xf

// XNet supplies the IPv4 address in network byte order. The transport stores it in host byte order.
#define BYTE_SWAP_LONG(v) ((((v) & 0xff0000) | ((v) >> 16)) >> 8 | ((((v) << 16) | ((v) & 0xff00)) << 8))

// Replaces a session's key and returns true if the registry entry is valid afterward.
// Unregisters the old key first. Failed registration leaves the entry invalid.
// Sessions using local addresses fill a valid entry without calling XNetRegisterKey.
// The repeated tests and the references match the original's code.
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

// Creates a host key and returns true if registration leaves a valid entry.
// Marks the identifier for online play or System Link. Local sessions use zeros.
// Even if key creation fails, the function tries to register the key.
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

// Returns true if the key in this registry entry converts the console's network address to a nonzero
// secure IPv4 address. The entry must be valid and both the entry and the session must use secure addresses.
// A converted IPv4 address of zero is stored with the supplied port but counts as a failure.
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

// Returns true if a key converts the console's network address to a nonzero secure IPv4 address.
// Uses the specified key. A key index of NONE tries the registry in order until a conversion succeeds.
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
