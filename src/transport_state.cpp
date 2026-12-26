// @flags /O2 /Gr
// Menus and online tasks check this before going online.

#include "globals.h"
#include "transport_state.h"

// @retail 0x8d7c0
bool transport_is_started(void)
{
	return g_transport_globals.initialized && g_transport_globals.started;
}
