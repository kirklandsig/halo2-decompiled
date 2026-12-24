// @flags /O2 /Ob1 /arch:SSE /Gr
/* The part of the sound update that follows the game: listeners, ambience, sound effects and the looping
   sounds of objects. */

#include "base_definitions.h"
#include "globals.h"
#include "local_cameras.h"
#include "object_queries.h"

struct s_cutscene_globals;
struct s_object;
extern s_cutscene_globals *g_cutscene_globals;
extern s_record_pool *g_object_looping_sounds;
extern dword g_sound_audible_clusters[16];

/* A looping sound, s_looping_sound in object_looping_sound_playback.cpp. attachment_kind: 1 follows an
   object, 4 is detached; source_or_end_time is the object for kind 1 and the tick at which the sound ends, or
   NONE, for kind 4. Bits of loop_flags: 0 under explicit control, 1 told to stop, 5 the active one of its
   tag. Bit 0 of audibility_flags: was audible. */
struct s_looping_sound_frame_view
{
	short salt;
	byte field_2;
	byte attachment_kind;
	union
	{
		word flags;
		struct
		{
			byte loop_flags;
			byte audibility_flags;
		};
	};
	short field_6;
	real field_8;
	long tag_index;
	long source_or_end_time;
	long field_14;
};

struct s_sound_system_update_flags
{
	byte field_0[0x78];
	bool initialized;
	bool hardware_available;
	bool enabled;
	byte field_7b[3];
	bool sources_updated;
};

struct s_sound_ambience_cutscene_view
{
	byte field_0[5];
	bool is_playing;
};

void sound_listeners_update(bool update_driver);
void sound_set_ambience(long ambience_index);
void sound_audible_clusters_update(void);
void __stdcall sound_listener_update_environments(real elapsed);
void __stdcall sound_effect_tracks_update(real elapsed);
void sound_impulse_update_unit_animations(void);
void sound_effects_update(void);
void __stdcall object_looping_sound_update(long datum_index);
s_object *object_try_get(long object_index, dword type_mask);
long __stdcall looping_sound_find_by_tag(long tag_index);
bool object_root_is_in_clusters(long object_index);

/* The pragma keeps the calls below out of line, to match the original's code. */
#pragma inline_depth(0)
// Runs once in a frame in which game time passes; elapsed is that time in seconds. The ambience is 0 during
// a cutscene, 1 until ducking_end_time and NONE otherwise. A detached loop is told to stop at its end time. A
// loop on an object is updated only while the object is in a cluster that a listener can hear, and is freed
// if it is under explicit control and its object is gone.
// @retail 0x18c060
void __stdcall game_looping_sounds_update(real elapsed)
{
	if (((s_sound_system_update_flags *)g_sound_system_globals)->initialized &&
		((s_sound_system_update_flags *)g_sound_system_globals)->hardware_available &&
		((s_sound_system_update_flags *)g_sound_system_globals)->enabled)
		sound_listeners_update(false);

	sound_audible_clusters_update();
	sound_listener_update_environments(elapsed);
	sound_effect_tracks_update(elapsed);
	sound_impulse_update_unit_animations();
	long ambience_index = NONE;
	if (g_cutscene_globals && ((s_sound_ambience_cutscene_view *)g_cutscene_globals)->is_playing)
		ambience_index = 0;
	else if (g_object_looping_sound_globals->ducking_end_time >= g_game_time_globals->game_time)
		ambience_index = 1;
	sound_set_ambience(ambience_index);

	s_data_datum_iterator iterator;
	iterator.data = g_object_looping_sounds;
	iterator.index = NONE;
	s_looping_sound_frame_view *sound;
	for (;;)
	{
		long candidate_index = iterator.index + 1;
		long found_index = NONE;
		s_record_pool *pool = iterator.data;
		if (candidate_index >= 0 && candidate_index < pool->high_water_index)
		{
			long index_limit = pool->high_water_index;
			dword *used_bits = pool->bitmap;
			do
			{
				if (used_bits[candidate_index >> 5] & (1 << (candidate_index & 0x1f)))
				{
					found_index = candidate_index;
					break;
				}
				candidate_index++;
			} while (candidate_index < index_limit);
		}
		if (found_index == NONE)
			break;
		sound = (s_looping_sound_frame_view *)(pool->data + pool->size * found_index);
		iterator.datum = (byte *)sound;
		iterator.index = found_index;
		iterator.datum_index = (sound->salt << 16) | found_index;
		if (sound->attachment_kind == 4 && sound->source_or_end_time != NONE &&
			sound->source_or_end_time <= g_game_time_globals->game_time)
		{
			((s_looping_sound_frame_view *)g_object_looping_sounds->data)[iterator.datum_index & 0xffff].flags |= 2;
		}
		if (sound->attachment_kind != 1)
		{
			object_looping_sound_update(iterator.datum_index);
		}
		else if ((sound->loop_flags & 1) && !object_try_get(sound->source_or_end_time, (dword)NONE))
		{
			/* If this is the active loop of its tag, the tag has none after this. */
			if (looping_sound_find_by_tag(sound->tag_index) == iterator.datum_index)
			{
				long loop_tag = sound->tag_index;
				long active_index = looping_sound_find_by_tag(loop_tag);
				if (active_index != NONE)
				{
					s_looping_sound_frame_view *active_sound = (s_looping_sound_frame_view *)g_object_looping_sounds->data + (active_index & 0xffff);
					if (active_sound->tag_index == loop_tag)
						active_sound->loop_flags &= ~0x20;
				}
			}
			record_pool_release(g_object_looping_sounds, iterator.datum_index);
		}
		else if (object_root_is_in_clusters(sound->source_or_end_time))
		{
			s_location location;
			object_get_root_location(sound->source_or_end_time, &location);
			if (location.cluster_index != NONE &&
				(g_sound_audible_clusters[location.cluster_index >> 5] & (1 << (location.cluster_index & 0x1f))))
			{
				object_looping_sound_update(iterator.datum_index);
			}
			else
				sound->audibility_flags &= ~1;
		}
	}
	((s_sound_system_update_flags *)g_sound_system_globals)->sources_updated = true;
	sound_effects_update();
}
#pragma inline_depth(255)
