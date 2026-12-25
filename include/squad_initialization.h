/* Gets a squad ready after its actors are created: its first orders and the structure bsp it is active in. */

#ifndef SQUAD_INITIALIZATION_H
#define SQUAD_INITIALIZATION_H

/* On the first call (flag 4), initializes the group first. */
void __fastcall squad_initialize_orders_and_activity(long squad_index);

#endif
