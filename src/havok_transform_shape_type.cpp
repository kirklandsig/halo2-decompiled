// @flags /O2 /GL-
// Havok (third-party physics library): returns the address of a static
// object in .data.
#include "eight_values_2d96c0.h"

extern descriptor_callback const g_412550[6];
struct object_4802f8;
extern object_4802f8 g_4802f8;

struct object_480370
{
    eight_values_2d96c0 fields;
};

object_480370 g_480370 = {
    eight_values_2d96c0(0, (long)&g_4802f8, g_412550, 0x50, 0, 0, 0, 0) // verified at 0x378d20
};

struct class_2df4b0
{
    object_480370 *function_2df4b0();
};

// @retail 0x2df4b0
object_480370 *class_2df4b0::function_2df4b0()
{
    return &g_480370;
}
