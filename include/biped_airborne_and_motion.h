/* Marks a biped airborne for jumps, strong damage impulses and vehicle exits. */

#ifndef BIPED_AIRBORNE_AND_MOTION_H
#define BIPED_AIRBORNE_AND_MOTION_H

union vector3f;

// Mark the biped airborne without waiting for the usual delay.
void __stdcall biped_mark_airborne(long object_index);

// Move at once or save the offset for the next animation tracking update.
void __fastcall biped_apply_animation_offset(long object_index, vector3f const *offset, bool move_now);

#endif
