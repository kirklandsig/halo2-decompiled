/* The radio of the voice chat: a local player talks to the rest of the team over it after pressing a talk
   button. */

#ifndef VOICE_RADIO_EFFECTS_H
#define VOICE_RADIO_EFFECTS_H

class c_voice_observer;

/* When voice chat considers a remote player dead, play the cutoff sound for local players on the same side
   if the last radio request was less than 0.3 seconds ago. */
void __stdcall voice_observer_play_death_cutoff(c_voice_observer *observer);

/* Updates the radio talk of each local player and finds the remote players on the same side who receive
   it. Nobody receives the talk of a player who is in the user interface, and the talk buttons are not
   read then. */
void __stdcall voice_observer_update_local_talkers(c_voice_observer *observer);

#endif
