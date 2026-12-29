// @flags /O2 /Gr
// This file handles two unrelated kinds of key for collision geometry.
// A level shape key names a child of the level's physics shape: a surface, a geometry instance or scenery.
// Start at the key layout above physlib_surface_key_is_active, which tests whether a child is active.
// c_physlib_level_surface_collection::next_key steps from child to child. An inactive key gives the empty shape
// defined below.
// A collision BSP key names one BSP of an object's collision model by region, permutation, BSP and node.
// Start at collision_model_bsp_iterator_initialize, which prepares the walk over an object's collision BSPs.
// s_collision_model_walk::advance takes each step. Only other files use this walk.
// A BSP divides space with planes for collision tests. A permutation is a choice of geometry for one model region.
#include "object_kinds.h"
#include "object_lifecycle.h"
#include "collision_flags.h"
#include "physlib_shape_type_names.h"
#include <string.h>
#include "physlib_object_base.h"
#include "collision_model_shapes.h"
#include "collision_model_lookup.h"
#include "object_tag_definitions.h"
#include "model_tag.h"
#include "layout_checks.h"
#include "base_definitions.h"
#include "globals.h"
#include "physlib_bsp_surface_keys.h"
#include "physlib_bsp_rigid_body.h"
#include "shape_user_value.h"
#include "shape_contact_listener.h"
#include "breakable_surface_groups.h"
#include "breakable_surface_state.h"
#include "physlib_scenery_map.h"
#include "structure_cluster_portals.h"
#include "collision_object_containment.h"
#include "object_model_transforms.h"
#include "bit_vector.h"
#include "scenery.h"
#include "matrix4x3.h"
#include "collision_bsp_queries.h"
#include "object_datum.h"
#include "object_dispatch.h"
#include "scenario_object_placement.h"
#include "physlib_bsp_shape_owner.h"
#include "physics_model_body_assembly.h"
#include "physlib_tree_shape_key_queries.h"
#include "physics_allocator.h"

#define k_collision_bsp_key_field_bits 8
#define k_collision_bsp_key_bsp_shift 8
#define k_collision_bsp_key_permutation_shift 16
#define k_collision_bsp_key_region_shift 24
#define k_collision_bsp_key_field_mask 0xff

#define k_breakable_surface_structure_dwords (k_breakable_surfaces_state_size / (int)sizeof(dword))

enum
{
	k_model_mapping_none = 0xff,
	k_scenery_key_region_limit = 32
};

struct c_shape_user_base : c_shape_counted_base
{
	dword user_value;
	c_shape_user_base() : user_value(0) {}
};

// The child shape of a key that is not active. It has zero reach and no ray hits.
struct c_physlib_empty_shape : c_shape_user_base
{
	virtual ~c_physlib_empty_shape();
	static void __cdecl operator delete(void *block)
	{
		g_physlib_memory_allocator->release_block((long)block, sizeof(c_physlib_empty_shape),
			k_physlib_shape_memory_tag);
	}
	virtual void *get_type_descriptor() { return ((c_physlib_shape_user_value *)this)->physlib_shape_get_base_type(); }
	virtual long shape_kind();
	virtual void get_bounds(long, long, long) {}
	virtual real reach(long);
	virtual void cast_ray(byte *, long, long);
	virtual void collect_hit(long ray, long body, long collector) { c_physlib_empty_shape::get_bounds(ray, body, collector); }
	// Ignores all three arguments and does nothing. The original's virtual function table
	// puts this function after collect_hit, the last query that shapes share.
	virtual void ignore_three_arguments(long a, long b, long c) { c_physlib_empty_shape::get_bounds(a, b, c); }
};

// Destroys the empty shape. It owns no child shapes.
// @retail 0x1efaf0 deleting
c_physlib_empty_shape::~c_physlib_empty_shape()
{
}

// Identifies an inactive child as the empty shape.
// @retail 0x1efad0
long c_physlib_empty_shape::shape_kind()
{
	return _physlib_shape_type_empty;
}

// Returns zero for the distance the empty shape extends from its origin in any direction.
// @retail 0x1efac0
real c_physlib_empty_shape::reach(long)
{
	return g_math_real_zero;
}

// Reports a miss without touching the ray hit record.
// @retail 0x1efae0
void c_physlib_empty_shape::cast_ray(byte *answer, long, long)
{
	*answer = 0;
}

// Fills the lookup and returns true if the object has both a model and a collision model.
// The lookup holds both models, the selected region permutations and the node transforms.
// If either model is missing, the lookup stays untouched and the function returns false.
// The volatile read is there to match the original's code.
// @retail 0x1efb40
bool s_collision_model_lookup::initialize(long object_handle)
{
	s_object_header_datum *headers = (s_object_header_datum *)g_object_headers->data;
	s_tag_instance *tags = g_tag_instances;
	s_object_common_datum *object = headers[object_handle & k_record_pool_index_mask].object;
	s_object_definition *definition = (s_object_definition *)tags[object->definition_index & k_tag_index_mask].bytes;
	bool result = false;

	if (definition->model_tag_index != NONE)
	{
		s_model_tag_view *model = (s_model_tag_view *)tags[definition->model_tag_index & k_tag_index_mask].bytes;

		if (model->collision_model_index != NONE)
		{
			s_collision_model_regions_view *collision_tag =
				(s_collision_model_regions_view *)tags[model->collision_model_index & k_tag_index_mask].bytes;

			signed char *permutations =
				(signed char *)((byte *)object + *(short volatile const *)&object->region_permutations_offset);
			transform4x3f *node_matrices = (transform4x3f *)((byte *)object + object->node_matrices_offset);

			region_permutations = permutations;
			object_index = object_handle;
			model_tag_data = model;
			found_collision_tag = collision_tag;
			matrices_by_node = node_matrices;
			result = true;
		}
	}

	return result;
}

// Returns the collision BSP selected by the region, permutation and BSP bytes of the key
// from s_collision_model_walk. The low byte selects the node transform and is unused here.
// @retail 0x1efd80
s_bsp3d *collision_model_object_resolve_bsp_key(s_collision_model_lookup *lookup, dword bsp_key)
{
	s_collision_model_region *region = &lookup->found_collision_tag->regions[bsp_key >> k_collision_bsp_key_region_shift];
	s_permutation_physics_shapes *permutation =
		&region->permutations[(bsp_key >> k_collision_bsp_key_permutation_shift) & k_collision_bsp_key_field_mask];

	return &permutation->bsps[(bsp_key >> k_collision_bsp_key_bsp_shift) & k_collision_bsp_key_field_mask].bsp;
}

// Advances to the next collision BSP and returns true if current_bsp points to one.
// The walk finishes the current permutation before trying the next region whose chosen
// permutation has any BSPs. After the last BSP it returns false and sets bsp_key to NONE.
// The key is also NONE before the first BSP.
// @retail 0x1efca0
bool s_collision_model_walk::advance()
{
	long current_region = NONE;
	long current_permutation;
	long next_bsp_index;
	s_permutation_physics_shapes *permutation = NULL;
	bool search_next_region = true;

	// The walk stays in this permutation until its last BSP.
	if (bsp_key != NONE)
	{
		current_region = region_index;
		current_permutation = permutation_index;
		long current_bsp_index = bsp_index;
		permutation = &collision_tag->regions[current_region].permutations[current_permutation];

		if (permutation)
		{
			if (current_bsp_index + 1 < permutation->bsp_count)
			{
				next_bsp_index = current_bsp_index + 1;
				search_next_region = false;
			}
		}
	}

	// Each new region contributes only its chosen permutation.
	if (search_next_region)
	{
		s_collision_model_regions_view *model = collision_tag;
		long count = model->region_count;

		for (;;)
		{
			current_region = current_region == NONE ? 0 : current_region + 1;

			if (current_region >= count)
			{
				current_region = NONE;
				break;
			}

			s_collision_model_region *region = &model->regions[current_region];

			current_permutation = region_permutations[current_region];
			if (current_permutation >= 0 && current_permutation < region->permutation_count)
			{
				permutation = &region->permutations[current_permutation];

				if (permutation->bsp_count > 0)
				{
					next_bsp_index = 0;
					break;
				}
			}
		}
	}

	if (current_region == NONE)
	{
		current_bsp = NULL;
		bsp_key = NONE;
	}
	else
	{
		s_collision_model_bsp_entry *bsp_entry = &permutation->bsps[next_bsp_index];

		// From high byte to low, pack the region, permutation, BSP and node.
		bsp_key = ((((((current_permutation & k_collision_bsp_key_field_mask) |
			(current_region << k_collision_bsp_key_field_bits)) << k_collision_bsp_key_field_bits) |
			(next_bsp_index & k_collision_bsp_key_field_mask)) << k_collision_bsp_key_field_bits) |
			(bsp_entry->node_index & k_collision_bsp_key_field_mask));
		current_bsp = &bsp_entry->bsp;
	}

	return current_bsp != NULL;
}

/* Unsigned views of s_model_region_mapping and s_model_permutation_mapping.
   The iterator checks for 0xff (no mapping) before treating collision indices as signed. */
struct s_collision_permutation_mapping
{
	long name;
	byte flags;
	byte collision_index;
	signed char physics_index;
	byte unknown07;
};
CHECK_SIZE(s_collision_permutation_mapping, sizeof(s_model_permutation_mapping));
CHECK_OFFSET(s_collision_permutation_mapping, collision_index, offsetof(s_model_permutation_mapping, collision_index));

struct s_collision_region_mapping
{
	long name;
	byte collision_index;
	signed char physics_index;
	byte unknown06[2];
	long permutation_count;
	s_collision_permutation_mapping *permutations;
};
CHECK_SIZE(s_collision_region_mapping, sizeof(s_model_region_mapping));
CHECK_OFFSET(s_collision_region_mapping, collision_index, offsetof(s_model_region_mapping, collision_index));
CHECK_OFFSET(s_collision_region_mapping, permutations, offsetof(s_model_region_mapping, permutations));

/* The region mappings of s_model_tag_view. */
struct s_model_collision_mappings
{
	byte fields_before_region_count[offsetof(s_model_tag_view, region_count)];
	long region_count;
	s_collision_region_mapping *regions;
};

/* The permutation chosen for each region of the collision model. */
struct s_collision_permutation_choices
{
	signed char values[k_model_region_limit];
};

/* This view covers the part of s_collision_model_walk set before the first step.
   It stores the collision model's address and the BSP key as longs. It also lets
   initialization copy all the region permutations in one assignment.
   The first call to advance supplies current_bsp. */
struct s_collision_walk_start
{
	long collision_tag;
	s_collision_permutation_choices region_permutations;
	long bsp_key;
};

// Prepares the collision BSP walk by mapping valid choices for the first 16 model regions.
// Unmapped regions and choices are skipped. Without model_tag_data, supply all 16 collision
// choices directly. Without region_permutations, every region uses permutation zero.
// @retail 0x1efbd0
void collision_model_bsp_iterator_initialize(dword collision_tag, s_collision_walk_start *iterator, s_model_collision_mappings *model_tag_data, signed char *region_permutations)
{
	iterator->collision_tag = collision_tag;
	iterator->bsp_key = NONE;

	if (!region_permutations)
	{
		memset(&iterator->region_permutations, 0, sizeof(iterator->region_permutations));
	}
	else if (!model_tag_data)
	{
		iterator->region_permutations = *(s_collision_permutation_choices *)region_permutations;
	}
	else
	{
		long count = k_model_region_limit;
		long i;

		if (model_tag_data->region_count <= k_model_region_limit)
		{
			count = model_tag_data->region_count;
		}

		memset(&iterator->region_permutations, k_model_mapping_none, sizeof(iterator->region_permutations));

		for (i = 0; i < count; i++)
		{
			s_collision_region_mapping *region = &model_tag_data->regions[i];
			long permutation_index = region_permutations[i];

			if (region->collision_index != k_model_mapping_none && permutation_index >= 0 && permutation_index < region->permutation_count)
			{
				s_collision_permutation_mapping *permutation = &region->permutations[permutation_index];

				if (permutation->collision_index != k_model_mapping_none)
				{
					iterator->region_permutations.values[(signed char)region->collision_index] = permutation->collision_index;
				}
			}
		}
	}
}

/* A level shape key holds the kind in the top 3 bits and the index in the low 16.
   kind 1  structure BSP surface
   kind 2  whole geometry instance
   kind 3  scenery with a physics model, indexed in g_physlib_scenery_map
   kind 4  scenery with a collision model only, indexed in the same map
   kind 5  geometry instance with the surface index in the middle 13 bits
   Scenery uses those 13 bits for the region (low 5) and permutation (high 8). */

/* Returns true if the child named by the key is active. Whole instances always count.
   Breakable surfaces must be intact. Scenery needs a mapped object with the selected permutation and no
   pending deletion. The owner is unused. */
// @retail 0x1ef3e0
bool physlib_surface_key_is_active(void const *owner, dword key)
{
	bool result = true;
	long key_index = key & k_level_key_index_mask;
	long key_part = (key >> k_level_key_part_shift) & k_level_key_part_mask;
	switch (key >> k_level_key_kind_shift)
	{
	case _level_key_kind_instance_surface:
		{
			s_structure_bsp_tag *loaded_section = g_loaded_level_section;
			s_collision_bsp_surface_view *surface = &loaded_section->instance_definitions[
				loaded_section->instances[key_index].definition_index].bsp.surfaces[key_part];
			if ((surface->flags & (int)k_surface_breakable_flag) &&
				!(byte)breakable_surface_is_intact(key_index, surface->breakable_index))
			{
				result = false;
			}
		}
		break;
	case _level_key_kind_structure_surface:
		{
			s_collision_bsp_surface_view *surface = &g_structure_collision_bsp->surfaces[key_index];
			if (surface->flags & (int)k_surface_breakable_flag)
			{
				// Each structure has 256 intact bits. A single word index across rows
				// keeps the original address calculation for this unaligned load.
				// The unsigned byte promotes to 0 through 255, so the original NONE check always passes.
				long bit = surface->breakable_index;
				if (bit != NONE &&
					!(((dword *)g_breakable_surface_state->structure_bits)[
						g_scenario_loaded_structure * k_breakable_surface_structure_dwords + (bit >> k_bit_vector_dword_shift)] &
						(1 << (bit & k_bit_vector_dword_mask))))
				{
					result = false;
				}
			}
		}
		break;
	case _level_key_kind_instance:
		break;
	case _level_key_kind_physics_scenery:
	case _level_key_kind_collision_scenery:
		{
			long scenery_object_index = g_physlib_scenery_map[key_index];
			if (scenery_object_index == NONE)
			{
				result = false;
			}
			else
			{
				s_object_header_datum *header =
					&((s_object_header_datum *)g_object_headers->data)[scenery_object_index & k_record_pool_index_mask];
				if (header->flags & (int)k_object_header_pending_deletion)
				{
					result = false;
				}
				else
				{
					long region = key_part & k_scenery_key_region_mask;
					__assume(region < k_scenery_key_region_limit);
					s_object_common_datum *object = header->object;
					signed char *region_permutations = (signed char *)object + object->region_permutations_offset;
					__assume(region_permutations != NULL);
					if (region_permutations[region] != ((key_part >> k_scenery_key_permutation_shift) & k_scenery_key_permutation_mask))
					{
						result = false;
					}
				}
			}
		}
		break;
	default:
		__assume(0);
	}
	return result;
}

// Removes inactive surface and scenery keys in place, preserving the order of the remaining keys.
// @retail 0x1eece0
void physlib_bsp_filter_surface_keys(s_surface_key_array *array, void *owner)
{
	long index = 0;
	if (array->count > 0)
	{
		do
		{
			if (!physlib_surface_key_is_active(&((c_physlib_level_tree_shape *)owner)->level_collection, array->keys[index]))
			{
				array->count--;
				for (long i = index; i < array->count; i++)
				{
					array->keys[i] = array->keys[i + 1];
				}
				index--;
			}
		} while (++index < array->count);
	}
}

// Tells whether the object supplies a physics model and its transforms.
PRIVATE inline bool surface_object_has_physics(long object_index)
{
	s_physics_node_matrices info;
	return object_model_bind_transforms(&info, object_index);
}

// Returns the next scenery permutation that can supply a collision shape, visible or not.
// position and the result encode region and permutation as in a level key. NONE starts and ends the search.
// With a physics model, the level of the permutation's first body must exceed k_maximum_low_body_level.
// The physics model gives each body its level. For objects with a physics component, its highest body level
// supplies a missing obstacle priority. Actors also ignore a crate whose bodies are all at or below that limit.
// Without a physics model, both the region and permutation must map to the collision model.
// @retail 0x1ef500
long physlib_scenery_next_collision_permutation(long object_index, long position)
{
	long region_index;
	long choice_index;
	long result = NONE;
	if (position == NONE)
	{
		region_index = 0;
		choice_index = NONE;
	}
	else
	{
		region_index = position & k_scenery_key_region_mask;
		choice_index = (position >> k_scenery_key_permutation_shift) & k_scenery_key_permutation_mask;
	}
	// For a physics model, follow both mappings and check the level of the first body.
	if (surface_object_has_physics(object_index))
	{
		s_physics_node_matrices transforms;
		object_model_bind_transforms(&transforms, object_index);
		s_model_tag_view *model = transforms.model;
		s_physics_model_tag *physics_model = transforms.physics_model_data;
		for (; result == NONE && region_index < model->region_count; ++region_index)
		{
			s_model_region_mapping *region = &model->region_mappings[region_index];
			if (region->physics_index != NONE)
			{
				for (++choice_index; result == NONE && choice_index < region->permutation_count; ++choice_index)
				{
					s_model_permutation_mapping *choice = &region->permutations[choice_index];
					if (choice->physics_index != NONE)
					{
						s_physics_model_region *regions = physics_model->regions;
						s_physics_model_permutation *permutations = regions[region->physics_index].permutations;
						s_physics_model_permutation *permutation = &permutations[choice->physics_index];
						if (permutation->body_count > 0)
						{
							long body_index = permutation->body_indices[0];
							s_physics_rigid_body *bodies = physics_model->rigid_bodies;
							if (bodies[body_index].level > k_maximum_low_body_level)
							{
								result = region_index | (choice_index << k_scenery_key_permutation_shift);
							}
						}
					}
				}
			}
			choice_index = NONE;
		}
	}
	else
	{
		// Without a physics model, a collision mapping for both the region and its permutation suffices.
		s_object_common_datum *object = ((s_object_header_datum *)g_object_headers->data)[object_index & k_record_pool_index_mask].object;
		s_object_definition *definition = (s_object_definition *)g_tag_instances[object->definition_index & k_tag_index_mask].bytes;
		s_model_tag_view *model = (s_model_tag_view *)g_tag_instances[definition->model_tag_index & k_tag_index_mask].bytes;
		for (; result == NONE && region_index < model->region_count; ++region_index)
		{
			s_model_region_mapping *region = &model->region_mappings[region_index];
			if (region->collision_index != NONE)
			{
				for (++choice_index; result == NONE && choice_index < region->permutation_count; ++choice_index)
				{
					if (region->permutations[choice_index].collision_index != NONE)
					{
						result = region_index | (choice_index << k_scenery_key_permutation_shift);
						break;
					}
				}
			}
			choice_index = NONE;
		}
	}
	return result;
}

// Counts eligible scenery permutations, visible or not. The object must be in a cluster.
// Without a physics model, every choice in every mapped region must map to a collision
// permutation with exactly one BSP tree, or the count is zero.
// @retail 0x1ef8d0
long physlib_scenery_count_collision_permutations(long object_index)
{
	long count = 0;
	if (scenery_has_collision_surfaces(object_index))
	{
		s_object_common_datum *object = ((s_object_header_datum *)g_object_headers->data)[object_index & k_record_pool_index_mask].object;
		s_object_definition *definition = (s_object_definition *)g_tag_instances[object->definition_index & k_tag_index_mask].bytes;
		s_model_tag_view *model = (s_model_tag_view *)g_tag_instances[definition->model_tag_index & k_tag_index_mask].bytes;
		if (model->region_count > 0)
		{
			long position = physlib_scenery_next_collision_permutation(object_index, NONE);
			while (position != NONE)
			{
				++count;
				position = physlib_scenery_next_collision_permutation(object_index, position);
			}
		}
	}
	return count;
}

// Returns the number of scenery placements in the scenario, including those with no mapped object.
static __forceinline long scenery_placement_count()
{
	short offset = g_object_type_definition_table[_object_kind_scenery]->scenario_datums_offset;
	// The object type supplies the offset of the placement block, which starts with its count.
	return ((s_scenario_block *)((byte *)g_scenario + offset))->count;
}

// Returns true if the entry in g_physlib_scenery_map names an object in a cluster
// (a section of the level) with an eligible collision permutation, selected or not.
static __forceinline bool surface_object_has_choices(long index, long *objects, s_record_pool *pool)
{
	long object_index = objects[index];
	return object_index != NONE && physlib_scenery_count_collision_permutations(object_index) &&
		((s_object_header_datum *)pool->data)[objects[index] & k_record_pool_index_mask].cluster_index != NONE;
}

// Returns the next slot of g_physlib_scenery_map whose object is in a cluster and has an eligible collision
// permutation. Pass NONE to start at slot zero. Returns NONE at the end.
// @retail 0x1ef810
long physlib_bsp_find_next_scenery(long index)
{
	long *objects = g_physlib_scenery_map;
	s_record_pool *pool = g_object_headers;
	++index;
	if (index < scenery_placement_count())
	{
		long next = index + 1;
		while (!surface_object_has_choices(index, objects, pool))
		{
			if (next >= scenery_placement_count())
			{
				break;
			}
			++index;
			++next;
		}
	}
	if (index >= scenery_placement_count() || !surface_object_has_choices(index, objects, pool))
	{
		index = NONE;
	}
	return index;
}

/* Returns the key after an existing structure surface, whole instance or scenery permutation.
   The walk visits these groups in order and skips instances without surfaces. Only the last
   structure surface is checked for the exclusion flag. Tree queries can expand small enough
   instances into individual surface keys. Do not pass those keys to this function.
   This walk skips the activity test. NONE ends the walk and cannot start it. */
// @retail 0x1ef6d0
dword c_physlib_level_surface_collection::next_key(dword key) const
{
	s_bsp3d *collision_tree = g_structure_collision_bsp;
	long count = collision_tree->surface_count;
	if (collision_tree->surface_count > 0)
	{
		s_collision_bsp_surface_view const *last_surface = &collision_tree->surfaces[collision_tree->surface_count - 1];
		if (last_surface->flags & k_collision_surface_excluded_flag)
		{
			--count;
		}
	}
	long *scenery_map = g_physlib_scenery_map;
	long index = key & k_level_key_index_mask;
	long position = (key >> k_level_key_part_shift) & k_level_key_part_mask;
	long kind = key >> k_level_key_kind_shift;
	if (kind == _level_key_kind_structure_surface)
	{
		if (index < count - 1)
		{
			return (index + 1) | k_level_key_structure_surface_bits;
		}
		index = NONE;
	}
	// One key covers all the surfaces of an instance.
	if (kind == _level_key_kind_structure_surface || kind == _level_key_kind_instance)
	{
		s_structure_bsp_tag *loaded_section = g_loaded_level_section;
		if (loaded_section->instance_count > 0)
		{
			for (; index < loaded_section->instance_count - 1; ++index)
			{
				s_structure_instance_definition *definition =
					&loaded_section->instance_definitions[loaded_section->instances[index + 1].definition_index];
				if (definition->bsp.surface_count > 0)
				{
					return (index + 1) | k_level_key_instance_bits;
				}
			}
		}
		index = NONE;
	}
	// The current scenery object's remaining permutations come first.
	long object_index;
	long next_position = NONE;
	if (index != NONE)
	{
		object_index = scenery_map[index];
		if (object_index != NONE)
		{
			next_position = physlib_scenery_next_collision_permutation(object_index, position);
		}
	}
	if (next_position == NONE)
	{
		index = physlib_bsp_find_next_scenery(index);
		if (index != NONE)
		{
			object_index = scenery_map[index];
			next_position = physlib_scenery_next_collision_permutation(object_index, NONE);
		}
	}
	// The key records which model supplies the scenery shape.
	if (index != NONE)
	{
		s_physics_node_matrices transforms;
		long next_kind = object_model_bind_transforms(&transforms, object_index) ?
			_level_key_kind_physics_scenery : _level_key_kind_collision_scenery;
		return (((next_kind << k_level_key_part_bits) | next_position) << k_level_key_part_shift) | index;
	}
	return (dword)NONE;
}

#include <new>

// Builds the empty shape in the caller's storage.
c_physlib_object_base *surface_empty_shape(void *storage)
{
	return new (storage) c_physlib_empty_shape;
}

// Clears the answer byte to report no ray hit. The hit record stays untouched.
// It uses the code of c_physlib_empty_shape::cast_ray to match the original's code.
void c_shape_contact_listener::cast_ray(byte *answer, long ray, long hit)
{
	((c_physlib_empty_shape *)this)->c_physlib_empty_shape::cast_ray(answer, ray, hit);
}
