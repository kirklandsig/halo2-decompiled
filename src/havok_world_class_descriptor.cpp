// @flags /O2 /GL-
// Havok (third-party physics library): returns the address of a static
// object in .data.
#include "descriptor_callbacks.h"
#include "world_3101c0.h"

extern descriptor_callback const g_413bf8[6];

extern c_havok_type_descriptor g_480120;

static char const world_class_name[] = "hkWorld";

struct s_havok_world_class
{
	c_havok_type_descriptor fields;
};

s_havok_world_class g_4805e0 = {
	c_havok_type_descriptor((long)world_class_name, (long)&g_480120, g_413bf8, 0x90, 0, 0, 0, 0)
};

// @retail 0x3111c0
void *c_havok_world::v3()
{
    return &g_4805e0;
}
