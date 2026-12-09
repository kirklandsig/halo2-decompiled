// @flags /O2 /GL-
// Havok (third-party physics library): returns the address of a static
// object in .data.
#include "unknown_1eb350.h"

struct object_480414
{
    long unknown0;
};

object_480414 g_480414;

// @retail 0x2fc520
void *c_shape_reference::v3()
{
    return &g_480414;
}
