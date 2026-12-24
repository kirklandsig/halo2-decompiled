// @flags /O2 /Gr
/* TRANSPORT_STATE.CPP: the online availability query that the online tasks
   and the session code test (lane D, outside its region: it blocked them) */

#include "base_definitions.h"
#include "globals.h"

// Tells whether the network transport is initialized and started.
// @retail 0x8d7c0
bool transport_is_started(void)
{
	return g_transport_globals.initialized && g_transport_globals.started;
}
