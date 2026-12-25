/* Gives an order to a squad group. */

#ifndef SQUAD_GROUP_TRANSITIONS_H
#define SQUAD_GROUP_TRANSITIONS_H

#include "base_definitions.h"

/* Sets this group's order without passing it to descendants. is_own_order distinguishes a direct order
   from an inherited one. */
void __fastcall squad_group_set_orders(short order_index, long group_index, byte is_own_order);

#endif
