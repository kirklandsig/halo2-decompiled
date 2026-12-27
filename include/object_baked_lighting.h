/* Matching placed objects to baked lighting in the structure. Also the angle constants, the test whether a new
   object is still kept awake, and setting an object's shield and recharge delay. */

#ifndef OBJECT_BAKED_LIGHTING_H
#define OBJECT_BAKED_LIGHTING_H

#include "base_definitions.h"

extern real g_angle_wrap_period;  /* one turn in radians */
extern real g_angle_wrap_limit;   /* half a turn in radians */

/* Tells whether the countdown that keeps a new object awake still runs. NONE gives false. */
bool __fastcall object_is_settling_after_creation(long object_index);

/* Sets an object's shield, as supplied, and delays its recharge by stun_ticks clamped to 0 through 32766. */
void __fastcall object_set_shield_vitality(long object_index, real shield, short stun_ticks);

/* Sets each object's baked_lighting_index to the first matching entry in the loaded structure.
   The type, placement source and ID must match. For _placement_source_with_origin_bsp (zero),
   the level section where the object originated must also match.
   Objects without a match or whose definition does not use baked lighting get NONE. */
void __fastcall objects_match_baked_lighting(void);

/* Returns true if the object has both a render model and a collision model and the render model has
   lighting weights for each vertex and triangle lookup tables for its sections.
   The lightmap lookup uses both. When both models exist, the function writes both tag indices
   even if it returns false. Otherwise it leaves both outputs unchanged. */
bool __fastcall object_get_lightmap_models(long object_index, long *render_index, long *collision_model_index);

#endif
