// @flags /O1 /Ob2 /arch:SSE /Gr
/* The step from one of the four local player slots to the next. */

#include "base_definitions.h"

// Returns the next local player slot, the first for NONE, or NONE at or beyond the last slot.
// @retail 0x190262
long player_slot_iterate_next(long index)
{
	long next;

	switch (index)
	{
	case NONE:
		next = 0;
		break;
	case 0:
		next = 1;
		break;
	case 1:
		next = 2;
		break;
	case 2:
		next = 3;
		break;
	default:
		next = NONE;
		break;
	}
	return next;
}
