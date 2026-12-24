// @flags /O2 /GL-
// Havok (third-party physics library): returns the address of a static
// object in .data.
#include "eight_values_2d96c0.h"
#include "descriptor_callbacks.h"

extern descriptor_callback const g_411fa8[6];
extern eight_values_2d96c0 g_480120;

struct object_4801ac
{
	eight_values_2d96c0 fields;
};

object_4801ac g_4801ac = {
	eight_values_2d96c0(0, (long)&g_480120, g_411fa8, 0x20, 0, 0, 0, 0) // verified at 0x378b60
};

// @retail 0x2da040
object_4801ac *eight_values_2d96c0::function_2da040()
{
    return &g_4801ac;
}
