// @flags /O2 /GL-
// Havok (third-party physics library): a virtual method that returns the
// address of a static object in .data.
#include "collision_instance_markers.h"
#include "eight_values_2d96c0.h"

struct s_havok_shape_base_type;
extern s_havok_shape_base_type g_4802f8;

struct s_havok_shape_collection_descriptor
{
    c_havok_type_descriptor fields;
};

s_havok_shape_collection_descriptor g_4803c4 = {
    c_havok_type_descriptor(0, (long)&g_4802f8, 0, 4, 0, 0, 0, 0) // verified at 0x378da0
};

// @retail 0x2fbb30
void *c_havok_shape_collection_base::v3()
{
    return &g_4803c4;
}
