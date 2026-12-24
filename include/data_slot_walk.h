/* DATA_SLOT_WALK.H: the walk over a data array's used slots as retail inlines
   it where the scan reads the array's high water index again at every step
   (0x6b890, 0x123680, texture_cache_forget_recent_textures, texture_cache_empty_everything,
   geometry_cache_block_unload, level_build_multiplayer_list, 0x1fb6f0, 0x1fb760); data_iterator_next_inlined
   (data_array.h) is the walk that keeps the bound in a register */

#ifndef DATA_SLOT_WALK_H
#define DATA_SLOT_WALK_H

#include "data_array.h"

/* puts an iterator at a slot; false when the slot is outside the array */
static inline bool data_iterator_start_at(s_record_pool_iterator *iterator, s_record_pool *data, long index)
{
	iterator->data = data;
	iterator->index = index;
	return iterator->index >= 0 && iterator->index < iterator->data->high_water_index;
}

/* the first used slot at or after the index, or NONE */
static inline long slot_walk_find_used(s_record_pool *data, long index)
{
	s_record_pool_iterator slot;

	if (data_iterator_start_at(&slot, data, index))
	{
		do
		{
			if (slot.data->bitmap[slot.index >> 5] & (1 << (slot.index & 0x1f)))
				return slot.index;
			slot.index++;
		}
		while (slot.index < slot.data->high_water_index);
	}
	return NONE;
}

/* steps an iterator to the next used datum, or NULL past the last one */
static inline byte *slot_walk_advance(s_record_pool_iterator *iterator)
{
	s_record_pool *data = iterator->data;
	long index = slot_walk_find_used(data, iterator->index + 1);
	byte *result;

	if (index != NONE)
	{
		result = data->data + data->size * index;
		iterator->index = index;
		iterator->datum_index = (*(short *)result << 16) | index;
	}
	else
	{
		iterator->index = data->maximum_count;
		iterator->datum_index = NONE;
		result = 0;
	}
	return result;
}

#endif
