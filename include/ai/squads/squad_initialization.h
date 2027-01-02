/* Brings a squad up to date after its actors spawn, move or change squads. */

#ifndef SQUAD_INITIALIZATION_H
#define SQUAD_INITIALIZATION_H

/* Chooses the squad's first order and updates its activity. The first call sets up the orders of the
   parent group if that is still to do. A valid order of the squad's own in the scenario then takes
   precedence over the group's.
   Each call binds the squad to the loaded structure BSP if squad_can_activate finds a member or an
   actor waiting to join. Otherwise it clears the binding. It recounts the squad, checks activity for all
   squads and unassigned actors and groups nearby awake teammates into clumps that share what they notice
   (ai_clumps.h). That can remove actors marked for cleanup. */
void __fastcall squad_initialize_orders_and_activity(long squad_index);

#endif
