/* In retreat (type 0x3a), the actor seeks firing positions away from its threat until it reaches safety or
   the search fails. */

#ifndef ACTOR_BEHAVIOR_RETREAT_H
#define ACTOR_BEHAVIOR_RETREAT_H

struct s_actor_retreat_route;
struct s_slot_handler_2;

enum { k_retreat_priority = 3 };

/* Tells whether the actor has arrived at the firing position it claimed. */
bool __fastcall actor_has_reached_retreat_position(long actor_index);

/* Requests at least 4 units of travel and 4 units of separation from the threat or remembered actor. */
void __fastcall actor_find_retreat_position(long actor_index, s_actor_retreat_route *route);

/* Tells whether the actor would have a clear line to its threat from the chosen position, so that it would
   not be safe there. A threat that the actor has not noticed yet (state 0) does not count. */
bool __fastcall actor_retreat_position_is_exposed(long actor_index, s_actor_retreat_route *route);

extern s_slot_handler_2 g_actor_behavior_retreat;

#endif
