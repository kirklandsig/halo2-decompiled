/* Plays the sounds of multiplayer events, such as the announcer, immediately or in order through a five-entry queue. */

#ifndef GAME_EVENT_SOUNDS_H
#define GAME_EVENT_SOUNDS_H

struct s_event;

/* Plays immediately, ignoring delay_ticks, or queues the sound with that delay if there is room.
   Except for respawn cues, each event can request four distinct sounds once each. A full queue or
   failed playback still uses up a request. The four-entry history matches events by hash and renews
   a match on each request less than 0.9 seconds after the previous one. */
void __fastcall game_event_sound_request(long sound_index, long delay_ticks, s_event *event, bool queue_sound);

/* Forgets the latest events and starts the queue with an entry that has no sound but a delay of two
   seconds. */
void __fastcall game_event_sounds_initialize(void);

/* Lets the queue advance next tick if playback_index matches its first sound. */
void __stdcall game_event_sound_on_stop(long object_index, long playback_index, long reason);

/* Advances the first entry in the sound queue by one tick. Only that entry counts down.
   The game tries to play its sound when the delay drops from zero to NONE.
   A later tick removes the entry once playback stops or if the sound could not start. */
void __fastcall game_event_sound_queue_update(void);

#endif
