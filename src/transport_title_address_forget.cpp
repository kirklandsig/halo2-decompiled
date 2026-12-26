// @flags /O2 /Gr /GL-
// Shutdown and reset invalidate the console's own address. transport_title_address_update clears
// the old address bytes when it next attempts a lookup.
#include "transport_and_player_cache.h"
#include "transport_title_address_forget.h"

// @retail 0x7a9a0
void __stdcall transport_title_address_forget(long unused)
{
	g_transport_and_bandwidth_globals.is_title_address_resolved = false;
	g_transport_and_bandwidth_globals.has_own_address = false;
}
