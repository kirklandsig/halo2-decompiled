// @flags /O2 /Gr
/* Makes a local identifier for a player without an online ID. A player slot takes one at sign-in, and so does a
   session user added without an ID. Its 64-bit value combines the machine's six-byte Ethernet address with the
   slot index. */

#include "base_definitions.h"
#include "transport_and_bandwidth.h"
#include "network_session_records.h"
#include <string.h>

/* The callers lay this record over an XUID, the online service's user ID, and it fills both fields. */
#pragma pack(push, 4)
struct s_local_user_identifier
{
	__int64 user_id;  /* qwUserID */
	dword signature;  /* dwUserFlags. k_local_user_signature marks an ID made here. */
};
#pragma pack(pop)
CHECK_SIZE(s_local_user_identifier, 0xc);

// Builds a local user identifier from the machine's Ethernet address and the slot index.
// From high bits to low, the ID holds address bytes 5 through 0 and the 16-bit slot index.
// Sets the signature that tells the session this is a local ID.
// @retail 0x14b410
inline void local_user_identifier_build(s_local_user_identifier *identifier, long slot_index)
{
	memset(identifier, 0, sizeof(s_local_user_identifier));
	identifier->user_id = (((((((__int64)g_transport_and_bandwidth_globals.hardware_address[5] << 8 |
		(__int64)g_transport_and_bandwidth_globals.hardware_address[4]) << 8 |
		(__int64)g_transport_and_bandwidth_globals.hardware_address[3]) << 8 |
		(__int64)g_transport_and_bandwidth_globals.hardware_address[2]) << 8 |
		(__int64)g_transport_and_bandwidth_globals.hardware_address[1]) << 8 |
		(__int64)g_transport_and_bandwidth_globals.hardware_address[0]) << 16) |
		(__int64)slot_index;
	identifier->signature = k_local_user_signature;
}
