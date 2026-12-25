/* Gives back the slots of the visibility tests, which count the visible pixels of lens flares and the
   water. */

#ifndef VISIBILITY_SLOTS_H
#define VISIBILITY_SLOTS_H

/* Clears a slot and its bits in the sets of the three frames. The clear slot has no linked slot, for which
   the value is 0x1ff. */
void __fastcall visibility_slot_release(long index);

/* Object creation releases slots with a matching owner index. */
void __fastcall visibility_slots_release_object(long object_index);

#endif
