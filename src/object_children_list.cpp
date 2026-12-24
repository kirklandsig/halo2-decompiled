// @flags /O2 /Gr
/* Collects the objects that are attached below an object into a new object list (object_list_creation.cpp),
   for the script functions. */

#include "base_definitions.h"
#include "globals.h"

/* An object's place in the attachment tree: its next sibling and its first child. */
struct s_object_tree_view
{
	long definition_index;
	byte unknown04[0xc - 4];
	long next_object_index;
	long first_object_index;
};

struct s_object_tree_header_view
{
	byte unknown00[8];
	s_object_tree_view *object;
};

long object_list_create(void);
void object_list_prepend(long list_index, long object_index);

static inline s_object_tree_view *object_tree_get(long object_index)
{
	return ((s_object_tree_header_view *)g_object_headers->data)[object_index & 0xffff].object;
}

/* Adds an object, the siblings after it and everything attached below them to an object list. Only objects of
   the given definition are added, or all of them for NONE. */
// @retail 0xbf8f0
void __stdcall object_list_append_tree(long object_index, long definition_index, long list_index)
{
	do
	{
		s_object_tree_view *object = object_tree_get(object_index);
		if (object->definition_index == definition_index || definition_index == NONE)
			object_list_prepend(list_index, object_index);
		if (object->next_object_index != NONE)
			object_list_append_tree(object->next_object_index, definition_index, list_index);
		object_index = object->first_object_index;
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
			long first_object_index = object_tree_get(object_index)->first_object_index;
			if (first_object_index != NONE)
				object_list_append_tree(first_object_index, definition_index, list_index);
		}
	}
	return list_index;
}
