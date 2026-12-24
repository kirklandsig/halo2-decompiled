#include "base_definitions.h"
#include "globals.h"
// @flags /O2 /Gr

struct s_tag_iterator
{
    long unknown00;
    long unknown04;
    long datum_index;
    long next_index;
    long group_tag;
};

class c_part;
struct s_pair_element;
struct s_single_element;
struct s_part_table
{
    byte unknown00[0x20];
    long pair_a_count;
    s_pair_element *pairs_a;
    long single_count;
    s_single_element *singles;
    long pair_b_count;
    s_pair_element *pairs_b;
    void construct_shapes();
    c_part *get_shape(long index);
};

long cache_list_find_next(s_tag_iterator *arg_0);
void collision_model_construct_shapes(long arg_0);
void vehicle_construct_sphere_shapes(void *arg_0);
void physics_model_construct_shapes(long arg_0, bool arg_1);

// Goes through all tags and constructs the shapes of bipeds, creatures, vehicles and physics models.
// @retail 0x11c840
void map_construct_physics_shapes()
{
    s_tag_iterator local_0;
    local_0.next_index = 0;
    local_0.group_tag = NONE;
    long local_1 = cache_list_find_next(&local_0);
    while (local_1 != NONE)
    {
        switch (*(dword *)&g_tag_instances[(short)local_1])
        {
        case 0x62697064:
            ((s_part_table *)(g_tag_instances[local_1 & 0xffff].bytes + 0x264))->construct_shapes();
            break;
        case 0x636f6c6c:
            collision_model_construct_shapes(local_1);
            break;
        case 0x63726561:
            ((s_part_table *)(g_tag_instances[local_1 & 0xffff].bytes + 0xd4))->construct_shapes();
            break;
        case 0x70686d6f:
            physics_model_construct_shapes(local_1, false);
            break;
        case 0x76656869:
            vehicle_construct_sphere_shapes(g_tag_instances[local_1 & 0xffff].bytes + 0x2ac);
            break;
        }
        local_1 = cache_list_find_next(&local_0);
    }
}
