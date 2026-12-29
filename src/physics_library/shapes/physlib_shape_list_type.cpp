// @flags /O2 /GL-
// The shape list descriptor has the shape collection descriptor as its parent.
// Its callbacks in physlib_class_descriptors.cpp create a list from a description,
// update an existing list and write a list back into a description.

#include "descriptor_callbacks.h"
#include "physics_shape_list.h"
#include "physlib_shape_collection_descriptor.h"

extern descriptor_callback const g_physlib_shape_list_callback_table[k_physlib_descriptor_callback_count];

struct s_physlib_shape_list_type
{
	c_physlib_type_descriptor fields;
};

// The fourth argument sizes the creation record. The live list also has room for four children.
s_physlib_shape_list_type g_physlib_shape_list_type = {
	c_physlib_type_descriptor(0, (long)&g_physlib_shape_collection_type, g_physlib_shape_list_callback_table,
		(long)sizeof(s_physlib_shape_list_info), 0, 0, 0, 0)
};

// @retail 0x2fde30
void *c_physlib_shape_list::get_type_descriptor()
{
	return &g_physlib_shape_list_type;
}
