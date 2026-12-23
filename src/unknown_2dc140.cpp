// @flags /O2 /GL-
// Havok (third-party physics library): returns the address of a static
// object in .data.
#include "descriptor_callbacks.h"
#include "child_shape_2dbfc0.h"

extern descriptor_callback const g_412368[6];
struct object_4802a8;
extern object_4802a8 g_4802a8;

struct object_48027c
{
	eight_values_2d96c0 fields;
};

object_48027c g_48027c = {
	eight_values_2d96c0(0, (long)&g_4802a8, g_412368, 0x14, 0, 0, 0, 0) // verified at 0x378bc0
};

// @retail 0x2dc140
void *c_2dbfc0::v3()
{
    return &g_48027c;
}
