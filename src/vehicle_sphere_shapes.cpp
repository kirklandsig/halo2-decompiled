// @flags /O2 /Gr
/* Builds the collision shape of a vehicle's friction points in the memory of its definition: sets of up to
   eight spheres, joined in one list. */

#include "base_definitions.h"
#include <new>
#include "shape_child_list.h"

#include "sphere_set_shape.h"

typedef c_physics_model_sphere_set c_havok_vehicle_sphere_set;

struct s_vehicle_sphere_set_child
{
    c_havok_vehicle_sphere_set *sphere_set;
    long collision_filter;
};

// Uses an array of children that the list does not own, which the top bit of capacity_and_flags says. The
// volatile stores match the order of the original's code.
inline c_havok_shape_list::c_havok_shape_list(s_vehicle_sphere_set_child *list, long count)
{
    *(long volatile *)&user_value = 0;
    *(long volatile *)&shape_count = count;
    *(s_vehicle_sphere_set_child *volatile *)&sphere_set_children = list;
    *(dword volatile *)&capacity_and_flags = count | 0x80000000;
}

inline c_physics_model_shape_list::c_physics_model_shape_list(s_vehicle_sphere_set_child *list, long count) : c_havok_shape_list(list, count)
{
    reference_count = 0x80;
}

typedef c_physics_model_shape_list c_havok_vehicle_sphere_list;

// Constructs the sphere sets and their list in place when a map is loaded. The parameter is the physics part
// of the vehicle's definition. The sets are numbered from 1, and c_query_batch_collector::collect finds the
// friction point of a hit sphere from the number of its set.
// @retail 0x205550
void vehicle_construct_sphere_shapes(void *vehicle_physics)
{
    byte *definition = (byte *)vehicle_physics;
    if (*(long *)(definition + 0x4c))
    {
        byte *shape_block = *(byte **)(definition + 0x50);
        for (long i = 0; i < *(long *)(shape_block + 0x38); i++)
            new (shape_block + 0x60 + i * 0x90) c_havok_vehicle_sphere_set;
        if (*(long *)(shape_block + 0x38) > 0)
        {
            s_vehicle_sphere_set_child *child_list = (s_vehicle_sphere_set_child *)(shape_block + 0x18);
            for (long child_index = 0; child_index < *(long *)(shape_block + 0x38); child_index++)
            {
                c_havok_vehicle_sphere_set *current_set = (c_havok_vehicle_sphere_set *)(shape_block + 0x60 + child_index * 0x90);
                child_list[child_index].sphere_set = current_set;
                child_list[child_index].collision_filter = 0;
                current_set->user_value = child_index + 1;
            }
            new (shape_block) c_havok_vehicle_sphere_list(child_list, *(long *)(shape_block + 0x38));
        }
    }
}
