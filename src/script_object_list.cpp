// @flags /O2 /Gr
/* The start of a script's walk over a list of game objects. The list's header names its first reference, and each
   call to object_list_advance_reference leaves the next one ready for the loop. */

#include "base_definitions.h"
#include "globals.h"
#include "script_object_list.h"

/* Returns the first object index, or NONE if the list is empty or missing.
   An empty list sets reference_index to NONE. A list_index of NONE leaves it untouched. */
// @retail 0x1dee50
long script_list_head_object(long list_index, long *reference_index)
{
	long object_index = NONE;
	if (list_index != NONE)
	{
		*reference_index = ((s_script_object_list *)g_object_list_headers->data)
			[list_index & k_record_pool_index_mask].first_reference_index;
		object_index = object_list_advance_reference(reference_index);
	}
	return object_index;
}
