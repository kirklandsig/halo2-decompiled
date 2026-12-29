// @flags /O2 /Ob1 /arch:SSE /Gr
/* Plays the sounds of multiplayer events, such as the announcer, immediately or in order through a five-entry queue.
   Start at game_event_sound_request. game_event_sound_queue_update advances the queue each tick.
   Most events suppress duplicate requests while their hash (a number made from the event fields)
   stays in the four-entry history and requests for that event arrive less than 0.9 seconds apart. */

#include "base_definitions.h"
#include <string.h>
#include "globals.h"
#include "x87_round.h"
#include "game_engine_shared_rules.h"
#include "game_event_sounds.h"
#include "game_engine_events.h"
#include "sound_play_requests.h"

enum
{
	k_event_sound_queue_capacity = 5,
	k_event_history_capacity = 4,
	k_sounds_per_event = 4,
	k_event_hash_subtype_shift = 12,
	k_event_hash_cause_team_shift = 4,
	k_event_hash_effect_team_shift = 8,
	k_unused_event_time = -1000
};

#define k_event_sound_start_delay_seconds 2.f
#define k_event_sound_repeat_seconds 0.9f

// A sound in the queue. Only the first one counts down or plays.
// delay_ticks counts steps of the game clock.
struct s_queued_event_sound
{
	long sound_index;
	dword playback_index;
	byte is_playing;
	byte padding_before_delay_ticks;
	short delay_ticks;
};

// An event hash and its first four distinct sound requests, even failed ones.
// Respawn cues can still play when all four slots are full.
struct s_event_history_entry
{
	dword hash;
	long sound_indices[k_sounds_per_event];
	long last_request_tick;
};

struct s_event_sound_globals
{
	s_queued_event_sound queue[k_event_sound_queue_capacity];
	s_event_history_entry history[k_event_history_capacity];
	long queue_count;  /* how many entries of the queue are in use */
};

CHECK_SIZE(s_queued_event_sound, 0xc);
CHECK_SIZE(s_event_history_entry, 0x18);
CHECK_SIZE(s_event_sound_globals, 0xa0);

s_event_sound_globals g_game_event_sounds;

void game_event_sound_enqueue(long sound_index, short delay_ticks);
s_event_history_entry *game_event_sound_get_history(s_event *key);

// Requests immediate playback of an event sound or queues it with its delay in ticks if there is room.
// Respawn cues can repeat. Other sounds must claim a free slot in the event's history.
// Immediate playback ignores the queue delay.
// @retail 0x23ef80
void game_event_sound_request(long sound_index, long delay_ticks, s_event *event, bool queue_sound)
{
	s_event *key = event;
	s_event_history_entry *entry = game_event_sound_get_history(key);
	bool added = false;

	for (long slot = 0; slot < k_sounds_per_event; slot++)
	{
		if (entry->sound_indices[slot] == sound_index)
		{
			break;
		}
		if (entry->sound_indices[slot] == NONE)
		{
			entry->sound_indices[slot] = sound_index;
			added = true;
			break;
		}
	}
	if (((key->type == _game_event_group_general &&
		(key->subtype == _match_event_respawn_countdown || key->subtype == _match_event_respawning))
		|| added) && sound_index != NONE)
	{
		if (queue_sound)
		{
			game_event_sound_enqueue(sound_index, (short)delay_ticks);
		}
		else
		{
			sound_play_nonspatial(1.0f, sound_index);
		}
	}
}

// Forgets the latest events and starts the queue with an entry that has no sound but a delay of two seconds.
// @retail 0x23f0a0
void game_event_sounds_initialize(void)
{
	memset(&g_game_event_sounds, 0, sizeof(g_game_event_sounds));
	g_game_event_sounds.queue[0].is_playing = 0;
	g_game_event_sounds.queue_count = 1;
	g_game_event_sounds.queue[0].sound_index = NONE;

	g_game_event_sounds.queue[0].delay_ticks = (short)real_to_long(
		g_game_time_globals->ticks_per_second * k_event_sound_start_delay_seconds);

	for (long i = 0; i < k_event_history_capacity; i++)
		g_game_event_sounds.history[i].last_request_tick = k_unused_event_time;
}

// Lets the queue advance on the next tick if the sound that stopped is its first one. The sound system calls this
// when a sound of the queue stops. The object and the reason do not matter.
// @retail 0x23f120
void __stdcall game_event_sound_on_stop(long object_index, long playback_index, long reason)
{
	if (g_game_event_sounds.queue[0].playback_index == playback_index)
		g_game_event_sounds.queue[0].is_playing = 0;
}

// Appends a sound and its delay in ticks if the five-entry queue has room.
// @retail 0x23f140
void game_event_sound_enqueue(long sound_index, short recent_entry_value)
{
	if (g_game_event_sounds.queue_count < k_event_sound_queue_capacity)
	{
		g_game_event_sounds.queue[g_game_event_sounds.queue_count].sound_index = sound_index;
		g_game_event_sounds.queue[g_game_event_sounds.queue_count].delay_ticks = recent_entry_value;
		g_game_event_sounds.queue_count++;
	}
}

// Finds the entry of an event that was last seen less than 0.9 seconds ago, or takes over the oldest entry
// and clears its sounds. Either way the event counts as seen now. Events are told apart by a hash only.
// @retail 0x23f180
s_event_history_entry *game_event_sound_get_history(s_event *key)
{
	s_game_time_globals *game_time = g_game_time_globals;
	long repeat_ticks = real_to_long(game_time->ticks_per_second * k_event_sound_repeat_seconds);

	// The hash ignores the recipient, so local players share a history. The shifts use unsigned 32-bit values.
	dword hash = (((((dword)key->subtype << k_event_hash_subtype_shift) ^ (dword)key->cause_team)
		<< k_event_hash_cause_team_shift) ^ ~((dword)key->effect_team << k_event_hash_effect_team_shift))
		^ ~(dword)key->effect_player_index ^ (dword)key->cause_player_index ^ (dword)key->type;
	long now = game_time->game_time;
	long history_index = NONE;
	long oldest_age = NONE;
	bool is_new = true;

	for (long i = 0; i < k_event_history_capacity; i++)
	{
		s_event_history_entry *entry = &g_game_event_sounds.history[i];
		if (entry->hash == hash && now - entry->last_request_tick < repeat_ticks)
		{
			history_index = i;
			is_new = false;
			break;
		}
		long age = now - entry->last_request_tick;
		if (age > oldest_age)
		{
			oldest_age = age;
			history_index = i;
		}
	}

	g_game_event_sounds.history[history_index].last_request_tick = now;
	if (is_new)
	{
		g_game_event_sounds.history[history_index].hash = hash;
		// All bits set marks each sound index as NONE, a free slot for this event.
		memset(g_game_event_sounds.history[history_index].sound_indices, 0xff,
			sizeof(g_game_event_sounds.history[history_index].sound_indices));
	}
	return &g_game_event_sounds.history[history_index];
}

/* Advances only the first queued sound by one tick. When the delay drops from zero to NONE,
   the game tries to play the sound unless its index is NONE, as in the silent startup delay.
   A later tick removes the entry once playback stops or if the sound could not start. */
// @retail 0x23f000
void game_event_sound_queue_update(void)
{
	if (g_game_event_sounds.queue_count)
	{
		if (g_game_event_sounds.queue[0].delay_ticks >= 0)
		{
			if (--g_game_event_sounds.queue[0].delay_ticks == NONE)
			{
				long sound_index = g_game_event_sounds.queue[0].sound_index;
				long playback_index = NONE;

				if (sound_index != NONE)
				{
					playback_index = sound_play_queued_event(1.0f, sound_index);
				}
				g_game_event_sounds.queue[0].playback_index = playback_index;
				if (playback_index != NONE)
				{
					g_game_event_sounds.queue[0].is_playing = true;
				}
			}
		}
		else if (!g_game_event_sounds.queue[0].is_playing)
		{
			for (long i = 1; i < g_game_event_sounds.queue_count; i++)
			{
				g_game_event_sounds.queue[i - 1] = g_game_event_sounds.queue[i];
			}
			g_game_event_sounds.queue_count--;
		}
	}
}
