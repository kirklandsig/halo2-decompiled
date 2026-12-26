/* Team radio in voice chat. The observer tracks who can hear each local player and plays a cutoff
   sound when a teammate dies mid-transmission. */

#ifndef VOICE_RADIO_EFFECTS_H
#define VOICE_RADIO_EFFECTS_H

class c_voice_observer;

/* Play the cutoff for local teammates when the dead player's radio timestamp is less than 0.3 seconds
   old. A mute in either direction suppresses the sound. The test also accepts a cleared timestamp
   during the first 0.3 seconds of play. */
void __stdcall voice_observer_play_death_cutoff(c_voice_observer *observer);

/* Rebuild each local player's radio listener mask. Menu focus skips the talk buttons and leaves
   the mask empty. Nearby chat uses a separate mask. */
void __stdcall voice_observer_update_local_talkers(c_voice_observer *observer);

#endif
