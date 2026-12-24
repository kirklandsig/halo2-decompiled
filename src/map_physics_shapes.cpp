// @flags /O2 /Gr
// When a map loads, the game constructs its collision shapes in place in the tag data.

#include "base_definitions.h"
#include "globals.h"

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

long cache_list_find_next(s_tag_iterator *iterator);
void collision_model_construct_shapes(long tag_index);
void vehicle_construct_sphere_shapes(void *vehicle_physics);
void physics_model_construct_shapes(long tag_index, bool restore);

// Biped and creature tags store the same sphere and capsule tables at different offsets.
// Collision models, physics models and vehicles each have their own shape layout.
// @retail 0x11c840
void map_construct_physics_shapes()
{
    s_tag_iterator iterator;
    iterator.next_index = 0;
    iterator.group_tag = NONE;
    long tag_index = cache_list_find_next(&iterator);
    while (tag_index != NONE)
    {
        switch (*(dword *)&g_tag_instances[(short)tag_index])
        {
        case 0x62697064: // A biped uses the 'bipd' tag group.
            ((s_part_table *)(g_tag_instances[tag_index & 0xffff].bytes + 0x264))->construct_shapes();
            break;
        case 0x636f6c6c:
            collision_model_construct_shapes(tag_index);
            break;
        case 0x63726561: // A creature uses the 'crea' tag group.
            ((s_part_table *)(g_tag_instances[tag_index & 0xffff].bytes + 0xd4))->construct_shapes();
            break;
        case 0x70686d6f:
            physics_model_construct_shapes(tag_index, false);
            break;
        case 0x76656869:
            vehicle_construct_sphere_shapes(g_tag_instances[tag_index & 0xffff].bytes + 0x2ac);
            break;
        }
        tag_index = cache_list_find_next(&iterator);
    }
}
