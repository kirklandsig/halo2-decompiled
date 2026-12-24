// @flags /O2 /Ob1 /arch:SSE /Gr
/* Collects the actions of the local players once a frame and hands them to the running simulation. */

#include "base_definitions.h"
#include "globals.h"
#include "network_message_types.h"

class c_simulation_world_state;
struct s_1870a0
{
    byte field_0[0x24];
};

/* the simulation's world; it is not running while its state is 0 */
struct s_player_control_world_view
{
    byte field_0[8];
    long state;
};
void __stdcall player_control_build_action(long acting_player_index, real frame_seconds, real elapsed_seconds, s_player_action *action);
void simulation_world_submit_local_actions(c_simulation_world_state *world, s_player_action *actions, dword mask);
long player_get_index(long local_player_index);

// Builds an action for each local player and submits them with a mask of the users that have one. While the
// simulation is halted they are built but not submitted. The first time is real, the second is game time.
// @retail 0x1870a0
void __stdcall player_control_submit_local_actions(real frame_seconds, real elapsed_seconds)
{
    s_player_action actions[4];
    dword mask = 0;

    for (long i = 0; i < 4; i++)
    {
        long player_index = player_get_index(i);
        if (player_index != NONE)
        {
            player_control_build_action(player_index, frame_seconds, elapsed_seconds, &actions[i]);
            mask |= 1 << i;
        }
    }
    if (!g_simulation_halted && ((s_player_control_world_view *)g_simulation_shared_game)->state)
        simulation_world_submit_local_actions((c_simulation_world_state *)g_simulation_shared_game, actions, mask);
}
