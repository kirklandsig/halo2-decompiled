// @flags /O2 /GL-
// The shape list descriptor inherits the shape collection fields and supplies
// callbacks for reading and writing the list.

#include "descriptor_callbacks.h"
#include "shape_child_list.h"

extern descriptor_callback const g_havok_shape_list_callback_table[6];
struct s_havok_shape_collection_descriptor;
extern s_havok_shape_collection_descriptor g_havok_shape_collection_type;

struct s_havok_shape_list_type
{
	c_havok_type_descriptor fields;
};

s_havok_shape_list_type g_havok_shape_list_type = {
	c_havok_type_descriptor(0, (long)&g_havok_shape_collection_type, g_havok_shape_list_callback_table, 0x1c, 0, 0, 0, 0)
};

// @retail 0x2fde30
void *c_havok_shape_list::v3()
{
    return &g_havok_shape_list_type;
}
