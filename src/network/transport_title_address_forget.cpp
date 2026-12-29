// @flags /O2 /Gr /GL-
// Invalidates the console's own network address on shutdown and reset by clearing both address flags.
// transport_title_address_update clears the old address bytes when it next attempts a lookup.
#include "transport_and_bandwidth.h"
#include "transport_title_address_forget.h"

// @retail 0x7a9a0
void __stdcall transport_title_address_forget(long unused)
{
	g_transport_and_bandwidth_globals.is_title_address_resolved = false;
	g_transport_and_bandwidth_globals.has_own_address = false;
}
