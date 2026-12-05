// @flags /O2 /GL-
// Havok (third-party physics library): returns the address of a static
// object in .data.
#include "descriptor_callbacks.h"
#include "world_3101c0.h"

extern descriptor_callback const g_413bf8[6];

struct object_4805e0
{
	registered_descriptor fields;
};

object_4805e0 g_4805e0 = { g_413bf8 };

// @retail 0x3111c0
void *c_3101c0::v3()
{
    return &g_4805e0;
}
