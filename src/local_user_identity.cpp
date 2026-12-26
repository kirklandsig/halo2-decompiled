// @flags /O2 /Gr
/* Player slots and session users can use a local identifier when no online ID is available.
   Its 64-bit value combines the machine's six-byte Ethernet address with the slot index. */

#include "base_definitions.h"
#include "globals.h"
#include "network_session_records.h"
#include <string.h>

#pragma pack(push, 4)
struct s_local_user_identifier
{
	__int64 value;
	dword signature;
};
#pragma pack(pop)

// The low 16 bits hold the index. The session checks the signature to recognize a local ID.
// @retail 0x14b410
inline void machine_identifier_build(s_local_user_identifier *identifier, long index)
{
	memset(identifier, 0, sizeof(s_local_user_identifier));
	identifier->value = (((((((__int64)g_transport_and_bandwidth_globals.hardware_address[5] << 8 | (__int64)g_transport_and_bandwidth_globals.hardware_address[4]) << 8 | (__int64)g_transport_and_bandwidth_globals.hardware_address[3]) << 8 |
		(__int64)g_transport_and_bandwidth_globals.hardware_address[2]) << 8 | (__int64)g_transport_and_bandwidth_globals.hardware_address[1]) << 8 | (__int64)g_transport_and_bandwidth_globals.hardware_address[0]) << 16) | (__int64)index;
	identifier->signature = k_local_user_signature;
}
