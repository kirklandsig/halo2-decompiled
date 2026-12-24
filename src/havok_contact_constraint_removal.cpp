// @flags /O2 /GL-
// Havok (third-party physics library): taking a contact point out of a contact constraint, and two small
// functions that many other parts share.
#include "havok_constraint_aggregate.h"
#include "pair_symmetry.h"

// Returns the object it is given and changes nothing. s_havok_constraint_aggregate's constructor and game
// code call it.
// @retail 0x31bc70
void *__fastcall havok_noop_constructor(void *object)
{
	return object;
}

// Reports that a pair agent treats its two shapes alike by setting the result to true.
// @retail 0x31bc80
void __stdcall c_havok_pair_symmetry_query::havok_pair_agent_is_symmetric(bool *result)
{
	*result = true;
}

// The solver space that a removed point gives back, zero at first.
struct s_havok_contact_size_reduction : s_havok_constraint_sizes
{
	s_havok_contact_size_reduction()
	{
		total = 0;
		term_bytes = 0;
		op_bytes = 0;
		results = 0;
	}
};

// Removes the point with this id. The later properties move down by one, the points themselves do not, and
// the ids of the later points follow. The id 0xff marks a free entry. The owner gets back the solver space of
// one row, and also that of the row for turning friction when only one point is left. The property that moves
// into the gap is no longer solved as a pair with the one before it (flags 0). havok_contact_build reads only
// bit 4 of the solver flags, which makes it compute the friction radius anew.
// @retail 0x31bc90
void s_havok_contact_constraint_prefix::remove(unsigned short id)
{
	long removed_index = ids.data[id];
	ids.data[id] = 0xff;
	long new_count = property_count;
	s_havok_contact_size_reduction sizes;
	if (new_count == 2)
	{
		sizes.op_bytes = 4;
		sizes.term_bytes = 0x20;
		sizes.results = 1;
	}
	--new_count;
	for (long i = removed_index; i < new_count; ++i)
	{
		s_havok_contact_property *base = properties;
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
