/* Change the order of one squad group. The caller passes the change on to groups and squads below
   that can inherit it (squad_management.cpp). See s_scenario_order in scenario_squads.h. */

#ifndef SQUAD_GROUP_TRANSITIONS_H
#define SQUAD_GROUP_TRANSITIONS_H

#include "base_definitions.h"

/* Record a direct order for nonzero is_own_order or an inherited one for zero. Reset the start tick
   and cancel any pending change. Even a repeated order starts its script again if it has one.
   NONE clears the order. */
void __fastcall squad_group_set_orders(short order_index, long group_index, byte is_own_order);

#endif
