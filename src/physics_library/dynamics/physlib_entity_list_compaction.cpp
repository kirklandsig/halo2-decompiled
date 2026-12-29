// @flags /O2 /GL-
// Detaching a listener, constraint or action can leave a null entry in its list.
// Compaction closes these gaps without changing the order of later callbacks.
#include "physlib_constraint_entities.h"

// Removes null entries and keeps the remaining references in their original order.
// Only entries after the first gap need to move.
static __forceinline void physlib_entity_compact_references(s_physlib_entity_reference_list *list)
{
	long count = list->size;
	long i;
	for (i = 0; i < count; i++)
	{
		if (list->data[i] == 0)
		{
			break;
		}
	}
	long kept = i;
	for (i = kept + 1; i < count; i++)
	{
		if (list->data[i] != 0)
		{
			list->data[kept] = list->data[i];
			kept++;
		}
	}
	list->resize(kept);
}

// @retail 0x30d320
void c_physlib_entity_list_compactor::physlib_entity_compact_constraints()
{
	physlib_entity_compact_references(&constraints);
}

// @retail 0x30d390
void c_physlib_entity_list_compactor::physlib_entity_compact_actions()
{
	physlib_entity_compact_references(&actions);
}

// @retail 0x30d400
void c_physlib_entity_list_compactor::physlib_entity_compact_reference_lists()
{
	physlib_entity_compact_references(&entity_listeners);
	physlib_entity_compact_constraints();
	physlib_entity_compact_actions();
}
