/* Updates squads, clumps, actors, dialogue and flocks once per game tick. */

#ifndef AI_TICK_H
#define AI_TICK_H

/* Skip inactive AI and distributed clients. Count down the silence before speech resumes only
   while AI is enabled. On the first disabled tick, clear actor controls once. */
void __fastcall ai_run_tick();

#endif
