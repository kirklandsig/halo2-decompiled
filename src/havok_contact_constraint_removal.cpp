// @flags /O2 /GL-
// Havok (third-party physics library): taking a contact point out of a contact constraint, and two small
// functions that many other parts share.
#include "havok_contact_constraint_sizes.h"
#include "havok_pair_order.h"
#include "havok_contact_constraint_removal.h"

// Returns the object it is given and changes nothing. s_havok_shared_deactivator_description's constructor and game
// code call it.
// @retail 0x31bc70
void *__fastcall havok_noop_constructor(void *object)
{
	return object;
}

// Reports that the agent reverses the order of the two bodies.
// @retail 0x31bc80
void __stdcall c_havok_pair_order_query::havok_pair_agent_is_swapped(bool *result)
{
	*result = true;
}

// The solver space that a removed point gives back, zero at first.
struct s_havok_contact_size_reduction : s_havok_constraint_info
{
	s_havok_contact_size_reduction()
	{
		maximum_term_bytes = 0;
		term_bytes = 0;
		operation_bytes = 0;
		result_count = 0;
	}
};

// Stores 0xff in the freed id's slot and adjusts later indices without changing their ids.
// Only the properties shift down. The point array just shrinks until the next refresh rewrites it.
// Clearing the flag at the gap prevents a shifted point from pairing with its new predecessor.
// @retail 0x31bc90
void s_havok_contact_constraint_prefix::remove(unsigned short id)
{
	long removed_index = ids.data[id];
	ids.data[id] = 0xff;
	long new_count = property_count;
	s_havok_contact_size_reduction sizes;
	// Removing one of two points also releases the row reserved for turning friction.
	if (new_count == 2)
	{
		sizes.operation_bytes = 4;
		sizes.term_bytes = 0x20;
		sizes.result_count = 1;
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
	sizes.operation_bytes += 4;
	sizes.term_bytes += 0x30;
	++sizes.result_count;
	owner->remove(this, &sizes);
	// havok_contact_build tests only mask 0x04 to recompute the radius for turning friction.
	solver_data.flags |= 5;
}
