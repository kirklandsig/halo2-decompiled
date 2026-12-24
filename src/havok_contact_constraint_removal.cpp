// @flags /O2 /GL-
#include "lane_b_constraint_leaves.h"
#include "pair_symmetry.h"
// Havok (third-party physics library): a function that gives back the object
// it is passed (the constructor at 0x31bc60 calls it, and game code).

// @retail 0x31bc70
void *__fastcall function_31bc70(void *arg_0)
{
	return arg_0;
}

// @retail 0x31bc80
void __stdcall query_31bc80::function_31bc80(bool *result)
{
	*result = true;
}

// sizes that start at zero
struct zeroed_sizes_31bc90 : lane_b_constraint_sizes
{
	zeroed_sizes_31bc90()
	{
		total = 0;
		term_bytes = 0;
		op_bytes = 0;
		results = 0;
	}
};

// @retail 0x31bc90
void lane_b_contact_constraint_prefix::remove(unsigned short id)
{
	long removed_index = ids.data[id];
	ids.data[id] = 0xff;
	long new_count = property_count;
	zeroed_sizes_31bc90 sizes;
	if (new_count == 2)
	{
		sizes.op_bytes = 4;
		sizes.term_bytes = 0x20;
		sizes.results = 1;
	}
	--new_count;
	for (long i = removed_index; i < new_count; ++i)
	{
		lane_b_contact_property *base = properties;
		base[i] = base[i + 1];
	}
	properties[removed_index].flags = 0;
	property_count = new_count;
	long &size = points.size;
	--size;
	for (long i = ids.size - 1; i >= 0; --i)
	{
		if (ids.data[i] != 0xff && ids.data[i] > removed_index)
		{
			--ids.data[i];
		}
	}
	sizes.op_bytes += 4;
	sizes.term_bytes += 0x30;
	++sizes.results;
	owner->remove(this, &sizes);
	solver_data.flags |= 5;
}
