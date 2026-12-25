/* Multiplayer events can play sounds immediately or in order through a five-entry queue. */

#ifndef GAME_EVENT_SOUNDS_H
#define GAME_EVENT_SOUNDS_H

struct s_event;

/* Rejects repeats and a fifth distinct sound for the same event. */
void __fastcall game_event_sound_request(long sound_index, long delay, s_event *event, bool flag);

/* Forgets the latest events and starts the queue with an entry that has no sound but a delay of two
   seconds. */
void __fastcall game_event_sounds_initialize(void);

/* Called when a queued sound stops (g_sound_source_event_callback_table); b is its playback index. If it
   is the first in the queue, the next one may move up. */
void __stdcall game_event_sound_on_stop(long a, long b, long c);

/* Only the first entry counts down. Playback starts when the delay drops from zero to NONE. A later tick
   removes the entry once playback stops or if the sound could not start. */
void __fastcall game_event_sound_queue_update(void);

#endif
