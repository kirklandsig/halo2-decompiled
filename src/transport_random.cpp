// @flags /O2 /Ob1 /Gr
/* Random bytes for identifiers of games and sessions. */

#include "transport_and_player_cache.h"
#include "globals.h"
#include <xtl.h>
#include <stdlib.h>
#include <time.h>
#include "transport_random.h"

/* Fills a buffer with count random bytes. The network library supplies them once the address cache is ready.
   Until then the generator mixes a random value with the tick count and the current time for its seed. */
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
		seed = seed * k_random_multiplier + k_random_increment;
		/* The two shifts and multiplication select the high byte of the updated seed. */
		buffer[i] = (byte)(((seed >> k_random_result_shift) * 256) >> k_random_result_shift);
	}
}
