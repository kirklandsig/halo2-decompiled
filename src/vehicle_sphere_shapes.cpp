// @flags /O2 /Gr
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

inline c_havok_shape_list::c_havok_shape_list(s_vehicle_sphere_set_child *arg_0, long arg_1)
{
    *(long volatile *)&user_value = 0;
    *(long volatile *)&shape_count = arg_1;
    *(s_vehicle_sphere_set_child *volatile *)&sphere_set_children = arg_0;
    *(dword volatile *)&capacity_and_flags = arg_1 | 0x80000000;
}

inline c_physics_model_shape_list::c_physics_model_shape_list(s_vehicle_sphere_set_child *list, long count) : c_havok_shape_list(list, count)
{
    reference_count = 0x80;
}

typedef c_physics_model_shape_list c_havok_vehicle_sphere_list;

// Constructs each sphere set in place, numbers it from one and links it into the vehicle shape list.
// @retail 0x205550
void vehicle_construct_sphere_shapes(void *arg_0)
{
    byte *local_0 = (byte *)arg_0;
    if (*(long *)(local_0 + 0x4c))
    {
        byte *local_1 = *(byte **)(local_0 + 0x50);
        for (long local_2 = 0; local_2 < *(long *)(local_1 + 0x38); local_2++)
            new (local_1 + 0x60 + local_2 * 0x90) c_havok_vehicle_sphere_set;
        if (*(long *)(local_1 + 0x38) > 0)
        {
            s_vehicle_sphere_set_child *local_3 = (s_vehicle_sphere_set_child *)(local_1 + 0x18);
            for (long local_4 = 0; local_4 < *(long *)(local_1 + 0x38); local_4++)
            {
                c_havok_vehicle_sphere_set *local_5 = (c_havok_vehicle_sphere_set *)(local_1 + 0x60 + local_4 * 0x90);
                local_3[local_4].sphere_set = local_5;
                local_3[local_4].collision_filter = 0;
                local_5->user_value = local_4 + 1;
            }
            new (local_1) c_havok_vehicle_sphere_list(local_3, *(long *)(local_1 + 0x38));
        }
    }
}
