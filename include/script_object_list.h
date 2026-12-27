/* Scripts walk lists of game objects by following links between records.
   Up to 48 lists share a pool of 128 object references. */

#ifndef SCRIPT_OBJECT_LIST_H
#define SCRIPT_OBJECT_LIST_H

#include "base_definitions.h"
#include "globals.h"
#include <xmmintrin.h>

/* One link in the pool shared by all script lists. */
struct s_script_object_reference
{
	short salt; /* Zero for a free slot, as in every record pool. */
	byte unknown02[2];
	long object_index;
	long next_reference_index; /* NONE ends the chain. */
};
CHECK_SIZE(s_script_object_reference, 0xc);

/* The header of one list. Garbage collection frees lists held by no script variable. Deleting an object also
   frees a global variable's list if removing the object brings its count to zero. */
struct s_script_object_list
{
	short salt;
	byte unknown02[2];
	short reference_count; /* Variables holding this list. Zero allows garbage collection. */
	short count; /* A prepend adds one even if the pool has no free link. */
	long first_reference_index; /* NONE for an empty chain. */
};
CHECK_SIZE(s_script_object_list, 0xc);
CHECK_OFFSET(s_script_object_list, reference_count, 4);
CHECK_OFFSET(s_script_object_list, count, 6);
CHECK_OFFSET(s_script_object_list, first_reference_index, 8);

extern s_record_pool *g_object_list_headers;
extern s_record_pool *g_object_list_references;

/* Returns the first object index and leaves reference_index at the next link.
   An empty list returns NONE and sets reference_index to NONE.
   A list_index of NONE returns NONE and leaves reference_index untouched. */
long script_list_head_object(long list_index, long *reference_index);

/* Returns the object at the current link and advances to the next link, or returns NONE at the end. */
long object_list_advance_reference(long *reference_index);

/* Returns the first object index and leaves reference_index at the next link.
   An empty list returns NONE and sets reference_index to NONE. A list_index of NONE
   returns NONE and leaves reference_index untouched.
   The original inlines script_list_head_object in these script functions.
   They still call object_list_advance_reference to read the first link. */
inline long object_list_get_first_inlined(long list_index, long *reference_index)
{
	long object_index = NONE;
	if (list_index != NONE)
	{
		*reference_index =
			((s_script_object_list *)g_object_list_headers->data)
				[list_index & k_record_pool_index_mask].first_reference_index;
		object_index = object_list_advance_reference(reference_index);
	}
	return object_index;
}

/* Returns the current object index and advances to the next link, or returns NONE at the end.
   The original inlines object_list_advance_reference in these script loops.
   It also prefetches the next link while reading this one. */
inline long script_list_advance_reference(long *reference_index)
{
	long object_index;
	if (*reference_index != NONE)
	{
		long size = g_object_list_references->size;
		byte *data = g_object_list_references->data;
		s_script_object_reference *reference =
			(s_script_object_reference *)(data + (*reference_index & k_record_pool_index_mask) * size);
		long next = reference->next_reference_index;

		if (next != NONE)
			_mm_prefetch((const char *)(data + (next & k_record_pool_index_mask) * size), _MM_HINT_T0);

		*reference_index = next;
		object_index = reference->object_index;
	}
	else
	{
		object_index = NONE;
	}
	return object_index;
}

#endif
