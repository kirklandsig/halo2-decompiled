/* The network transport keeps keys for the party, the party being joined, the match, and the listings of the
   party and the match. */

#ifndef XNET_KEY_REGISTRY_H
#define XNET_KEY_REGISTRY_H

#include "transport_and_bandwidth.h"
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
	bool host; /* Set for a host slot, even when local addresses use a zero key. */
	byte unknown2[2];
	long local; /* Nonzero for local addresses, which skip registration with XNet. */
	XNKID kid; /* Session or listing ID used to look up the key. */
	XNKEY key;
};

/* The transport keeps the slots as bytes. The index must be in [0, k_session_key_count). */
#define SESSION_KEY_ENTRY(index) \
	(&(*(s_xnet_registry_entry (*)[k_session_key_count])g_transport_and_bandwidth_globals.key_registry)[index])

/* Replaces the key at index with a host key and returns true if the slot is valid afterward.
   Local sessions store a zero ID and key and return true. Otherwise online selects Xbox Live when
   true and System Link when false. Even if key creation fails, the function tries registration.
   If registration fails, it leaves the slot invalid and returns false. */
bool __fastcall transport_security_create_key(long uses_local_addresses, long index, bool online);

#endif
