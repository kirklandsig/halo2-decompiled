/* Gets a squad ready after its actors are created: its first orders and the structure bsp it is active in. */

#ifndef SQUAD_INITIALIZATION_H
#define SQUAD_INITIALIZATION_H

/* Initialize the parent group before choosing the first order. */
void __fastcall squad_initialize_orders_and_activity(long squad_index);

#endif
