/* Whether a request to join a session comes from the machine that it names. The console takes the name on trust, so a
   stranger could ask in the name of a member. */

#ifndef JOIN_REQUEST_SENDER_H
#define JOIN_REQUEST_SENDER_H

#if GAME_BUILD

#include "network_session_records.h"
#include <string.h>

bool __fastcall transport_security_resolve_address(const s_network_address_and_port *address, long local, long *index_out,
	XNKID *kid_out, XNKEY *key_out, XNADDR *xnaddr_out);

/* Tells whether the address belongs to the machine in the request. A machine asks for itself alone. */
inline bool join_request_names_its_sender(s_session_join_request const *request, s_network_address_and_port const *address,
	long uses_local_addresses)
{
	XNADDR sender;
	return transport_security_resolve_address(address, uses_local_addresses, NULL, NULL, NULL, &sender) &&
		memcmp(&sender, &request->member_identity, sizeof(sender)) == 0;
}

#endif

#endif
