/* Checks that a request to join a session comes from the machine that it names. Only the PC version makes this
   check. The console takes the name on trust, so a stranger could ask in the name of a member. */

#ifndef JOIN_REQUEST_SENDER_H
#define JOIN_REQUEST_SENDER_H

#if GAME_BUILD

#include "network_session_records.h"
#include <string.h>

/* Returns true if the address resolves to a machine's XNADDR. Local sessions use only the IPv4 address.
   Otherwise XNet supplies the XNADDR and session ID. The key index, session ID and key outputs may be NULL.
   A missing key leaves the index at NONE and the key zero even if the address resolves. */
bool __fastcall transport_security_resolve_address(const s_network_address_and_port *address, long uses_local_addresses,
	long *index_out, XNKID *kid_out, XNKEY *key_out, XNADDR *xnaddr_out);

/* Returns true if the sender's address resolves to the machine identity in the request.
   Returns false if the address cannot be resolved. The check concerns the machine that
   asks to join, even when it lists several players or reserves places for its party. */
inline bool join_request_names_its_sender(s_session_join_request const *request, s_network_address_and_port const *address,
	long uses_local_addresses)
{
	XNADDR sender;
	return transport_security_resolve_address(address, uses_local_addresses, NULL, NULL, NULL, &sender) &&
		memcmp(&sender, &request->member_identity, sizeof(sender)) == 0;
}

#endif

#endif
