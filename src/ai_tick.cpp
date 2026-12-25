// @flags /O2 /Gr
/* The ai's part of a game tick. */

#include "base_definitions.h"
#include "globals.h"
#include "ai_tick.h"
#include "ai_player_vehicle_events.h"
#include "squad_management.h"
#include "ai_clumps.h"
#include "actor_lifecycle.h"
#include "vocalization_selection.h"
#include "flock_iteration.h"
#include "actor_unit_management.h"

// Runs the ai for one tick, but not on a network client (mode 4). The ticks for which vocalizations stay
// silent are counted down here. After the ai has been disabled, the controls of its actors are reset once.
// @retail 0x1c83c0
void ai_run_tick()
{
 if (g_ai_shared_state->active && g_current_game->simulation_mode != 4)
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
