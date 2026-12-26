/* Forces a biped into the air or moves it by an offset from its animation. */

#ifndef BIPED_AIRBORNE_AND_MOTION_H
#define BIPED_AIRBORNE_AND_MOTION_H

union vector3f;

/* Wakes the biped and sets its airborne timer to the threshold. */
void __stdcall biped_mark_airborne(long object_index);

/* Only animation-driven physics takes this offset. Move now or replace the pending offset. */
void __fastcall biped_apply_animation_offset(long object_index, vector3f const *offset, bool move_now);

#endif
