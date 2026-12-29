// @flags /O2 /Gr
// Tells menus and online tasks whether the transport layer is initialized and its network libraries are running.

#include "globals.h"
#include "transport_state.h"

// @retail 0x8d7c0
bool transport_is_started(void)
{
	return g_transport_globals.initialized && g_transport_globals.started;
}
