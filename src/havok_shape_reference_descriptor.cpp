// @flags /O2 /GL-
// Havok (third-party physics library): returns the address of a static
// object in .data.
#include "unknown_1eb350.h"
#include "eight_values_2d96c0.h"

struct object_4802f8;
extern object_4802f8 g_4802f8;

struct object_480414
{
    eight_values_2d96c0 fields;
};

object_480414 g_480414 = {
    eight_values_2d96c0(0, (long)&g_4802f8, 0, 8, 0, 0, 0, 0) // verified at 0x378e10
};

// @retail 0x2fc520
void *c_shape_reference::v3()
{
    return &g_480414;
}
