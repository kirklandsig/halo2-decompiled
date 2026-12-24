// @flags /O2 /GL-
// Havok (third-party physics library): returns the address of a static
// object in .data.
#include "havok_type_descriptor.h"
#include "descriptor_callbacks.h"

extern descriptor_callback const g_havok_type_descriptor_callback_table[6];
extern c_havok_type_descriptor g_havok_base_type_descriptor;

struct s_havok_descriptor_own_type
{
	c_havok_type_descriptor fields;
};

s_havok_descriptor_own_type g_havok_descriptor_type = {
	c_havok_type_descriptor(0, (long)&g_havok_base_type_descriptor, g_havok_type_descriptor_callback_table, 0x20, 0, 0, 0, 0) // verified at 0x378b60
};

// Returns the type descriptor that describes type descriptors.
// @retail 0x2da040
s_havok_descriptor_own_type *c_havok_type_descriptor::havok_type_descriptor_get_own_type()
{
    return &g_havok_descriptor_type;
}
