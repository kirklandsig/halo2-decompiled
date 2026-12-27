// @flags /O2 /GL- /GX
// The multisphere agent asks the dispatcher for a collision agent for each sphere.
// Only successful creations get an entry. Contact, distance and overlap tests use the saved
// sphere index and count down separately for child keys. Casts use the countdown for both.

#include "havok_multisphere_dispatch.h"
#include "havok_growable_array.h"

// Builds the list of child agents. The dispatcher selects a factory for each pair of shape types.
// @retail 0x2e8a40
c_havok_multisphere_agent::c_havok_multisphere_agent(s_havok_transform_agent_side const *multisphere_body,
	s_havok_child_query_body const *other_body, s_havok_dispatch *const *input, void *manager) : c_havok_agent_base(manager)
{
	s_havok_entry_storage &array = agents;
	s_havok_multisphere const *shape = (s_havok_multisphere const *)multisphere_body->shape;
	long count = shape->sphere_count;
	long capacity = array.capacity_and_flags & k_havok_array_capacity_mask;
	if (capacity < count)
		havok_array_set_capacity(&array, count >= capacity * 2 ? count : capacity * 2, sizeof(s_havok_sphere_entry));
	c_havok_sphere_shape sphere(0.0f);
	s_havok_transform_agent_placement placement(*multisphere_body->placement);
	s_havok_sphere_body child(multisphere_body, &placement);
	__m128 const *point = shape->spheres;
	for (long i = 0; i < count; ++point, ++i)
	{
		__m128 rotated;
		havok_rotate(rotated, placement.transform, *point);
		// Each centre is relative to the parent body, so translations never accumulate between spheres.
		havok_set_add(placement.transform.columns[k_havok_transform_translation_column],
			multisphere_body->placement->transform.columns[k_havok_transform_translation_column], rotated);
		sphere.radius = point->m128_f32[k_havok_sphere_radius_lane];
		child.shape = &sphere;
		child.key = i;
		s_havok_dispatch *table = *input;
		// Both shapes use the same virtual type query to select the factory.
		long sphere_type = ((c_havok_transform_type_view *)child.shape)->type();
		long other_type = ((c_havok_transform_type_view *)other_body->shape)->type();
		havok_create_handler_proc handler = table->create[sphere_type][other_type];
		c_havok_child_agent *agent = handler(&child, other_body, input, manager);
		if (agent)
		{
			if (array.entry_count == (array.capacity_and_flags & k_havok_array_capacity_mask))
				havok_array_double_capacity(&array, sizeof(s_havok_sphere_entry));
			s_havok_sphere_entry &entry = array.entries[array.entry_count++];
			entry.agent = agent;
			entry.sphere_index = i;
		}
	}
}
