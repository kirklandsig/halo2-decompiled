// @flags /O2 /GL-
// Havok (third-party physics library): returns the address of a static
// object in .data.

#include "shape_contact_listener.h"
#include "eight_values_2d96c0.h"

struct object_4802f8;
extern object_4802f8 g_4802f8;

struct object_4804dc
{
    eight_values_2d96c0 fields;
};

object_4804dc g_4804dc = {
    eight_values_2d96c0(0, (long)&g_4802f8, 0, 4, 0, 0, 0, 0) // verified at 0x378f40
};

// @retail 0x2fdfa0
void *c_shape_contact_listener::v3()
{
    return &g_4804dc;
}
