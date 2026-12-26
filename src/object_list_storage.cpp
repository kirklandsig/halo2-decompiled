// @flags /O2 /Ob1 /arch:SSE /Gr
/* Script object lists share a pool of links to objects. This file also computes a bounding sphere
   for a set of points. */
#include "base_definitions.h"
#include <xmmintrin.h>
#include <math.h>
#include "globals.h"
#include "object_datum.h"
#include "object_list_storage.h"
#include "script_object_list.h"
#include "record_pool.h"
#include "ai_assault_and_references.h"

enum
{
	k_script_object_list_capacity = 0x30,
	k_script_object_reference_capacity = 0x80
};

s_record_pool *g_object_list_references;

// With /Ob1 the survivor loop needs this forced inline form after its first out-of-line read.
PRIVATE __forceinline long object_list_next_inlined(long *reference_index)
{
	long object_index;
	if (*reference_index != NONE)
	{
		long size = g_object_list_references->size;
		byte *data = g_object_list_references->data;
		s_script_object_reference *reference = (s_script_object_reference *)(data + (*reference_index & 0xffff) * size);
		long next = reference->next_reference_index;

		if (next != NONE)
			_mm_prefetch((const char *)(data + (next & 0xffff) * size), _MM_HINT_T0);

		*reference_index = next;
		object_index = reference->object_index;
	}
	else
		object_index = NONE;
	return object_index;
}

// Returns the object at the current link and moves on to the next link, or returns NONE at the end.
// @retail 0x1dee80
long object_list_advance_reference(long *reference_index)
{
	if (*reference_index != NONE)
	{
		long size = g_object_list_references->size;
		byte *data = g_object_list_references->data;
		s_script_object_reference *reference = (s_script_object_reference *)(data + (*reference_index & 0xffff) * size);
		long next = reference->next_reference_index;
		if (next != NONE)
			_mm_prefetch((const char *)(data + (next & 0xffff) * size), _MM_HINT_T0);
		*reference_index = next;
		return reference->object_index;
	}
	return NONE;
}

// Counts the objects in the list that are still alive, that is, whose body vitality is not used up.
// @retail 0x1defb0
short object_list_get_survivor_count(long list_index)
{
	struct
	{
		long reference;
	} state;
	long count = 0;
	if (list_index != NONE)
	{
		state.reference = ((s_script_object_list *)g_object_list_headers->data)[list_index & 0xffff].first_reference_index;
		long object_index = object_list_advance_reference(&state.reference);
		while (object_index != NONE)
		{
			s_object_common_datum *object = OBJECT_DATUM_AT(object_index);
			if (!TEST_FIELD_BIT(object->body_depleted))
				count++;
			object_index = object_list_next_inlined(&state.reference);
		}
	}
	return (short)count;
}

// Allocates the pools for 48 script object lists and the 128 references they share.
// @retail 0x1ded00
void object_list_allocate_pools(void)
{
	g_object_list_headers = data_new_inlined("object list header", k_script_object_list_capacity,
		(long)sizeof(s_script_object_list), 0, g_game_state_allocator);
	g_object_list_references = reference_list_create_pool("list object", 0, k_script_object_reference_capacity);
}

// Removes the first reference to an object, decreases the list count and reports whether it was found.
// @retail 0x1dee00
bool object_list_erase_reference(long list_index, long object_index)
{
	s_script_object_list *list = &((s_script_object_list *)g_object_list_headers->data)[list_index & 0xffff];
	bool result = false;
	if (reference_list_has_key(&list->first_reference_index, g_object_list_references, object_index))
	{
		reference_list_unlink_first_match(g_object_list_references, &list->first_reference_index, object_index);
		--list->count;
		result = true;
	}
	return result;
}

// Frees every list that no script variable holds, with its references.
// @retail 0x1deed0
void object_lists_garbage_collect(void)
{
	s_record_pool *lists = g_object_list_headers;
	long index = data_datum_index(lists, record_pool_get_next_used_index(lists, 0));
	while (index != NONE)
	{
		s_script_object_list *list = &((s_script_object_list *)lists->data)[index & 0xffff];
		if (list->reference_count == 0 && index != NONE)
		{
			// Inlining is disabled here to match the original's code.
			#pragma inline_depth(0)
			reference_list_free(g_object_list_references, list->first_reference_index);
			#pragma inline_depth()
			record_pool_release(lists, index);
		}
		index = data_datum_index(lists, data_next_absolute_index_inlined(lists, index == NONE ? 0 : (index & 0xffff) + 1));
	}
}

// Centers a sphere between the two points farthest apart and makes its radius reach all the points. The
// result holds them all but is not always the smallest such sphere. With no points it is an empty sphere at
// the origin.
// @retail 0x1df080
void bounding_sphere_from_points(point3f const *points, long count, point3f *center, real *radius)
{
	long second = 0;
	long first = 0;
	real maximum_distance_squared = 0.0f;
	if (count > 1)
	{
		for (long i = 0; i < count; ++i)
		{
			for (long j = i + 1; j < count; ++j)
			{
				vector3f delta;
				vector3d_from_points3d(&points[j], &points[i], &delta);
				real distance_squared = delta.j * delta.j + delta.i * delta.i + delta.k * delta.k;
				if (distance_squared > maximum_distance_squared)
				{
					maximum_distance_squared = distance_squared;
					second = j;
					first = i;
				}
			}
		}

		real initial_radius = (real)sqrt(maximum_distance_squared) * 0.5f;
		point3f midpoint;
		midpoint.x = (points[second].x + points[first].x) * 0.5f;
		midpoint.y = (points[second].y + points[first].y) * 0.5f;
		midpoint.z = (points[second].z + points[first].z) * 0.5f;
		*center = midpoint;

		// A third point can lie outside the sphere through the farthest pair.
		real larger_radius = 0.0f;
		for (long i = 0; i < count; ++i)
		{
			real x = center->x - points[i].x;
			real y = center->y - points[i].y;
			real z = center->z - points[i].z;
			real distance = (real)sqrt(x * x + y * y + z * z);
			if (distance > initial_radius && distance > larger_radius)
				larger_radius = distance;
		}
		if (larger_radius > 0.0f)
			*radius = larger_radius;
		else
			*radius = initial_radius;
	}
	else
	{
		*radius = 0.0f;
		if (count == 0)
			*center = *g_real_math_origin3d;
		else
			*center = points[0];
	}
}
