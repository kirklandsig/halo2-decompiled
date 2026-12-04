// @flags /O2 /GL-
// Havok (third-party physics library): returns the address of a static
// object in .data.
#include "descriptor_callbacks.h"

extern descriptor_callback const g_413090[6];

struct object_48039c
{
	registered_descriptor fields;
};

object_48039c g_48039c = { g_413090 };

struct class_2fbac0
{
    object_48039c *function_2fbac0();
};

// @retail 0x2fbac0
object_48039c *class_2fbac0::function_2fbac0()
{
    return &g_48039c;
}
