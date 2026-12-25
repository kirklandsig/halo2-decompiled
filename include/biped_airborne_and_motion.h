/* Marks a biped airborne for jumps, strong damage impulses and vehicle exits. */

#ifndef BIPED_AIRBORNE_AND_MOTION_H
#define BIPED_AIRBORNE_AND_MOTION_H

union vector3f;

/* Sets the airborne flag (bit 0 of +0x348) and sets the count of airborne ticks (+0x399) to the 0.18
   seconds for which biped_is_airborne would otherwise wait. Also wakes the physics of the biped. */
void __stdcall biped_mark_airborne(long object_index);

/* In the two physics modes in which an animation controls the position (4 and 5), moves the biped by the
   offset at once, or keeps the offset (+0x3f8, with a flag at +0x415) for the next physics update. */
void __fastcall biped_apply_animation_offset(long object_index, vector3f const *offset, bool move);

#endif
