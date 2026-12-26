/* At startup the sound driver opens the sound device, loads the effects image and creates the streams,
   voices and buffers that bring effects and reverbs back to the speakers. */

#ifndef SOUND_DRIVER_INITIALIZATION_H
#define SOUND_DRIVER_INITIALIZATION_H

struct s_sound_driver_counts;

/* Use the requested channel counts by type and voice count. On failure, shut down the driver and return false. */
bool __fastcall sound_driver_initialize(s_sound_driver_counts const *counts);

#endif
