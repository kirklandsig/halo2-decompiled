// @flags /O2 /GL-
// Enables and disables collisions between the 32 collision groups.
// Each group has a mask of the groups it can collide with.
#include "pair_filter_class.h"

// Enable every pair across the two masks in both directions. A group in both masks can hit itself.
// @retail 0x2df950
void c_physlib_collision_group_filter::physlib_mask_filter_enable_groups(long group_mask, long other_group_mask)
{
	for (int i = 0; i < k_collision_group_count; i++)
	{
		unsigned long bit = 1 << i;
		if (group_mask & bit)
		{
			enabled[i] |= other_group_mask;
		}
		if (other_group_mask & bit)
		{
			enabled[i] |= group_mask;
		}
	}
}

// Disable one pair in both directions. The arguments are group indices from 0 to 31.
// @retail 0x2df990
void c_physlib_collision_group_filter::physlib_mask_filter_disable_pair(long group, long other_group)
{
	enabled[group] &= ~(1 << other_group);
	enabled[other_group] &= ~(1 << group);
}
