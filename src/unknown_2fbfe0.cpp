// @flags /O2 /GL-
// Havok (third-party physics library): returns the address of a static
// object in .data.
#include "descriptor_callbacks.h"
#include "unknown_1c3b70.h"

extern descriptor_callback const g_413178[6];
struct object_4802f8;
extern object_4802f8 g_4802f8;

struct object_4803ec
{
	eight_values_2d96c0 fields;
};

object_4803ec g_4803ec = {
	eight_values_2d96c0(0, (long)&g_4802f8, g_413178, 8, 0, 0, 0, 0) // verified at 0x378dd0
};

// @retail 0x2fbfe0
void *c_1c5910::v3()
{
    return &g_4803ec;
}
