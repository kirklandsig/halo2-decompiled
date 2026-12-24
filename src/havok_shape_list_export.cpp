// @flags /O2 /GL-
// Havok (third-party physics library): copies an object's pairs out into two
// lists through its own method.

#include "physics_shape_list.h"

// Copies the user value and separates the shape entries into arrays of child pointers and filters.
// @retail 0x2fde10
void __cdecl havok_shape_list_export_description(c_havok_shape_list_storage const *object, s_havok_shape_list_info *lists)
{
	object->havok_shape_list_export_entries(lists);
}
