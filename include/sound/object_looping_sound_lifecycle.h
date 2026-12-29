/* Sets up and resets the pool of looping sounds that objects, effects, impacts and scripts share. Map changes
   also reset sound levels and the stored obstruction of each door, which tells how much sound it blocks.
   Sound classes fade at the end of a multiplayer match. The angles of a source's cone, the directions in
   which it is loudest, are packed into 16 bits. */

#ifndef OBJECT_LOOPING_SOUND_LIFECYCLE_H
#define OBJECT_LOOPING_SOUND_LIFECYCLE_H

#include "base_definitions.h"

/* Reserves the pool of 1024 loops and the shared sound settings in game state. */
void object_looping_sounds_initialize(void);

/* Empties the looping sound pool and resets door obstruction, gains and the filter.
   Clears the impulse slots that track sounds played once.
   Named sound classes fade in over two seconds in multiplayer. */
void object_looping_sounds_initialize_for_new_map(void);

/* Invalidates a live pool and clears the sound end and ducking timers.
   The ducking timer tells the game how long to lower the volume of other sounds. */
void object_looping_sounds_dispose_from_old_map(void);

/* Refreshes listener environments and clears the obstruction of each door if sound settings are allocated. */
void object_looping_sounds_initialize_for_new_structure_bsp(void);

/* Fades named sound classes over one second when a multiplayer match ends.
   Ambient nature and machinery fade to 0.2 gain. The other named classes fade to silence. */
void __fastcall sound_classes_fade_on_finish(void);

/* Clamps the cone angle to 0 through pi radians and packs it as an unsigned 16-bit value in a short. */
short __fastcall sound_pack_source_angle(real angle);

/* Returns the door's sound obstruction from 0 to 1. portal_reference is an index from 0 to 127
   into the list of portals that doors open and close (s_machine_portal_references).
   Zero obstruction leaves the sound unblocked. */
real __fastcall sound_portal_get_obstruction(long portal_reference);

#endif
