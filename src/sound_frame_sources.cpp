// @flags /O2 /Ob1 /arch:SSE /Gr
/* The part of the sound update that follows the game: listeners, ambience, sound effects and the looping
   sounds of objects. The sounds themselves go on in sound_playback.cpp, also while game time stands still. */

#include "base_definitions.h"
#include "globals.h"
#include "local_cameras.h"
#include "object_queries.h"
#include "sound_frame_sources.h"
#include "cutscene_state.h"
#include "sound_source_updates.h"
#include "sound_playback.h"
#include "sound_class_definitions.h"
#include "sound_looping_paths.h"
#include "sound_effect_tracks.h"
#include "sound_effect_playback.h"
#include "object_looping_sound_playback.h"
#include "looping_sound_tag_lookup.h"
#include "object_attachment.h"
#include "record_pool.h"
#include "bit_vector.h"

struct s_sound_system_update_flags
{
	byte unknown00[0x78];
	bool initialized;
	bool hardware_available;
	bool enabled;
	byte unknown7b[3];
	bool sources_updated;
};

/* The pragma keeps the calls below out of line, to match the original's code. */
#pragma inline_depth(0)
// Updates listeners, ambience, looping sounds and sound effects each frame that game time advances.
// elapsed is in seconds. A cutscene takes priority over other sounds that temporarily lower the volume of
// sound classes (ducking). Detached loops request a stop at their end tick.
// An object loop updates only if its root object's cluster is within earshot of a listener.
// An explicitly controlled object loop is freed if its object is gone.
// @retail 0x18c060
void __stdcall game_looping_sounds_update(real elapsed)
{
	// Refresh the listeners before testing which clusters they can hear.
	if (((s_sound_system_update_flags *)g_sound_system_globals)->initialized &&
		((s_sound_system_update_flags *)g_sound_system_globals)->hardware_available &&
		((s_sound_system_update_flags *)g_sound_system_globals)->enabled)
		sound_listeners_update(false);

	sound_audible_clusters_update();
	sound_listener_update_environments(elapsed);
	sound_effect_tracks_update(elapsed);
	sound_impulse_update_unit_animations();

	// A cutscene takes priority when both kinds of ambience would lower other sounds.
	long ambience_index = NONE;
	if (g_cutscene_globals && g_cutscene_globals->is_playing)
		ambience_index = _sound_ambience_cutscene;
	else if (g_object_looping_sound_globals->ducking_end_time >= g_game_time_globals->game_time)
		ambience_index = _sound_ambience_ducking;
	sound_set_ambience(ambience_index);

	// Walk the pool bitmap here because the pragma keeps data_datum_iterator_next out of line.
	s_data_datum_iterator iterator;
	iterator.data = g_object_looping_sounds;
	iterator.index = NONE;
	s_looping_sound_datum *sound;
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
				if (used_bits[candidate_index >> k_record_pool_word_shift] & (1 << (candidate_index & k_record_pool_bit_mask)))
				{
					found_index = candidate_index;
					break;
				}
				candidate_index++;
			} while (candidate_index < index_limit);
		}
		if (found_index == NONE)
			break;
		sound = (s_looping_sound_datum *)(pool->data + pool->size * found_index);
		iterator.datum = (byte *)sound;
		iterator.index = found_index;
		iterator.datum_index = (sound->salt << k_record_pool_salt_shift) | found_index;

		// Detached loops can end on a game tick even without an object to stop them.
		if (sound->type == _object_looping_sound_detached && sound->end_tick != NONE &&
			sound->end_tick <= g_game_time_globals->game_time)
		{
			((s_looping_sound_datum *)g_object_looping_sounds->data)[iterator.datum_index & k_record_pool_index_mask].flags |=
				(long)(1 << _object_looping_sound_stop_requested_bit);
		}
		if (sound->type != _object_looping_sound_on_object)
		{
			object_looping_sound_update(iterator.datum_index);
		}
		else if ((sound->loop_flags & (1 << _object_looping_sound_explicit_control_bit)) &&
			!object_try_get(sound->source_index, (dword)NONE))
		{
			// Clear the flag that lets scripts find this loop by tag before freeing it.
			// Keep both lookups for the original compiler.
			if (looping_sound_find_by_tag(sound->tag_index) == iterator.datum_index)
			{
				long loop_tag = sound->tag_index;
				long active_index = looping_sound_find_by_tag(loop_tag);
				if (active_index != NONE)
				{
					s_looping_sound_datum *active_sound =
						(s_looping_sound_datum *)g_object_looping_sounds->data + (active_index & k_record_pool_index_mask);
					if (active_sound->tag_index == loop_tag)
						active_sound->loop_flags &= ~(long)(1 << _object_looping_sound_active_for_tag_bit);
				}
			}
			record_pool_release(g_object_looping_sounds, iterator.datum_index);
		}
		else if (object_root_is_in_clusters(sound->source_index))
		{
			// Only advance an attached loop if a listener can hear its root cluster.
			s_location location;
			object_get_root_location(sound->source_index, &location);
			if (location.cluster_index != NONE &&
				(g_sound_audible_clusters[location.cluster_index >> k_bit_vector_dword_shift] &
					(1 << (location.cluster_index & k_bit_vector_dword_mask))))
			{
				object_looping_sound_update(iterator.datum_index);
			}
			else
			{
				// audibility_flags is the high byte of flags, so the bit's number there is lower by 8.
				sound->audibility_flags &= ~(long)(1 << (_object_looping_sound_was_audible_bit - 8));
			}
		}
	}

	/* looping_sounds_update can now drop loops whose sources made no request this frame. */
	((s_sound_system_update_flags *)g_sound_system_globals)->sources_updated = true;
	sound_effects_update();
}
#pragma inline_depth(255)
