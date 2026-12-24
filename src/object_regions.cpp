// @flags /O2 /Gr
/* The regions of an object's model: which permutation and damage state each region shows. Also looks up
   objects by index, walks the object table, climbs to parents, and reads or sets tint colors. */
#include "base_definitions.h"
#include "real_math_types.h"
#include "globals.h"
#include "object_regions.h"
#include "object_iterator.h"
#include "model_name_lookup.h"
#include <string.h>

#include "object_masks_storage.h"
#include "partition_colliding_storage.h"
#include "partition_noncolliding_storage.h"

struct s_object_blocks_ab
{
	long tag_index;
	byte unknown04[0xb1 - 4];
	char variant;
	byte unknownb2[0x118 - 0xb2];
	short regions_size;
	short regions_offset;
	byte unknown11c[0x12a - 0x11c];
	short animation_offset;
};

struct s_object_blocks_header_ab
{
	byte unknown00[8];
	s_object_blocks_ab *object;
};

void __stdcall object_region_change_damage_state(long object_index, long region_index, long state, bool flag);

// Requests a damage state for each region. Lower states and requests with no matching choice are ignored.
// The volatile pointer is there to match the original's code.
// @retail 0xbf890
void object_set_region_states(long object_index, byte const *states)
{
	s_object_blocks_ab volatile *object = ((s_object_blocks_header_ab *)g_object_headers->data)[object_index & 0xffff].object;
	long count = object->regions_size / 10;
	for (long i = 0; i < count; ++i)
	{
		object_region_change_damage_state(object_index, i, states[i], false);
	}
}

struct s_object_variant_definition_ab
{
	byte unknown00[0x30];
	string_handle variant;
	byte unknown34[4];
	long model_index;
};

void object_wake_with_parents(long object_index);

__declspec(noinline) void object_cancel_pose_blend(long object_index);

// Stops the blend from an object's last animation pose, so that the new pose shows at once.
// @retail 0xba3d0
void object_cancel_pose_blend(long object_index)
{
	s_object_blocks_ab *object = ((s_object_blocks_header_ab *)g_object_headers->data)[object_index & 0xffff].object;
	byte *state = (byte *)object + object->animation_offset + 0x64;
	state[1] = 0;
	state[0] = 0;
	state[3] = 0;
	object_wake_with_parents(object_index);
}

static __forceinline s_object_blocks_ab *object_blocks_get_ab(long object_index)
{
    return ((s_object_blocks_header_ab *)g_object_headers->data)[object_index & 0xffff].object;
}

/* What an object keeps of the last change of one of its regions. A region takes 10 bytes in an object: the
   current permutation, the one saved when permutations were chosen and this record. */
struct s_region_change_ab
{
    char variant;
    byte state;
    byte flags;
    byte unknown03;
    long stamp;
};

void object_update_effect_locations(long object_index);
void havok_object_on_permutation_change(char const *variants, long object_index);
void havok_object_wake_neighbors(long object_index);

// Sets the named permutation in the named region of an object, or in all regions when region_name is 0. A
// region that has no such permutation stays as it is; permutation_name 0 leaves a region with nothing to
// show.
// @retail 0xba410
void __stdcall object_set_permutation_by_name(long object_index, long region_name, long permutation_name)
{
    char previous[16];
    s_object_blocks_header_ab *header = (s_object_blocks_header_ab *)g_object_headers->data + (object_index & 0xffff);
    s_object_blocks_ab *object = header->object;
    s_object_variant_definition_ab *definition = (s_object_variant_definition_ab *)g_tag_instances[object->tag_index & 0xffff].bytes;
    if (definition->model_index != NONE)
    {
        long region_index = model_find_region(definition->model_index, (string_handle)region_name);
        char *regions = (char *)object + object->regions_offset;
        long count = object->regions_size / 10;
        memcpy(previous, regions, count);
        if (((byte *)header)[3] == 6 && *(short *)((byte *)object + 0x1a) != NONE &&
            !(((byte *)object)[0x12c] & 2))
            havok_object_wake_neighbors(object_index);
        for (long i = 0; i < count; i++)
        {
            if (i == region_index || !region_name)
            {
                long variant = model_region_find_permutation(i, definition->model_index, (string_handle)permutation_name);
                if (variant != NONE || !permutation_name)
                {
                    regions[i] = (char)variant;
                    s_region_change_ab *change = (s_region_change_ab *)(regions + count * 2) + i;
                    change->variant = 0xff;
                    change->state = 0;
                    change->flags = 0;
                    change->stamp = NONE;
                }
            }
        }
        object_update_effect_locations(object_index);
        havok_object_on_permutation_change(previous, object_index);
    }
}

struct s_region_permutation_choice;
bool object_change_region_permutations(long object_index, long model_index, long variant,
    long region_index, long state, bool force, long a, short b, char *regions, s_region_permutation_choice *changes);

// Requests a damage state for one region or, for NONE, all regions. A change needs a matching variant
// choice and a lower state also needs force. Effects and physics are updated even if no choice matches.
// @retail 0xba6f0
void __stdcall object_region_change_damage_state(long object_index, long region_index, long state, bool force)
{
    char previous[16];
    s_object_blocks_header_ab *header = (s_object_blocks_header_ab *)g_object_headers->data + (object_index & 0xffff);
    s_object_blocks_ab *object = header->object;
    s_object_variant_definition_ab *definition = (s_object_variant_definition_ab *)g_tag_instances[object->tag_index & 0xffff].bytes;
    if (definition->model_index != NONE)
    {
        long count = object->regions_size / 10;
        char *regions = (char *)object + object->regions_offset;
        s_region_change_ab *changes = (s_region_change_ab *)(regions + count * 2);
        memcpy(previous, regions, count);
        if (((byte *)header)[3] == 6 && *(short *)((byte *)object + 0x1a) != NONE &&
            !(((byte *)object)[0x12c] & 2))
            havok_object_wake_neighbors(object_index);
        object_change_region_permutations(object_index, definition->model_index, object->variant, region_index,
            state, force, NONE, 0, regions, (s_region_permutation_choice *)changes);
        object_update_effect_locations(object_index);
        havok_object_on_permutation_change(previous, object_index);
        object_wake_with_parents(object_index);
    }
}

// Sets an object's model variant from a name, or from the name in its definition.
// @retail 0xba540
void object_set_variant(long object_index, string_handle name)
{
	s_object_blocks_ab *object = object_blocks_get_ab(object_index);
	s_object_variant_definition_ab *definition = (s_object_variant_definition_ab *)g_tag_instances[object->tag_index & 0xffff].bytes;
	string_handle resolved = name;
	if (!resolved)
		resolved = definition->variant;
	object->variant = (char)model_find_variant(definition->model_index, resolved);
}

// Returns the region count and three optional arrays. states holds current permutations, a holds the
// permutations saved by object_choose_permutations and b holds 8-byte change records. The parameter
// order matches the original's code.
// @retail 0xba690
void object_get_region_arrays(long object_index, long *state_count, byte **states, long *a, long *b)
{
	s_object_blocks_ab *object = ((s_object_blocks_header_ab *)g_object_headers->data)[object_index & 0xffff].object;
	*state_count = object->regions_size;
	byte *regions = (byte *)object + object->regions_offset;
	*state_count /= 10;
	if (states)
		*states = regions;
	if (a)
		*a = (long)(regions + *state_count);
	if (b)
		*b = (long)(regions + 2 * *state_count);
}

void render_model_choose_permutations(long render_model_index, long variant_index,
    char *permutation_indices, s_region_permutation_choice *region_choices, dword fixed_region_mask);

// Picks and saves each region's permutation and updates effects and physics. With a model, regions marked
// in fixed_region_mask get NONE. Without a model, every region gets permutation zero.
// @retail 0xba590
void __stdcall object_choose_permutations(long object_index, dword fixed_region_mask)
{
    byte *states;
    long count;
    long saved_states;
    long choices;
    char previous[16];
    s_object_blocks_ab *object = object_blocks_get_ab(object_index);
    s_object_variant_definition_ab *definition = (s_object_variant_definition_ab *)g_tag_instances[object->tag_index & 0xffff].bytes;
    object_get_region_arrays(object_index, &count, &states, &saved_states, &choices);
    memcpy(previous, states, count);
    if (definition->model_index != NONE)
        render_model_choose_permutations(definition->model_index, object->variant,
            (char *)states, (s_region_permutation_choice *)choices, fixed_region_mask);
    else
    {
        for (long i = 0; i < count; ++i)
        {
            states[i] = 0;
            s_region_change_ab *choice = &((s_region_change_ab *)choices)[i];
            choice->variant = 0xff;
            choice->state = 0;
            choice->flags = 0;
        }
    }
    memcpy((void *)saved_states, states, count);
    object_update_effect_locations(object_index);
    havok_object_on_permutation_change(previous, object_index);
}

#define OBJECT_HEADER(index) ((s_object_header *)(g_object_headers->data + g_object_headers->size * (index)))

__declspec(noinline) bool object_get_tint_color(long object_index, long index, point3f *out);

// Reads one of an object's current tint colors; returns false when it has no such color. The object holds its
// base colors followed by as many current ones, at markers_offset.
// @retail 0xbad50
bool object_get_tint_color(long object_index, long index, point3f *out)
{
	s_object *object = ((s_object_header *)g_object_headers->data)[object_index & 0xffff].object;
	byte *base = object->markers_offset + (byte *)object;
	bool result = false;
	long count = (long)((dword)(long)object->markers_size / 12) / 2;

	if (index >= 0 && index < count)
	{
		*out = *(point3f *)(base + (count + index) * 12);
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
		long index = object_index & 0xffff;
		if (index < g_object_headers->high_water_index)
		{
			s_object_header *h = OBJECT_HEADER(index);
			if (h->identifier && h->identifier == (object_index >> 16))
				header = h;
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
		long index = object_index & 0xffff;
		if (index >= 0 && index < g_object_headers->high_water_index)
		{
			s_object_header *h = OBJECT_HEADER(index);
			if (h->identifier && h->identifier == (object_index >> 16))
				header = h;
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
	iterator->signature = 0x86868686;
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
	s_object_header *header = (s_object_header *)(g_object_headers->data + index * 12);
	s_object *result = 0;

	while (index < g_object_headers->high_water_index)
	{
		short identifier = header->identifier;
		long object_index = (identifier << 16) | index;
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
			s_object *object = ((s_object_header *)g_object_headers->data)[object_index & 0xffff].object;
			if (!TEST_FIELD_BIT(object->is_variant_child))
				break;
			object_index = object->parent_index;
		}
		while (object_index != NONE);
	}
	return object_index;
}

__declspec(noinline) long object_get_root(long object_index);

// Returns the topmost parent of an object.
// @retail 0xbaf80
long object_get_root(long object_index)
{
	long result = NONE;

	while (object_index != NONE)
	{
		result = object_index;
		object_index = ((s_object_header *)g_object_headers->data)[object_index & 0xffff].object->parent_index;
	}
	return result;
}

bool havok_component_find_closest_point(long component_index, point3f const *origin, point3f *point, vector3f *normal);

// Finds the point of an object's physics shape closest to a point, and the normal there. Without such a point
// it gives the object's center and the up direction.
// @retail 0xbaff0
void object_find_surface_point(long object_index, point3f const *origin, point3f *point, vector3f *normal)
{
	byte *object = (byte *)((s_object_header *)g_object_headers->data)[object_index & 0xffff].object;
	long component_index = *(long *)(object + 0xb4);
	if (component_index == NONE || !havok_component_find_closest_point(component_index, origin, point, normal))
	{
		*point = *(point3f *)(object + 0x30);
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
		object_index = ((s_object_header *)g_object_headers->data)[object_index & 0xffff].object->parent_index;
	}
	return ancestor_index != NONE && current == ancestor_index;
}

void object_render_state_update_colors(long object_index, bool force);

// Sets one of an object's tint colors, both the base and the current one.
// @retail 0xbacc0
bool object_change_color_store(long object_index, long index, point3f const *point)
{
    bool result = false;
    s_object *object = ((s_object_header *)g_object_headers->data)[object_index & 0xffff].object;
    point3f *points = (point3f *)((byte *)object + object->markers_offset);
    long count = (long)((dword)(long)object->markers_size / 12) / 2;
    if (index >= 0 && index < count)
    {
        points[index] = *point;
        points[index + count] = *point;
        object_render_state_update_colors(object_index, true);
        result = true;
    }
    return result;
}

#include <xmmintrin.h>

struct s_cluster_link_ab
{
    long salt;
    long object_index;
    long next;
};

// Returns the object of a link and moves next to the following link, or returns NONE at the end of the list.
static __forceinline long cluster_link_next_ab(s_record_pool *array, long *next)
{
    long result;
    if (*next != NONE)
    {
        long size = array->size;
        byte *data = array->data;
        s_cluster_link_ab *link = (s_cluster_link_ab *)(data + (*next & 0xffff) * size);
        long following = link->next;

        if (following != NONE)
            _mm_prefetch((char const *)(data + (following & 0xffff) * size), _MM_HINT_T0);
        *next = following;
        result = link->object_index;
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
    ++g_object_masks_storage.stamp;
    g_object_masks_storage.active = true;
    for (short i = 0; i < cluster_count; i++)
    {
        short cluster = clusters[i];
        long next;
        long object;

        if (mask & 1)
        {
            next = ((long *)g_partition_colliding_storage.cluster_first_data_references)[cluster];
            object = cluster_link_next_ab((s_record_pool *)g_partition_colliding_storage.data_references, &next);
            while (object != NONE)
            {
                long index = object & 0xffff;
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
                object = cluster_link_next_ab((s_record_pool *)g_partition_colliding_storage.data_references, &next);
            }
        }
        if (mask & 2)
        {
            next = ((long *)g_partition_noncolliding_storage.cluster_first_data_references)[cluster];
            object = cluster_link_next_ab((s_record_pool *)g_partition_noncolliding_storage.data_references, &next);
            while (object != NONE)
            {
                long index = object & 0xffff;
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
                object = cluster_link_next_ab((s_record_pool *)g_partition_noncolliding_storage.data_references, &next);
            }
        }
    }
    g_object_masks_storage.active = false;
    return count;
}

struct s_object_functions_definition_ab
{
    byte unknown00[0x64];
    long count;
    s_object_function_ab *functions;
};
bool object_dispatch_query_function_value(long object_index, long name, real *value, bool *enabled);
bool object_interpolated_value_get(long object_index, long name, real *value, long *index);
real tag_function_evaluate(s_tag_data const *function, real input, real range);
bool __stdcall object_find_named_value(long object_index, long name, real *value);

bool object_function_evaluate(s_object_function_ab const *function, long object_index, real *out);

// Requests a new permutation for one region or, for NONE, all regions. Each region's bit in bit_mask
// gives the requested value of state flag bit_index. The volatile read matches the original's code.
// @retail 0xba7f0
void __stdcall object_set_region_state_flag(long object_index, long region_index, long bit_index, long bit_mask)
{
    char previous[16];
    s_object_blocks_ab *object = ((s_object_blocks_header_ab *)g_object_headers->data)[object_index & 0xffff].object;
    s_object_variant_definition_ab *definition = (s_object_variant_definition_ab *)g_tag_instances[object->tag_index & 0xffff].bytes;
    long model_index = *(long volatile *)&definition->model_index;
    if (model_index != NONE)
    {
        char *regions = (char *)object + object->regions_offset;
        long count = object->regions_size / 10;
        memcpy(previous, regions, count);
        object_change_region_permutations(object_index, model_index, object->variant, region_index,
            NONE, false, bit_index, (short)bit_mask, regions,
            (s_region_permutation_choice *)(regions + count * 2));
        object_update_effect_locations(object_index);
        havok_object_on_permutation_change(previous, object_index);
    }
}
