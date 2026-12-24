// @flags /O2 /Gr
/* OBJECT_CHILDREN_LIST.CPP: the objects below an object in the attachment tree,
   collected into a new object list (objects.cpp; outside functions lane A's
   script functions need) */

#include "base_definitions.h"
#include "globals.h"

/* an object's place in the attachment tree */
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

/* adds an object, its next objects and everything below them (of a definition,
   or of any for NONE) to an object list */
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

/* a new object list of the objects (of a definition) below an object */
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
