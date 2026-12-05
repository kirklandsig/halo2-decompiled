// @flags /O2 /GL-
// Havok (third-party physics library): returns the address of a static
// object in .data.
#include "descriptor_callbacks.h"
#include "unknown_1c3b70.h"

extern descriptor_callback const g_413178[6];

struct object_4803ec
{
	registered_descriptor fields;
};

object_4803ec g_4803ec = { g_413178 };

// @retail 0x2fbfe0
void *c_1c5910::v3()
{
    return &g_4803ec;
}
