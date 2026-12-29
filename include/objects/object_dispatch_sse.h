/* Calls the object's types in base-first order for creation, updates, removal, cluster visibility,
   function values and network entities. Creation callbacks stop on failure. Queries stop at the first answer.
   The sse in the name is the /arch:SSE flag of object_dispatch_sse.cpp.
   object_dispatch.h has the table of callbacks and the calls for movement, animation, physics and sound. */

#ifndef OBJECT_DISPATCH_SSE_H
#define OBJECT_DISPATCH_SSE_H

#include "base_definitions.h"

/* Runs the object's creation callbacks and returns true if all succeed.
   Passes on the address of the placement and that of an initially false flag for a memory shortage.
   A false return stops creation callbacks and tells the caller to remove the object, even if the flag is clear. */
bool __fastcall object_dispatch_create(long object_index, long placement, long out_of_memory_address);

/* Lets each of the object's types place the object from the scenario placement at address scenario_datum. */
void __fastcall object_dispatch_place(long object_index, long scenario_datum);

/* Lets each of the object's types finish setting up the new object after it enters the physics world. */
void __fastcall object_dispatch_finish_creation(long object_index);

/* Lets each of the object's types release what it holds for the object, before the object is deleted. */
void __fastcall object_dispatch_remove(long object_index);

/* Updates each of the object's types for this tick and returns true if any keeps the object awake. */
bool __fastcall object_dispatch_update(long object_index);

/* Runs the second update of a tick, after the physics, in each of the object's types. */
void __fastcall object_dispatch_late_update(long object_index);

/* Returns true if a type answers whether the object is in any of the given clusters.
   The answer itself is the bool at visible, which must start as false.
   clusters points to a bit vector. */
bool __fastcall object_dispatch_test_cluster_visibility(long object_index, long clusters, long visible);

/* Gets the object's named function value and returns true if a type recognizes the name.
   The first answer wins even if the value is disabled.
   An unknown name gives zero, disabled and false. */
bool __fastcall object_dispatch_query_function_value(long object_index, long name, real *value, bool *enabled);

/* Tells each of the object's types that the object got a network entity. */
void __fastcall object_dispatch_attach_simulation_entity(long object_index);

/* Tells each of the object's types that the object loses its network entity. */
void __fastcall object_dispatch_detach_simulation_entity(long object_index);

/* Lets each type drop references to the object being removed. */
void __fastcall object_dispatch_object_removed(long object_index, long deleted_object_index);

/* Tells each of the object's types that a player is being deleted. */
void __fastcall object_dispatch_player_removed(long object_index, long player_index);

#endif
