// @flags /O2 /Gr
// The level's physics shape uses keys to identify surfaces, geometry instances and scenery.
// These routines enumerate children, check which are active and walk an object's collision BSPs.
// A BSP divides space with planes for collision tests. A permutation is a choice of geometry for one model region.
// An inactive key gives the empty shape defined below.
// Start at havok_surface_key_is_active for the activity test.
#include "object_kinds.h"
#include "object_lifecycle.h"
#include "collision_flags.h"
#include "havok_shape_type_names.h"
#include <string.h>
#include "havok_object_base.h"
#include "collision_model_shapes.h"
#include "collision_model_lookup.h"
#include "object_tag_definitions.h"
#include "model_tag.h"
#include "layout_checks.h"
#include "base_definitions.h"
#include "globals.h"
#include "havok_bsp_surface_keys.h"
#include "havok_bsp_rigid_body.h"
#include "shape_user_value.h"
#include "shape_contact_listener.h"
#include "breakable_surface_groups.h"
#include "breakable_surface_state.h"
#include "havok_scenery_map.h"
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
#include "havok_bsp_shape_owner.h"
#include "physics_model_body_assembly.h"
#include "havok_tree_shape_key_queries.h"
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
struct c_havok_empty_shape : c_shape_user_base
{
	virtual ~c_havok_empty_shape();
	static void __cdecl operator delete(void *block)
	{
		g_havok_memory_allocator->release_block((long)block, sizeof(c_havok_empty_shape), _havok_memory_tag_shape);
	}
	virtual void *get_type_descriptor() { return ((c_havok_shape_user_value *)this)->havok_shape_get_base_type(); }
	virtual long shape_kind();
	virtual void get_bounds(long, long, long) {}
	virtual real reach(long);
	virtual void cast_ray(byte *, long, long);
	virtual void collect_hit(long ray, long body, long collector) { c_havok_empty_shape::get_bounds(ray, body, collector); }
	// Ignores all three arguments and does nothing. The original's virtual function table
	// puts this function after collect_hit, the last query that shapes share.
	virtual void ignore_three_arguments(long a, long b, long c) { c_havok_empty_shape::get_bounds(a, b, c); }
};

// Destroys the empty shape. It owns no child shapes.
// @retail 0x1efaf0 deleting
c_havok_empty_shape::~c_havok_empty_shape()
{
}

// Identifies an inactive child as the empty shape.
// @retail 0x1efad0
long c_havok_empty_shape::shape_kind()
{
	return _havok_shape_type_empty;
}

// Returns zero for the distance the empty shape extends from its origin in any direction.
// @retail 0x1efac0
real c_havok_empty_shape::reach(long)
{
	return g_math_real_zero;
}

// Reports a miss without touching the ray hit record.
// @retail 0x1efae0
void c_havok_empty_shape::cast_ray(byte *answer, long, long)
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
			s_collision_model_regions_view *collision_model =
				(s_collision_model_regions_view *)tags[model->collision_model_index & k_tag_index_mask].bytes;

			void *permutations = (byte *)object + *(short volatile const *)&object->region_permutations_offset;
			void *node_matrices = (byte *)object + object->node_matrices_offset;

			region_permutations = permutations;
			object_index = object_handle;
			model_tag_data = model;
			collision_model_definition = collision_model;
			matrices_by_node = node_matrices;
			result = true;
		}
	}

	return result;
}

// Returns the collision BSP selected by the region, permutation and BSP bytes of the key
// from s_collision_model_walk. The low byte selects the node transform and is unused here.
// @retail 0x1efd80
void *collision_model_object_resolve_bsp_key(s_collision_model_lookup *lookup, dword bsp_key)
{
	s_collision_model_region *region = &lookup->collision_model_definition->regions[bsp_key >> k_collision_bsp_key_region_shift];
	s_permutation_physics_shapes *permutation =
		&region->permutations[(bsp_key >> k_collision_bsp_key_permutation_shift) & k_collision_bsp_key_field_mask];

	return permutation->bsps[(bsp_key >> k_collision_bsp_key_bsp_shift) & k_collision_bsp_key_field_mask].data;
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
		permutation = &collision_model->regions[current_region].permutations[current_permutation];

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
		s_collision_model_regions_view *model = collision_model;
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
		current_bsp = bsp_entry->data;
	}

	return current_bsp != NULL;
}

/* Unsigned views of s_model_region_mapping and s_model_permutation_mapping.
   The collision iterator compares each index with 0xff before treating it as signed. */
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
	long collision_model;
	s_collision_permutation_choices region_permutations;
	long bsp_key;
};

// Prepares s_collision_model_walk to visit the collision BSPs for the chosen permutations.
// With both inputs present, it maps the choices of up to 16 model regions to collision
// regions and skips unmapped regions. Without model_tag_data, region_permutations already
// refer to collision permutations. Without region_permutations, the iterator starts with
// permutation zero in every region.
// @retail 0x1efbd0
void collision_model_bsp_iterator_initialize(dword collision_model, s_collision_walk_start *iterator, s_model_collision_mappings *model_tag_data, signed char *region_permutations)
{
	iterator->collision_model = collision_model;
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

/* A key names a child of the level's shape (c_havok_level_surface_collection). Its top three bits are the kind, the low
   16 bits an index, and the 13 bits between them name a part of the thing at that index:
   kind 1  a surface of the structure BSP
   kind 2  a whole instance of the level's geometry
   kind 3  scenery with a physics model; the index is its place in g_havok_scenery_map
   kind 4  scenery with a collision model only, by the same index
   kind 5  one surface of an instance of the geometry; the 13 bits are the surface
   For scenery the 13 bits are the region of its model (5 bits) and above them the permutation (8 bits). */

/* Returns true if the child named by the key is active. Whole instances always count.
   Breakable surfaces must be intact. Scenery needs a mapped object with the selected permutation and no
   pending deletion. The owner is unused. */
// @retail 0x1ef3e0
bool havok_surface_key_is_active(void const *owner, dword key)
{
	bool result = true;
	long key_index = key & k_level_key_index_mask;
	long key_part = (key >> k_level_key_part_shift) & k_level_key_part_mask;
	switch (key >> k_level_key_kind_shift)
	{
	case _level_key_kind_instance_surface:
		{
			s_structure_bsp_tag *structure_bsp = g_loaded_level_section;
			s_collision_bsp_surface_view *surface = &structure_bsp->instance_definitions[
				structure_bsp->instances[key_index].definition_index].bsp.surfaces[key_part];
			if ((surface->flags & (int)k_surface_breakable_flag) &&
				!(byte)breakable_surface_is_intact(key_index, surface->breakable_index))
			{
				result = false;
			}
		}
		break;
	case _level_key_kind_structure_surface:
		{
			s_collision_bsp_surface_view *surface = &((s_bsp3d *)g_structure_collision_bsp)->surfaces[key_index];
			if (surface->flags & (int)k_surface_breakable_flag)
			{
				// Each structure has 256 intact bits. A single word index across rows
				// keeps the original address calculation for this unaligned load.
				// The unsigned byte promotes to 0 through 255, so the original NONE check always passes.
				long bit = surface->breakable_index;
				if (bit != NONE &&
					!(((dword *)((s_breakable_surface_state *)g_breakable_surface_state)->structure_bits)[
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
			long scenery_object_index = g_havok_scenery_map[key_index];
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
void havok_bsp_filter_surface_keys(s_surface_key_array *array, void *owner)
{
	long index = 0;
	if (array->count > 0)
	{
		do
		{
			if (!havok_surface_key_is_active(&((c_havok_level_tree_shape *)owner)->level_collection, array->keys[index]))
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

// Returns the next scenery permutation that can supply a collision shape, whether or not the object shows it now.
// position and the result hold the region and permutation as the middle 13 bits of a level key do. NONE starts
// the search and marks its end.
// With a physics model, the permutation's first body must have a level above k_maximum_low_body_level. The level
// ranks how much of an obstacle a body is. Without a physics model, the region and the permutation must both map
// to the collision model.
// @retail 0x1ef500
long havok_scenery_next_collision_permutation(long object_index, long position)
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
	// For a physics model, follow both mappings and check the first body's obstacle level.
	if (surface_object_has_physics(object_index))
	{
		s_physics_node_matrices transforms;
		object_model_bind_transforms(&transforms, object_index);
		s_model_tag_view *model = transforms.model;
		s_shape_block_table *physics_model = (s_shape_block_table *)transforms.physics_model_data;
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

// Counts eligible scenery permutations, including those the object does not currently display.
// Scenery without collision surfaces contributes none.
// @retail 0x1ef8d0
long havok_scenery_count_collision_permutations(long object_index)
{
	long count = 0;
	if (scenery_has_collision_surfaces(object_index))
	{
		s_object_common_datum *object = ((s_object_header_datum *)g_object_headers->data)[object_index & k_record_pool_index_mask].object;
		s_object_definition *definition = (s_object_definition *)g_tag_instances[object->definition_index & k_tag_index_mask].bytes;
		s_model_tag_view *model = (s_model_tag_view *)g_tag_instances[definition->model_tag_index & k_tag_index_mask].bytes;
		if (model->region_count > 0)
		{
			long position = havok_scenery_next_collision_permutation(object_index, NONE);
			while (position != NONE)
			{
				++count;
				position = havok_scenery_next_collision_permutation(object_index, position);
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

// Tells whether a place in g_havok_scenery_map has an object that supplies a shape
// and lies in a cluster (a section of the level).
static __forceinline bool surface_object_has_choices(long index, long *objects, s_record_pool *pool)
{
	long object_index = objects[index];
	return object_index != NONE && havok_scenery_count_collision_permutations(object_index) &&
		((s_object_header_datum *)pool->data)[objects[index] & k_record_pool_index_mask].cluster_index != NONE;
}

// Finds the next place in g_havok_scenery_map after index whose object supplies a shape and lies in a
// cluster, or NONE.
// @retail 0x1ef810
long havok_bsp_find_next_scenery(long index)
{
	long *objects = g_havok_scenery_map;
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
dword c_havok_level_surface_collection::next_key(dword key) const
{
	// The global uses a forward declaration. s_bsp3d names the surface count and array.
	s_bsp3d *collision_bsp = (s_bsp3d *)g_structure_collision_bsp;
	long count = collision_bsp->surface_count;
	if (collision_bsp->surface_count > 0)
	{
		s_collision_bsp_surface_view const *last_surface = &collision_bsp->surfaces[collision_bsp->surface_count - 1];
		if (last_surface->flags & k_collision_surface_excluded_flag)
		{
			--count;
		}
	}
	long *scenery_map = g_havok_scenery_map;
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
		s_structure_bsp_tag *structure_bsp = g_loaded_level_section;
		if (structure_bsp->instance_count > 0)
		{
			for (; index < structure_bsp->instance_count - 1; ++index)
			{
				s_structure_instance_definition *definition =
					&structure_bsp->instance_definitions[structure_bsp->instances[index + 1].definition_index];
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
			next_position = havok_scenery_next_collision_permutation(object_index, position);
		}
	}
	if (next_position == NONE)
	{
		index = havok_bsp_find_next_scenery(index);
		if (index != NONE)
		{
			object_index = scenery_map[index];
			next_position = havok_scenery_next_collision_permutation(object_index, NONE);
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
c_havok_object_base *surface_empty_shape(void *storage)
{
	return new (storage) c_havok_empty_shape;
}

// Clears the answer byte to report no ray hit. The hit record stays untouched.
// It uses the code of c_havok_empty_shape::cast_ray to match the original's code.
void c_shape_contact_listener::clear_hit(byte *answer, long ray, long hit)
{
	((c_havok_empty_shape *)this)->c_havok_empty_shape::cast_ray(answer, ray, hit);
}
