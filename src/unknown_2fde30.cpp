// @flags /O2 /GL-
// Havok (third-party physics library): returns the address of a static
// object in .data.
#include "descriptor_callbacks.h"
#include "shape_child_list.h"

extern descriptor_callback const g_413324[6];

struct object_4804b4
{
	registered_descriptor fields;
};

object_4804b4 g_4804b4 = { g_413324 };

// @retail 0x2fde30
void *list_shape_2fc120::v3()
{
    return &g_4804b4;
}
