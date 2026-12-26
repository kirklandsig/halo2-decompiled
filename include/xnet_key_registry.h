/* The registry of the session keys, eight at most. */

#ifndef XNET_KEY_REGISTRY_H
#define XNET_KEY_REGISTRY_H

#include "transport_and_player_cache.h"
#include <xtl.h>

enum { k_session_key_count = 8 };

/* The places in the registry that the game uses: one for each session, and one for each listing with the online
   service. */
enum e_session_key_index
{
	_session_key_party,
	_session_key_joining,
	_session_key_match,
	_session_key_party_listing,
	_session_key_match_listing
};

struct s_xnet_registry_entry
{
	bool valid;
	bool host;
	byte unknown2[2];
	long local;
	XNKID kid;
	XNKEY key;
};

/* The transport keeps the registry as plain bytes. */
#define SESSION_KEY_ENTRY(index) \
	(&(*(s_xnet_registry_entry (*)[k_session_key_count])g_transport_and_bandwidth_globals.key_registry)[index])

/* Creates a host key and marks its identifier for online play or system link. Local sessions use zeros.
   Even if key creation fails, the function tries to register the key and returns the registration
   result. */
bool __fastcall transport_security_create_key(long local, long index, bool online);

#endif
