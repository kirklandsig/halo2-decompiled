/* Releases the slots of the renderer's visibility tests. A slot holds one test, which counts the visible pixels of a
   lens flare or of the water (visibility_slot.h). */

#ifndef VISIBILITY_SLOTS_H
#define VISIBILITY_SLOTS_H

/* Clears the slot and discards its pending results in all three frames.
   index must be in the range 0 through k_visibility_slot_count - 1. */
void __fastcall visibility_slot_release(long index);

/* Releases light and sky flare slots whose owner index matches the low 16 bits of object_index.
   The owner index is a light index for a light flare and zero for a sky flare. The match compares numbers
   without checking whether the object owns the flare.
   Object creation calls this function. Object flares stay in place. An object_index of NONE does nothing. */
void __fastcall visibility_slots_release_light_and_sky_flares(long object_index);

#endif
