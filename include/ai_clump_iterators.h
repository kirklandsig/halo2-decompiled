/* Iterators visit the actors in a clump and each actor's prop references. */

#ifndef AI_CLUMP_ITERATORS_H
#define AI_CLUMP_ITERATORS_H

struct s_actor_view;
struct s_iterator;
struct s_prop_datum;

/* Returns the next actor of the clump and keeps its index in the iterator, or returns null at the end. */
s_actor_view *__fastcall clump_advance_member_walk(s_iterator *iterator);

/* Starts a walk over the prop references of an actor. */
void __fastcall actor_prop_iterator_begin(long actor_index, s_iterator *iterator);

/* Returns the actor's next prop reference and keeps its index in the iterator, or returns null at the end. */
s_prop_datum *__fastcall actor_advance_contact_walk(s_iterator *iterator);

// Walkers keep their last ground location while airborne.
bool __fastcall biped_can_update_ground_location(long object_index);

// Check the ground contact of the outermost parent.
bool __fastcall path_can_update_root_location(long object_index);

/* A root biped qualifies if it has a ground surface or checked for one this tick. A root creature
   qualifies unless it is walking and airborne. Other roots never qualify. */
bool __fastcall path_can_use_ground_contact(long object_index);

#endif
