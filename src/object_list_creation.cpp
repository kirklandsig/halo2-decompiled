// @flags /O2 /Ob1 /Gr
/* Making and filling the object lists that scripts work with. A list (g_object_list_headers) is the head of a
   chain of references (g_object_list_references), each of which names one object. */

#include "base_definitions.h"
#include "globals.h"
#include "data_array.h"

struct s_object_list
{
	word salt;
	short reference_count;
	short unknown04;
	short count;
	long first_reference_index;
};

struct s_object_list_reference
{
	word salt;
	word unknown02;
	long object_index;
	long next_reference_index;
};

extern s_record_pool *g_object_list_headers;
extern s_record_pool *g_object_list_references;

void object_lists_garbage_collect(void);

// Creates an empty list. When there is no room it frees lists held by no script variable and tries once more.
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
		s_object_list *list = &((s_object_list *)lists->data)[list_index & 0xffff];
		list->count = 0;
		list->first_reference_index = NONE;
	}

	return list_index;
}

// Adds an object at the head of a list. The count grows even when there is no free reference left for it.
// @retail 0x1dedb0
void object_list_prepend(long list_index, long object_index)
{
	s_object_list *list = &((s_object_list *)g_object_list_headers->data)[list_index & 0xffff];
	long reference_index = record_pool_allocate(g_object_list_references);

	if (reference_index != NONE)
	{
		s_object_list_reference *reference = (s_object_list_reference *)(g_object_list_references->data + (reference_index & 0xffff) * g_object_list_references->size);
		reference->object_index = object_index;
		reference->next_reference_index = list->first_reference_index;
		list->first_reference_index = reference_index;
	}

	list->count++;
}
