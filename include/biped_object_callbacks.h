/* These callbacks in g_object_type_biped adjust a biped's placement and orientation, report its state to
   object functions and clear references when objects or scenery disappear. */

#ifndef BIPED_OBJECT_CALLBACKS_H
#define BIPED_OBJECT_CALLBACKS_H

#include "base_definitions.h"

struct s_biped_creation_data;
union vector3f;

/* Forgets the last ground probe and the ground it found, because the structure is about to be unloaded. */
void __stdcall biped_on_bsp_unload(long index);

/* Raises the spawn point by the collision radius along the up vector, for a biped that does not fly and
   whose origin is at the center of its collision shape instead of its bottom (bit 0 of the physics
   flags). */
void __stdcall biped_offset_spawn_by_radius(s_biped_creation_data *creation_data);

/* Takes the biped out of the count of active ragdolls. A ragdoll_state of 1 is a ragdoll that is still
   awake. */
void __stdcall biped_on_remove(long index);

/* Drops the melee target when that object (value) is removed. */
void __stdcall biped_on_object_removed(long index, long value);

bool __stdcall biped_query_function_value(long index, long code, real *out, bool *flag);

/* Keeps the forward vector (a) of a moved biped horizontal and its up vector (b) vertical. Either may be
   null. Bipeds that are attached, that can follow surfaces or that are fallen bodies (mode 3) may tilt. */
void __stdcall biped_stay_upright_on_move(long index, long unused, vector3f *a, vector3f *b);

#endif
