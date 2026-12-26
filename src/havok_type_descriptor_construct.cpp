// @flags /O2 /GL-
// Havok builds its static type descriptors from eight arguments. The lists contain only the items
// and members declared by this type. Lookups follow the parent link for inherited entries.
#include "havok_type_descriptor.h"

// The parent comes before the callback table here. The settings record puts the callbacks first.
// @retail 0x2d9750
c_havok_type_descriptor::c_havok_type_descriptor(long type_name_, long parent_type_, descriptor_callback const *callbacks_,
	long description_size_, long declared_items_, long declared_item_count_, long members_, long member_count_)
	: type_name(type_name_), parent_type(parent_type_), callbacks(callbacks_), description_size(description_size_),
	  declared_items(declared_items_), declared_item_count(declared_item_count_), members(members_), member_count(member_count_)
{
}
