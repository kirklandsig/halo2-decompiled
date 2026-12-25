// @flags /O2 /GL- /GX
// The multisphere agent asks the dispatcher for a collision agent for each sphere.
// It saves each agent with the original sphere index. Later contact and overlap tests use
// that index to select the sphere but assign child keys by counting down through the saved entries.

#include "havok_multisphere_dispatch.h"
#include "havok_growable_array.h"

// @retail 0x2e8a40
c_havok_multisphere_agent::c_havok_multisphere_agent(s_havok_child_query_body const *a, s_havok_child_query_body const *b, s_havok_dispatch *const *input, void *manager) : c_havok_agent_base(manager)
{
	s_havok_entry_storage &array = agents;
	s_havok_multisphere const *shape = (s_havok_multisphere const *)a->shape;
	long count = shape->sphere_count;
	long capacity = array.capacity_and_flags & 0x7fffffff;
	if (capacity < count)
		havok_array_set_capacity(&array, count >= capacity * 2 ? count : capacity * 2, sizeof(s_havok_sphere_entry));
	c_havok_sphere_shape sphere(0.0f);
	s_havok_transform_agent_placement placement(*(s_havok_transform_agent_placement const *)a->placement);
	s_havok_sphere_body child(a, &placement);
	__m128 const *point = shape->spheres;
	for (long i = 0; i < count; ++point, ++i)
	{
		__m128 rotated;
		havok_rotate(rotated, placement.transform, *point);
		// Each centre is relative to the parent body, so translations never accumulate between spheres.
		havok_set_add(placement.transform.columns[3],
			((s_havok_transform_agent_placement const *)a->placement)->transform.columns[3], rotated);
		sphere.radius = ((float const *)point)[3];
		child.shape = &sphere;
		child.key = i;
		s_havok_dispatch *table = *input;
		long first = ((c_havok_transform_type_view *)child.shape)->type();
		long second = ((c_havok_transform_type_view *)b->shape)->type();
		havok_create_handler_proc handler = table->create[first][second];
		c_havok_child_agent *agent = handler(&child, b, input, manager);
		if (agent)
		{
			if (array.entry_count == (array.capacity_and_flags & 0x7fffffff))
				havok_array_double_capacity(&array, sizeof(s_havok_sphere_entry));
			s_havok_sphere_entry &entry = array.entries[array.entry_count++];
			entry.agent = agent;
			entry.sphere_index = i;
		}
	}
}
