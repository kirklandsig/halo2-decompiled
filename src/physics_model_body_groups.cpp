// @flags /O2 /Gr
/* Sorts the rigid bodies of an object's physics model by the node they belong to, leaving out those of
   region permutations the object does not show, and finds which body of the object's physics component
   moves each node. */

#include "base_definitions.h"
#include "globals.h"
#include <string.h>
#include "physics_model_body_groups.h"

enum
{
	k_maximum_bodies_per_node = 0x40,
	k_maximum_physics_nodes = 256,
	k_region_permutation_none = 0xff
};

#define k_region_permutation_bytes_per_region 10

/* The permutation data has 10 bytes for each region. Its first bytes, one for each region, are the active
   permutations (0xff for none). */
struct s_model_object
{
	long definition_index;
	byte unknown04[0xb4 - 4];
	long havok_component_index;
	byte unknownb8[0x118 - 0xb8];
	short region_permutations_size;
	short region_permutations_offset;
};

struct s_model_object_header
{
	byte unknown00[8];
	s_model_object *object;
};

struct s_model_object_definition
{
	byte unknown00[0x38];
	long model_index;
};

struct s_model_tag
{
	byte unknown00[0x24];
	long physics_model_index;
};

struct s_model_permutation
{
	byte unknown00[6];
	char physics_permutation_index;
	byte unknown07;
};

struct s_model_region
{
	byte unknown00[5];
	char physics_region_index;
	byte unknown06[6];
	s_model_permutation *permutations;
};

struct s_model_regions
{
	byte unknown00[0x70];
	long region_count;
	s_model_region *regions;
};

struct s_physics_model_rigid_body
{
	short node_index;
	short region;
	short permutation;
	byte unknown06[0x90 - 6];
};

/* the physics model: its rigid bodies and the number of its nodes */
struct s_physics_model_node_view
{
	byte unknown00[0x38];
	long rigid_body_count;
	s_physics_model_rigid_body *rigid_bodies;
	byte unknown40[0xc8 - 0x40];
	long node_count;
};

/* the rigid bodies of one node */
struct s_physics_node_body_list
{
	byte body_indices[k_maximum_bodies_per_node];
	long count;
};

/* the rigid bodies of each node, and those without a node */
struct s_physics_node_body_lists
{
	long count;
	s_physics_node_body_list lists[k_maximum_physics_nodes];
	s_physics_node_body_list unlisted;
};

static inline s_model_object *model_object_get(long object_index)
{
	return ((s_model_object_header *)g_object_headers->data)[object_index & 0xffff].object;
}

// Finds the model's region that has the given number in the physics model, and its active permutation if that
// one has the given permutation number. Either result is NONE when there is no match.
// @retail 0x181cf0
void object_model_find_active_permutation(long model_index, long object_index, long *region_index, long physics_region_index, long physics_permutation_index, long *permutation_index)
{
	s_model_regions *model = (s_model_regions *)g_tag_instances[model_index & 0xffff].bytes;
	s_model_object *object = model_object_get(object_index);
	long region = NONE;
	byte *permutations = (byte *)object + object->region_permutations_offset;
	long object_region_count = object->region_permutations_size / k_region_permutation_bytes_per_region;

	*region_index = region;
	*permutation_index = NONE;
	for (region = 0; region < model->region_count; region++)
	{
		s_model_region *region_entry = &model->regions[region];

		if (region_entry->physics_region_index == physics_region_index)
		{
			long valid_index;

			*region_index = region;
			if (region < 0)
			{
				valid_index = 0;
			}
			else
			{
				valid_index = object_region_count - 1;
				if (region <= valid_index)
				{
					valid_index = region;
				}
			}
			if (valid_index == region && permutations[region] != k_region_permutation_none)
			{
				long permutation = (char)permutations[region];
				if (region_entry->permutations[permutation].physics_permutation_index == physics_permutation_index)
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
s_physics_node_body_lists *physics_model_build_node_body_lists(s_physics_node_body_lists *lists, long object_index, bool include_inactive_bodies)
{
	s_model_object *object = model_object_get(object_index);
	long model_index = ((s_model_object_definition *)g_tag_instances[object->definition_index & 0xffff].bytes)->model_index;

	lists->count = 0;
	if (model_index != NONE)
	{
		long physics_model_index = ((s_model_tag *)g_tag_instances[model_index & 0xffff].bytes)->physics_model_index;
		if (physics_model_index != NONE)
		{
			s_physics_model_node_view *physics_model = (s_physics_model_node_view *)g_tag_instances[physics_model_index & 0xffff].bytes;
			long i;

			lists->count = physics_model->node_count;
			for (i = 0; i < lists->count; i++)
			{
				lists->lists[i].count = 0;
			}
			lists->unlisted.count = 0;

			for (i = 0; i < physics_model->rigid_body_count; i++)
			{
				s_physics_model_rigid_body *rigid_body = &physics_model->rigid_bodies[i];
				long node_index = rigid_body->node_index;
				s_physics_node_body_list *list = node_index == NONE ? &lists->unlisted : &lists->lists[node_index];
				long region_index;
				long permutation_index;

				if (!include_inactive_bodies)
				{
					object_model_find_active_permutation(model_index, object_index, &region_index, rigid_body->region, rigid_body->permutation, &permutation_index);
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

/* a rigid body of the physics component (0x60 bytes) and the physics model's bodies it was built from */
struct s_model_rigid_body
{
	byte unknown00[0x48];
	char *model_body_indices;
	long model_body_count;
	byte unknown50[0x10];
};

struct s_model_havok_component
{
	byte unknown00[0x70];
	s_model_rigid_body *rigid_bodies;
	long rigid_body_count;
	byte unknown78[0xa0 - 0x78];
};

/* the component's rigid body that moves each node, and the one that moves the bodies without a node */
struct s_list_rigid_bodies
{
	long count;
	char lists[k_maximum_physics_nodes];
	char unlisted;
};

// Finds which rigid body of the object's physics component moves each node of the physics model; NONE for a
// node that no body moves.
// @retail 0x181bd0
s_list_rigid_bodies *havok_component_map_node_bodies(long object_index, s_list_rigid_bodies *rigid_bodies)
{
	s_model_object *object = model_object_get(object_index);
	long model_index = ((s_model_object_definition *)g_tag_instances[object->definition_index & 0xffff].bytes)->model_index;

	rigid_bodies->count = 0;
	rigid_bodies->unlisted = NONE;
	if (model_index != NONE)
	{
		long physics_model_index = ((s_model_tag *)g_tag_instances[model_index & 0xffff].bytes)->physics_model_index;
		if (physics_model_index != NONE)
		{
			s_physics_model_node_view *physics_model = (s_physics_model_node_view *)g_tag_instances[physics_model_index & 0xffff].bytes;
			s_model_havok_component *component = &((s_model_havok_component *)g_havok_components->data)[object->havok_component_index & 0xffff];
			long i;

			rigid_bodies->count = physics_model->node_count;
			memset(rigid_bodies->lists, NONE, sizeof(rigid_bodies->lists));
			for (i = 0; i < component->rigid_body_count; i++)
			{
				long j;

				for (j = 0; j < component->rigid_bodies[i].model_body_count; j++)
				{
					long model_body_index = component->rigid_bodies[i].model_body_indices[j];
					if (model_body_index != NONE)
					{
						long node_index = physics_model->rigid_bodies[model_body_index].node_index;
						if (node_index != NONE)
						{
							rigid_bodies->lists[node_index] = (char)i;
						}
						else
						{
							rigid_bodies->unlisted = (char)i;
						}
					}
				}
			}
		}
	}
	return rigid_bodies;
}