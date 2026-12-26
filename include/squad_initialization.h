/* Choose a squad's first order and refresh its activity after spawning, moving or transferring actors. */

#ifndef SQUAD_INITIALIZATION_H
#define SQUAD_INITIALIZATION_H

/* On the first call initialize the parent group, then prefer a valid squad order over inheritance.
   Every call refreshes this squad's BSP binding and statistics, checks activation for all
   squads and unassigned actors, and regroups all AI clumps. */
void __fastcall squad_initialize_orders_and_activity(long squad_index);

#endif
