// @flags /O2 /Ob1 /Gr
/* Making and filling the object lists that scripts work with. A list (g_object_list_headers) is the head of a
   chain of references (g_object_list_references), each of which names one object. */

#include "base_definitions.h"
#include "globals.h"
#include "object_list_creation.h"
#include "script_object_list.h"
#include "object_list_storage.h"
#include "record_pool.h"
#if GAME_BUILD
#include "game_notes.h"
#endif

// Creates an empty list and returns its index or NONE.
// When there is no room it frees lists held by no script variable and tries once more.
// @retail 0x1ded60
long object_list_create(void)
{
	s_record_pool *lists = g_object_list_headers;
	long list_index = record_pool_allocate(lists);

	if (list_index == NONE)
	{
		object_lists_garbage_collect();
		list_index = record_pool_allocate(lists);
	}

	if (list_index != NONE)
	{
		s_script_object_list *list =
			&((s_script_object_list *)lists->data)[list_index & k_record_pool_index_mask];
		list->count = 0;
		list->first_reference_index = NONE;
	}
#if GAME_BUILD
	else
		port_game_note("the scripts of this level keep more than 48 lists of objects: a new one stays empty");
#endif

	return list_index;
}

// Adds an object at the head of a list. The count grows even when there is no free reference left for it.
// @retail 0x1dedb0
void object_list_prepend(long list_index, long object_index)
{
#if GAME_BUILD /* No list was free. The console's code writes to the place of list 65,535, far past the last. */
	if (list_index == NONE)
		return;
#endif
	s_script_object_list *list =
		&((s_script_object_list *)g_object_list_headers->data)[list_index & k_record_pool_index_mask];
	long reference_index = record_pool_allocate(g_object_list_references);

	if (reference_index != NONE)
	{
		s_script_object_reference *reference = (s_script_object_reference *)(g_object_list_references->data +
			(reference_index & k_record_pool_index_mask) * g_object_list_references->size);
		reference->object_index = object_index;
		reference->next_reference_index = list->first_reference_index;
		list->first_reference_index = reference_index;
	}

	list->count++;
}
