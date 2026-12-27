// @flags /O2 /GL-
// Havok (third-party physics library): the solver space that a contact constraint needs and the ids of its
// contact points.
#include "havok_contact_constraint_sizes.h"
#include "havok_contact_constraints.h"

#define k_contact_base_maximum_term_bytes 0x80
#define k_contact_base_operation_bytes 0x2c
#define k_linear_friction_row_count 2

enum
{
	k_turning_friction_minimum_contacts = 2,
	k_free_contact_point_index = 0xff
};

// Reports the solver space needed for the contact constraint. Counts one normal row per point,
// two shared friction rows and, for two or more points, one turning friction row.
// maximum_term_bytes always includes the turning friction row, giving a base of 0x80 bytes
// (two 0x30 linear friction rows plus one 0x20 turning friction row).
// havok_contact_build can leave the friction space unused.
// @retail 0x31bd90
void c_havok_default_contact_constraint::info(s_havok_constraint_info *output) const
{
	s_havok_constraint_info *sizes = (s_havok_constraint_info *)output;
	sizes->maximum_term_bytes = 0;
	sizes->term_bytes = 0;
	sizes->result_count = 0;
	// The contact operation header takes 0x18 bytes. The 0x2c base below includes it
	// and the five words of the linear friction operation.
	sizes->operation_bytes = k_havok_contact_operation_header_bytes;
	long count = properties.size;
	sizes->maximum_term_bytes = k_contact_base_maximum_term_bytes + count * k_contact_linear_row_term_bytes;
	sizes->term_bytes = (count + k_linear_friction_row_count) * k_contact_linear_row_term_bytes;
	sizes->operation_bytes = k_contact_base_operation_bytes + count * k_contact_row_operation_bytes;
	sizes->result_count = count + k_linear_friction_row_count;
	if (count >= k_turning_friction_minimum_contacts)
	{
		sizes->term_bytes += k_contact_turning_row_term_bytes;
		sizes->operation_bytes += k_contact_row_operation_bytes;
		sizes->result_count++;
	}
}

// Stores the point index and returns its id. Reuses the highest id whose entry contains 0xff,
// or appends an entry if all ids are in use.
// @retail 0x31be20
long s_havok_contact_id_array::allocate(unsigned char point_index)
{
	for (long i = size - 1; i >= 0; --i)
	{
		if (data[i] == k_free_contact_point_index)
		{
			data[i] = point_index;
			return i;
		}
	}
	if (size == (capacity_and_flags & k_havok_array_capacity_mask))
	{
		havok_array_double_capacity(this, sizeof(unsigned char));
	}
	data[size] = point_index;
	size++;
	return size - 1;
}
