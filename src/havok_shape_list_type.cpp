// @flags /O2 /GL-
// The shape list descriptor inherits the shape collection fields and supplies
// callbacks for reading and writing the list.

#include "descriptor_callbacks.h"
#include "physics_shape_list.h"
#include "havok_shape_collection_descriptor.h"

extern descriptor_callback const g_havok_shape_list_callback_table[k_havok_descriptor_callback_count];

struct s_havok_shape_list_type
{
	c_havok_type_descriptor fields;
};

// The fourth argument sizes the creation record. The live list also has room for four children.
s_havok_shape_list_type g_havok_shape_list_type = {
	c_havok_type_descriptor(0, (long)&g_havok_shape_collection_type, g_havok_shape_list_callback_table,
		(long)sizeof(s_havok_shape_list_info), 0, 0, 0, 0)
};

// @retail 0x2fde30
void *c_havok_shape_list::get_type_descriptor()
{
	return &g_havok_shape_list_type;
}
