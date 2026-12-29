/* Marks a biped airborne or moves it by an offset from its animation. */

#ifndef BIPED_AIRBORNE_AND_MOTION_H
#define BIPED_AIRBORNE_AND_MOTION_H

union vector3f;

/* Wakes the biped, sets its airborne flag and sets airborne_ticks high enough to skip the delay
   in biped_is_airborne. Leaves its position and velocity alone. */
void __stdcall biped_mark_airborne(long object_index);

/* Applies the world-space offset to the biped's position if move_now is true. Otherwise it
   replaces the pending offset for the next animation tracking update. Both actions require
   animation-driven physics. */
void __fastcall biped_apply_animation_offset(long object_index, vector3f const *offset, bool move_now);

#endif
