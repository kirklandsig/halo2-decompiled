// @flags /O2 /GL-
// Havok (third-party physics library): returns the address of a static
// object in .data.
#include "descriptor_callbacks.h"
#include "world_3101c0.h"

extern descriptor_callback const g_413bf8[6];

extern eight_values_2d96c0 g_480120;

static char const world_class_name[] = "hkWorld";

struct object_4805e0
{
	eight_values_2d96c0 fields;
};

object_4805e0 g_4805e0 = {
	eight_values_2d96c0((long)world_class_name, (long)&g_480120, g_413bf8, 0x90, 0, 0, 0, 0)
};

// @retail 0x3111c0
void *c_3101c0::v3()
{
    return &g_4805e0;
}
