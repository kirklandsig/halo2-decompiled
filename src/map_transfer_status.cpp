// @flags /O2 /Ob1 /arch:SSE /Gr
// The loading screen tracks the current copy from disc to the map cache. One more map can wait in the queue.

#include "base_definitions.h"
#include "cache_copy_globals.h"

#define PIN(x, lo, hi) ((x) < (lo) ? (lo) : (x) > (hi) ? (hi) : (x))

// A queued or active copy counts as pending. The optional fraction runs from 0 to 1 and uses
// byte counts only in states 11 and 12. Cleanup reports 1 even after a failed or cancelled copy.
// @retail 0x2148b0
bool cache_copy_is_pending(real *progress)
{
	bool result = false;
	real fraction = 0.0f;

	if (g_cache_copy_globals.state)
	{
		if (g_cache_copy_globals.state < 11)
		{
			fraction = 0.0f;
		}
		else if (g_cache_copy_globals.state > 12)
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
	else if (g_cache_copy_globals.requests[1].map_name[0])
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

long map_location_get(char const *map_name);
bool map_names_equal(char const *map_name, char const *other_map_name);

// A cached map counts as complete. Only the map being copied can report partial progress.
// @retail 0x214940
real cache_copy_progress_for_map(char const *map_name)
{
	real result = 0.0f;
	long location = map_location_get(map_name);

	if (location == 3)
	{
		return 1.0f;
	}
	if (location == 2)
	{
		if (map_names_equal(g_cache_copy_globals.path, map_name))
		{
			cache_copy_is_pending(&result);
		}
		return result;
	}
	return 0.0f;
}
