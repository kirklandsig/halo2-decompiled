// @flags /O2 /GL-
// Havok (third-party physics library): an object drops the cleared entries
// from three of its lists, keeping the others in order.
#include "havok_growable_array.h"

ELEMENTS_2D91D0(s_havok_entity_reference_list, void *);

// drops the null entries, keeping the others in order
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
	s_havok_entity_reference_list third;
	s_havok_entity_reference_list first;
	s_havok_entity_reference_list second;

	void havok_entity_compact_constraints();
	void havok_entity_compact_actions();
	void havok_entity_compact_reference_lists();
};

// Removes cleared entries from the entity constraint list while preserving the order of the rest.
// @retail 0x30d320
void c_havok_entity_list_compactor::havok_entity_compact_constraints()
{
	havok_entity_compact_references(&first);
}

// Removes cleared entries from the entity action list while preserving the order of the rest.
// @retail 0x30d390
void c_havok_entity_list_compactor::havok_entity_compact_actions()
{
	havok_entity_compact_references(&second);
}

// Compacts the listener, constraint and action arrays without reordering the surviving entries.
// @retail 0x30d400
void c_havok_entity_list_compactor::havok_entity_compact_reference_lists()
{
	havok_entity_compact_references(&third);
	havok_entity_compact_constraints();
	havok_entity_compact_actions();
}
