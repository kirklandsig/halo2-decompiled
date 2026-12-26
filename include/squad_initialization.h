/* After a spawn, choose the squad's first order and decide where its members can be active. */

#ifndef SQUAD_INITIALIZATION_H
#define SQUAD_INITIALIZATION_H

/* On the first call initialize the parent group, then prefer a valid squad order over inheritance.
   Every call updates the BSP binding, statistics and activation and regroups the AI clumps. */
void __fastcall squad_initialize_orders_and_activity(long squad_index);

#endif
