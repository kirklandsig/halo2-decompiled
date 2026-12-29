// @flags /O2 /GL-
// Adding a contact point to a contact constraint, with its properties, its id and the solver space it needs. A solver
// row handles one direction of force or torque.
// The island, a group of bodies solved together, reserves that space for all its contacts.
#include "physlib_constraint_manager.h"

CHECK_LAYOUT(offsetof(s_physlib_contact_constraint_prefix, properties) == offsetof(c_physlib_contact_constraint, properties));

#define k_added_contact_base_maximum_term_bytes 0xb0
#define k_solver_flags_point_added 6

// Adds one point at the end of the array, unset, and returns it. A full array at least doubles.
static __forceinline s_physlib_solver_contact_point *physlib_constraint_append_contact_point(
	s_physlib_contact_constraint_prefix::point_array &points)
{
	long index = points.size;
	long count = index + 1;
	long capacity = points.capacity_and_flags & k_physlib_array_capacity_mask;
	if (capacity < count)
	{
		capacity *= 2;
		physlib_array_set_capacity(&points, count >= capacity ? count : capacity,
			sizeof(s_physlib_solver_contact_point));
	}
	points.size = count;
	return points.data + index;
}

// Makes room for at least `request` properties. An array that grows at least doubles.
static __forceinline void physlib_contact_properties_reserve(contact_property_array *elements, long request)
{
	long const capacity = elements->capacity_and_flags & k_physlib_array_capacity_mask;
	if (capacity < request)
	{
		long const doubled = capacity * 2;
		physlib_array_set_capacity(elements, request < doubled ? doubled : request, sizeof(s_physlib_contact_property));
	}
}

// Copies `count` properties, the last first, so that they can move up within one array.
static __forceinline void physlib_contact_properties_copy_backward(s_physlib_contact_property *to,
	s_physlib_contact_property const *from, long count)
{
	for (long i = count - 1; i >= 0; i--)
	{
		to[i] = from[i];
	}
}

// Returns the property at the given byte offset. Written this way to match the original's code.
static __forceinline s_physlib_contact_property *physlib_contact_property_at_offset(contact_property_array *elements, long offset)
{
	return (s_physlib_contact_property *)((char *)elements->data + offset);
}

// Opens a gap of `count` properties at `index`, moving the later ones up, and returns the first of the gap.
// The capacity is tested here and again in physlib_contact_properties_reserve, to match the original's code.
static __forceinline s_physlib_contact_property *physlib_contact_properties_insert_space(contact_property_array *elements,
	long index, long count)
{
	long const new_size = count + elements->size;
	long const tail = elements->size - index;
	if (new_size > (elements->capacity_and_flags & k_physlib_array_capacity_mask))
	{
		physlib_contact_properties_reserve(elements, new_size);
	}
	long const offset = index * (long)sizeof(s_physlib_contact_property);
	physlib_contact_properties_copy_backward(physlib_contact_property_at_offset(elements, offset) + count,
		physlib_contact_property_at_offset(elements, offset), tail);
	elements->size = new_size;
	return physlib_contact_property_at_offset(elements, offset);
}

// Adds a point and its properties to the contact constraint and accounts for the extra solver space.
// Returns the id and supplies pointers for the manager to fill in the geometry and material.
// Impulse and bias start at zero. If the preceding point is unpaired, the solver handles
// its normal row and the new point's normal row together.
// @retail 0x31be80
long s_physlib_contact_constraint_prefix::add(s_physlib_solver_contact_point **point,
	s_physlib_contact_property **property)
{
	s_physlib_constraint_info sizes;
	sizes.term_bytes = 0;
	sizes.operation_bytes = 0;
	sizes.result_count = 0;
	// The island needs the peak for the whole constraint after insertion. The other three
	// fields count only the extra space. The 0xb0 is 0x30 bytes for the new point,
	// 0x60 for the two sliding friction rows and 0x20 for the turning friction row.
	sizes.maximum_term_bytes = property_count * k_contact_linear_row_term_bytes + k_added_contact_base_maximum_term_bytes;
	// Each point needs a row along its contact normal. The second also reserves a row for turning friction.
	if (property_count == 1)
	{
		sizes.operation_bytes = k_contact_row_operation_bytes;
		sizes.term_bytes = k_contact_turning_row_term_bytes;
		sizes.result_count = 1;
	}
	sizes.operation_bytes += k_contact_row_operation_bytes;
	sizes.term_bytes += k_contact_linear_row_term_bytes;
	++sizes.result_count;
	owner->add(this, &sizes);

	// physlib_contact_build tests only mask 0x04 to recompute the radius for turning friction.
	solver_data.flags |= k_solver_flags_point_added;
	long index = points.size;
	s_physlib_solver_contact_point *added_point = physlib_constraint_append_contact_point(points);
	// s_physlib_contact_constraint_prefix splits the property array into three fields.
	// c_physlib_contact_constraint names the same memory as one array.
	s_physlib_contact_property *added_property = physlib_contact_properties_insert_space(
		&((c_physlib_contact_constraint *)this)->properties, index, 1);
	added_property->impulse = 0;
	added_property->bias = 0;
	added_property->flags = k_physlib_contact_row_starts_operation;
	if (index > 0 && added_property[-1].flags == k_physlib_contact_row_starts_operation)
	{
		added_property->flags = k_physlib_contact_row_pairs_with_previous;
	}
	*point = added_point;
	*property = added_property;
	return ids.allocate((unsigned char)index);
}
