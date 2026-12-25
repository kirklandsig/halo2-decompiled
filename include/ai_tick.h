/* The ai's part of a game tick. */

#ifndef AI_TICK_H
#define AI_TICK_H

/* Runs the ai for one tick, but not on a network client (mode 4). The ticks for which vocalizations stay
   silent are counted down here. After the ai has been disabled, the controls of its actors are reset
   once. */
void __fastcall ai_run_tick();

#endif
