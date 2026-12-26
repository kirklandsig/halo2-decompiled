/* Brings a squad up to date after its actors spawn, move or change squads. */

#ifndef SQUAD_INITIALIZATION_H
#define SQUAD_INITIALIZATION_H

/* Chooses the squad's first order and updates its activity. The first call sets up the orders of the
   parent group if that is still to do. A valid order of the squad's own in the scenario then takes
   precedence over the group's.
   Every call binds the squad to the loaded part of the level (the structure BSP) if one of its actors
   can be active there, or to none, and recounts its statistics. It also wakes or suspends all squads and
   unassigned actors, and sorts nearby actors of one team into clumps, which share what they notice
   (ai_clumps.h). That can remove actors marked for cleanup. */
void __fastcall squad_initialize_orders_and_activity(long squad_index);

#endif
