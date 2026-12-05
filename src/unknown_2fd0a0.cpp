// @flags /O2 /GL-
// Havok (third-party physics library): returns the address of a static
// object in .data.
#include "descriptor_callbacks.h"
#include "convex_hull_shape.h"

extern descriptor_callback const g_4132b4[6];

struct object_48048c
{
	registered_descriptor fields;
};

object_48048c g_48048c = { g_4132b4 };

// @retail 0x2fd0a0
void *c_shape_array_members::v3()
{
    return &g_48048c;
}
