#include "base_definitions.h"
#include "globals.h"

// @flags /O2 /Gr

void collision_bsp_construct_shapes(long arg_1, void *arg_0);

struct s_permutation_physics_shapes
{
    byte field_0[8];
    byte *field_8;
    long field_c;
    byte *field_10;
};

struct s_collision_model_region
{
    long field_0;
    long field_4;
    s_permutation_physics_shapes *field_8;
};

struct s_collision_model_regions_view
{
    byte field_0[0x1c];
    long field_1c;
    s_collision_model_region *field_20;
};

// Walks all regions and permutations of a collision model and builds the physics shapes for each BSP.
// @retail 0x2122b0
void collision_model_construct_shapes(long arg_0)
{
    s_collision_model_regions_view *local_0 = (s_collision_model_regions_view *)g_tag_instances[arg_0 & 0xffff].bytes;
    for (long local_1 = 0; local_1 < local_0->field_1c; local_1++)
    {
        s_collision_model_region *local_2 = &local_0->field_20[local_1];
        for (long local_3 = 0; local_3 < local_2->field_4; local_3++)
        {
            s_permutation_physics_shapes *local_4 = &local_2->field_8[local_3];
            for (long local_5 = 0; local_5 < local_4->field_c; local_5++)
            {
                byte *blocks = local_4->field_8;

                collision_bsp_construct_shapes((long)(local_4->field_10 + local_5 * 0x70), blocks + local_5 * 0x44 + 4);
            }
        }
    }
}
