// @flags /O2 /GL-
// Removes one contact point from a contact constraint. The island, a group of bodies solved
// together, releases the space reserved for each solver row it loses. Each row handles one
// direction of force or torque.
#include "physlib_contact_constraint_sizes.h"

#define k_solver_flags_point_removed 5

enum
{
	k_free_contact_point_index = 0xff,
	k_turning_friction_minimum_contacts = 2
};

// Removal reduces the island's running totals but leaves its peak term size unchanged.
struct s_physlib_contact_size_reduction : s_physlib_constraint_info
{
	s_physlib_contact_size_reduction()
	{
		maximum_term_bytes = 0;
		term_bytes = 0;
		operation_bytes = 0;
		result_count = 0;
	}
};

// Removes the point identified by id and reduces the island's reservation for solver rows.
// Stores 0xff in the freed ID's slot and adjusts later indices without changing their IDs.
// Only the properties shift down. The point array just shrinks until the next refresh rewrites it.
// A nonzero flag tells the solver to solve this point's normal row and the preceding one together.
// Clearing the flag at the gap prevents a shifted point from pairing with its new predecessor.
// @retail 0x31bc90
void s_physlib_contact_constraint_prefix::remove(unsigned short id)
{
	long removed_index = ids.data[id];
	ids.data[id] = k_free_contact_point_index;
	long point_count = property_count;
	s_physlib_contact_size_reduction sizes;
	// Removing one of two points also releases the row reserved for turning friction.
	if (point_count == k_turning_friction_minimum_contacts)
	{
		sizes.operation_bytes = k_contact_row_operation_bytes;
		sizes.term_bytes = k_contact_turning_row_term_bytes;
		sizes.result_count = 1;
	}
	--point_count;
	for (long i = removed_index; i < point_count; ++i)
	{
		s_physlib_contact_property *base = properties;
		base[i] = base[i + 1];
	}
	properties[removed_index].flags = k_physlib_contact_row_starts_operation;
	property_count = point_count;
	long &size = points.size;
	--size;
	for (long i = ids.size - 1; i >= 0; --i)
	{
		if (ids.data[i] != k_free_contact_point_index && ids.data[i] > removed_index)
		{
			--ids.data[i];
		}
	}
	sizes.operation_bytes += k_contact_row_operation_bytes;
	sizes.term_bytes += k_contact_linear_row_term_bytes;
	++sizes.result_count;
	owner->remove(this, &sizes);
	// physlib_contact_build tests only mask 0x04 to recompute the radius for turning friction.
	solver_data.flags |= k_solver_flags_point_removed;
}
