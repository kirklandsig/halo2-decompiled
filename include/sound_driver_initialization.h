/* Starts the sound driver: opens the sound device, loads the effects image of the sound processor and
   creates the streams, the voices and the buffers that bring effects and reverbs back to the speakers. */

#ifndef SOUND_DRIVER_INITIALIZATION_H
#define SOUND_DRIVER_INITIALIZATION_H

struct s_sound_driver_counts;

/* Reserves the driver state and sets up playback. */
bool __fastcall sound_driver_initialize(s_sound_driver_counts const *counts);

#endif
