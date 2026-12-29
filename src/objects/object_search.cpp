// @flags /O2 /Gr
/* Finds objects by index, type, parent links or map cluster (a region of the level).
   Start at object_try_get for one object, object_iterator_new for a walk over the object table
   or objects_find_in_clusters for a list of clusters.
   For a radius search see objects_search_by_radius in object_transforms.cpp.
   object_get_controlling_parent follows links created by model variants. object_get_root follows all
   parent links. object_find_surface_point finds the nearest point on an object's physics bodies. */

#include "base_definitions.h"
#include "object_datum.h"
#include "real_math_types.h"
#include "globals.h"
#include "object_regions.h"
#include "cluster_reference_lists.h"
#include "object_iterator.h"
#include "object_search_marks.h"
#include "partition_colliding_storage.h"
#include "partition_noncolliding_storage.h"
#include "physlib_component_closest_point.h"
#include "object_transforms.h"
#include <xmmintrin.h>

#define OBJECT_HEADER(index) ((s_object_header *)(g_object_headers->data + g_object_headers->size * (index)))

// Returns an object if its index is still valid and its type is in the mask, or NULL.
// The low half of the index selects a slot. The high half distinguishes successive occupants.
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

// Returns an object or NULL under the same conditions as object_try_get.
// Masking the index to 16 bits makes the extra index >= 0 test always true.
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

// Returns the index of the first object in the parent chain that its parent's model variant did not create.
// Starts with the object itself. Returns NONE if the chain runs out or the input is NONE.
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

// Returns the index of the topmost parent, following ordinary attachments as well as links created by
// model variants. An unattached object is its own root. NONE gives NONE.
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

// Finds the point closest to origin on an object's nonfixed bodies in the physics world, and the normal there.
// Without such a point it gives the object's center and the up direction.
// @retail 0xbaff0
void object_find_surface_point(long object_index, point3f const *origin, point3f *point, vector3f *normal)
{
	s_object_common_datum *object = OBJECT_DATUM_AT(object_index);
	long component_index = object->physlib_component_index;
	if (component_index == NONE || !physlib_component_find_closest_point(component_index, origin, point, normal))
	{
		*point = object->bounds_center;
		*normal = *g_real_math_up3d;
	}
}

// Returns true if ancestor_index names object_index itself or any of its parents.
// NONE never counts as an ancestor.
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

// Returns the object index held by the link at *next and sets *next to the link after it.
// Returns NONE at the end of the list.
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

// Collects object indices from the listed clusters, each only once, and returns the number stored.
// Bit 0 selects collidable objects and bit 1 the others. Zero selects both. The list stops at maximum.
// @retail 0xbb430
short objects_find_in_clusters(long mask, short cluster_count, short const *clusters, short maximum, long *objects)
{
	short count = 0;
	if (!mask)
		mask = NONE;
	// An object can touch several clusters. Mark it once for the whole search.
	++g_object_search_marks.stamp;
	g_object_search_marks.active = true;
	for (short i = 0; i < cluster_count; i++)
	{
		short cluster = clusters[i];
		long next;
		long object;

		// Each cluster contributes its collidable objects first.
		if (mask & k_search_collidable_objects_flag)
		{
			next = g_partition_colliding_storage.cluster_first_data_references[cluster];
			object = cluster_link_next_object(g_partition_colliding_storage.data_references, &next);
			while (object != NONE)
			{
				long index = object & k_object_pool_index_mask;
				if (g_object_search_marks.marks[index] != g_object_search_marks.stamp)
				{
					g_object_search_marks.marks[index] = g_object_search_marks.stamp;
					if (count >= maximum)
					{
						g_object_search_marks.active = false;
						return count;
					}
					objects[count++] = object;
				}
				object = cluster_link_next_object(g_partition_colliding_storage.data_references, &next);
			}
		}
		// Both lists share the same marks and count.
		if (mask & k_search_noncollidable_objects_flag)
		{
			next = g_partition_noncolliding_storage.cluster_first_data_references[cluster];
			object = cluster_link_next_object(g_partition_noncolliding_storage.data_references, &next);
			while (object != NONE)
			{
				long index = object & k_object_pool_index_mask;
				if (g_object_search_marks.marks[index] != g_object_search_marks.stamp)
				{
					g_object_search_marks.marks[index] = g_object_search_marks.stamp;
					if (count >= maximum)
					{
						g_object_search_marks.active = false;
						return count;
					}
					objects[count++] = object;
				}
				object = cluster_link_next_object(g_partition_noncolliding_storage.data_references, &next);
			}
		}
	}
	g_object_search_marks.active = false;
	return count;
}
