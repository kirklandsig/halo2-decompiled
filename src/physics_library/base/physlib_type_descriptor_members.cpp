// @flags /O2 /GL-
// The physics library numbers a type's items and members separately. Each list starts with
// inherited entries in order from the root down and ends with the entries declared by this type.
// The stored counts cover only this type. The count methods include all ancestors.
// Callers must keep indices within those totals.
#include "physlib_type_descriptor.h"

// @retail 0x2d95e0
long c_physlib_type_descriptor::item_at(int index)
{
	int parent_count = parent ? parent->get_item_count() : 0;
	if (index < parent_count)
	{
		return parent->item_at(index);
	}
	return items[index - parent_count];
}

// @retail 0x2d9620
int c_physlib_type_descriptor::get_item_count()
{
	return item_count + (parent ? parent->get_item_count() : 0);
}

// @retail 0x2d9650
s_physlib_type_member *c_physlib_type_descriptor::get_member(int index)
{
	int parent_count = parent ? parent->get_member_count() : 0;
	if (index < parent_count)
	{
		return parent->get_member(index);
	}
	return &declared_members[index - parent_count];
}

// @retail 0x2d9690
int c_physlib_type_descriptor::get_member_count()
{
	return member_count + (parent ? parent->get_member_count() : 0);
}
