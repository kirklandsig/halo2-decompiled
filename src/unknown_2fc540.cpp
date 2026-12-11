// @flags /O2 /GL-
// Havok (third-party physics library): returns the address of a static
// object in .data.
#include "descriptor_callbacks.h"
#include "sphere_set_shape.h"

extern descriptor_callback const g_4131fc[6];

struct object_48043c
{
	registered_descriptor fields;
};

object_48043c g_48043c = { g_4131fc };

// @retail 0x2fc540
void *c_sphere_set_shape::v3()
{
    return &g_48043c;
}
