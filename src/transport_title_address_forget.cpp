// @flags /O2 /Gr /GL-
// Shutdown and reset leave the address bytes in place. The next update queries them again.
#include "transport_and_player_cache.h"
#include "transport_title_address_forget.h"

// @retail 0x7a9a0
void __stdcall transport_title_address_forget(long unused)
{
	g_transport_and_bandwidth_globals.is_title_address_resolved = false;
	g_transport_and_bandwidth_globals.has_own_address = false;
}
