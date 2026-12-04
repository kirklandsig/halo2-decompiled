// @flags /O2 /GL-
// Havok (third-party physics library): returns the address of a static
// object in .data.
#include "descriptor_callbacks.h"

extern descriptor_callback const g_412368[6];

struct object_48027c
{
	registered_descriptor fields;
};

object_48027c g_48027c = { g_412368 };

struct class_2dc140
{
    object_48027c *function_2dc140();
};

// @retail 0x2dc140
object_48027c *class_2dc140::function_2dc140()
{
    return &g_48027c;
}
