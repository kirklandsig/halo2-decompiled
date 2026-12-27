// @flags /O2 /Ob1 /Gr
/* Matchmaking looks up a hopper (a matchmaking playlist) by its slot in the loaded list. The lookup returns NULL
   if the list is unavailable, the slot is outside the list or the hopper fails validation. */

#include "matchmaking_hopper.h"

// @retail 0x192e60
s_matchmaking_hopper *matchmaking_hopper_get(long index)
{
	s_matchmaking_hopper *result = NULL;

	if (matchmaking_hopper_valid(index))
	{
		result = &g_matchmaking_hoppers[index];
	}
	return result;
}
