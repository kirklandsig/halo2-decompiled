/* The voice chat observer tracks radio listeners and plays a cutoff sound when a remote talker dies.
   Radio reaches the same side, or everyone in games without sides. */

#ifndef VOICE_RADIO_EFFECTS_H
#define VOICE_RADIO_EFFECTS_H

class c_voice_observer;

/* When voice_player_is_alive first reports a remote player dead, play the cutoff for local players
   on the same side if the last radio request was less than 0.3 seconds ago. A mute in either direction
   suppresses the sound. Clear the timestamp even if nobody hears it. A cleared timestamp also passes
   during the first 0.3 seconds of play. */
void __stdcall voice_observer_play_death_cutoff(c_voice_observer *observer);

/* Rebuild each local player's mask of remote radio listeners. White or D-pad up starts a transmission.
   Menu focus skips the buttons and leaves the mask empty. Nearby chat uses a separate mask. */
void __stdcall voice_observer_update_local_talkers(c_voice_observer *observer);

#endif
