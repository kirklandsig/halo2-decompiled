/* Retreat favors positions farther from the threat. After forced retreat, path updates
   discard exposed destinations until the actor reaches safety. */

#ifndef ACTOR_BEHAVIOR_RETREAT_H
#define ACTOR_BEHAVIOR_RETREAT_H

enum { k_retreat_priority = 3 };

struct s_actor_retreat_route;
struct s_slot_action_handler;

extern s_slot_action_handler g_actor_behavior_retreat;

/* True on arrival at the claimed position. Being inside its arrival radius also counts unless the actor still
   has clear or partial sight of the threat. */
bool __fastcall actor_has_reached_retreat_position(long actor_index);

/* Seeks a retreat position. Bonuses start above four units. The travel bonus peaks at eight
   units, then falls to zero. The threat distance bonus reaches its maximum at seven units.
   Stores the adopted position in the route or g_firing_position_none on failure. */
void __fastcall actor_find_retreat_position(long actor_index, s_actor_retreat_route *route);

/* Returns true if the actor would have a clear view of the threat from the retreat position.
   Returns false without a valid position or a threat the actor has perceived. */
bool __fastcall actor_retreat_position_is_exposed(long actor_index, s_actor_retreat_route *route);

#endif
