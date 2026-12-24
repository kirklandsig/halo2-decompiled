#include "base_definitions.h"
#include "cache_copy_globals.h"
// @flags /O2 /Ob1 /arch:SSE /Gr





#define PIN(x, lo, hi) ((x) < (lo) ? (lo) : (x) > (hi) ? (hi) : (x))

// Reports whether a map copy is queued or active and optionally returns its progress from zero to one.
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
			// + 0.0f: kept only with the match (it loads the count before the total is reread, as retail)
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
