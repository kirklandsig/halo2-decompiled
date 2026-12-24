// @flags /O2 /GL-
// Havok (third-party physics library): returns the address of a static
// object in .data.
#include "descriptor_callbacks.h"
#include "triangle_shape.h"

extern descriptor_callback const g_413264[6];
struct object_4802a8;
extern object_4802a8 g_4802a8;

struct object_480464
{
	eight_values_2d96c0 fields;
};

object_480464 g_480464 = {
	eight_values_2d96c0(0, (long)&g_4802a8, g_413264, 0x40, 0, 0, 0, 0) // verified at 0x378e80
};

// @retail 0x2fca70
void *c_triangle_shape::v3()
{
    return &g_480464;
}
