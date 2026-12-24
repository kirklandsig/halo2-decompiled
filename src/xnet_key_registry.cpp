#include "transport_and_player_cache.h"
// @flags /O2 /Ob1 /arch:SSE /Gr
/* XNET_KEY_REGISTRY.CPP: the registered XNet keys and the secure addresses
   they give (outside its regions: the network session and observer
   register and resolve their keys through them). The key registry g_transport_and_bandwidth_globals.key_registry
   is in network_session_codecs.cpp. */

#include "base_definitions.h"
#include "network_address_checks.h"
#include <xtl.h>

struct s_xnet_registry_entry
{
	bool valid;
	bool host;
	byte unknown2[2];
	long local;
	XNKID kid;
	XNKEY key;
};



#define BYTE_SWAP_LONG(v) ((((v) & 0xff0000) | ((v) >> 16)) >> 8 | ((((v) << 16) | ((v) & 0xff00)) << 8))

// @retail 0x7a920
bool transport_security_register_key(long index, long local, bool host, const XNKID *kid, const XNKEY *key)
{
	bool local_2 = false;
	const volatile long *local_3 = &local;
	const XNKID *const *local_0 = &kid;
	const XNKID *local_1 = *local_0;
	s_xnet_registry_entry *entry = &(*(s_xnet_registry_entry (*)[8])g_transport_and_bandwidth_globals.key_registry)[index];

	if (entry->valid && (*(s_xnet_registry_entry (*)[8])g_transport_and_bandwidth_globals.key_registry)[index].valid)
	{
		XNetUnregisterKey(&entry->kid);
		entry->valid = local_2;
	}
	if (*local_3 || XNetRegisterKey(local_1, key) == 0)
	{
		local_2 = true;
		entry->kid = *local_1;
		entry->key = *key;
		entry->host = host;
		entry->local = *local_3;
		entry->valid = local_2;
	}
	return local_2;
}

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
		kid.ab[0] = (kid.ab[0] & 0xf) | (online ? XNET_XNKID_ONLINE_PEER : XNET_XNKID_SYSTEM_LINK);
	}
	if (transport_security_register_key(index, local, true, &kid, &key))
		return true;
	return false;
}

// @retail 0x7adf0
bool transport_security_get_address(long key_index, long local, const XNADDR *xnaddr, word port, s_network_address_and_port *address)
{
	s_xnet_registry_entry *entry = &(*(s_xnet_registry_entry (*)[8])g_transport_and_bandwidth_globals.key_registry)[key_index];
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

// Turns a console's network address into a secure address with the given key, or with the first key that fits.
// @retail 0x7ab10
bool transport_security_find_address(long key_index, long local, word port, const XNADDR *xnaddr, s_network_address_and_port *address)
{
	if (key_index == NONE)
	{
		for (long i = 0; i < 8; i++)
		{
			if (transport_security_get_address(i, local, xnaddr, port, address))
				return true;
		}
		return false;
	}
	return transport_security_get_address(key_index, local, xnaddr, port, address);
}
