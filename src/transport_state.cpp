// @flags /O2 /Gr
/* The question whether the network can be used, which the online tasks and the menus ask before they go
   online. */

#include "base_definitions.h"
#include "globals.h"
#include "transport_state.h"

// Tells whether the transport layer is set up and its network libraries are running.
// @retail 0x8d7c0
bool transport_is_started(void)
{
	return g_transport_globals.initialized && g_transport_globals.started;
}
