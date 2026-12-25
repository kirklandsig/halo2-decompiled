// @flags /O2 /Gr /GL-
// The transport layer's shutdown and reset function for the console's own network address.
#include "transport_and_player_cache.h"
#include "base_definitions.h"
#include "transport_title_address_forget.h"

// Marks the console's own address as unknown, so that transport_title_address_update looks it up again.
// @retail 0x7a9a0
void __stdcall transport_title_address_forget(long unused)
{
	g_transport_and_bandwidth_globals.is_title_address_resolved = false;
	g_transport_and_bandwidth_globals.has_own_address = false;
}
