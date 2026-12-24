// @flags /O2 /Gr
/* SCRIPT_OBJECT_LIST.CPP: the first object of a script object list (the rest of
   the object lists are in object_list_creation.cpp and object_list_storage.cpp) */

#include "base_definitions.h"
#include "globals.h"
#include "script_object_list.h"

/* the first object of an object list; reference_index then walks the rest
   through object_list_advance_reference */
// @retail 0x1dee50
long script_list_head_object(long list_index, long *reference_index)
{
	long object_index = NONE;
	if (list_index != NONE)
	{
		*reference_index = ((s_script_object_list *)g_object_list_headers->data)[list_index & 0xffff].first_reference_index;
		object_index = object_list_advance_reference(reference_index);
	}
	return object_index;
}
