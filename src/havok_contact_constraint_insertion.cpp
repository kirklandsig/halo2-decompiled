// @flags /O2 /GL-
// Contact storage insertion and its material/notification path.
#include "havok_constraint_manager.h"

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

// room for at least `request` properties, at least twice the old room
static __forceinline void havok_contact_properties_reserve(contact_property_array *elements, long request)
{
	long const capacity = elements->capacity_and_flags & 0x7fffffff;
	if (capacity < request)
	{
		long const doubled = capacity * 2;
		havok_array_set_capacity(elements, request < doubled ? doubled : request, sizeof(s_havok_contact_property));
	}
}

// copies `count` properties, the last first
static __forceinline void havok_contact_properties_copy_backward(s_havok_contact_property *to,
	s_havok_contact_property const *from, long count)
{
	for (long i = count - 1; i >= 0; i--)
	{
		to[i] = from[i];
	}
}

// the property `offset` bytes into the storage
static __forceinline s_havok_contact_property *havok_contact_property_at_offset(contact_property_array *elements, long offset)
{
	return (s_havok_contact_property *)((char *)elements->data + offset);
}

// makes room for `count` properties at `index`, the later ones moving up;
// gives the first of them (the same insertion as havok_tree_agent_update_overlaps's: the outer test
// against the capacity and the reserve's own test are both kept)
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

// the property insert is written like havok_tree_agent_update_overlaps's (a capacity test around the
// reserve helper, which tests again), which keeps the count in ecx across the
// grow call as in retail; the gap is addressed by its byte offset, which is
// reloaded after the move loop as in retail.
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
