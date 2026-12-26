// @flags /O2 /Gr
/* Collects the objects that are attached below an object into a new object list (object_list_creation.cpp),
   for the script functions. */

#include "base_definitions.h"
#include "globals.h"
#include "object_datum.h"
#include "object_children_list.h"
#include "object_list_creation.h"

/* Adds an object, the siblings after it and everything attached below them to an object list. Only objects of
   the given definition are added, or all of them for NONE. */
// @retail 0xbf8f0
void __stdcall object_list_prepend_tree(long object_index, long definition_index, long list_index)
{
	do
	{
		s_object_common_datum *object = OBJECT_DATUM_AT(object_index);
		if (object->definition_index == definition_index || definition_index == NONE)
			object_list_prepend(list_index, object_index);
		if (object->next_sibling_index != NONE)
			object_list_prepend_tree(object->next_sibling_index, definition_index, list_index);
		object_index = object->first_child_index;
	} while (object_index != NONE);
}

/* Returns a new list of the objects of a definition (NONE for any) below an object. The object itself is not
   in it. The result is NONE without an object or when no list is free. */
// @retail 0xbf950
long object_list_from_children(long object_index, long definition_index)
{
	long list_index = NONE;

	if (object_index != NONE)
	{
		list_index = object_list_create();
		if (list_index != NONE)
		{
			long first_child_index = OBJECT_DATUM_AT(object_index)->first_child_index;
			if (first_child_index != NONE)
				object_list_prepend_tree(first_child_index, definition_index, list_index);
		}
	}
	return list_index;
}
