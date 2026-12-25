/* Iterators visit the actors in a clump and each actor's prop references. */

#ifndef AI_CLUMP_ITERATORS_H
#define AI_CLUMP_ITERATORS_H

struct s_clump_object_view;
struct s_iterator;
struct s_node_view;

/* Returns the next actor of the clump and keeps its index in the iterator, or returns null at the end. */
s_clump_object_view *__fastcall clump_advance_member_walk(s_iterator *iterator);

/* Starts a walk over the prop references of an actor. The index is the actor's, not a clump's. */
void __fastcall actor_prop_iterator_begin(long clump_index, s_iterator *iterator);

/* Returns the actor's next prop reference and keeps its index in the iterator, or returns null at the end. */
s_node_view *__fastcall actor_advance_contact_walk(s_iterator *iterator);

/* Tells whether the biped's location on the ground can be updated: not while it is airborne in physics
   mode 1. In the other modes it always can. */
bool __fastcall biped_can_update_ground_location(long object_index);

/* Tells whether the location of the object at the top of the hierarchy can be updated: not while it is a
   biped (type 0) or creature (type 12) that is airborne in physics mode 1. */
bool __fastcall path_can_update_root_location(long object_index);

/* A root biped qualifies if it has a ground surface or checked for one this tick. A root creature
   qualifies unless it is airborne in physics mode 1. Other roots never qualify. */
bool __fastcall path_can_use_ground_contact(long object_index);

#endif
