/* Releases the renderer's pending pixel counts for lens flares and water. */

#ifndef VISIBILITY_SLOTS_H
#define VISIBILITY_SLOTS_H

/* Clears the slot and discards its pending results in all three frames.
   index must be in the range 0 through k_visibility_slot_count - 1. */
void __fastcall visibility_slot_release(long index);

/* Releases light and sky flare slots whose owner index matches the low 16 bits of object_index.
   Object creation calls this function. Object flares stay in place. An object_index of NONE does nothing. */
void __fastcall visibility_slots_release_light_and_sky_flares(long object_index);

#endif
