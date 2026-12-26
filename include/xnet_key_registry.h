/* The network transport keeps keys for the party, the game being joined, the match and their listings. */

#ifndef XNET_KEY_REGISTRY_H
#define XNET_KEY_REGISTRY_H

#include "transport_and_player_cache.h"
#include <xtl.h>

enum { k_session_key_count = 8 };

/* Each session and each listing uses its own slot. */
enum e_session_key_index
{
	_session_key_party,
	_session_key_joining,
	_session_key_match,
	_session_key_party_listing,
	_session_key_match_listing
};

/* One slot in the transport registry. Only valid entries can supply a session key. */
struct s_xnet_registry_entry
{
	bool valid;
	bool host; /* Set when this machine creates the host key. */
	byte unknown2[2];
	long local; /* Nonzero for local addresses, which skip registration with XNet. */
	XNKID kid;
	XNKEY key;
};

/* The transport keeps the slots as bytes. The index must be in [0, k_session_key_count). */
#define SESSION_KEY_ENTRY(index) \
	(&(*(s_xnet_registry_entry (*)[k_session_key_count])g_transport_and_bandwidth_globals.key_registry)[index])

/* Replaces the host key in this slot. Local sessions store zeros. Otherwise online selects Xbox Live
   when true and System Link when false. Returns the registration result even if key creation failed. */
bool __fastcall transport_security_create_key(long uses_local_addresses, long index, bool online);

#endif
