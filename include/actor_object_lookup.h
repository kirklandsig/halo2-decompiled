/* Finds the actor that controls an object. */

#ifndef ACTOR_OBJECT_LOOKUP_H
#define ACTOR_OBJECT_LOOKUP_H

/* Reads the actor index directly for bipeds and vehicles. Only creatures with controller type 0 use the
   creature block. Returns NONE if no actor is found. */
long __fastcall actor_get_for_object(long object_index);

#endif
