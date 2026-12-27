/* Finds the actor that controls an object. */

#ifndef ACTOR_OBJECT_LOOKUP_H
#define ACTOR_OBJECT_LOOKUP_H

/* Returns the index of the actor that controls the object, or NONE if no actor is found.
   Bipeds and vehicles store the actor index directly. Swarm creatures (controller type 0)
   share the actor in their AI block. */
long __fastcall actor_get_for_object(long object_index);

#endif
