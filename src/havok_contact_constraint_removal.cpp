// @flags /O2 /GL-
// Removes one contact point from a contact constraint.
#include "havok_contact_constraint_sizes.h"

#define k_solver_row_operation_bytes 4
#define k_turning_friction_row_term_bytes 0x20
#define k_contact_row_term_bytes 0x30
#define k_solver_flags_point_removed 5

enum
{
	k_free_contact_point_index = 0xff,
	k_turning_friction_minimum_contacts = 2
};

// Removal reduces the island's running totals but leaves its peak term size unchanged.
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
	ids.data[id] = k_free_contact_point_index;
	long point_count = property_count;
	s_havok_contact_size_reduction sizes;
	// Removing one of two points also releases the row reserved for turning friction.
	if (point_count == k_turning_friction_minimum_contacts)
	{
		sizes.operation_bytes = k_solver_row_operation_bytes;
		sizes.term_bytes = k_turning_friction_row_term_bytes;
		sizes.result_count = 1;
	}
	--point_count;
	for (long i = removed_index; i < point_count; ++i)
	{
		s_havok_contact_property *base = properties;
		base[i] = base[i + 1];
	}
	properties[removed_index].flags = 0;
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
	sizes.operation_bytes += k_solver_row_operation_bytes;
	sizes.term_bytes += k_contact_row_term_bytes;
	++sizes.result_count;
	owner->remove(this, &sizes);
	// havok_contact_build tests only mask 0x04 to recompute the radius for turning friction.
	solver_data.flags |= k_solver_flags_point_removed;
}
