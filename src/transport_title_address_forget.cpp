#include "transport_and_player_cache.h"
// @flags /O2 /Gr /GL-
#include "base_definitions.h"




// Forgets the title's network address, so that it is read again.
// @retail 0x7a9a0
void __stdcall transport_title_address_forget(long unused)
{
	g_4cf791 = false;
	g_4cf792 = false;
}
