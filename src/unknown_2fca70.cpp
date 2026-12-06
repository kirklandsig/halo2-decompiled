// @flags /O2 /GL-
// Havok (third-party physics library): returns the address of a static
// object in .data.
#include "descriptor_callbacks.h"
#include "triangle_shape.h"

extern descriptor_callback const g_413264[6];

struct object_480464
{
	registered_descriptor fields;
};

object_480464 g_480464 = { g_413264 };

// @retail 0x2fca70
void *c_triangle_shape::v3()
{
    return &g_480464;
}
