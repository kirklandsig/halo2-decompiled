// @flags /O1 /Ob2 /arch:SSE /Gr
/* The step from one of the four local player slots to the next. */

#include "base_definitions.h"
#include "ui_widget_base.h"
#include "record_pool.h"

/* Returns the slot after a slot: the first after NONE, and NONE after the last. */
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
