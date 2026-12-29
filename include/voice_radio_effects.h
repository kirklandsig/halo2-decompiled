/* The team radio of voice chat. It tracks potential radio listeners and plays a cutoff sound when a remote
   talker dies. Players on the same side qualify, or everyone in the world in games without sides.
   A c_voice_observer is an s_voice_player_settings with functions added but no fields.
   voice_player_settings_update in network_voice.cpp casts its settings to it for both calls. */

#ifndef VOICE_RADIO_EFFECTS_H
#define VOICE_RADIO_EFFECTS_H

class c_voice_observer;

/* Plays the cutoff sound for local players on the same side as a dead remote player in the world whose voice
   last arrived by radio less than 0.3 seconds ago. Each call checks this afresh. A mute in either direction
   suppresses the sound. The time of arrival is cleared even if nobody hears the sound, so it plays once.
   Only during the first 0.3 seconds of play does a cleared timestamp pass again. */
void __stdcall voice_observer_play_death_cutoff(c_voice_observer *observer);

/* Runs each local player's radio and rebuilds the mask of remote players eligible to receive it.
   White or D-pad up starts a transmission. Menu focus skips the buttons and leaves the mask empty.
   Nearby chat uses a separate mask. When the voice arrives, voice_talker_update_active_routes chooses how
   each listener hears it, if at all. */
void __stdcall voice_observer_update_local_talkers(c_voice_observer *observer);

#endif
