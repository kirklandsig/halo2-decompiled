// @flags /O2 /GL-
// The physics library builds its static type descriptors from eight arguments. The lists contain only the items and
// members declared by this type. Lookups follow the parent link for inherited entries.
#include "physlib_type_descriptor.h"

// Builds a type descriptor from eight individual values. The parent comes before the callback table
// in the argument list. The settings record puts the callbacks first.
// @retail 0x2d9750
c_physlib_type_descriptor::c_physlib_type_descriptor(long name_address, long parent_address, descriptor_callback const *operations,
	long size_in_bytes, long item_list, long number_of_items, long member_list, long number_of_members)
	: type_name(name_address), parent_type(parent_address), callbacks(operations), description_size(size_in_bytes),
	  declared_items(item_list), item_count(number_of_items), members(member_list), member_count(number_of_members)
{
}
