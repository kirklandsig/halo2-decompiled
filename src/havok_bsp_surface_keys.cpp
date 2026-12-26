// @flags /O2 /Gr
// The level's physics shape uses keys to identify surfaces, geometry instances and scenery.
// These routines enumerate children, check which are active and walk an object's collision BSPs.
#include "object_kinds.h"
#include <string.h>
#include "havok_object_base.h"
#include "collision_model_lookup.h"
#include "object_tag_definitions.h"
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
#include "scenery.h"
#include "matrix4x3.h"
#include "collision_bsp_queries.h"
#include "object_datum.h"
#include "havok_bsp_shape_owner.h"
#include "physics_model_body_assembly.h"

#define k_datum_index_mask 0xffff

#define k_collision_bsp_key_field_bits 8
#define k_collision_bsp_key_bsp_shift 8
#define k_collision_bsp_key_permutation_shift 16
#define k_collision_bsp_key_region_shift 24
#define k_collision_bsp_key_field_mask 0xff

#define k_level_key_index_mask 0xffff
#define k_level_key_part_shift 16
#define k_level_key_part_bits 13
#define k_level_key_part_mask 0x1fff
#define k_level_key_kind_shift 29
#define k_level_key_structure_surface_bits 0x20000000
#define k_level_key_instance_bits 0x40000000

#define k_scenery_key_region_mask 31
#define k_scenery_key_permutation_shift 5
#define k_scenery_key_permutation_mask 0xff

#define k_collision_surface_breakable_flag 8
#define k_collision_surface_excluded_flag 0x10
#define k_breakable_surface_structure_dwords 8
#define k_object_header_pending_deletion_flag 0x10

enum e_havok_memory_tag
{
	_havok_memory_tag_shape = 0x22
};

enum e_havok_shape_kind
{
	_havok_shape_kind_empty = 0x1b
};

enum e_level_key_kind
{
	_level_key_kind_structure_surface = 1,
	_level_key_kind_instance = 2,
	_level_key_kind_physics_scenery = 3,
	_level_key_kind_collision_scenery = 4,
	_level_key_kind_instance_surface = 5
};

enum
{
	k_maximum_model_regions = 16,
	k_model_mapping_none = 0xff,
	k_scenery_key_region_limit = 32
};

struct c_shape_user_base : c_shape_counted_base
{
	dword user_value;
	c_shape_user_base() : user_value(0) {}
};

// Missing surfaces use an empty shape with zero reach and no ray hits.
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
	virtual void slot_9(long a, long b, long c) { c_havok_empty_shape::get_bounds(a, b, c); }
	virtual void slot_10(long a, long b, long c) { c_havok_empty_shape::get_bounds(a, b, c); }
};

// @retail 0x1efaf0 deleting
c_havok_empty_shape::~c_havok_empty_shape()
{
}

// @retail 0x1efad0
long c_havok_empty_shape::shape_kind()
{
	return _havok_shape_kind_empty;
}

// @retail 0x1efac0
real c_havok_empty_shape::reach(long)
{
	return g_math_real_zero;
}

// @retail 0x1efae0
void c_havok_empty_shape::cast_ray(byte *answer, long, long)
{
	*answer = 0;
}

/* The data of a tag. The definition of an object has its model at model_index, and a model has its collision
   model at bsp_tag_index. */
struct s_tag_ref_data
{
	byte unknown00[0xc];
	long bsp_tag_index;
	byte unknown10[0x38 - 0x10];
	long model_index;
};

struct s_tag_instance_view
{
	byte unknown00[8];
	s_tag_ref_data *data;
	byte unknown0c[4];
};

struct s_object_view
{
	long tag_index;
	byte unknown04[0x116 - 4];
	short node_matrices_offset;
	byte unknown118[2];
	short region_permutations_offset;
};

struct s_object_header_view
{
	byte unknown00[8];
	s_object_view *object;
};

// Finds the object's model, collision model, selected region permutations and node transforms. Leaves the lookup
// untouched if either model is missing. The volatile read is there to match the original's code.
// @retail 0x1efb40
bool s_collision_model_lookup::initialize(long object_handle)
{
	s_object_header_view *headers = (s_object_header_view *)g_object_headers->data;
	s_tag_instance_view *tags = (s_tag_instance_view *)g_tag_instances;
	s_object_view *object = headers[object_handle & k_datum_index_mask].object;
	s_tag_ref_data *definition = tags[object->tag_index & k_datum_index_mask].data;
	bool result = false;

	if (definition->model_index != NONE)
	{
		s_tag_ref_data *model = tags[definition->model_index & k_datum_index_mask].data;

		if (model->bsp_tag_index != NONE)
		{
			s_tag_ref_data *collision_model = tags[model->bsp_tag_index & k_datum_index_mask].data;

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

/* The collision model tag (s_table): its regions (s_group), their permutations (s_sub) and the BSPs of those
   (s_item). node_index is the node that a BSP moves with. */
struct s_item
{
	signed char node_index;
	byte unknown01[3];
	byte data[0x40];
};

struct s_sub
{
	long unknown00;
	long count;
	s_item *items;
	long unknown0c;
	long unknown10;
};

struct s_group
{
	long unknown00;
	long count;
	s_sub *subs;
};

struct s_table
{
	byte unknown00[0x1c];
	long count;
	s_group *groups;
};

/* The table pointer occupies the same slot as collision_model_definition in s_collision_model_lookup. */
struct s_table_holder
{
	byte unknown00[8];
	s_table *table;
};

// Returns the collision BSP at a position of s_collision_model_walk. The lowest byte, the node, is not needed for that.
// @retail 0x1efd80
void *collision_model_object_resolve_bsp_key(s_table_holder *holder, dword bsp_key)
{
	s_group *region = &holder->table->groups[bsp_key >> k_collision_bsp_key_region_shift];
	s_sub *permutation =
		&region->subs[(bsp_key >> k_collision_bsp_key_permutation_shift) & k_collision_bsp_key_field_mask];

	return permutation->items[(bsp_key >> k_collision_bsp_key_bsp_shift) & k_collision_bsp_key_field_mask].data;
}

// Goes to the next BSP of the permutation, or to the first one of the next region whose chosen permutation
// has any. Returns false after the last BSP; bsp_key is NONE then, as it is before the first.
// @retail 0x1efca0
bool s_collision_model_walk::advance()
{
	long current_region = NONE;
	long current_permutation;
	long next_bsp_index;
	s_sub *permutation = NULL;
	bool search_next_region = true;

	if (bsp_key != NONE)
	{
		current_region = region_index;
		current_permutation = permutation_index;
		long current_bsp_index = bsp_index;
		permutation = &collision_model->groups[current_region].subs[current_permutation];

		if (permutation)
		{
			if (current_bsp_index + 1 < permutation->count)
			{
				next_bsp_index = current_bsp_index + 1;
				search_next_region = false;
			}
		}
	}

	if (search_next_region)
	{
		s_table *model = collision_model;
		long count = model->count;

		for (;;)
		{
			current_region = current_region == NONE ? 0 : current_region + 1;

			if (current_region >= count)
			{
				current_region = NONE;
				break;
			}

			s_group *region = &model->groups[current_region];

			current_permutation = region_permutations[current_region];
			if (current_permutation >= 0 && current_permutation < region->count)
			{
				permutation = &region->subs[current_permutation];

				if (permutation->count > 0)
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
		s_item *bsp_entry = &permutation->items[next_bsp_index];

		// From high byte to low, pack the region, permutation, BSP and node.
		bsp_key = ((((((current_permutation & k_collision_bsp_key_field_mask) |
			(current_region << k_collision_bsp_key_field_bits)) << k_collision_bsp_key_field_bits) |
			(next_bsp_index & k_collision_bsp_key_field_mask)) << k_collision_bsp_key_field_bits) |
			(bsp_entry->node_index & k_collision_bsp_key_field_mask));
		current_bsp = bsp_entry->data;
	}

	return current_bsp != NULL;
}

/* The regions of a model (s_mix_entry) and their permutations (s_mix_item). id is the region of the collision
   model that belongs to the region, and value the permutation there; 0xff stands for none. */
struct s_mix_item
{
	byte unknown00[5];
	byte value;
	byte unknown06[2];
};

struct s_mix_entry
{
	byte unknown00[4];
	byte id;
	byte unknown05[3];
	long count;
	s_mix_item *items;
};

struct s_mix_source
{
	byte unknown00[0x70];
	long count;
	s_mix_entry *entries;
};

struct s_mix_values
{
	signed char values[k_maximum_model_regions];
};

/* The first fields of s_collision_model_walk. values holds one selected permutation per collision region.
   The first call to advance supplies current_bsp. */
struct s_mix_output
{
	long collision_model;
	s_mix_values values;
	long bsp_key;
};

// Maps the selected permutations of up to 16 model regions to collision regions for s_collision_model_walk.
// Unmapped regions are skipped. Without model_tag_data, region_permutations already refer to collision permutations.
// Without region_permutations, the iterator starts with permutation zero in every region.
// @retail 0x1efbd0
void collision_model_bsp_iterator_initialize(dword collision_model, s_mix_output *iterator, s_mix_source *model_tag_data, signed char *region_permutations)
{
	iterator->collision_model = collision_model;
	iterator->bsp_key = NONE;

	if (!region_permutations)
	{
		memset(&iterator->values, 0, sizeof(iterator->values));
	}
	else if (!model_tag_data)
	{
		iterator->values = *(s_mix_values *)region_permutations;
	}
	else
	{
		long count = k_maximum_model_regions;
		long i;

		if (model_tag_data->count <= k_maximum_model_regions)
		{
			count = model_tag_data->count;
		}

		memset(&iterator->values, k_model_mapping_none, sizeof(iterator->values));

		for (i = 0; i < count; i++)
		{
			s_mix_entry *region = &model_tag_data->entries[i];
			long permutation_index = region_permutations[i];

			if (region->id != k_model_mapping_none && permutation_index >= 0 && permutation_index < region->count)
			{
				s_mix_item *permutation = &region->items[permutation_index];

				if (permutation->value != k_model_mapping_none)
				{
					iterator->values.values[(signed char)region->id] = permutation->value;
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

/* A collision surface. Bit 3 of flags marks a breakable surface, and bit is its number. */
struct s_surface_flags
{
	byte field_0[4];
	byte flags;
	byte bit;
	byte field_6[2];
};

/* The structure's collision BSP supplies the list of surfaces. */
struct s_surface_list
{
	byte field_0[0x28];
	long count;
	s_surface_flags *surfaces;
};

/* The tag of the structure BSP (s_surface_globals) with the definitions of its geometry (s_surface_owner) and
   their instances. */
struct s_surface_owner
{
	byte field_0[0x9c];
	s_surface_flags *surfaces;
	byte field_a0[0xc8 - 0xa0];
};

struct s_surface_instance
{
	byte field_0[0x34];
	short owner;
	byte field_36[0x58 - 0x36];
};

struct s_surface_globals
{
	byte field_0[0x13c];
	s_surface_owner *owners;
	long count;
	s_surface_instance *instances;
};

struct s_surface_object_header
{
	short salt;
	byte flags;
	byte type;
	byte field_4[4];
	s_object_view *object;
};

/* Whole instances always count. Breakable surfaces must be intact. Scenery needs a mapped object
   with the selected permutation and no pending deletion. The owner is unused. */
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
			s_surface_globals *structure_bsp = (s_surface_globals *)g_loaded_level_section;
			s_surface_flags *surface = &structure_bsp->owners[structure_bsp->instances[key_index].owner].surfaces[key_part];
			if ((surface->flags & k_collision_surface_breakable_flag) && !(byte)breakable_surface_is_intact(key_index, surface->bit))
			{
				result = false;
			}
		}
		break;
	case _level_key_kind_structure_surface:
		{
			s_surface_flags *surface = &((s_surface_list *)g_structure_collision_bsp)->surfaces[key_index];
			if (surface->flags & k_collision_surface_breakable_flag)
			{
				// After the first byte, g_breakable_surface_state holds 256 bits per structure.
				long bit = surface->bit;
				if (bit != NONE &&
					!(((dword *)(g_breakable_surface_state + 1))[
						g_scenario_loaded_structure * k_breakable_surface_structure_dwords + (bit >> 5)] &
						(1 << (bit & 31))))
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
				s_surface_object_header *header =
					&((s_surface_object_header *)g_object_headers->data)[scenery_object_index & k_datum_index_mask];
				if (header->flags & k_object_header_pending_deletion_flag)
				{
					result = false;
				}
				else
				{
					long region = key_part & k_scenery_key_region_mask;
					__assume(region < k_scenery_key_region_limit);
					s_object_view *object = header->object;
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

struct s_surface_key_array
{
	dword *keys;
	long count;
};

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

/* A view of the result of object_model_bind_transforms. The model pointer is at model_references + 8.
   Despite its name, node_indices points to the physics model's tag data. */
struct s_physics_node_matrices
{
	byte unknown00[8];
	transform4x3f root_matrix;
	byte model_references[0x48 - 0x3c];
	short *node_indices;
	byte unknown4c[4];
	transform4x3f *field_50;
};

/* A permutation of a region of a model. second is the permutation of the collision model that belongs to it,
   and third that of the physics model; NONE stands for none. */
struct s_model_choice
{
	long field_0;
	signed char first;
	signed char second;
	signed char third;
	byte field_7;
};

/* A region of a model. first is the region of the collision model that belongs to it, and second that of the
   physics model; NONE stands for none. */
struct s_model_region
{
	long field_0;
	signed char first;
	signed char second;
	short field_6;
	long count;
	s_model_choice *choices;
};

struct s_model_regions
{
	byte field_0[0x70];
	long count;
	s_model_region *regions;
};

PRIVATE inline bool surface_object_has_physics(long object_index)
{
	s_physics_node_matrices info;
	return object_model_bind_transforms(&info, object_index);
}

// Finds the next scenery permutation in the middle 13 key bits. NONE marks both ends of the search.
// A physics permutation needs a first body with a level above 1. Without a physics model, the region and
// permutation must both map to the collision model.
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
	if (surface_object_has_physics(object_index))
	{
		s_physics_node_matrices transforms;
		object_model_bind_transforms(&transforms, object_index);
		s_model_regions *model = *(s_model_regions **)&transforms.model_references[8];
		byte *physics_model = (byte *)transforms.node_indices;
		for (; result == NONE && region_index < model->count; ++region_index)
		{
			s_model_region *region = &model->regions[region_index];
			if (region->second != NONE)
			{
				for (++choice_index; result == NONE && choice_index < region->count; ++choice_index)
				{
					s_model_choice *choice = &region->choices[choice_index];
					if (choice->third != NONE)
					{
						// Look up the physics_model region's permutation and check its first rigid body's level.
						byte *physics_regions = *(byte **)(physics_model + 0xc4);
						byte *physics_permutations = *(byte **)(physics_regions + region->second * 12 + 8);
						byte *physics_permutation = physics_permutations + choice->third * 12;
						if (*(long *)(physics_permutation + 4) > 0)
						{
							long body_index = **(short **)(physics_permutation + 8);
							s_physics_rigid_body *bodies = ((s_shape_block_table *)physics_model)->rigid_bodies;
							if (bodies[body_index].level > 1)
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
		s_object_view *object = ((s_object_header_view *)g_object_headers->data)[object_index & k_datum_index_mask].object;
		s_object_definition *definition = (s_object_definition *)g_tag_instances[object->tag_index & k_datum_index_mask].bytes;
		s_model_regions *model = (s_model_regions *)g_tag_instances[definition->model_tag_index & k_datum_index_mask].bytes;
		for (; result == NONE && region_index < model->count; ++region_index)
		{
			s_model_region *region = &model->regions[region_index];
			if (region->first != NONE)
			{
				for (++choice_index; result == NONE && choice_index < region->count; ++choice_index)
				{
					if (region->choices[choice_index].second != NONE)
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

// Returns zero for scenery without collision surfaces. Otherwise counts all eligible permutations,
// including those the object does not currently display.
// @retail 0x1ef8d0
long havok_scenery_count_collision_permutations(long object_index)
{
	long count = 0;
	if (scenery_has_collision_surfaces(object_index))
	{
		s_object_view *object = ((s_object_header_view *)g_object_headers->data)[object_index & k_datum_index_mask].object;
		s_object_definition *definition = (s_object_definition *)g_tag_instances[object->tag_index & k_datum_index_mask].bytes;
		s_model_regions *model = (s_model_regions *)g_tag_instances[definition->model_tag_index & k_datum_index_mask].bytes;
		if (model->count > 0)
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

// Returns the number of scenery placements in the scenario. Offset 0xa of the scenery type definition gives
// the offset of its placement count in the scenario.
static __forceinline long surface_object_count()
{
	short offset = *(short *)((byte *)g_object_type_definition_table[_object_kind_scenery] + 0xa);
	return *(long *)((byte *)g_scenario + offset);
}

// Tells whether a place in g_havok_scenery_map has an object that supplies a shape and lies in a cluster.
static __forceinline bool surface_object_has_choices(long index, long *objects, s_record_pool *pool)
{
	long object_index = objects[index];
	return object_index != NONE && havok_scenery_count_collision_permutations(object_index) &&
		((s_object_header_datum *)pool->data)[objects[index] & k_datum_index_mask].cluster_index != NONE;
}

// Finds the next place in g_havok_scenery_map after index whose object supplies a shape and lies in a
// cluster, or NONE.
// @retail 0x1ef810
long havok_bsp_find_next_scenery(long index)
{
	long *objects = g_havok_scenery_map;
	s_record_pool *pool = g_object_headers;
	++index;
	if (index < surface_object_count())
	{
		long next = index + 1;
		while (!surface_object_has_choices(index, objects, pool))
		{
			if (next >= surface_object_count())
			{
				break;
			}
			++index;
			++next;
		}
	}
	if (index >= surface_object_count() || !surface_object_has_choices(index, objects, pool))
	{
		index = NONE;
	}
	return index;
}

/* Advances through structure surfaces, whole instances with surfaces, then scenery permutations.
   Only the last structure surface is checked for the exclusion flag. The tree queries expand whole
   instances into individual surface keys. This walk skips the activity test and ends at NONE. */
// @retail 0x1ef6d0
dword c_havok_level_surface_collection::next_key(dword key) const
{
	s_surface_list *collision_bsp = (s_surface_list *)g_structure_collision_bsp;
	long count = collision_bsp->count;
	if (collision_bsp->count > 0)
	{
		s_surface_flags const *last_surface = &collision_bsp->surfaces[collision_bsp->count - 1];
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
	if (kind == _level_key_kind_structure_surface || kind == _level_key_kind_instance)
	{
		s_surface_globals *structure_bsp = (s_surface_globals *)g_loaded_level_section;
		if (structure_bsp->count > 0)
		{
			for (; index < structure_bsp->count - 1; ++index)
			{
				s_surface_owner *owner = &structure_bsp->owners[structure_bsp->instances[index + 1].owner];
				if (*(long *)((byte *)owner + 0x98) > 0)
				{
					return (index + 1) | k_level_key_instance_bits;
				}
			}
		}
		index = NONE;
	}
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

struct s_lookup_ray_result
{
	dword bsp_key;
	short node_index;
	short region_index;
	s_bsp_trace_result hit;
};

// No ray hits this shape. It uses the code of c_havok_empty_shape::cast_ray to match the original's code.
void c_shape_contact_listener::clear_hit(byte *answer, long ray, long hit)
{
	((c_havok_empty_shape *)this)->c_havok_empty_shape::cast_ray(answer, ray, hit);
}
