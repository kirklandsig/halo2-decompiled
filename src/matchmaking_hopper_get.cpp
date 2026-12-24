// @flags /O2 /Ob1 /Gr
/* MATCHMAKING_HOPPER_GET.CPP: the lookup of a matchmaking hopper. It is in a file of its own for /Ob1: retail calls it from 19
   functions, and tools/build.py's inline limit of 71 would expand it where retail, with 64, calls it
   (docs/INLINE_LIMIT.md, section 2). */

#include "matchmaking_hopper.h"

// Gets the matchmaking hopper at an index, or NULL if it is not loaded or not valid.
// @retail 0x192e60
s_surface_description *matchmaking_hopper_get(long index)
{
	s_surface_description *result = NULL;

	if (matchmaking_hopper_valid(index))
	{
		result = &g_matchmaking_hoppers[index];
	}
	return result;
}
