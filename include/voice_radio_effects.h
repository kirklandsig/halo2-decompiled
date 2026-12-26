/* The voice chat observer tracks potential radio listeners and plays a cutoff sound when a remote talker dies.
   Players on the same side qualify, or everyone in the world in games without sides. */

#ifndef VOICE_RADIO_EFFECTS_H
#define VOICE_RADIO_EFFECTS_H

class c_voice_observer;

/* Plays the cutoff sound for local players on the same side as a dead remote player in the world whose last
   radio request is less than 0.3 seconds old. Each call checks this afresh. A mute in either direction
   suppresses the sound. The request's timestamp is cleared even if nobody hears the sound, so it plays once.
   Only during the first 0.3 seconds of play does a cleared timestamp pass again. */
void __stdcall voice_observer_play_death_cutoff(c_voice_observer *observer);

/* Runs each local player's radio and rebuilds the mask of remote players eligible to receive it.
   White or D-pad up starts a transmission. Menu focus skips the buttons and leaves the mask empty.
   Nearby chat uses a separate mask. The voice router decides what each listener hears. */
void __stdcall voice_observer_update_local_talkers(c_voice_observer *observer);

#endif
