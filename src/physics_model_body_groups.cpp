// @flags /O2 /Gr
/* Groups the physics model's rigid bodies by node. Building the object's physics component uses only
   active permutations. Damage follows constraints through all permutations. Once bodies have been
   combined, a second lookup gives the component body that moves each node. */

#include "base_definitions.h"
#include "globals.h"
#include <string.h>
#include "physics_model_body_groups.h"
#include "object_datum.h"
#include "object_tag_definitions.h"
#include "object_regions.h"
#include "model_tag.h"
#include "physics_model_body_assembly.h"

enum
{
	k_maximum_bodies_per_node = 0x40,
	k_maximum_physics_nodes = 256,
	k_region_permutation_none = 0xff,
	k_tag_slot_mask = 0xffff,
	k_havok_component_index_mask = 0xffff
};

// Each entry is an index into the physics model, before bodies are combined.
struct s_physics_node_body_list
{
	byte body_indices[k_maximum_bodies_per_node];
	long count;
};

// Bodies without a node share the extra list.
struct s_physics_node_body_lists
{
	long count;
	s_physics_node_body_list lists[k_maximum_physics_nodes];
	s_physics_node_body_list unlisted;
};

// Translate the physics region and permutation to indices in the model tag. Keep the first matching
// region even if its active permutation is missing or maps to a different physics permutation.
// In that case only permutation_index stays NONE.
// @retail 0x181cf0
void object_model_find_active_permutation(long model_index, long object_index, long *region_index,
	long physics_region_index, long physics_permutation_index, long *permutation_index)
{
	s_model_tag_view *model = (s_model_tag_view *)g_tag_instances[model_index & k_tag_slot_mask].bytes;
	s_object_common_datum *object = OBJECT_DATUM_AT(object_index);
	long region = NONE;
	byte *permutations = (byte *)object + object->region_permutations_offset;
	long object_region_count = object->region_permutations_size / k_region_permutation_bytes;

	*region_index = region;
	*permutation_index = NONE;
	for (region = 0; region < model->region_count; region++)
	{
		s_model_region_mapping *region_entry = &model->region_mappings[region];

		if (region_entry->physics_region_index == physics_region_index)
		{
			long clamped_region;

			// A model region can exist without a permutation on this object.
			*region_index = region;
			if (region < 0)
			{
				clamped_region = 0;
			}
			else
			{
				clamped_region = object_region_count - 1;
				if (region <= clamped_region)
				{
					clamped_region = region;
				}
			}
			if (clamped_region == region && permutations[region] != k_region_permutation_none)
			{
				long permutation = (char)permutations[region];
				if (region_entry->permutations[permutation].physics_index == physics_permutation_index)
				{
					*permutation_index = permutation;
				}
			}
			return;
		}
	}
}

// Sorts the indices of the physics model's rigid bodies by node. Unless include_inactive_bodies is set, only the
// bodies of the object's active region permutations are listed.
// @retail 0x181a80
s_physics_node_body_lists *physics_model_build_node_body_lists(s_physics_node_body_lists *lists,
	long object_index, bool include_inactive_bodies)
{
	s_object_common_datum *object = OBJECT_DATUM_AT(object_index);
	long model_index = ((s_object_definition *)g_tag_instances[object->definition_index & k_tag_slot_mask].bytes)->model_tag_index;

	lists->count = 0;
	if (model_index != NONE)
	{
		long physics_model_index = ((s_model_tag_view *)g_tag_instances[model_index & k_tag_slot_mask].bytes)->physics_model_index;
		if (physics_model_index != NONE)
		{
			s_shape_block_table *physics_model = (s_shape_block_table *)g_tag_instances[physics_model_index & k_tag_slot_mask].bytes;
			long i;

			lists->count = physics_model->node_count;
			for (i = 0; i < lists->count; i++)
			{
				lists->lists[i].count = 0;
			}
			lists->unlisted.count = 0;

			for (i = 0; i < physics_model->body_count; i++)
			{
				s_physics_rigid_body *rigid_body = &physics_model->rigid_bodies[i];
				long node_index = rigid_body->node_index;
				s_physics_node_body_list *list = node_index == NONE ? &lists->unlisted : &lists->lists[node_index];
				long region_index;
				long permutation_index;

				if (!include_inactive_bodies)
				{
					object_model_find_active_permutation(model_index, object_index, &region_index,
						rigid_body->region, rigid_body->permutation, &permutation_index);
					if (region_index == NONE || permutation_index == NONE)
					{
						continue;
					}
				}
				list->body_indices[list->count++] = (byte)i;
			}
		}
	}
	return lists;
}

// The rigid body pointer and count are direct members to match the original's code. They are the data and size of
// s_havok_component::rigid_bodies.
struct s_model_havok_component
{
	byte unknown00[0x70];
	s_havok_component_rigid_body *rigid_bodies;
	long rigid_body_count;
	byte unknown78[0xa0 - 0x78];
};
CHECK_SIZE(s_model_havok_component, sizeof(s_havok_component));
CHECK_OFFSET(s_model_havok_component, rigid_bodies, offsetof(s_havok_component, rigid_bodies.data));
CHECK_OFFSET(s_model_havok_component, rigid_body_count, offsetof(s_havok_component, rigid_bodies.size));

/* the component's rigid body that moves each node, and the one that moves the bodies without a node */
struct s_list_rigid_bodies
{
	long count;
	char lists[k_maximum_physics_nodes];
	char unlisted;
};

// Map each node to the simulated body that moves it. Unassigned nodes keep NONE.
// @retail 0x181bd0
s_list_rigid_bodies *havok_component_map_node_bodies(long object_index, s_list_rigid_bodies *rigid_bodies)
{
	s_object_common_datum *object = OBJECT_DATUM_AT(object_index);
	long model_index = ((s_object_definition *)g_tag_instances[object->definition_index & k_tag_slot_mask].bytes)->model_tag_index;

	rigid_bodies->count = 0;
	rigid_bodies->unlisted = NONE;
	if (model_index != NONE)
	{
		long physics_model_index = ((s_model_tag_view *)g_tag_instances[model_index & k_tag_slot_mask].bytes)->physics_model_index;
		if (physics_model_index != NONE)
		{
			s_shape_block_table *physics_model = (s_shape_block_table *)g_tag_instances[physics_model_index & k_tag_slot_mask].bytes;
			s_model_havok_component *component = &((s_model_havok_component *)g_havok_components->data)
				[object->havok_component_index & k_havok_component_index_mask];
			long component_body;

			rigid_bodies->count = physics_model->node_count;
			memset(rigid_bodies->lists, NONE, sizeof(rigid_bodies->lists));
			// The nodes array lists the model bodies combined into one simulated body.
			// If several drive the same node, the last one visited wins.
			for (component_body = 0; component_body < component->rigid_body_count; component_body++)
			{
				long member;

				for (member = 0; member < component->rigid_bodies[component_body].node_count; member++)
				{
					long model_body_index = component->rigid_bodies[component_body].nodes[member];
					if (model_body_index != NONE)
					{
						long node_index = physics_model->rigid_bodies[model_body_index].node_index;
						if (node_index != NONE)
						{
							rigid_bodies->lists[node_index] = (char)component_body;
						}
						else
						{
							rigid_bodies->unlisted = (char)component_body;
						}
					}
				}
			}
		}
	}
	return rigid_bodies;
}
