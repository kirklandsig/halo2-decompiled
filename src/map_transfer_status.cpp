// @flags /O2 /Ob1 /arch:SSE /Gr
// Tells whether the game is copying a map from the disc to the map cache on the hard disk, and how far the copy
// has come. The loading screen shows the fraction. One more map can wait in the queue.

#include "base_definitions.h"
#include "cache_copy_globals.h"
#include "map_transfer_status.h"
#include "cache_copy_requests.h"
#include "value_limits.h"

// Returns true if a map copy is queued or active. If progress is supplied, writes a fraction from 0 to 1.
// Only the data copy uses byte counts. Cleanup reports 1 even after a failed or canceled copy.
// @retail 0x2148b0
bool cache_copy_is_pending(real *progress)
{
	bool result = false;
	real fraction = 0.0f;

	if (g_cache_copy_globals.state)
	{
		if (g_cache_copy_globals.state < _cache_copy_state_copy_piece)
		{
			fraction = 0.0f;
		}
		else if (g_cache_copy_globals.state > _cache_copy_state_piece_copied)
		{
			fraction = 1.0f;
		}
		else if (g_cache_copy_globals.progress.total > 0)
		{
			// Adding zero keeps the reads of completed and total in the original order.
			fraction = ((real)g_cache_copy_globals.progress.completed + 0.0f) / (real)g_cache_copy_globals.progress.total;
		}
		result = true;
	}
	else if (g_cache_copy_globals.requests[_cache_copy_request_waiting].map_name[0])
	{
		fraction = 0.0f;
		result = true;
	}
	fraction = PIN(fraction, 0.0f, 1.0f);
	if (progress)
	{
		*progress = fraction;
	}
	return result;
}

// Returns the fraction of the named map copied to the cache.
// A cached map gives 1. Only the map being copied can give partial progress. All other maps give 0.
// @retail 0x214940
real cache_copy_progress_for_map(char const *map_name)
{
	real result = 0.0f;
	long location = map_location_get(map_name);

	if (location == _map_location_cached)
	{
		return 1.0f;
	}
	if (location == _map_location_copying)
	{
		if (map_names_equal(g_cache_copy_globals.path, map_name))
		{
			cache_copy_is_pending(&result);
		}
		return result;
	}
	return 0.0f;
}
