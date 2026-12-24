// @flags /O2 /Ob1 /arch:SSE /Gr
/* Script object lists share a pool of links to objects. This file also computes a bounding sphere
   for a set of points. */
#include "base_definitions.h"
#include <xmmintrin.h>
#include <math.h>
#include "globals.h"

/* Each link in g_object_list_references holds an object index in value. */
struct s_linked_datum
{
	byte unknown00[4];
	long value;
	long next;
};

s_record_pool *g_object_list_references;

// Advances the link index and prefetches the next link while returning the current object index.
PRIVATE __forceinline long object_list_next_inlined(long *index)
{
	long result;
	if (*index != NONE)
	{
		long size = g_object_list_references->size;
		byte *data = g_object_list_references->data;
		s_linked_datum *datum = (s_linked_datum *)(data + (*index & 0xffff) * size);
		long next = datum->next;

		if (next != NONE)
			_mm_prefetch((const char *)(data + (next & 0xffff) * size), _MM_HINT_T0);

		*index = next;
		result = datum->value;
	}
	else
		result = NONE;
	return result;
}

// Returns the object at the current link and moves on to the next link, or returns -1 at the end.
// @retail 0x1dee80
long object_list_advance_reference(long *index)
{
	if (*index != NONE)
	{
		long size = g_object_list_references->size;
		byte *data = g_object_list_references->data;
		s_linked_datum *datum = (s_linked_datum *)(data + (*index & 0xffff) * size);
		long next = datum->next;
		if (next != NONE)
			_mm_prefetch((const char *)(data + (next & 0xffff) * size), _MM_HINT_T0);
		*index = next;
		return datum->value;
	}
	return NONE;
}

struct s_counted_object_list
{
	byte unknown00[8];
	long first;
};

struct s_counted_object
{
	byte unknown000[0x10a];
	word unknown10a_0 : 2;
	word excluded : 1;
	word unknown10a_3 : 13;
};

struct s_counted_object_header
{
	byte unknown00[8];
	s_counted_object *object;
};

extern s_record_pool *g_object_list_headers;

// Counts the objects in the list that are still alive, that is, whose body vitality is not used up.
// @retail 0x1defb0
short object_list_get_survivor_count(long list_index)
{
	struct { long reference; } state;
	long count = 0;
	if (list_index != NONE)
	{
		state.reference = ((s_counted_object_list *)g_object_list_headers->data)[list_index & 0xffff].first;
		long object_index = object_list_advance_reference(&state.reference);
		while (object_index != NONE)
		{
			s_counted_object *object = ((s_counted_object_header *)g_object_headers->data)[object_index & 0xffff].object;
			if (!TEST_FIELD_BIT(object->excluded))
				count++;
			object_index = object_list_next_inlined(&state.reference);
		}
	}
	return (short)count;
}

/* The users field counts script variables that hold the list. */
struct s_mutable_object_list
{
 word salt;
 short field_02;
 short users;
 short count;
 long first;
};

s_record_pool *reference_list_create_pool(char const *name, long size, long count);
void reference_list_unlink_first_match(s_record_pool *pool, long *head, long key);
bool reference_list_has_key(long *head, s_record_pool *pool, long key);
void reference_list_free(s_record_pool *pool, long index);

// Allocates the pools for 48 script object lists and the 128 references they share.
// @retail 0x1ded00
void object_list_allocate_pools(void)
{
 g_object_list_headers = data_new_inlined("object list header", 0x30, 12, 0, g_game_state_allocator);
 g_object_list_references = reference_list_create_pool("list object", 0, 0x80);
}

// Removes the first reference to an object, decreases the list count and reports whether it was found.
// @retail 0x1dee00
bool object_list_erase_reference(long list_index, long object_index)
{
 s_mutable_object_list *list = &((s_mutable_object_list *)g_object_list_headers->data)[list_index & 0xffff];
 bool result = false;
 if (reference_list_has_key(&list->first, g_object_list_references, object_index))
 {
  reference_list_unlink_first_match(g_object_list_references, &list->first, object_index);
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
  s_mutable_object_list *list = &((s_mutable_object_list *)lists->data)[index & 0xffff];
  if (list->users == 0 && index != NONE)
  {
   // Inlining is disabled here to match the original's code.
   #pragma inline_depth(0)
   reference_list_free(g_object_list_references, list->first);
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
 long b = 0;
 long a = 0;
 real maximum = 0.0f;
 if (count > 1)
 {
  for (long i = 0; i < count; ++i)
  {
   for (long j = i + 1; j < count; ++j)
   {
    vector3f delta;
    vector3d_from_points3d(&points[j], &points[i], &delta);
    real distance = delta.j * delta.j + delta.i * delta.i + delta.k * delta.k;
    if (distance > maximum)
    {
     maximum = distance;
     b = j;
     a = i;
    }
   }
  }
  real initial_radius = (real)sqrt(maximum) * 0.5f;
  point3f midpoint;
  midpoint.x = (points[b].x + points[a].x) * 0.5f;
  midpoint.y = (points[b].y + points[a].y) * 0.5f;
  midpoint.z = (points[b].z + points[a].z) * 0.5f;
  *center = midpoint;
  real larger_radius = 0.0f;
  for (long i = 0; i < count; ++i)
  {
   real x = center->x - points[i].x;
   real y = center->y - points[i].y;
   real z = center->z - points[i].z;
   real distance = (real)sqrt(x*x + y*y + z*z);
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
