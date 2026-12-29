/* The lists of game objects that level scripts make, and the functions that walk through one.
   A list is a header (s_script_object_list) and a chain of links (s_script_object_reference), each of which names
   one object. Up to 48 lists share a pool of 128 links. A walk begins with object_list_begin_walk and goes on with
   object_list_advance_reference. The forms that end in _inlined do the same. */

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

/* Begins a walk: returns the index of the list's first object and leaves reference_index at the next link.
   An empty list returns NONE and sets reference_index to NONE.
   A list_index of NONE returns NONE and leaves reference_index untouched. */
long object_list_begin_walk(long list_index, long *reference_index);

/* Goes on with a walk: returns the index of the object at the current link and advances to the next link, or returns
   NONE at the end. */
long object_list_advance_reference(long *reference_index);

/* Begins a walk just as object_list_begin_walk does, for the script functions into which the original inlines it.
   They still call object_list_advance_reference to read the first link. */
inline long object_list_begin_walk_inlined(long list_index, long *reference_index)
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

/* Goes on with a walk just as object_list_advance_reference does, for the script loops into which the original
   inlines it. Both forms prefetch the next link while reading this one. */
inline long object_list_advance_reference_inlined(long *reference_index)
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
