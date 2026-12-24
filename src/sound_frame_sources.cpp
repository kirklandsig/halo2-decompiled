// @flags /O2 /Ob1 /arch:SSE /Gr
#include "base_definitions.h"
#include "globals.h"
#include "local_cameras.h"
#include "object_queries.h"

struct s_cutscene_globals;
struct s_object;
extern s_cutscene_globals *g_cutscene_globals;
extern s_record_pool *g_object_looping_sounds;
extern dword g_sound_audible_clusters[16];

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

void sound_listeners_update(bool arg_0);
void sound_set_ambience(long arg_0);
void sound_audible_clusters_update(void);
void __stdcall sound_listener_update_environments(real arg_0);
void __stdcall sound_effect_tracks_update(real arg_0);
void sound_impulse_update_unit_animations(void);
void sound_effects_update(void);
void __stdcall object_looping_sound_update(long arg_0);
s_object *object_try_get(long arg_0, dword arg_1);
long __stdcall looping_sound_find_by_tag(long arg_0);
bool object_root_is_in_clusters(long arg_0);

#pragma inline_depth(0)
// Refreshes listeners, ambience and effects, updates audible loops and drops loops whose owners are gone.
// @retail 0x18c060
void __stdcall game_looping_sounds_update(real arg_0)
{
	if (((s_sound_system_update_flags *)g_sound_system_globals)->initialized &&
		((s_sound_system_update_flags *)g_sound_system_globals)->hardware_available &&
		((s_sound_system_update_flags *)g_sound_system_globals)->enabled)
		sound_listeners_update(false);

	sound_audible_clusters_update();
	sound_listener_update_environments(arg_0);
	sound_effect_tracks_update(arg_0);
	sound_impulse_update_unit_animations();
	long local_0 = NONE;
	if (g_cutscene_globals && ((s_sound_ambience_cutscene_view *)g_cutscene_globals)->is_playing)
		local_0 = 0;
	else if (g_object_looping_sound_globals->ducking_end_time >= g_game_time_globals->game_time)
		local_0 = 1;
	sound_set_ambience(local_0);

	s_data_datum_iterator local_2;
	local_2.data = g_object_looping_sounds;
	local_2.index = NONE;
	s_looping_sound_frame_view *local_3;
	for (;;)
	{
		long local_9 = local_2.index + 1;
		long local_10 = NONE;
		s_record_pool *local_11 = local_2.data;
		if (local_9 >= 0 && local_9 < local_11->high_water_index)
		{
			long local_12 = local_11->high_water_index;
			dword *local_13 = local_11->bitmap;
			do
			{
				if (local_13[local_9 >> 5] & (1 << (local_9 & 0x1f)))
				{
					local_10 = local_9;
					break;
				}
				local_9++;
			} while (local_9 < local_12);
		}
		if (local_10 == NONE)
			break;
		local_3 = (s_looping_sound_frame_view *)(local_11->data + local_11->size * local_10);
		local_2.datum = (byte *)local_3;
		local_2.index = local_10;
		local_2.datum_index = (local_3->salt << 16) | local_10;
		if (local_3->attachment_kind == 4 && local_3->source_or_end_time != NONE &&
			local_3->source_or_end_time <= g_game_time_globals->game_time)
		{
			((s_looping_sound_frame_view *)g_object_looping_sounds->data)[local_2.datum_index & 0xffff].flags |= 2;
		}
		if (local_3->attachment_kind != 1)
		{
			object_looping_sound_update(local_2.datum_index);
		}
		else if ((local_3->loop_flags & 1) && !object_try_get(local_3->source_or_end_time, (dword)NONE))
		{
			if (looping_sound_find_by_tag(local_3->tag_index) == local_2.datum_index)
			{
				long local_5 = local_3->tag_index;
				long local_6 = looping_sound_find_by_tag(local_5);
				if (local_6 != NONE)
				{
					s_looping_sound_frame_view *local_7 = (s_looping_sound_frame_view *)g_object_looping_sounds->data + (local_6 & 0xffff);
					if (local_7->tag_index == local_5)
						local_7->loop_flags &= ~0x20;
				}
			}
			record_pool_release(g_object_looping_sounds, local_2.datum_index);
		}
		else if (object_root_is_in_clusters(local_3->source_or_end_time))
		{
			s_location local_8;
			object_get_root_location(local_3->source_or_end_time, &local_8);
			if (local_8.cluster_index != NONE &&
				(g_sound_audible_clusters[local_8.cluster_index >> 5] & (1 << (local_8.cluster_index & 0x1f))))
			{
				object_looping_sound_update(local_2.datum_index);
			}
			else
				local_3->audibility_flags &= ~1;
		}
	}
	((s_sound_system_update_flags *)g_sound_system_globals)->sources_updated = true;
	sound_effects_update();
}
#pragma inline_depth(255)
