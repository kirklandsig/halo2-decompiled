// @flags /O2 /GL-
// Havok (third-party physics library): returns the address of a static
// object in .data.
#include "eight_values_2d96c0.h"
#include "descriptor_callbacks.h"

extern descriptor_callback const g_411fa8[6];
extern c_havok_type_descriptor g_480120;

struct s_havok_descriptor_own_type
{
	c_havok_type_descriptor fields;
};

s_havok_descriptor_own_type g_4801ac = {
	c_havok_type_descriptor(0, (long)&g_480120, g_411fa8, 0x20, 0, 0, 0, 0) // verified at 0x378b60
};

// Returns the type descriptor that describes type descriptors.
// @retail 0x2da040
s_havok_descriptor_own_type *c_havok_type_descriptor::havok_type_descriptor_get_own_type()
{
    return &g_4801ac;
}
