// @flags /O2 /Ob1 /arch:SSE /Gr
/* Collects the actions of the local players once a frame and hands them to the running simulation. */

#include "base_definitions.h"
#include "globals.h"
#include "player_action.h"
#include "player_control_action_submission.h"
#include "player_control_action_builder.h"
#include "simulation_world_and_updates.h"
#include "local_player_lookup.h"

enum
{
	k_local_user_count = sizeof(g_player_control_globals->entries) / sizeof(s_player_control_view)
};

struct s_player_control_world_view
{
	byte unknown00[8];
	long state;
};
CHECK_OFFSET(s_player_control_world_view, state, 8);

// Build one action per occupied local user slot. The mask tells the world which entries are valid.
// Check for a halt or an unused world just before handing them over.
// @retail 0x1870a0
void __stdcall player_control_submit_local_actions(real frame_seconds, real elapsed_seconds)
{
	s_player_action actions[k_local_user_count];
	dword user_mask = 0;

	for (long user_index = 0; user_index < (long)k_local_user_count; user_index++)
	{
		long player_index = player_get_index(user_index);
		if (player_index != NONE)
		{
			player_control_build_action(player_index, frame_seconds, elapsed_seconds, &actions[user_index]);
			user_mask |= 1 << user_index;
		}
	}

	if (!g_simulation_halted && ((s_player_control_world_view *)g_simulation_shared_game)->state)
		simulation_world_submit_local_actions((c_simulation_world_state *)g_simulation_shared_game, actions, user_mask);
}
