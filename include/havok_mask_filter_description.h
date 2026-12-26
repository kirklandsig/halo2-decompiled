#ifndef HAVOK_MASK_FILTER_DESCRIPTION_H
#define HAVOK_MASK_FILTER_DESCRIPTION_H

enum
{
	k_collision_group_count = 32
};

#define k_all_collision_groups_mask 0xffffffff

struct s_havok_mask_filter_description
{
	long field_0;
	unsigned long enabled[k_collision_group_count];
};

#endif
