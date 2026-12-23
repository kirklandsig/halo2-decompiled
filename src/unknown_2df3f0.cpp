// @flags /O2 /GL-
// Havok (third-party physics library): returns the address of a static
// object in .data.
#include "eight_values_2d96c0.h"

extern descriptor_callback const g_412508[6];
struct object_4802a8;
extern object_4802a8 g_4802a8;

struct object_480348
{
    eight_values_2d96c0 fields;
};

object_480348 g_480348 = {
    eight_values_2d96c0(0, (long)&g_4802a8, g_412508, 8, 0, 0, 0, 0) // verified at 0x378cf0
};

struct class_2df3f0
{
    object_480348 *function_2df3f0();
};

// @retail 0x2df3f0
object_480348 *class_2df3f0::function_2df3f0()
{
    return &g_480348;
}
