#include "base_definitions.h"
#include "globals.h"
// @flags /O2 /Gr

void ai_players_update_vehicles();
void squad_update_all();
void clump_update_all();
void actor_update_all();
void vocalization_queues_update();
void flock_update_all();
void actor_on_ai_disabled();

// Updates players, squads, clumps and actors each AI tick and resets actors once when AI is disabled.
// @retail 0x1c83c0
void ai_run_tick()
{
 if (g_ai_shared_state->active && g_current_game_options->mode != 4)
 {
  if (g_ai_shared_state->enabled)
  {
   ai_players_update_vehicles();
   short local_0 = g_ai_shared_state->vocalization_silence_ticks;
   if (local_0 > 0)
    g_ai_shared_state->vocalization_silence_ticks = local_0 - 1;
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
