/* Matching placed objects to baked light in the structure, setting shield recharge delay, testing
   flags and measuring the difference between two angles. */

#ifndef OBJECT_BAKED_LIGHTING_H
#define OBJECT_BAKED_LIGHTING_H

#include "base_definitions.h"

extern real g_angle_wrap_period;  /* one turn in radians */
extern real g_angle_wrap_limit;   /* half a turn in radians */

/* Bit numbers start at zero. The setters take bits 0 to 31 in a dword or 0 to 15 in a word.
   The test takes a bit number across an array of dwords. */
void __fastcall dword_flag_set(dword *flags, long bit, bool value);
void __fastcall word_flag_set(word *flags, long bit, bool value);
bool __fastcall bit_vector_has_bit(const dword *flags, long bit);

/* Subtracts reference_angle from angle in radians and adjusts by at most one turn.
   For inputs within one turn of each other the result is in (-pi, pi]. */
real __fastcall angle_subtract_wrapped(real angle, real reference_angle);

/* True while the initial awake countdown runs. NONE gives false. */
bool __fastcall object_is_settling_after_creation(long object_index);

/* Stores shield as supplied and delays recharge by stun_ticks clamped to 0 through 32766. */
void __fastcall object_set_shield_vitality(long object_index, real shield, short stun_ticks);

/* Sets each object's baked_lighting_index to the first matching entry in the loaded structure.
   The type, placement source and ID must match, and for source zero, the origin BSP as well.
   Objects without a match or whose definition does not use baked lighting get NONE. */
void __fastcall objects_match_baked_lighting(void);

/* Writes both tag indices only when both models exist. Returns true only if the render model also
   has light transfer data and section triangles. */
bool __fastcall object_get_lightmap_models(long object_index, long *render_index, long *collision_model_index);

#endif
