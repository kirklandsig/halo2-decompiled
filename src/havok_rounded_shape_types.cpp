// @flags /O2 /GL-
// Havok (third-party physics library): returns the address of a static
// object in .data.
#include "eight_values_2d96c0.h"

extern eight_values_2d96c0 g_4802d0;

struct object_4802a8
{
    eight_values_2d96c0 fields;
};

object_4802a8 g_4802a8 = {
    eight_values_2d96c0(0, (long)&g_4802d0, 0, 8, 0, 0, 0, 0) // verified at 0x378c20
};
// its parent, which only other descriptors name; verified at 0x378c50
struct object_4802f8;
extern object_4802f8 g_4802f8;
eight_values_2d96c0 g_4802d0(0, (long)&g_4802f8, 0, 4, 0, 0, 0, 0);

struct class_2df1c0
{
    object_4802a8 *function_2df1c0();
};

// @retail 0x2df1c0
object_4802a8 *class_2df1c0::function_2df1c0()
{
    return &g_4802a8;
}
