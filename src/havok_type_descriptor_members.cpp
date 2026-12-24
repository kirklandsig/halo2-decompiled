// @flags /O2 /GL-
// Havok numbers a type's items and members separately. Each list starts with inherited entries
// in order from the root down and ends with the entries declared by this type.
// Both counts include all ancestors, and callers must keep indices within those counts.
#include "havok_type_descriptor.h"

// @retail 0x2d95e0
long c_havok_type_descriptor::item_at(int index)
{
	int parent_count = parent ? parent->get_item_count() : 0;
	if (index < parent_count)
	{
		return parent->item_at(index);
	}
	return items[index - parent_count];
}

// @retail 0x2d9620
int c_havok_type_descriptor::get_item_count()
{
	return item_count + (parent ? parent->get_item_count() : 0);
}

// @retail 0x2d9650
s_havok_type_member *c_havok_type_descriptor::get_entry(int index)
{
	int parent_count = parent ? parent->get_entry_count() : 0;
	if (index < parent_count)
	{
		return parent->get_entry(index);
	}
	return &entries[index - parent_count];
}

// @retail 0x2d9690
int c_havok_type_descriptor::get_entry_count()
{
	return entry_count + (parent ? parent->get_entry_count() : 0);
}
