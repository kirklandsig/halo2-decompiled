// @flags /O2 /GL-
// The Havok creation callback builds a type descriptor from an eight-field settings record.
// The callback table precedes the parent in the record and follows it in the descriptor.
#include "havok_type_descriptor.h"

// The descriptor shares the lists from the record and looks up inherited entries through the parent.
// @retail 0x2d96c0
c_havok_type_descriptor::c_havok_type_descriptor(s_havok_type_descriptor_settings const &values)
{
	type_name = values.type_name;
	parent_type = values.parent;
	callbacks = values.callbacks;
	description_size = values.description_size;
	declared_items = values.declared_items;
	declared_item_count = values.declared_item_count;
	members = values.members;
	member_count = values.member_count;
}
