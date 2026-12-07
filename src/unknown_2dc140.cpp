// @flags /O2 /GL-
// Havok (third-party physics library): returns the address of a static
// object in .data.
#include "descriptor_callbacks.h"
#include "child_shape_2dbfc0.h"

extern descriptor_callback const g_412368[6];

struct object_48027c
{
	registered_descriptor fields;
};

object_48027c g_48027c = { g_412368 };

// @retail 0x2dc140
void *c_2dbfc0::v3()
{
    return &g_48027c;
}
