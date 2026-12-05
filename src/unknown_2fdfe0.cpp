// @flags /O2 /GL-
// Havok (third-party physics library): returns the address of a static
// object in .data.
#include "descriptor_callbacks.h"

extern descriptor_callback const g_413394[6];

struct object_480504
{
	registered_descriptor fields;
};

object_480504 g_480504 = { g_413394 };

struct class_2fdfe0
{
    object_480504 *function_2fdfe0();
};

// @retail 0x2fdfe0
object_480504 *class_2fdfe0::function_2fdfe0()
{
    return &g_480504;
}
