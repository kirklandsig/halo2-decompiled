// @flags /O2 /GL-
// Havok (third-party physics library): adding a contact point to a contact constraint, with its properties,
// its id and the solver space it needs.
#include "havok_constraint_manager.h"

// Adds one point at the end of the array, unset, and returns it. A full array at least doubles.
static __forceinline s_havok_solver_contact_point *havok_constraint_append_contact_point(
	s_havok_contact_constraint_prefix::point_array &points)
{
	long index = points.size;
	long count = index + 1;
	long capacity = points.capacity_and_flags & 0x7fffffff;
	if (capacity < count)
	{
		capacity *= 2;
		havok_array_set_capacity(&points, count >= capacity ? count : capacity, sizeof(s_havok_solver_contact_point));
	}
	points.size = count;
	return points.data + index;
}

// Makes room for at least `request` properties. An array that grows at least doubles.
static __forceinline void havok_contact_properties_reserve(contact_property_array *elements, long request)
{
	long const capacity = elements->capacity_and_flags & 0x7fffffff;
	if (capacity < request)
	{
		long const doubled = capacity * 2;
		havok_array_set_capacity(elements, request < doubled ? doubled : request, sizeof(s_havok_contact_property));
	}
}

// Copies `count` properties, the last first, so that they can move up within one array.
static __forceinline void havok_contact_properties_copy_backward(s_havok_contact_property *to,
	s_havok_contact_property const *from, long count)
{
	for (long i = count - 1; i >= 0; i--)
	{
		to[i] = from[i];
	}
}

// The property `offset` bytes into the storage. Written this way to match the original's code.
static __forceinline s_havok_contact_property *havok_contact_property_at_offset(contact_property_array *elements, long offset)
{
	return (s_havok_contact_property *)((char *)elements->data + offset);
}

// Opens a gap of `count` properties at `index`, moving the later ones up, and returns the first of the gap.
// The capacity is tested here and again in havok_contact_properties_reserve, to match the original's code.
static __forceinline s_havok_contact_property *havok_contact_properties_insert_space(contact_property_array *elements,
	long index, long count)
{
	long const new_size = count + elements->size;
	long const tail = elements->size - index;
	if (new_size > (elements->capacity_and_flags & 0x7fffffff))
	{
		havok_contact_properties_reserve(elements, new_size);
	}
	long const offset = index * (long)sizeof(s_havok_contact_property);
	havok_contact_properties_copy_backward(havok_contact_property_at_offset(elements, offset) + count,
		havok_contact_property_at_offset(elements, offset), tail);
	elements->size = new_size;
	return havok_contact_property_at_offset(elements, offset);
}

// Adds a point, gives back pointers to it and to its cleared properties, and returns its id. The owner is
// told how much more solver space the constraint needs: each point takes one row, and the second point also
// brings the row for turning friction, which needs two points. A property with flags 1 is solved together
// with the one before it, so the points form pairs. havok_contact_build reads only bit 4 of the solver flags,
// which makes it compute the friction radius anew.
// @retail 0x31be80
long s_havok_contact_constraint_prefix::add(s_havok_solver_contact_point **point,
	s_havok_contact_property **property)
{
	s_havok_constraint_sizes sizes;
	sizes.term_bytes = 0;
	sizes.op_bytes = 0;
	sizes.results = 0;
	sizes.total = property_count * 0x30 + 0xb0;
	if (property_count == 1)
	{
		sizes.op_bytes = 4;
		sizes.term_bytes = 0x20;
		sizes.results = 1;
	}
	sizes.op_bytes += 4;
	sizes.term_bytes += 0x30;
	++sizes.results;
	owner->add(this, &sizes);
	solver_data.flags |= 6;
	long index = points.size;
	s_havok_solver_contact_point *added_point = havok_constraint_append_contact_point(points);
	s_havok_contact_property *added_property = havok_contact_properties_insert_space(
		(contact_property_array *)&properties, index, 1);
	added_property->impulse = 0;
	added_property->bias = 0;
	added_property->flags = 0;
	if (index > 0 && added_property[-1].flags == 0)
		added_property->flags = 1;
	*point = added_point;
	*property = added_property;
	return ids.allocate((unsigned char)index);
}
