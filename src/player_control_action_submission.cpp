#include "base_definitions.h"
#include "globals.h"
#include "network_message_types.h"
// @flags /O2 /Ob1 /arch:SSE /Gr

class c_simulation_world_state;
struct s_1870a0
{
    byte field_0[0x24];
};
struct s_player_control_world_view
{
    byte field_0[8];
    long field_8;
};
void __stdcall player_control_build_action(long arg_0, real arg_1, real arg_2, s_player_action *arg_3);
void simulation_world_submit_local_actions(c_simulation_world_state *arg_0, s_player_action *arg_1, dword arg_2);
long player_get_index(long local_player_index);

// Builds a command for each assigned user and submits the commands and user mask to the active simulation.
// @retail 0x1870a0
void __stdcall player_control_submit_local_actions(real arg_0, real arg_1)
{
    s_player_action actions[4];
    dword mask = 0;

    for (long i = 0; i < 4; i++)
    {
        long player_index = player_get_index(i);
        if (player_index != NONE)
        {
            player_control_build_action(player_index, arg_0, arg_1, &actions[i]);
            mask |= 1 << i;
        }
    }
    if (!g_simulation_halted && ((s_player_control_world_view *)g_simulation_shared_game)->field_8)
        simulation_world_submit_local_actions((c_simulation_world_state *)g_simulation_shared_game, actions, mask);
}
