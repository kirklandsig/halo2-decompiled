/* SCRIPT_OBJECT_LIST.H */

#ifndef SCRIPT_OBJECT_LIST_H
#define SCRIPT_OBJECT_LIST_H

#include "base_definitions.h"
#include "globals.h"
#include <xmmintrin.h>

/* the first object of an object list; reference_index then walks the rest */
long script_list_head_object(long list_index, long *reference_index);
long object_list_advance_reference(long *reference_index);

/* the object references of the object lists (g_object_list_references, object_list_storage.cpp) */
struct s_script_object_reference
{
	byte unknown00[4];
	long object_index;
	long next_reference_index;
};

extern s_record_pool *g_object_list_references;

/* the object lists (g_object_list_headers), 12 bytes each */
struct s_script_object_list
{
	byte unknown00[8];
	long first_reference_index;
};

extern s_record_pool *g_object_list_headers;

/* the inline copy of script_list_head_object (0x1dee50) that retail places in
   callers in other files */
inline long object_list_get_first_inlined(long list_index, long *reference_index)
{
	long object_index = NONE;
	if (list_index != NONE)
	{
		*reference_index = ((s_script_object_list *)g_object_list_headers->data)[list_index & 0xffff].first_reference_index;
		object_index = object_list_advance_reference(reference_index);
	}
	return object_index;
}

/* the inline copy of object_list_advance_reference that LTCG places in callers' loops */
inline long script_list_advance_reference(long *reference_index)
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
	{
		object_index = NONE;
	}
	return object_index;
}

#endif