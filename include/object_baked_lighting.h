/* Finds the lighting that the structure stores for objects placed by the scenario. */

#ifndef OBJECT_BAKED_LIGHTING_H
#define OBJECT_BAKED_LIGHTING_H

#include "base_definitions.h"

void __fastcall dword_flag_set(dword *flags, long bit, bool value);
void __fastcall word_flag_set(word *flags, long bit, bool value);
bool __fastcall bit_vector_has_bit(const dword *flags, long bit);

/* Adjusts a minus b by at most one turn. For angles within one turn of each other, the result lies between
   minus and plus half a turn, with either exact half turn returned as positive. */
real __fastcall angle_subtract_wrapped(real a, real b);

/* Checks whether the countdown that keeps a new object awake is still running. */
bool __fastcall object_is_settling_after_creation(long object_index);

/* Sets an object's shield and the ticks its recharge is held back for. */
void __fastcall object_set_shield_vitality(long object_index, real shield, short value);

/* Finds the stored lighting entry of every object. */
void __fastcall objects_match_baked_lighting(void);

/* Writes both tag indices only if the render model and animation tag exist. Even then, a lightmap lookup
   requires both extra geometry and section groups, so the function can still return false. */
bool __fastcall object_get_lightmap_models(long object_index, long *render_index, long *animation_index);

extern real g_angle_wrap_period;
extern real g_angle_wrap_limit;

#endif
