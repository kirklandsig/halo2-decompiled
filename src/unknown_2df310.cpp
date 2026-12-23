// @flags /O2 /GL-
// Havok (third-party physics library): returns the address of a static
// object in .data.
#include "eight_values_2d96c0.h"

extern descriptor_callback const g_4124d0[6];
struct object_4802a8;
extern object_4802a8 g_4802a8;

struct object_480320
{
    eight_values_2d96c0 fields;
};

object_480320 g_480320 = {
    eight_values_2d96c0(0, (long)&g_4802a8, g_4124d0, 0x30, 0, 0, 0, 0) // verified at 0x378cb0
};

struct class_2df310
{
    object_480320 *function_2df310();
};

// @retail 0x2df310
object_480320 *class_2df310::function_2df310()
{
    return &g_480320;
}
