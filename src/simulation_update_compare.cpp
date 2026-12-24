// @flags /O2 /Ob1 /Gr
/* The comparison of two tick updates by the actions of the players in them, which the synchronous update
   message uses. */

#include "base_definitions.h"
#include "network_message_types.h"

/* the start of a tick update; the mask has a bit for each player whose action is set */
struct s_player_action_update
{
	long unknown00;
	long unknown04;
	dword player_mask;
	s_player_action actions[16];
};

// Tells whether two updates have actions for the same players that differ by less than one encoding step.
// An action of b that is close enough takes over the angles, movement and other compared values of a.
// @retail 0x88060
bool simulation_update_actions_are_close(void *a, void *b)
{
	s_player_action_update *state = (s_player_action_update *)a;
	s_player_action_update *update = (s_player_action_update *)b;
	bool result = true;
	if (state->player_mask == update->player_mask)
	{
		for (long i = 0; i < 16; i++)
		{
			if (state->player_mask & (1 << i))
				result = result && player_action_copy_if_close(&state->actions[i], &update->actions[i]);
		}
	}
	else
	{
		result = false;
	}
	return result;
}
