// @flags /O2 /GL-
// Havok (third-party physics library): returns the address of a static
// object in .data.
#include "eight_values_2d96c0.h"
#include "descriptor_callbacks.h"

extern descriptor_callback const g_411fa8[6];

struct object_4801ac
{
	registered_descriptor fields;
};

object_4801ac g_4801ac = { g_411fa8 };

// @retail 0x2da040
object_4801ac *eight_values_2d96c0::function_2da040()
{
    return &g_4801ac;
}
