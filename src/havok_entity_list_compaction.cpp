// @flags /O2 /GL-
// Detaching a listener, constraint or action can leave a null entry in its list.
// Compaction closes these gaps without changing the order of later callbacks.
#include "havok_growable_array.h"

HAVOK_GROWABLE_ARRAY(s_havok_entity_reference_list, void *);

// Only entries after the first gap need to move.
static __forceinline void havok_entity_compact_references(s_havok_entity_reference_list *list)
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

class c_havok_entity_list_compactor
{
public:
	char unknown0[0x7c];
	s_havok_entity_reference_list entity_listeners;
	s_havok_entity_reference_list constraints;
	s_havok_entity_reference_list actions;

	void havok_entity_compact_constraints();
	void havok_entity_compact_actions();
	void havok_entity_compact_reference_lists();
};

// @retail 0x30d320
void c_havok_entity_list_compactor::havok_entity_compact_constraints()
{
	havok_entity_compact_references(&constraints);
}

// @retail 0x30d390
void c_havok_entity_list_compactor::havok_entity_compact_actions()
{
	havok_entity_compact_references(&actions);
}

// @retail 0x30d400
void c_havok_entity_list_compactor::havok_entity_compact_reference_lists()
{
	havok_entity_compact_references(&entity_listeners);
	havok_entity_compact_constraints();
	havok_entity_compact_actions();
}
