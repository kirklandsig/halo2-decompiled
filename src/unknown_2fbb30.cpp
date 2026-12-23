// @flags /O2 /GL-
// Havok (third-party physics library): a virtual method that returns the
// address of a static object in .data.
#include "unknown_244980.h"
#include "eight_values_2d96c0.h"

struct object_4802f8;
extern object_4802f8 g_4802f8;

struct object_4803c4
{
    eight_values_2d96c0 fields;
};

object_4803c4 g_4803c4 = {
    eight_values_2d96c0(0, (long)&g_4802f8, 0, 4, 0, 0, 0, 0) // verified at 0x378da0
};

// @retail 0x2fbb30
void *c_244980_base::v3()
{
    return &g_4803c4;
}
