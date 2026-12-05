// @flags /O2 /GL-
// Havok (third-party physics library): returns the address of a static
// object in .data.
#include "descriptor_callbacks.h"

extern descriptor_callback const g_4131fc[6];

struct object_48043c
{
	registered_descriptor fields;
};

object_48043c g_48043c = { g_4131fc };

struct class_2fc540
{
    object_48043c *function_2fc540();
};

// @retail 0x2fc540
object_48043c *class_2fc540::function_2fc540()
{
    return &g_48043c;
}
