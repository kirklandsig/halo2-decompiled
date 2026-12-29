// @flags /O2 /GL- /GX
// The multisphere agent asks the dispatcher for a collision agent for each sphere.
// Only successful creations get an entry. Contact, distance and overlap tests use the saved
// sphere index and count down separately for child keys. Casts use the countdown for both.

#include "physlib_multisphere_dispatch.h"
#include "physlib_growable_array.h"

// Builds the list of child agents. The dispatcher selects a factory for each pair of shape types.
// @retail 0x2e8a40
c_physlib_multisphere_agent::c_physlib_multisphere_agent(s_physlib_transform_agent_side const *multisphere_body,
	s_physlib_child_query_body const *other_body, s_physlib_dispatch *const *input, void *manager) : c_physlib_agent_base(manager)
{
	s_physlib_entry_storage &array = agents;
	s_physlib_multisphere const *shape = (s_physlib_multisphere const *)multisphere_body->shape;
	long count = shape->sphere_count;
	long capacity = array.capacity_and_flags & k_physlib_array_capacity_mask;
	if (capacity < count)
		physlib_array_set_capacity(&array, count >= capacity * 2 ? count : capacity * 2,
			sizeof(s_physlib_sphere_entry));
	c_physlib_sphere_shape sphere(0.0f);
	s_physlib_transform_agent_placement placement(*multisphere_body->placement);
	s_physlib_sphere_body child(multisphere_body, &placement);
	__m128 const *point = shape->spheres;
	for (long i = 0; i < count; ++point, ++i)
	{
		__m128 rotated;
		physlib_rotate(rotated, placement.transform, *point);
		// Each center is relative to the parent body, so translations never accumulate between spheres.
		physlib_set_add(placement.transform.columns[k_physlib_transform_translation_column],
			multisphere_body->placement->transform.columns[k_physlib_transform_translation_column], rotated);
		sphere.radius = point->m128_f32[k_physlib_sphere_radius_lane];
		child.shape = &sphere;
		child.key = i;
		s_physlib_dispatch *table = *input;
		// Both shapes use the same virtual type query to select the factory.
		long sphere_type = ((c_physlib_shape_type_view *)child.shape)->type();
		long other_type = ((c_physlib_shape_type_view *)other_body->shape)->type();
		physlib_create_handler_proc handler = table->create[sphere_type][other_type];
		c_physlib_child_agent *agent = handler(&child, other_body, input, manager);
		if (agent)
		{
			if (array.entry_count == (array.capacity_and_flags & k_physlib_array_capacity_mask))
				physlib_array_double_capacity(&array, sizeof(s_physlib_sphere_entry));
			s_physlib_sphere_entry &entry = array.entries[array.entry_count++];
			entry.agent = agent;
			entry.sphere_index = i;
		}
	}
}
