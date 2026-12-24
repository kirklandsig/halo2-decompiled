// @flags /O2 /Ob1 /arch:SSE /Gr
/* GAME_EVENT_SOUNDS.CPP: the sounds of game events: an event's sound plays
   once while the same event repeats (remembered by the event's hash), and
   the sounds queued with a delay (moved out of camera_director_and_spectator.cpp: retail
   calls its helpers out of line) */

#include "base_definitions.h"
#include <string.h>
#include "globals.h"
#include "slot_handler.h"

struct s_recent_entry
{
	long id;
	dword playback_index;
	byte is_playing;
	byte unknown09;
	short value;
};

struct s_hash_entry
{
	dword hash;
	long values[4];
	long time;
};

struct s_recent_globals
{
	s_recent_entry recent[5];
	s_hash_entry hashes[4];
	long count;
};

struct s_hash_key
{
	dword v0;
	dword v1;
	dword unknown08;
	dword v3;
	dword cause_team;
	dword effect_player_index;
	dword effect_team;
};

void __stdcall game_event_sound_on_stop(long a, long b, long c);

s_recent_globals g_game_event_sounds;

/* 23f120 is slot 4 of the sound source table g_sound_source_event_callback_table (sound_source_callbacks.cpp) */

struct s_event;
long sound_play_nonspatial(real scale, long tag_index);
void game_event_sound_enqueue(long id, short value);
s_hash_entry *game_event_sound_get_history(s_hash_key *key);

/* plays the event's sound unless the same event played it lately: a sound
   is remembered under the event's hash (four per hash); a new one, or an
   event of kind 0x14 or 0x15, plays (queued with its delay when asked) */
// @retail 0x23ef80
void game_event_sound_request(long sound_index, long delay, s_event *event, bool flag)
{
	s_hash_key *key = (s_hash_key *)event;
	s_hash_entry *entry = game_event_sound_get_history(key);
	bool added = false;

	for (long i = 0; i < 4; i++)
	{
		if (entry->values[i] == sound_index)
		{
			break;
		}
		if (entry->values[i] == NONE)
		{
			entry->values[i] = sound_index;
			added = true;
			break;
		}
	}
	if ((key->v0 == 0 && (key->v1 == 0x14 || key->v1 == 0x15) || added) && sound_index != NONE)
	{
		if (flag)
		{
			game_event_sound_enqueue(sound_index, (short)delay);
		}
		else
		{
			sound_play_nonspatial(1.0f, sound_index);
		}
	}
}

// Clears recent sound history and starts the queue with a two-second pause.
// @retail 0x23f0a0
void game_event_sounds_initialize(void)
{
	memset(&g_game_event_sounds, 0, sizeof(g_game_event_sounds));
	g_game_event_sounds.recent[0].is_playing = 0;
	g_game_event_sounds.count = 1;
	g_game_event_sounds.recent[0].id = NONE;

	g_game_event_sounds.recent[0].value = (short)real_to_long(g_game_time_globals->ticks_per_second * 2.f);

	for (long i = 0; i < 4; i++)
		g_game_event_sounds.hashes[i].time = -1000;
}

// Clears the playing flag if the sound that stopped is the first one in the queue.
// @retail 0x23f120
void __stdcall game_event_sound_on_stop(long a, long b, long c)
{
	if (g_game_event_sounds.recent[0].playback_index == b)
		g_game_event_sounds.recent[0].is_playing = 0;
}

// Appends a sound and its delay in ticks if the five-entry queue has room.
// @retail 0x23f140
void game_event_sound_enqueue(long id, short recent_entry_value)
{
	if (g_game_event_sounds.count < 5)
	{
		g_game_event_sounds.recent[g_game_event_sounds.count].id = id;
		g_game_event_sounds.recent[g_game_event_sounds.count].value = recent_entry_value;
		g_game_event_sounds.count++;
	}
}

// Refreshes the event hash entry if seen within 0.9 seconds or reuses the oldest entry and clears its sounds.
// @retail 0x23f180
s_hash_entry *game_event_sound_get_history(s_hash_key *key)
{
	s_game_time_globals *game_time = g_game_time_globals;
	long threshold = real_to_long(game_time->ticks_per_second * 0.9f);

	dword hash = ((((key->v1 << 12) ^ key->cause_team) << 4) ^ ~(key->effect_team << 8)) ^ ~key->effect_player_index ^ key->v3 ^ key->v0;
	long now = game_time->game_time;
	long best = NONE;
	long best_age = NONE;
	bool is_new = true;

	for (long i = 0; i < 4; i++)
	{
		s_hash_entry *entry = &g_game_event_sounds.hashes[i];
		if (entry->hash == hash && now - entry->time < threshold)
		{
			best = i;
			is_new = false;
			break;
		}
		long age = now - entry->time;
		if (age > best_age)
		{
			best_age = age;
			best = i;
		}
	}

	g_game_event_sounds.hashes[best].time = now;
	if (is_new)
	{
		g_game_event_sounds.hashes[best].hash = hash;
		memset(g_game_event_sounds.hashes[best].values, 0xff, sizeof(g_game_event_sounds.hashes[best].values));
	}
	return &g_game_event_sounds.hashes[best];
}

long sound_play_queued_event(real scale, long tag_index);

/* counts down the first queued sound's delay and plays it; once it has
   played (and finished), the next one moves up */
// @retail 0x23f000
void game_event_sound_queue_update(void)
{
	if (g_game_event_sounds.count)
	{
		if (g_game_event_sounds.recent[0].value >= 0)
		{
			if (--g_game_event_sounds.recent[0].value == NONE)
			{
				long id = g_game_event_sounds.recent[0].id;
				long handle = NONE;

				if (id != NONE)
				{
					handle = sound_play_queued_event(1.0f, id);
				}
				g_game_event_sounds.recent[0].playback_index = handle;
				if (handle != NONE)
				{
					g_game_event_sounds.recent[0].is_playing = true;
				}
			}
		}
		else if (!g_game_event_sounds.recent[0].is_playing)
		{
			for (long i = 1; i < g_game_event_sounds.count; i++)
			{
				g_game_event_sounds.recent[i - 1] = g_game_event_sounds.recent[i];
			}
			g_game_event_sounds.count--;
		}
	}
}
