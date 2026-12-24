#include "base_definitions.h"
#include "slot_handler.h"
#include "real_math_types.h"
// @flags /O2 /arch:SSE /Gr

void *actor_get_current_grenade_settings(long arg_0);
bool actor_solve_grenade_trajectory(short arg_0, point3f const *arg_1, real arg_2, point3f const *arg_3,
    real const *arg_4, bool arg_5, vector3f *arg_6, real *arg_7, real *arg_8,
    vector3f *arg_9, real *arg_10);
bool ai_projectile_path_is_clear(long arg_0, point3f const *arg_1, vector3f const *arg_2,
    real arg_3, real arg_4, long arg_5, bool arg_6);

// Saves a clear grenade trajectory and its target and gives the actor one second to throw.
// @retail 0x1ffa30
bool __stdcall actor_prepare_grenade_throw(s_path_node_position const *arg_1, long arg_0, long arg_2, long arg_3, bool arg_4)
{
    bool local_10 = false;
    s_actor_view *local_0 = actor_get(arg_0);
    byte *local_1 = (byte *)actor_get_current_grenade_settings(arg_0);
    point3f local_2;
    if (arg_1->output_index != NONE)
    {
        if (!path_node_point_to_world(arg_1->output_index, &arg_1->point, &local_2))
            local_2 = arg_1->point;
    }
    else
        local_2 = arg_1->point;
    if (local_1)
    {
        point3f local_3 = *(point3f *)((byte *)local_0 + 0x22c);
        vector3f local_4;
        real local_5;
        real local_6;
        vector3f local_7;
        real local_8;
        if (actor_solve_grenade_trajectory(*(short *)(local_1 + 4), &local_3, *(real *)(local_1 + 0x14),
            &local_2, NULL, false, &local_4, &local_5, &local_6, &local_7, &local_8) &&
            ai_projectile_path_is_clear(arg_0, &local_3, &local_7, local_6, local_8, arg_3, local_0->vehicle_index != NONE))
        {
            *(short *)((byte *)local_0 + 0x7c4) = g_game_time_globals->ticks_per_second;
            *(s_path_node_position *)((byte *)local_0 + 0x7d0) = *arg_1;
            *(long *)((byte *)local_0 + 0x7e0) = arg_2;
            *(long *)((byte *)local_0 + 0x7e4) = arg_3;
            *(vector3f *)((byte *)local_0 + 0x7e8) = local_4;
            *(real *)((byte *)local_0 + 0x7f4) = local_5;
            *(bool *)((byte *)local_0 + 0x7c6) = false;
            *(bool *)((byte *)local_0 + 0x7cc) = arg_4;
            local_10 = true;
        }
    }
    return local_10;
}
