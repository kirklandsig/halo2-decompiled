/* These callbacks in g_object_type_biped adjust a biped's placement and orientation, report its state to
   object functions (named values that drive effects, tints and sounds) and clear references when
   objects or scenery disappear. They also remove deleted
   bipeds from the count of active ragdolls (bodies moved by physics). */

#ifndef BIPED_OBJECT_CALLBACKS_H
#define BIPED_OBJECT_CALLBACKS_H

#include "base_definitions.h"

struct s_object_placement_data;
union vector3f;

/* Clears the cached ground references and the time of the last ground probe before the structure BSP
   unloads. The BSP is the loaded part of the level, whose surfaces the biped remembers by their indices.
   The biped keeps its last ground position. */
void __stdcall biped_on_bsp_unload(long biped_index);

/* Raises the spawn point of a nonflying biped by one radius along the placement's up axis if its collision
   shape is centered. The origin of such a biped is the center of its lower sphere, not its feet. */
void __stdcall biped_offset_spawn_by_radius(s_object_placement_data *placement);

/* Drops an active ragdoll from the game count. */
void __stdcall biped_on_remove(long biped_index);

/* Forgets the melee target if it was the removed object. */
void __stdcall biped_on_object_removed(long biped_index, long removed_object_index);

/* Returns true if it supplies a value for flight, stun or the fraction of maximum flight speed.
   Clamps magnitude to [0, 1] and writes true to active for a positive value and false for zero.
   An unknown name, an absent stun or a speed query without a positive maximum returns false
   and leaves both outputs untouched. */
bool __stdcall biped_query_function_value(long biped_index, long function_name, real *magnitude, bool *active);

/* Levels forward and restores world up unless the biped is attached, aligned to surfaces or in fallen-body
   physics (_biped_physics_fallen), with or without an active ragdoll.
   Either axis may be null. The position is unchanged. */
void __stdcall biped_stay_upright_on_move(long biped_index, long position_address, vector3f *forward, vector3f *up);

#endif
