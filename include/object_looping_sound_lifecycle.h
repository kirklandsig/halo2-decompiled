/* Setting up and resetting the looping sounds that objects, effects, impacts and scripts play, up to 1024
   of them, when a game or a map starts or ends, with the fades of the sound classes that go with it. */

#ifndef OBJECT_LOOPING_SOUND_LIFECYCLE_H
#define OBJECT_LOOPING_SOUND_LIFECYCLE_H

#include "base_definitions.h"

void object_looping_sounds_initialize(void);

/* Empties the looping sounds for a new map and resets the portal scales, impulse slots, gains and filter. */
void object_looping_sounds_initialize_for_new_map(void);

void object_looping_sounds_dispose_from_old_map(void);
void object_looping_sounds_initialize_for_new_structure_bsp(void);

/* At the end of a multiplayer match, three ambient classes fade to 0.2 gain and the rest to silence. Both
   fades take one second. */
void __fastcall sound_classes_fade_on_finish(void);

short __fastcall sound_pack_source_angle(real angle);

/* Returns the scale stored for a door portal, from 0 to 1, by which sound reaches the clusters behind it. */
real __fastcall sound_portal_get_obstruction(long index);

#endif
