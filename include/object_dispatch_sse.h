/* Dispatch visits the object's type hierarchy base first for creation, updates, removal, function values
   and network entities. */

#ifndef OBJECT_DISPATCH_SSE_H
#define OBJECT_DISPATCH_SSE_H

#include "base_definitions.h"

/* Passes the placement address and the address of an initially false memory shortage flag to each type.
   A false return stops creation callbacks and tells the caller to remove the object, even if the flag is clear. */
bool __fastcall object_dispatch_create(long object_index, long placement, long out_of_memory_address);

/* Passes the address of the scenario placement to each type. */
void __fastcall object_dispatch_place(long object_index, long scenario_datum);

/* Tells each of the object's types that the new object is fully set up. */
void __fastcall object_dispatch_finish_creation(long object_index);

/* Lets each of the object's types release what it holds for the object, before the object is deleted. */
void __fastcall object_dispatch_remove(long object_index);

/* Runs the tick update of each of the object's types. Returns true when one keeps the object awake. */
bool __fastcall object_dispatch_update(long object_index);

/* Runs the second update of a tick, after the physics, in each of the object's types. */
void __fastcall object_dispatch_late_update(long object_index);

/* clusters points to a bit vector. visible must point to a bool initialized to false.
   Returns true as soon as a type supplies an answer. Read the flag only in that case. */
bool __fastcall object_dispatch_test_cluster_visibility(long object_index, long clusters, long visible);

/* Returns true when a type recognizes the name, even if the value is disabled. The first answer wins.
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
