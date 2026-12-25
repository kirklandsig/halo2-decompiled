// @flags /O2 /GL-
// Havok (third-party physics library): the solver space that a contact constraint needs, the ids of its
// contact points, and the constructor of the empty base of the deactivators' settings.
#include "havok_contact_constraint_sizes.h"
#include "havok_contact_constraints.h"
#include "havok_contact_constraint_removal.h"

// @retail 0x31bc60
s_havok_shared_deactivator_description::s_havok_shared_deactivator_description()
{
	havok_noop_constructor(this);
}

// Reports the solver space for the contacts of two bodies: one row for each point and two for the friction
// between them, and from two points on one more row for the friction against turning.
// @retail 0x31bd90
void c_havok_default_contact_constraint::info(s_havok_constraint_info *output) const
{
	s_havok_constraint_info *sizes = (s_havok_constraint_info *)output;
	sizes->maximum_term_bytes = 0;
	sizes->term_bytes = 0;
	sizes->result_count = 0;
	sizes->operation_bytes = 0x18;
	long count = properties.size;
	sizes->maximum_term_bytes = 0x80 + count * 0x30;
	sizes->term_bytes = (count + 2) * 0x30;
	sizes->operation_bytes = 0x2c + count * 4;
	sizes->result_count = count + 2;
	if (count >= 2)
	{
		sizes->term_bytes += 0x20;
		sizes->operation_bytes += 4;
		sizes->result_count++;
	}
}

// Stores the point index and returns its id. Reuses the highest id whose entry contains 0xff,
// or appends an entry if all ids are in use.
// @retail 0x31be20
long s_havok_contact_id_array::allocate(unsigned char value)
{
	for (long i = size - 1; i >= 0; --i)
	{
		if (data[i] == 0xff)
		{
			data[i] = value;
			return i;
		}
	}
	if (size == (capacity_and_flags & 0x7fffffff))
	{
		havok_array_double_capacity(this, 1);
	}
	data[size] = value;
	size++;
	return size - 1;
}
