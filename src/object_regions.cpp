// @flags /O2 /Gr
/* Chooses the permutations and damage states shown by an object's model regions. Start at object_choose_permutations
   for creation and object_region_change_damage_state for damage. Also looks up objects by index or cluster,
   walks the object table, climbs to parents, finds surface points and reads or sets tint colors. */
#include "base_definitions.h"
#include "object_datum.h"
#include "real_math_types.h"
#include "globals.h"
#include "object_regions.h"
#include "cluster_reference_lists.h"
#include "object_iterator.h"
#include "model_name_lookup.h"
#include <string.h>

#include "object_masks_storage.h"
#include "partition_colliding_storage.h"
#include "partition_noncolliding_storage.h"
#include "simulation_entity_create.h"
#include "effect_instances.h"
#include "game_havok_world.h"
#include "render_model_nodes_and_permutations.h"
#include "havok_component_closest_point.h"
#include "object_render_cache.h"
#include "object_base_type.h"
#include "object_tag_definitions.h"
#include "animation_state.h"
#include "object_kinds.h"
#include "object_transforms.h"
#include <xmmintrin.h>

enum
{
	k_previous_permutation_capacity = k_model_region_limit,
	k_no_permutation_choice = 0xff,
	k_scenery_unregistered = 2,
};

// scenery_unregister sets this flag after removing the placement from the surface lookup.
struct s_scenery_registration
{
	s_object_common_datum object;
	byte flags_low;
};
CHECK_OFFSET(s_scenery_registration, flags_low, 0x12c);
CHECK_OFFSET(s_animation_state, pose_blend, 0x64);
CHECK_OFFSET(s_object_definition, default_model_variant, 0x30);

void __stdcall object_region_change_damage_state(long object_index, long region_index, long state, bool force);

// Requests a damage state for each region. Lower states and requests with no matching choice are ignored.
// The volatile pointer is there to match the original's code.
// @retail 0xbf890
void object_set_region_states(long object_index, byte const *states)
{
	s_object_common_datum volatile *object = OBJECT_DATUM_AT(object_index);
	long count = object->region_permutations_size / k_region_permutation_bytes;
	for (long i = 0; i < count; ++i)
	{
		object_region_change_damage_state(object_index, i, states[i], false);
	}
}

__declspec(noinline) void object_cancel_pose_blend(long object_index);

// Stops the blend from an object's last animation pose, so that the new pose shows at once.
// Requires an animation state.
// @retail 0xba3d0
void object_cancel_pose_blend(long object_index)
{
	s_object_common_datum *object = OBJECT_DATUM_AT(object_index);
	s_animation_blend_counter *blend = &((s_animation_state *)((byte *)object + object->animation_state_offset))->pose_blend;
	blend->duration_ticks = 0;
	blend->progress_ticks = 0;
	blend->blend_flags = 0;
	object_wake_with_parents(object_index);
}

// Sets the named permutation in the named region of an object, or in all regions when region_name is 0. A
// region that has no such permutation stays as it is; permutation_name 0 leaves a region with nothing to
// show.
// @retail 0xba410
void __stdcall object_set_permutation_by_name(long object_index, long region_name, long permutation_name)
{
	char previous[k_previous_permutation_capacity];
	s_object_header_datum *header = (s_object_header_datum *)g_object_headers->data + (object_index & k_object_pool_index_mask);
	s_object_common_datum *object = header->object;
	s_object_definition *definition =
		(s_object_definition *)g_tag_instances[object->definition_index & 0xffff].bytes;
	if (definition->model_tag_index != NONE)
	{
		long region_index = model_find_region(definition->model_tag_index, (string_handle)region_name);
		char *regions = (char *)object + object->region_permutations_offset;
		long count = object->region_permutations_size / k_region_permutation_bytes;
		memcpy(previous, regions, count);
		if (header->type == _object_kind_scenery && object->scenario_placement_index != NONE &&
			!(((s_scenery_registration *)object)->flags_low & k_scenery_unregistered))
			havok_object_wake_neighbors(object_index);
		for (long i = 0; i < count; i++)
		{
			if (i == region_index || !region_name)
			{
				long permutation = model_region_find_permutation(i, definition->model_tag_index, (string_handle)permutation_name);
				if (permutation != NONE || !permutation_name)
				{
					// Set the visible model permutation directly and clear the variant choice used for damage.
					regions[i] = (char)permutation;
					s_region_permutation_choice *change =
						(s_region_permutation_choice *)(regions + count * k_region_permutation_array_count) + i;
					change->variant_permutation_index = k_no_permutation_choice;
					change->damage_state = 0;
					change->state_flags = 0;
					change->effect_index = NONE;
				}
			}
		}
		object_update_effect_locations(object_index);
		havok_object_on_permutation_change(previous, object_index);
	}
}

// Requests a damage state for one region or, for NONE, all regions. A change needs a matching variant
// choice and a lower state also needs force. Effect locations are checked even if no choice matches.
// @retail 0xba6f0
void __stdcall object_region_change_damage_state(long object_index, long region_index, long state, bool force)
{
	char previous[k_previous_permutation_capacity];
	s_object_header_datum *header = (s_object_header_datum *)g_object_headers->data + (object_index & k_object_pool_index_mask);
	s_object_common_datum *object = header->object;
	s_object_definition *definition =
		(s_object_definition *)g_tag_instances[object->definition_index & 0xffff].bytes;
	if (definition->model_tag_index != NONE)
	{
		long count = object->region_permutations_size / k_region_permutation_bytes;
		char *regions = (char *)object + object->region_permutations_offset;
		s_region_permutation_choice *choices =
			(s_region_permutation_choice *)(regions + count * k_region_permutation_array_count);
		memcpy(previous, regions, count);
		if (header->type == _object_kind_scenery && object->scenario_placement_index != NONE &&
			!(((s_scenery_registration *)object)->flags_low & k_scenery_unregistered))
			havok_object_wake_neighbors(object_index);
		object_change_region_permutations(object_index, definition->model_tag_index, object->variant_index, region_index,
			state, force, NONE, 0, regions, choices);
		object_update_effect_locations(object_index);
		havok_object_on_permutation_change(previous, object_index);
		object_wake_with_parents(object_index);
	}
}

// Sets an object's model variant from a name, or from the name in its definition.
// @retail 0xba540
void object_set_variant(long object_index, string_handle name)
{
	s_object_common_datum *object = OBJECT_DATUM_AT(object_index);
	s_object_definition *definition =
		(s_object_definition *)g_tag_instances[object->definition_index & 0xffff].bytes;
	string_handle resolved = name;
	if (!resolved)
		resolved = (string_handle)definition->default_model_variant;
	object->variant_index = (char)model_find_variant(definition->model_tag_index, resolved);
}

// Returns the region count and optionally the addresses of the current permutations, the permutations
// saved at creation and the variant choices, one per region. The count is required.
// The parameter order matches the original's code.
// @retail 0xba690
void object_get_region_arrays(long object_index, long *region_count, byte **current_permutations,
	long *saved_permutations, long *choices)
{
	s_object_common_datum *object = OBJECT_DATUM_AT(object_index);
	*region_count = object->region_permutations_size;
	byte *regions = (byte *)object + object->region_permutations_offset;
	*region_count /= k_region_permutation_bytes;
	if (current_permutations)
		*current_permutations = regions;
	if (saved_permutations)
		*saved_permutations = (long)(regions + *region_count);
	if (choices)
		*choices = (long)(regions + k_region_permutation_array_count * *region_count);
}

// Picks and saves each region's permutation and updates effects and physics. With a model, regions marked
// in fixed_region_mask get NONE. Without a model, every region gets permutation zero.
// @retail 0xba590
void __stdcall object_choose_permutations(long object_index, dword fixed_region_mask)
{
	byte *permutations;
	long count;
	long saved_permutations;
	long choices;
	char previous[k_previous_permutation_capacity];
	s_object_common_datum *object = OBJECT_DATUM_AT(object_index);
	s_object_definition *definition =
		(s_object_definition *)g_tag_instances[object->definition_index & 0xffff].bytes;
	object_get_region_arrays(object_index, &count, &permutations, &saved_permutations, &choices);
	memcpy(previous, permutations, count);
	if (definition->model_tag_index != NONE)
		render_model_choose_permutations(definition->model_tag_index, object->variant_index,
			(char *)permutations, (s_region_permutation_choice *)choices, fixed_region_mask);
	else
	{
		for (long i = 0; i < count; ++i)
		{
			permutations[i] = 0;
			s_region_permutation_choice *choice = &((s_region_permutation_choice *)choices)[i];
			choice->variant_permutation_index = k_no_permutation_choice;
			choice->damage_state = 0;
			choice->state_flags = 0;
		}
	}
	memcpy((void *)saved_permutations, permutations, count);
	object_update_effect_locations(object_index);
	havok_object_on_permutation_change(previous, object_index);
}

#define OBJECT_HEADER(index) ((s_object_header *)(g_object_headers->data + g_object_headers->size * (index)))

__declspec(noinline) bool object_get_tint_color(long object_index, long tint_index, point3f *color);

// Reads one of an object's current tint colors; returns false when it has no such color. The object holds its
// base colors followed by as many current ones, at change_colors_offset.
// @retail 0xbad50
bool object_get_tint_color(long object_index, long tint_index, point3f *color)
{
	s_object *object = ((s_object_header *)g_object_headers->data)[object_index & k_object_pool_index_mask].object;
	byte *base = object->change_colors_offset + (byte *)object;
	bool result = false;
	long count = (long)((dword)(long)object->change_colors_size / (long)sizeof(color3f)) / k_object_tint_array_count;

	if (tint_index >= 0 && tint_index < count)
	{
		*color = *(point3f *)(base + (count + tint_index) * (long)sizeof(point3f));
		result = true;
	}
	return result;
}

// Returns an object if its index is still valid and its type is in the mask, or NULL.
// @retail 0xbadc0
s_object *object_try_get(long object_index, dword type_mask)
{
	s_object_header *header = 0;

	if (object_index != NONE)
	{
		long index = object_index & k_object_pool_index_mask;
		if (index < g_object_headers->high_water_index)
		{
			s_object_header *candidate = OBJECT_HEADER(index);
			if (candidate->identifier && candidate->identifier == (object_index >> k_record_pool_salt_shift))
				header = candidate;
		}
	}

	s_object *result = 0;
	if (header && (type_mask & (1 << header->type)))
		result = header->object;
	return result;
}

// Works like object_try_get. Masking the index to 16 bits makes the extra index >= 0 test always true.
// Written this way to match the original's code.
// @retail 0xbae20
s_object *object_try_get_bounded(long object_index, dword type_mask)
{
	s_object_header *header = 0;

	if (object_index != NONE)
	{
		long index = object_index & k_object_pool_index_mask;
		if (index >= 0 && index < g_object_headers->high_water_index)
		{
			s_object_header *candidate = OBJECT_HEADER(index);
			if (candidate->identifier && candidate->identifier == (object_index >> k_record_pool_salt_shift))
				header = candidate;
		}
	}

	s_object *result = 0;
	if (header && (type_mask & (1 << header->type)))
		result = header->object;
	return result;
}

// Starts a walk over all objects of the given types whose table entry has all the given flags. A type mask of
// 0 means every type.
// @retail 0xbae80
void object_iterator_new(s_object_table_cursor *iterator, dword type_mask, byte flags)
{
	iterator->signature = k_object_iterator_signature;
	if (!type_mask)
		type_mask = NONE;
	iterator->type_mask = type_mask;
	iterator->flags = flags;
	iterator->index = 0;
	iterator->object_index = NONE;
}

// Returns the next object matching the iterator's types and required flags, or NULL at the end.
// @retail 0xbaeb0
s_object *object_advance_walk(s_object_table_cursor *iterator)
{
	short index = iterator->index;
	s_object_header *header = (s_object_header *)(g_object_headers->data + index * (long)sizeof(s_object_header));
	s_object *result = 0;

	while (index < g_object_headers->high_water_index)
	{
		short identifier = header->identifier;
		long object_index = (identifier << k_record_pool_salt_shift) | index;
		index++;
		if (identifier && (header->flags & iterator->flags) == iterator->flags && (iterator->type_mask & (1 << header->type)))
		{
			iterator->object_index = object_index;
			result = header->object;
			break;
		}
		header++;
	}

	iterator->index = index;
	return result;
}

__declspec(noinline) long object_get_controlling_parent(long object_index);

// Climbs from an object to its parent as long as the object is one that the parent's model variant created,
// and returns the object where that ends.
// @retail 0xbaf40
long object_get_controlling_parent(long object_index)
{
	if (object_index != NONE)
	{
		do
		{
			s_object *object = ((s_object_header *)g_object_headers->data)[object_index & k_object_pool_index_mask].object;
			if (!TEST_FIELD_BIT(object->is_variant_child))
				break;
			object_index = object->parent_index;
		}
		while (object_index != NONE);
	}
	return object_index;
}

__declspec(noinline) long object_get_root(long object_index);

// Follow every parent link, including ordinary attachments. An unattached object is its own root.
// @retail 0xbaf80
long object_get_root(long object_index)
{
	long result = NONE;

	while (object_index != NONE)
	{
		result = object_index;
		object_index = ((s_object_header *)g_object_headers->data)[object_index & k_object_pool_index_mask].object->parent_index;
	}
	return result;
}

// Finds the closest point on an object's nonfixed bodies in the physics world, and the normal there.
// Without such a point it gives the object's center and the up direction.
// @retail 0xbaff0
void object_find_surface_point(long object_index, point3f const *origin, point3f *point, vector3f *normal)
{
	s_object_common_datum *object = OBJECT_DATUM_AT(object_index);
	long component_index = object->havok_component_index;
	if (component_index == NONE || !havok_component_find_closest_point(component_index, origin, point, normal))
	{
		*point = object->bounds_center;
		*normal = *g_real_math_up3d;
	}
}

// Checks whether an object is another object or is attached somewhere below it.
// @retail 0xbafb0
bool object_is_descendant_of(long ancestor_index, long object_index)
{
	long current = NONE;

	while (object_index != NONE && current != ancestor_index)
	{
		current = object_index;
		object_index = ((s_object_header *)g_object_headers->data)[object_index & k_object_pool_index_mask].object->parent_index;
	}
	return ancestor_index != NONE && current == ancestor_index;
}

// Sets one of an object's tint colors, both the base and the current one.
// @retail 0xbacc0
bool object_change_color_store(long object_index, long tint_index, point3f const *color)
{
	bool result = false;
	s_object *object = ((s_object_header *)g_object_headers->data)[object_index & k_object_pool_index_mask].object;
	point3f *colors = (point3f *)((byte *)object + object->change_colors_offset);
	long count = (long)((dword)(long)object->change_colors_size / (long)sizeof(color3f)) / k_object_tint_array_count;
	if (tint_index >= 0 && tint_index < count)
	{
		colors[tint_index] = *color;
		colors[tint_index + count] = *color;
		object_render_state_update_colors(object_index, true);
		result = true;
	}
	return result;
}

// Returns the object of a link and moves next to the following link, or returns NONE at the end of the list.
static __forceinline long cluster_link_next_object(s_record_pool *array, long *next)
{
	long result;
	if (*next != NONE)
	{
		long size = array->size;
		byte *links = array->data;
		s_data_reference *link = (s_data_reference *)(links + (*next & k_record_pool_index_mask) * size);
		long following = link->next_reference_index;

		if (following != NONE)
			_mm_prefetch((char const *)(links + (following & k_record_pool_index_mask) * size), _MM_HINT_T0);
		*next = following;
		result = link->data_index;
	}
	else
	{
		result = NONE;
	}
	return result;
}

// Collects the objects in a list of clusters, each only once, up to a maximum. Bit 0 of the mask asks for the
// objects that collide and bit 1 for the others; a mask of 0 asks for both.
// @retail 0xbb430
short objects_find_in_clusters(long mask, short cluster_count, short const *clusters, short maximum, long *objects)
{
	short count = 0;
	if (!mask)
		mask = NONE;
	// An object can touch several clusters. Mark it once for the whole search.
	++g_object_masks_storage.stamp;
	g_object_masks_storage.active = true;
	for (short i = 0; i < cluster_count; i++)
	{
		short cluster = clusters[i];
		long next;
		long object;

		// Each cluster contributes its collidable objects first.
		if (mask & k_search_collidable_objects_flag)
		{
			next = ((long *)g_partition_colliding_storage.cluster_first_data_references)[cluster];
			object = cluster_link_next_object((s_record_pool *)g_partition_colliding_storage.data_references, &next);
			while (object != NONE)
			{
				long index = object & k_object_pool_index_mask;
				if (g_object_masks_storage.marks[index] != g_object_masks_storage.stamp)
				{
					g_object_masks_storage.marks[index] = g_object_masks_storage.stamp;
					if (count >= maximum)
					{
						g_object_masks_storage.active = false;
						return count;
					}
					objects[count++] = object;
				}
				object = cluster_link_next_object((s_record_pool *)g_partition_colliding_storage.data_references, &next);
			}
		}
		// Both lists share the same marks and count.
		if (mask & k_search_noncollidable_objects_flag)
		{
			next = ((long *)g_partition_noncolliding_storage.cluster_first_data_references)[cluster];
			object = cluster_link_next_object((s_record_pool *)g_partition_noncolliding_storage.data_references, &next);
			while (object != NONE)
			{
				long index = object & k_object_pool_index_mask;
				if (g_object_masks_storage.marks[index] != g_object_masks_storage.stamp)
				{
					g_object_masks_storage.marks[index] = g_object_masks_storage.stamp;
					if (count >= maximum)
					{
						g_object_masks_storage.active = false;
						return count;
					}
					objects[count++] = object;
				}
				object = cluster_link_next_object((s_record_pool *)g_partition_noncolliding_storage.data_references, &next);
			}
		}
	}
	g_object_masks_storage.active = false;
	return count;
}

// Requests a new permutation for one region or, for NONE, all regions. Each region's bit in bit_mask
// gives the requested value of state flag bit_index. If no choice matches, it tries again with all flags clear.
// NONE for the damage state preserves the current damage. The
// volatile read matches the original's code.
// @retail 0xba7f0
void __stdcall object_set_region_state_flag(long object_index, long region_index, long bit_index, long bit_mask)
{
	char previous[k_previous_permutation_capacity];
	s_object_common_datum *object = OBJECT_DATUM_AT(object_index);
	s_object_definition *definition =
		(s_object_definition *)g_tag_instances[object->definition_index & 0xffff].bytes;
	long model_index = *(long volatile *)&definition->model_tag_index;
	if (model_index != NONE)
	{
		char *regions = (char *)object + object->region_permutations_offset;
		long count = object->region_permutations_size / k_region_permutation_bytes;
		memcpy(previous, regions, count);
		object_change_region_permutations(object_index, model_index, object->variant_index, region_index,
			NONE, false, bit_index, (short)bit_mask, regions,
			(s_region_permutation_choice *)(regions + count * k_region_permutation_array_count));
		object_update_effect_locations(object_index);
		havok_object_on_permutation_change(previous, object_index);
	}
}
