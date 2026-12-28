// @flags /O2 /Gr
// Advances the AI by one game tick and stops active actors when the AI is disabled.

#include "base_definitions.h"
#include "globals.h"
#include "game_loop.h"
#include "ai_tick.h"
#include "ai_player_vehicle_events.h"
#include "squad_management.h"
#include "ai_clumps.h"
#include "actor_lifecycle.h"
#include "vocalization_selection.h"
#include "flock_iteration.h"
#include "actor_unit_management.h"

// Runs the AI for one game tick if it is active and enabled and the game is not a distributed client.
// Starting a map makes the AI active, except in multiplayer. Scripts can disable and enable it.
// A distributed client receives the actors' controls from the host.
// Only the first eligible tick after the AI is disabled stops the active actors.
// @retail 0x1c83c0
void ai_run_tick()
{
	if (g_ai_shared_state->active && g_current_game->simulation_mode != _simulation_distributed_client)
	{
		if (g_ai_shared_state->enabled)
		{
			ai_players_update_vehicles();
			short silence_ticks = g_ai_shared_state->vocalization_silence_ticks;
			if (silence_ticks > 0)
				g_ai_shared_state->vocalization_silence_ticks = silence_ticks - 1;

			squad_update_all();
			clump_update_all();
			actor_update_all();
			vocalization_queues_update();
			flock_update_all();
			g_ai_shared_state->was_enabled = true;
		}
		else if (g_ai_shared_state->was_enabled)
		{
			actor_on_ai_disabled();
			g_ai_shared_state->was_enabled = false;
		}
	}
}
