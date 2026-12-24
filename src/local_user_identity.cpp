// @flags /O2 /Gr
/* LOCAL_USER_IDENTITY.CPP: a 64-bit identifier made of this machine's six byte
   address (g_transport_hardware_address) and an index */

#include "base_definitions.h"
#include "globals.h"
#include <string.h>

#pragma pack(push, 4)
struct s_local_user_identifier
{
	__int64 value;
	dword signature;
};
#pragma pack(pop)

// @retail 0x14b410
inline void machine_identifier_build(s_local_user_identifier *identifier, long index)
{
	memset(identifier, 0, sizeof(s_local_user_identifier));
	identifier->value = (((((((__int64)g_transport_and_bandwidth_globals.hardware_address[5] << 8 | (__int64)g_transport_and_bandwidth_globals.hardware_address[4]) << 8 | (__int64)g_transport_and_bandwidth_globals.hardware_address[3]) << 8 |
		(__int64)g_transport_and_bandwidth_globals.hardware_address[2]) << 8 | (__int64)g_transport_and_bandwidth_globals.hardware_address[1]) << 8 | (__int64)g_transport_and_bandwidth_globals.hardware_address[0]) << 16) | (__int64)index;
	identifier->signature = 0xbad00000;
}
