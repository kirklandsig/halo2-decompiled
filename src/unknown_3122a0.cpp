// @flags /O2 /GL-
// Havok (third-party physics library): returns the address of a static
// object in .data.
#include "descriptor_callbacks.h"

extern descriptor_callback const g_4144c4[6];

struct object_480630
{
	registered_descriptor fields;
};

object_480630 g_480630 = { g_4144c4 };

struct class_3122a0
{
    object_480630 *function_3122a0();
};

// @retail 0x3122a0
object_480630 *class_3122a0::function_3122a0()
{
    return &g_480630;
}
