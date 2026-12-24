// @flags /O2 /GL-
// Havok (third-party physics library): builds the eight-value object from a
// structure, with its second and third values swapped.
#include "havok_type_descriptor.h"

// Describes a type by name, parent, callbacks, size and members and includes inherited entries in lookups.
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
