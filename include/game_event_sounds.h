/* Multiplayer events can play sounds immediately or in order through a five-entry queue. */

#ifndef GAME_EVENT_SOUNDS_H
#define GAME_EVENT_SOUNDS_H

struct s_event;

// Respawn cues bypass duplicate suppression. Only queued sounds use the delay.
void __fastcall game_event_sound_request(long sound_index, long delay_ticks, s_event *event, bool queue_sound);

/* Forgets the latest events and starts the queue with an entry that has no sound but a delay of two
   seconds. */
void __fastcall game_event_sounds_initialize(void);

// Allow the queue to advance when its first sound stops.
void __stdcall game_event_sound_on_stop(long object_index, long playback_index, long reason);

/* Only the first entry counts down. Playback starts when the delay drops from zero to NONE. A later tick
   removes the entry once playback stops or if the sound could not start. */
void __fastcall game_event_sound_queue_update(void);

#endif
