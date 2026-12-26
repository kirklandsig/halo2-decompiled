/* Marks a biped airborne or moves it by an offset from its animation. */

#ifndef BIPED_AIRBORNE_AND_MOTION_H
#define BIPED_AIRBORNE_AND_MOTION_H

union vector3f;

/* Wakes the biped, sets its airborne flag and advances its timer to the threshold.
   Leaves its position and velocity alone. */
void __stdcall biped_mark_airborne(long object_index);

/* Only animation-driven physics takes this world-space offset. Apply it to the position now
   or replace the pending offset for the next animation tracking update. */
void __fastcall biped_apply_animation_offset(long object_index, vector3f const *offset, bool move_now);

#endif
