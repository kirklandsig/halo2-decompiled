// @flags /O2 /Ob1 /Gr
/* Random bytes for identifiers of games and sessions. */

#include "transport_and_player_cache.h"
#include "base_definitions.h"
#include <xtl.h>
#include <stdlib.h>
#include <time.h>

/* Fills a buffer with count random bytes. They come from the network library once the transport layer is
   set up, before that from a simple generator seeded with the time. */
// @retail 0x7ad80
void transport_get_random_bytes(long count, byte *buffer)
{
	if (g_transport_and_bandwidth_globals.is_address_cache_ready)
	{
		XNetRandom(buffer, count);
		return;
	}

	dword now = (dword)time(0);
	dword seed = rand() ^ GetTickCount() ^ now;
	for (long i = 0; i < count; i++)
	{
		seed = seed * 0x19660d + 0x3c6ef35f;
		/* the top byte of the seed */
		buffer[i] = (byte)(((seed >> 16) * 256) >> 16);
	}
}
