// @flags /O2 /Gr
/* Gives back the slots of the visibility tests, which count the visible pixels of lens flares and the water. */
#include "visibility_test_storage.h"

#include "base_definitions.h"
#include "visibility_slot.h"
#include "object_datum.h"
#include <string.h>
#include "visibility_slots.h"

// This file reaches two bit fields of s_visibility_slot through the slot's words to match the original's code.
// kind starts at bit 3 of the first word. Its middle bit is set for the flares of lights and the sky.
// linked_slot_index starts at bit 7 of the second word.
enum
{
	_visibility_slot_kind_word = 0,
	_visibility_slot_link_word = 1,
	k_visibility_slot_link_shift = 7,
	k_visibility_slot_kind_middle_bit_mask = 0x10
};

// Frees a slot. First drops its pending results from all frames, then clears it, with no second test linked.
// @retail 0x20e50
void visibility_slot_release(long index)
{
	s_visibility_slot *slot = &g_visibility_test_storage.visibility.slots[index];
	long frame = 0;

	do
	{
		g_visibility_test_storage.visibility.bitsets[frame][index >> k_visibility_slot_word_shift] &=
			~(1 << (index & k_visibility_slot_bit_mask));
		frame++;
	}
	while (frame < k_visibility_test_frame_count);

	memset(slot, 0, sizeof(s_visibility_slot));
	((dword *)slot)[_visibility_slot_link_word] |= k_no_visibility_slot << k_visibility_slot_link_shift;
}

// Releases light and sky flare slots whose owner index equals the new object's pool index.
// The slot stores the light's index for a light flare and zero for a sky flare.
// The middle bit of kind selects these flares, so object flares with the same owner index survive.
// @retail 0x2e1e0
void visibility_slots_release_light_and_sky_flares(long object_index)
{
	if (object_index != NONE)
	{
		long owner_index = object_index & k_object_pool_index_mask;
		for (long slot_index = 0; slot_index < g_visibility_test_storage.visibility.count; ++slot_index)
		{
			s_visibility_slot *slot = &g_visibility_test_storage.visibility.slots[slot_index];
			if (((dword *)slot)[_visibility_slot_kind_word] & k_visibility_slot_kind_middle_bit_mask)
			{
				// The masked index is never NONE. The test stands as in the original.
				if (owner_index == NONE || owner_index == slot->owner_index)
					visibility_slot_release(slot_index);
			}
		}
	}
}

s_visibility_test_storage g_visibility_test_storage;
