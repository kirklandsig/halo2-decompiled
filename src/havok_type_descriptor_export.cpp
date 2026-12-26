// @flags /O2 /GL-
// Havok writes a type descriptor into the eight-field record that its creation callback accepts.

#include "havok_type_descriptor_callbacks.h"

// Only six fields are written. The declared item list and count keep their previous values,
// which are zero if the caller first clears the record with havok_type_description_construct.
// @retail 0x2d9570
void c_havok_type_descriptor_values::get(s_havok_type_description *out) const
{
	out->type_name = type_name;
	out->parent_type = parent_type;
	out->callbacks = callbacks;
	out->description_size = description_size;
	out->members = members;
	out->member_count = member_count;
}
