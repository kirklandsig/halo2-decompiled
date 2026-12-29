/* At startup the sound driver opens the sound device, loads the effects image and creates the streams,
   voices and buffers that bring effects and reverbs back to the speakers. */

#ifndef SOUND_DRIVER_INITIALIZATION_H
#define SOUND_DRIVER_INITIALIZATION_H

#include "sound_definition_records.h"

/* How many channels and voices the sound system starts with. The driver reads channels and voices, its total of
   standard voices. per_type_voice_count divides the game's own voices (g_sound_voices) among the channel types.
   Both sets of counts are in mono, stereo, WMA order.
   Playback initializes the voice counts as little-endian bytes and reads them as shorts. */
struct s_sound_driver_counts
{
	short channels[k_sound_channel_type_count];
	byte per_type_voice_count[k_sound_channel_type_count * sizeof(short)];
	short voices;
};
CHECK_OFFSET(s_sound_driver_counts, per_type_voice_count, 0x6);
CHECK_OFFSET(s_sound_driver_counts, voices, 0xc);

/* Starts the driver and returns true if device setup, image loading and creation of all requested channels
   and standard voices succeed. The driver uses the mono, stereo and WMA channel counts and the total
   standard voice count. The game uses the per-type voice counts separately. The effects image can add
   another voice. The result does not cover the effect send, reverb or impulse buffers.
   Failure in any of the checked steps leads to disposal and a false result. A channel that fails leaves
   a null stream. Its creation still sets the headroom of that stream, and disposal still tries to stop it. */
bool __fastcall sound_driver_initialize(s_sound_driver_counts const *counts);

#endif
