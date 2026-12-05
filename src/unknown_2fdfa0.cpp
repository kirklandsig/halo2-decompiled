// @flags /O2 /GL-
// Havok (third-party physics library): returns the address of a static
// object in .data.

#include "shape_contact_listener.h"

struct object_4804dc
{
    long unknown0;
};

object_4804dc g_4804dc;

// @retail 0x2fdfa0
void *c_shape_contact_listener::v3()
{
    return &g_4804dc;
}
