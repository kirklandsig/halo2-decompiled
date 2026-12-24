// the lookup of a marker identifier's slot name, called by 0x242ba0
#include "unknown_2420a0.h"
#include "globals.h"

/* the slot (0..8) whose first or second identifier is the value, or 9 */
static __forceinline long slot_find(long value)
{
	long i;

	for (i = 0; i < 9; i++)
	{
		if (g_51ec80->b[i] == value || g_51ec80->c[i] == value)
			break;
	}

	return i;
}

static inline long slot_name(long slot)
{
	if (slot < 9)
		return (short)g_4e9ae8->name.c[slot];
	return NONE;
}

// @retail 0x242b60
long function_242b60(long value)
{
	return slot_name(slot_find(value));
}
