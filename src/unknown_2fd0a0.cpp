// @flags /O2 /GL-
// Havok (third-party physics library): returns the address of a static
// object in .data.
#include "descriptor_callbacks.h"
#include "convex_hull_shape.h"

extern descriptor_callback const g_4132b4[6];
struct object_4802a8;
extern object_4802a8 g_4802a8;

struct object_48048c
{
	eight_values_2d96c0 fields;
};

object_48048c g_48048c = {
	eight_values_2d96c0(0, (long)&g_4802a8, g_4132b4, 0x20, 0, 0, 0, 0) // verified at 0x378ec0
};

// @retail 0x2fd0a0
void *c_shape_array_members::v3()
{
    return &g_48048c;
}
