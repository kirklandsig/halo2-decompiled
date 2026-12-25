/* These callbacks in g_object_type_biped adjust a biped's placement and orientation, report its state to
   object functions and clear references when objects or scenery disappear. */

#ifndef BIPED_OBJECT_CALLBACKS_H
#define BIPED_OBJECT_CALLBACKS_H

#include "base_definitions.h"

struct s_object_placement_data;
union vector3f;

// Discard cached ground contacts before unloading the BSP.
void __stdcall biped_on_bsp_unload(long biped_index);

void __stdcall biped_offset_spawn_by_radius(s_object_placement_data *placement);
void __stdcall biped_on_remove(long biped_index);
void __stdcall biped_on_object_removed(long biped_index, long removed_object_index);

// On success, return the magnitude clamped to [0, 1] and whether the value is positive.
bool __stdcall biped_query_function_value(long biped_index, long function_name, real *magnitude, bool *active);

// Position is unchanged. Either axis may be null.
void __stdcall biped_stay_upright_on_move(long biped_index, long position_address, vector3f *forward, vector3f *up);

#endif
