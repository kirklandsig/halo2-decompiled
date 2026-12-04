// @flags /O2 /GL-
// Havok (third-party physics library): returns the address of a static
// object in .data.
#include "descriptor_callbacks.h"

extern descriptor_callback const g_413bf8[6];

struct object_4805e0
{
	registered_descriptor fields;
};

object_4805e0 g_4805e0 = { g_413bf8 };

struct class_3111c0
{
    object_4805e0 *function_3111c0();
};

// @retail 0x3111c0
object_4805e0 *class_3111c0::function_3111c0()
{
    return &g_4805e0;
}
