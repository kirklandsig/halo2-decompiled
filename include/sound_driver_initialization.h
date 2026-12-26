/* At startup the sound driver opens the sound device, loads the effects image and creates the streams,
   voices and buffers that bring effects and reverbs back to the speakers. */

#ifndef SOUND_DRIVER_INITIALIZATION_H
#define SOUND_DRIVER_INITIALIZATION_H

struct s_sound_driver_counts;

/* Use the mono, stereo and WMA channel counts and the total standard voice count.
   The game uses the per-type voice counts separately. The effects image can add another voice.
   If device setup, image loading or creation of a channel or standard voice fails, dispose and return false. */
bool __fastcall sound_driver_initialize(s_sound_driver_counts const *counts);

#endif
