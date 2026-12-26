/* Releases the renderer's pending pixel counts for lens flares and water. */

#ifndef VISIBILITY_SLOTS_H
#define VISIBILITY_SLOTS_H

/* Clears the slot and discards its pending results in all three frames. */
void __fastcall visibility_slot_release(long index);

/* On object creation, release matching owner indices unless object_index is NONE. The kind mask selects
   light and sky flares and leaves object flares alone. */
void __fastcall visibility_slots_release_object(long object_index);

#endif
