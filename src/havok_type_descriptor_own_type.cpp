// @flags /O2 /GL-
// All Havok type descriptors share a single descriptor for their own type.
// It lives in the data section and its callbacks work with 32-byte description records.
#include "havok_type_descriptor.h"
#include "descriptor_callbacks.h"

extern descriptor_callback const g_havok_type_descriptor_callback_table[6];
extern c_havok_type_descriptor g_havok_base_type_descriptor;

struct s_havok_descriptor_own_type
{
	c_havok_type_descriptor fields;
};

s_havok_descriptor_own_type g_havok_descriptor_type = {
	c_havok_type_descriptor(0, (long)&g_havok_base_type_descriptor, g_havok_type_descriptor_callback_table, 0x20, 0, 0, 0, 0)
};

// @retail 0x2da040
s_havok_descriptor_own_type *c_havok_type_descriptor::havok_type_descriptor_get_own_type()
{
    return &g_havok_descriptor_type;
}
