// @flags /O2 /Gr
/* Gives back the slots of the visibility tests, which count the visible pixels of lens flares and the water.
   The file also holds the helper that constructs the elements of an array. */
#include "visibility_test_storage.h"

#include "base_definitions.h"
#include "visibility_slot.h"
#include <string.h>
#include "visibility_slots.h"

typedef void *(__fastcall *constructor_proc)(void *);

// @retail 0x20670
void __stdcall vector_constructor_iterator(void *array, unsigned size, int count, constructor_proc constructor)
{
	while (--count >= 0)
	{
		constructor(array);
		array = (char *)array + size;
	}
}


// Clears a slot and its bits in the sets of the three frames. The clear slot has no linked slot, for which
// the value is 0x1ff.
// @retail 0x20e50
void visibility_slot_release(long index)
{
	s_visibility_slot *slot = &g_visibility_test_storage.visibility.slots[index];
	long i = 0;

	do
	{
		g_visibility_test_storage.visibility.bitsets[i][index >> 5] &= ~(1 << (index & 0x1f));
		i++;
	}
	while (i < 3);

	memset(slot, 0, sizeof(s_visibility_slot));
	((dword *)slot)[1] |= 0xff80;
}

// Object creation releases slots with a matching owner index. The original tests bit 0x10, which selects
// light and sky flares (kinds 2 and 3) and leaves object flares (kind 0) alone.
// @retail 0x2e1e0
void visibility_slots_release_object(long object_index)
{
    if (object_index != NONE)
    {
        long index = object_index & 0xffff;
        for (long i = 0; i < g_visibility_test_storage.visibility.count; ++i)
        {
            s_visibility_slot *slot = &g_visibility_test_storage.visibility.slots[i];
            if (((dword *)slot)[0] & 0x10)
            {
                if (index == NONE || index == slot->owner_index)
                    visibility_slot_release(i);
            }
        }
    }
}

s_visibility_test_storage g_visibility_test_storage;
