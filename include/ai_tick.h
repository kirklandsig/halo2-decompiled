/* Updates squads, clumps, actors, dialogue and flocks once per game tick.
   A clump is a group of actors that share a list of targets. */

#ifndef AI_TICK_H
#define AI_TICK_H

/* Run the AI for one game tick. Skip inactive AI and distributed clients.
   Count down the silence before speech resumes only while AI is enabled.
   On the first eligible tick after AI is disabled, clear actor controls once. */
void __fastcall ai_run_tick();

#endif
