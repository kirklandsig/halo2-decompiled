// @flags /O2 /Ob1 /arch:SSE /Gr
/* Plays looping sounds, such as music: tracks that repeat, with occasional detail sounds over them.
   Start at looping_sound_start_or_continue, which a source calls to start, continue or end a loop.
   looping_sounds_update adjusts the tracks and schedules the details. looping_sound_feed_voice feeds one voice
   of a track its sound data, a chunk at a time. sound_voice_build_channel_properties fills in the channel settings
   for tracks and also for one-shots, which sound_playback.cpp feeds, including those that belong to a track.
   A voice tracks the playback of one sound and names its driver channel, if it has one. A track can have
   several sounds at once, each with a voice of its own. A permutation is one variation of a sound.
   A source identifier and definition select a loop. Shared spatial sources use the marked definition
   index as their identifier. A separate owner key lets loops and sound effects share a controller for start times,
   sound choices and Doppler shifts, the pitch changes as a source approaches or recedes. */

#include "static_memory_pool_state.h"
#include "base_definitions.h"
#include "normalize3d.h"
#include "vector_angles.h"
#include "data_array.h"
#include "local_cameras.h"
#include "sound_sources.h"
#include "crc.h"
#include "sound_permutation_timing.h"
#include "sound_class_definitions.h"
#include "sound_mixbins.h"
#include "sound_speaker_gains.h"
#include "sound_playback.h"
#include "vector_products.h"
#include "bit_vector.h"
#include <string.h>
#include "layout_checks.h"
#include <math.h>

#include "record_pool.h"
#include "static_memory_pool.h"
#include "random_numbers.h"
#include "player_lifecycle.h"
#include "sound_driver_channels.h"
#include "structure_location.h"
#include "sound_gain_curves.h"
#include "vector3d_compression.h"
#include "sound_permutation_selection.h"
#include "clamped_inverse_lerp.h"
#include "sound_transmission_and_effects.h"
#include "sound_driver.h"
#include "sound_effect_impulses.h"
#include "tag_links.h"
#include "looping_sounds.h"
#include "sound_driver_channel_properties.h"
#include "matrix_products.h"
#include "vector_magnitudes.h"


enum
{
	k_maximum_looping_sounds = 128,
	k_maximum_looping_sound_controllers = 64,
	k_maximum_looping_tracks = 3,
	k_maximum_looping_details = 12,
	k_maximum_overlapping_pitch_ranges = 9,
	k_sound_allocation_mask = 3,   /* four-byte alignment */
	k_sound_first_chunk = 0,
	k_sound_no_mixbin_byte = 0xff,
	k_milliseconds_per_second = 1000
};

#define k_sound_milliseconds_per_second_real 1000.f
#define k_minimum_sound_distance 0.001f
#define k_pitch_range_crossfade_seconds 0.75f
#define k_loop_resume_fade_seconds 0.5f
#define k_real_epsilon 0.0001f

// What a track of a playing loop does now. Its sounds are linked in rings (s_looping_track_links). The primary sound
// starts the ring that the track visits and drives the phase changes between the intro, loop, transitions and ending.
// Others can still be fading out. A sound started without a primary can remain in a ring of its own.
struct s_looping_track_state
{
	long primary_sound_index;
	dword used_permutations;	/* marks draws even if skipped. A reset can keep the previous choice marked. */
	dword permutation_generator_state;	/* seed of the choices if the definition asks for a controller */
	char playback_phase;	/* e_looping_track_phase */
	char next_phase;
	byte voice_notification_count;	/* voice notifications outside fade-outs this update. Nothing reads it. */
	byte unknown0f;
	real pitch_scale;	/* follows the source scale and sets the pitch */
};
CHECK_SIZE(s_looping_track_state, 0x14);

// The first three bits carry over from the last request.
enum e_looping_sound_instance_flag
{
	_looping_sound_alternate_bit,
	_looping_sound_finishes_alone_bit,
	_looping_sound_no_details_bit,
	_looping_sound_alternate_flag = 1 << _looping_sound_alternate_bit,
	_looping_sound_finishes_alone_flag = 1 << _looping_sound_finishes_alone_bit,
	_looping_sound_no_details_flag = 1 << _looping_sound_no_details_bit,
	_looping_sound_ended_flag = 0x8	/* a play-once loop's primary sound reached its last chunk without changing phase */
};

// A playing loop, one record in g_looping_sounds.
struct s_looping_sound_instance
{
	short salt;
	short sound_flags;	/* e_sound_flag */
	long definition_index;
	long identifier;	/* the source's, or the marked definition index for a shared loop */
	s_sound_source_location source;
	byte flags;	/* e_looping_sound_instance_flag */
	byte playing_sound_count;
	byte state;	/* the last request, e_looping_sound_request */
	byte last_source_update_count;	/* the whole source_update_count at the last request */
	long controller_index;	/* NONE for the shared fallback */
	long detail_sound_times[k_maximum_looping_details];	/* when each may play next, in milliseconds on the sound clock */
	s_looping_track_state tracks[k_maximum_looping_tracks];
	real speaker_gains[k_sound_corner_speaker_count];	/* of a shared loop, summed over its sources */
};
CHECK_OFFSET(s_looping_sound_instance, tracks, 0x88);
CHECK_OFFSET(s_looping_sound_instance, speaker_gains, 0xc4);
CHECK_SIZE(s_looping_sound_instance, 0xd4);

#define CONTROLLERS ((s_record_pool *)g_looping_sound_controllers)
#define LOOPING_SOUNDS ((s_record_pool *)g_looping_sounds)

// This file's view of s_sound_listener in sound_playback.cpp, the frame in which a local player hears the world.
struct s_looping_listener
{
	long leaf_index;
	short cluster_index;
	bool active;
	byte is_in_fog;
	transform4x3f matrix;
	vector3f velocity;
};
CHECK_SIZE(s_looping_listener, sizeof(s_local_camera));
CHECK_OFFSET(s_looping_listener, matrix, 8);

// This file's view of s_sound_system_view in sound_playback.cpp, the state of the sound system.
struct s_looping_sound_system
{
	byte channel_and_voice_state[0x78];
	bool initialized;
	bool hardware_available;
	bool enabled;
	bool is_paused;
	byte updating_while_waiting;
	bool blocks_waiting_update;
	bool sources_updated;
	union
	{
		byte source_update_count;
		struct
		{
			byte source_update_phase : 1;
			byte source_update_count_high_bits : 7;
		};
	};
	dword last_update_ticks;
	long time;	/* milliseconds on the sound clock */
	s_looping_listener listeners[k_sound_listener_count];
	byte environments[0x1e0 - 0x1a8];	/* two s_sound_environment records */
	real elapsed_time;	/* seconds between the last two readings of the sound clock */
};
CHECK_OFFSET(s_looping_sound_system, source_update_count, 0x7f);
CHECK_OFFSET(s_looping_sound_system, listeners, 0x88);
CHECK_OFFSET(s_looping_sound_system, elapsed_time, 0x1e0);

#define LISTENER_MATRIX(listener_index) \
	(&((s_looping_sound_system *)g_sound_system_globals)->listeners[listener_index].matrix)

// Counts the frames in which the sources of sounds were updated, starting over after 255.
// Loops remember the whole count. Controllers remember only its low bit, the source update phase.
#define SOURCE_UPDATE_COUNT (((s_looping_sound_system *)g_sound_system_globals)->source_update_count)

// Returns true if the sound system is initialized and enabled and has its hardware.
static inline bool looping_sound_system_available(void)
{
	s_looping_sound_system *system = (s_looping_sound_system *)g_sound_system_globals;
	return system->initialized && system->hardware_available && system->enabled;
}

// Returns the loop's controller, or for NONE the shared fallback, a controller without an owner.
static inline c_looping_sound_control *controller_get(long index)
{
	c_looping_sound_control *result = (c_looping_sound_control *)g_sound_playback_fallback_controller;
	if (index != NONE)
		result = (c_looping_sound_control *)CONTROLLERS->data + (index & k_record_pool_index_mask);
	return result;
}

// Returns the index of the next record in use, including its generation number, or NONE at the end.
// For NONE it starts with the first.
// Some walks below write out their later steps with data_next_absolute_index_inlined, as the original's code has them.
static inline long next_sound_datum(s_record_pool *pool, long index)
{
	long start = index == NONE ? 0 : (index & k_record_pool_index_mask) + 1;
	return data_datum_index(pool, record_pool_get_next_used_index(pool, start));
}

// Returns the indexed controller or the shared fallback for NONE.
// @retail 0x2198f0
c_looping_sound_control *looping_sound_controller_from_index(long index)
{
	return controller_get(index);
}

// Returns the controller for a valid pooled handle or NULL for an invalid one.
// NONE selects the shared fallback.
// @retail 0x219910
c_looping_sound_control *looping_sound_controller_try_and_get(long index)
{
	c_looping_sound_control *result = (c_looping_sound_control *)g_sound_playback_fallback_controller;
	if (index != NONE)
		result = (c_looping_sound_control *)datum_get_inlined(CONTROLLERS, index);
	return result;
}

// Returns the index of the owner's controller, or NONE.
// The owner is an object index, a marked looping sound index or a marked sound effect index.
// @retail 0x219960
long looping_sound_controller_index_of_owner(long owner_handle)
{
	long result = NONE;
	if (looping_sound_system_available() && owner_handle != NONE)
	{
		s_record_pool *pool = CONTROLLERS;
		for (result = next_sound_datum(pool, NONE); result != NONE; result = next_sound_datum(pool, result))
		{
			if (controller_get(result)->owner_handle == owner_handle)
				break;
		}
	}
	return result;
}

// Takes a reference to the owner's controller and returns its index, or NONE if none is available.
// @retail 0x219a30
long looping_sound_controller_find_and_reference(long owner_handle)
{
	long result = NONE;
	if (looping_sound_system_available() && owner_handle != NONE)
	{
		result = looping_sound_controller_index_of_owner(owner_handle);
		if (result != NONE)
			((c_looping_sound_control *)CONTROLLERS->data)[result & k_record_pool_index_mask].controller_add_reference();
	}
	return result;
}

// Drops a reference and frees the controller when its last user leaves. NONE leaves the fallback alone.
// @retail 0x219c80
inline void looping_sound_controller_release(long index)
{
	if (index != NONE)
	{
		c_looping_sound_control *controller = (c_looping_sound_control *)CONTROLLERS->data + (index & k_record_pool_index_mask);
		if (--controller->reference_count == 0)
			record_pool_release(CONTROLLERS, index);
	}
}

// Advances each pooled controller's shared random sequence by one step. sound_system_update calls this once.
// sound_system_update_while_waiting leaves the sequences alone.
// @retail 0x219cc0
void looping_sound_controllers_update(void)
{
	s_record_pool *pool = CONTROLLERS;
	long index = next_sound_datum(pool, NONE);
	while (index != NONE)
	{
		c_looping_sound_control *controller = controller_get(index);
		controller->generator_state = controller->generator_state * k_random_multiplier + k_random_increment;
		long start = index == NONE ? 0 : (index & k_record_pool_index_mask) + 1;
		index = data_datum_index(pool, data_next_absolute_index_inlined(pool, start));
	}
}

// Sets a controller's owner and random seed and clears its count of waiting sounds and its Doppler shifts.
static inline void controller_initialize(c_looping_sound_control *controller, long owner_handle, dword seed,
	bool source_update_phase)
{
	controller->owner_handle = owner_handle;
	controller->generator_state = seed;
	// The other phase stands here, so that a source can still set the Doppler shifts in this one.
	controller->last_source_update_phase = !source_update_phase;
	controller->synch_count = 0;
	controller->synch_playback = true;
	memset(controller->doppler_pitches, 0, sizeof(controller->doppler_pitches));
}

// Sets the owner and random seed and clears the waiting count and Doppler shifts, as controller_initialize does.
// @retail 0x219e90
void c_looping_sound_control::initialize(long owner_handle, dword seed, bool source_update_phase)
{
	controller_initialize(this, owner_handle, seed, source_update_phase);
}

// Adds count sounds to those the controller waits for. The fallback keeps no count.
// A looping voice leaves the count when it queues its first chunk or stops, as does a one-shot with a controller
// of its own (one_shot_controller_index). A track's one-shot leaves the count only when it stops.
// @retail 0x219f60
void c_looping_sound_control::add_unstarted_sounds(long count)
{
	if (owner_handle != NONE)
		synch_count += count;
}

// Creates the pool of active looping sounds shared by all sources and returns whether allocation succeeded.
// @retail 0x21a0c0
bool looping_sounds_initialize(void)
{
	g_looping_sounds = record_pool_new_in_static_memory(k_maximum_looping_sounds, "looping sounds",
		sizeof(s_looping_sound_instance));
	if (g_looping_sounds)
	{
		LOOPING_SOUNDS->valid = true;
		record_pool_release_all(LOOPING_SOUNDS);
	}
	return g_looping_sounds != NULL;
}

// Frees a loop and gives up its reference to its controller.
// @retail 0x21b070
void looping_sound_remove_datum(long index)
{
	s_looping_sound_instance *sound = (s_looping_sound_instance *)LOOPING_SOUNDS->data + (index & k_record_pool_index_mask);
	looping_sound_controller_release(sound->controller_index);
	record_pool_release(LOOPING_SOUNDS, index);
}

/* Removes every loop, releasing each pooled controller with its last user. */
// @retail 0x21a1e0
void looping_sounds_delete_all(void)
{
	s_record_pool *pool = LOOPING_SOUNDS;
	if (pool)
	{
		s_record_pool_iterator iterator = { pool, NONE, NONE };
		while (data_iterator_next_inlined(&iterator))
		{
			looping_sound_remove_datum(iterator.datum_index);
		}
	}
}

// Returns the index of the owner's existing or new controller and takes a reference to it.
// Returns NONE if sound is unavailable, the owner is NONE or a new controller cannot be allocated.
// Only the first user seeds its random sequence.
// @retail 0x219a90
long looping_sound_controller_find_or_new(long owner_handle)
{
	s_looping_sound_system *system = (s_looping_sound_system *)g_sound_system_globals;
	long result = NONE;
	if (system->initialized && system->hardware_available && system->enabled && owner_handle != NONE)
	{
		result = looping_sound_controller_index_of_owner(owner_handle);
		if (result == NONE)
			result = record_pool_allocate(CONTROLLERS);
		if (result != NONE)
		{
			// Keep the fallback and repeated index test here for the original compiler.
			c_looping_sound_control *controller = (c_looping_sound_control *)g_sound_playback_fallback_controller;
			if (result != NONE)
				controller = (c_looping_sound_control *)CONTROLLERS->data + (result & k_record_pool_index_mask);
			if (controller->controller_add_reference() == 1)
				controller->initialize(owner_handle, random_seed_generate(), system->source_update_phase);
		}
	}
	return result;
}

// Allocates the controller pool and a separate fallback in game state and returns true if both are available.
// The fallback lets loops play without a pooled controller.
// The size added to the game state checksum includes the fallback's alignment padding.
// @retail 0x219b40
bool looping_sound_controllers_initialize(void)
{
	g_looping_sound_controllers = record_pool_new_in_static_memory(k_maximum_looping_sound_controllers,
		"sound playback controllers", sizeof(c_looping_sound_control));
	byte *top = (byte *)(g_static_memory_pool.size + g_static_memory_pool.base);
	byte *memory = (byte *)(((dword)top + k_sound_allocation_mask) & ~k_sound_allocation_mask);
	long aligned_size = (memory - top) + sizeof(c_looping_sound_control);
	g_static_memory_pool.size += aligned_size;
	crc32_add_bytes(&g_static_memory_pool.checksum, &aligned_size, sizeof(aligned_size));
	g_sound_playback_fallback_controller = memory;
	if (g_looping_sound_controllers && g_sound_playback_fallback_controller)
	{
		CONTROLLERS->valid = true;
		record_pool_release_all(CONTROLLERS);
		byte phase = SOURCE_UPDATE_COUNT;
		dword seed = random_seed_generate();
		c_looping_sound_control *controller = (c_looping_sound_control *)g_sound_playback_fallback_controller;
		controller->owner_handle = NONE;
		controller->generator_state = seed;
		controller->last_source_update_phase = ~phase;
		controller->synch_count = 0;
		controller->synch_playback = true;
		memset(controller->doppler_pitches, 0, sizeof(controller->doppler_pitches));
	}
	return g_looping_sound_controllers && g_sound_playback_fallback_controller;
}

// Sets the controller's Doppler shifts from the first source that calls in each source update phase.
// A source in world space sets a shift for each local user with a player. Any other clears all shifts.
// Only the low bit of the update count is compared with that of the last phase handled, so a controller that
// misses one update skips the next as well. The fallback skips this update.
// @retail 0x219ed0
void c_looping_sound_control::update_listener_doppler(s_sound_source_location const *source, bool source_update_phase)
{
	if (owner_handle != NONE && this->last_source_update_phase != source_update_phase)
	{
		if (source->spatialization == _sound_spatialization_in_world)
		{
			for (long index = first_user_with_a_player(); index != NONE; index = next_user_with_a_player(index))
				doppler_pitches[index] = sound_listener_get_doppler_pitch(index, &source->spatial);
		}
		else
		{
			memset(doppler_pitches, 0, sizeof(doppler_pitches));
		}
		this->last_source_update_phase = source_update_phase;
	}
}

// Updates the Doppler shifts of the owner's controller from this source unless this source update phase is handled.
// Does nothing if sound is unavailable or the owner has no controller.
// @retail 0x219c30
void looping_sound_controller_update_source(long owner_handle, s_sound_source_location const *source)
{
	s_looping_sound_system *system = (s_looping_sound_system *)g_sound_system_globals;
	if (system->initialized && system->hardware_available && system->enabled && owner_handle != NONE)
	{
		long index = looping_sound_controller_index_of_owner(owner_handle);
		if (index != NONE)
		{
			c_looping_sound_control *controller = looping_sound_controller_try_and_get(index);
			if (controller)
				controller->update_listener_doppler(source, system->source_update_phase);
		}
	}
}

// Starts the streams of each owned controller together once its waiting count reaches zero.
// Resume selects controllers with synch_playback set. Frame end selects the rest and sets the flag.
// The flag starts set and clears whenever the waiting count drops.
// @retail 0x219d90
void looping_sound_controllers_synchronize(bool resuming_playback)
{
	long index = next_sound_datum(CONTROLLERS, NONE);
	while (index != NONE)
	{
		c_looping_sound_control *controller = controller_get(index);
		if (resuming_playback ? (controller->synch_playback && controller->owner_handle != NONE && controller->synch_count == 0) :
			(!controller->synch_playback && controller->owner_handle != NONE && controller->synch_count == 0))
		{
			sound_driver_synchronize_controller_streams(index);
			if (!resuming_playback)
				controller->synch_playback = true;
		}
		long start = index == NONE ? 0 : (index & k_record_pool_index_mask) + 1;
		index = data_datum_index(CONTROLLERS, data_next_absolute_index_inlined(CONTROLLERS, start));
	}
}

// Finds the new leaf and cluster for each loop positioned in the world after a structure change.
// @retail 0x21a100
void looping_sound_update_locations(void)
{
	s_record_pool *pool = LOOPING_SOUNDS;
	long index = next_sound_datum(pool, NONE);
	while (index != NONE)
	{
		s_looping_sound_instance *sound = (s_looping_sound_instance *)pool->data + (index & k_record_pool_index_mask);
		if (sound->source.spatialization == _sound_spatialization_in_world)
		{
			// This call stays out of line to match the original's code.
#pragma inline_depth(0)
			location_find_for_position(&sound->source.spatial.location, &sound->source.spatial.position);
#pragma inline_depth()
		}
		long start = index == NONE ? 0 : (index & k_record_pool_index_mask) + 1;
		index = data_datum_index(pool, data_next_absolute_index_inlined(pool, start));
	}
}

enum
{
	/* s_looping_track_links::flags. Several pitch ranges can play at once. */
	_looping_track_link_overlaps_pitch_ranges_flag = 0x1
};

// Links the sounds of a track in a ring. It lies in the playing sound, in the space for a sound marker.
struct s_looping_track_links
{
	long controller_index;	/* NONE without a pooled controller or a synchronized start */
	char track_index;
	byte flags;

	/* Used only if the definition asks for a synchronized start. NONE until the first chunk is queued, then the
	   controller's count of waiting sounds just before this one left it. One-shots and the fallback keep NONE. */
	char synch_state;
	char unused_overlap_byte;	/* Overlapping pitch ranges set this to NONE. Nothing tests it. */
	dword permutation_generator_state;	/* copies of the track's seed and mask, used while this sound is not primary */
	dword used_permutations;
	long next_sound_index;
	long previous_sound_index;
};

// A sound in g_sound_sources while it plays on a track. The same storage as s_sound_playback.
struct s_looping_track_sound
{
	short salt; /* Generation of this playback slot, distinct from the loop source identifier. */
	char state;	/* e_sound_playback_state */
	byte one_shot_synch_count;	/* as in s_sound_playback. Tracks use loop.synch_state. */
	union
	{
		word flags;
		struct
		{
			word has_distance_delay : 1;
			word holds_reference : 1;
			word has_no_listener : 1;
			word transition_pending : 1;
			word waits_for_chunk : 1;
			word source_lost : 1;
			word stop_requested : 1;	/* after the chunks that are queued */
			word fading : 1;
			word unknown04_8 : 1;
			word channel_initialized : 1;
			word unknown04_10 : 6;
		};
	};
	short sound_flags;	/* e_sound_flag */
	long platform_playback;
	long definition_index;
	long looping_sound_index;
	s_sound_source_callbacks const *source;
	s_sound_source_location location;
	s_looping_track_links loop;
	byte unused_source_data[0x8c - 0x74];	/* the rest of s_sound_playback::source_data */
	long start_time;
	real pitch;
	dword gain;
	dword seed;
	char pitch_range_index;
	char permutation_index;
	short chunk_index;
	byte rate_limit_stage_index;
	char listener_index;
	short requested_buffer_index;
	char mixbin;
	byte unknowna5[3];
	long one_shot_controller_index;	/* NONE for sounds on a track. Synchronized ones use loop.controller_index. */
	short voice_index;
	short fade_curve;
	long fade_gain;
	long fade_start_time;
	long fade_end_time;
};
CHECK_SIZE(s_looping_track_sound, sizeof(s_sound_playback));
CHECK_OFFSET(s_looping_track_sound, platform_playback, offsetof(s_sound_playback, platform_playback));
CHECK_OFFSET(s_looping_track_sound, loop, offsetof(s_sound_playback, marker));

// Returns the state of one of a loop's tracks.
static inline s_looping_track_state *looping_track_get(long index, short track_index)
{
	s_looping_sound_instance *sound = (s_looping_sound_instance *)LOOPING_SOUNDS->data + (index & k_record_pool_index_mask);
	return sound->tracks + track_index;
}

// Returns the playing sound at an index of g_sound_sources, as a sound on a track.
static inline s_looping_track_sound *track_sound_get(s_record_pool *pool, long index)
{
	return (s_looping_track_sound *)pool->data + (index & k_record_pool_index_mask);
}

// Creates a loop, finds or creates its controller and schedules its first detail sounds.
// Returns the loop's index, or NONE if sound is unavailable or the pool is full.
// Seeds the tracks if the definition requests a controller.
// @retail 0x21aeb0
long looping_sound_create_instance(long definition_index, short sound_flags, long identifier, long controller_owner_key)
{
	long result = NONE;
	if (looping_sound_system_available())
	{
		result = record_pool_allocate(LOOPING_SOUNDS);
		if (result == NONE)
			goto done;
		{
			s_looping_sound_instance *sound = (s_looping_sound_instance *)LOOPING_SOUNDS->data + (result & k_record_pool_index_mask);
			sound->sound_flags = sound_flags;
			sound->definition_index = definition_index;
			sound->identifier = identifier;
			sound->controller_index = looping_sound_controller_find_or_new(controller_owner_key);
			sound->playing_sound_count = 0;
			sound->flags = 0;
			s_looping_sound_tag *definition = (s_looping_sound_tag *)g_tag_instances[definition_index & k_tag_index_mask].bytes;

			// Set the first deadline for each occasional sound.
			for (long i = 0; i < definition->detail_sound_count; i++)
			{
				s_looping_detail_definition *detail = &definition->detail_sounds[i];
				real delay;
				if (detail->flags & _looping_detail_starts_at_once_flag)
					delay = 0;
				else
					delay = random_real_between(&g_random_seeds->local_seed, __FILE__, __LINE__, detail->period_lower,
						detail->period_upper);
				sound->detail_sound_times[i] = (long)(delay * k_sound_milliseconds_per_second_real +
					(real)((s_looping_sound_system *)g_sound_system_globals)->time);
			}

			// Tracks with a pooled controller all start from its seed. The fallback steps its seed for each track.
			if (definition->flags & k_looping_sound_needs_controller_flags)
			{
				c_looping_sound_control *controller = controller_get(sound->controller_index);
				s_looping_track_state *track = sound->tracks;
				for (long i = 0; i < definition->track_count; i++, track++)
				{
					if (controller->owner_handle == NONE)
						random_next(&controller->generator_state);
					track->permutation_generator_state = controller->generator_state;
				}
			}
		}
	}
done:
	return result;
}

/* Sounds can overlap on one track during a crossfade. The iterator visits each sound in the ring once. */
struct s_track_sound_iterator
{
	long first;
	long index;
	long count;
};

// Sets the iterator to begin with the sound first, whose ring it will visit. NONE gives no sounds.
static inline void track_sound_iterator_new(s_track_sound_iterator *iterator, long first)
{
	iterator->first = first;
	iterator->index = first;
	iterator->count = 0;
}

// Returns the next sound index or NONE after one trip around the ring.
static inline long track_sound_iterator_next(s_track_sound_iterator *iterator)
{
	if (iterator->count > 0 && iterator->index != NONE)
	{
		s_looping_track_links *links = &track_sound_get(g_sound_sources, iterator->index)->loop;
		iterator->index = links->next_sound_index;
		if (links->next_sound_index == iterator->first)
			iterator->index = NONE;
	}
	iterator->count++;
	return iterator->index;
}

// Returns the first sound on this track with the requested definition and pitch range, or NONE.
// A pitch range of NONE accepts any range.
// @retail 0x21b870
long looping_sound_find_sound(long looping_sound_index, long definition_index, long pitch_range_index, short track_index)
{
	s_track_sound_iterator iterator;
	long index;
	track_sound_iterator_new(&iterator, looping_track_get(looping_sound_index, track_index)->primary_sound_index);
	while ((index = track_sound_iterator_next(&iterator)) != NONE)
	{
		s_looping_track_sound *sound = track_sound_get(g_sound_sources, index);
		if (sound->definition_index == definition_index &&
			(pitch_range_index == NONE || sound->pitch_range_index == pitch_range_index))
			return index;
	}
	return NONE;
}

// Inserts a new sound into the track's ring, after the primary sound. Without a primary sound it does nothing.
// The caller has made the new sound a ring of its own and decides whether to make it primary.
// @retail 0x21bc80
void looping_sound_link_sound(long looping_sound_index, short track_index, long sound_index)
{
	s_looping_track_state *track = looping_track_get(looping_sound_index, track_index);
	s_looping_track_links *links = &track_sound_get(g_sound_sources, sound_index)->loop;
	if (track->primary_sound_index != NONE)
	{
		s_looping_track_links *primary_links = &track_sound_get(g_sound_sources, track->primary_sound_index)->loop;
		links->next_sound_index = primary_links->next_sound_index;
		links->previous_sound_index = track->primary_sound_index;
		primary_links->next_sound_index = sound_index;
		track_sound_get(g_sound_sources, links->next_sound_index)->loop.previous_sound_index = sound_index;
	}
}

// Returns the loop with this definition and source identifier, or NONE.
// The same source can have separate loops for different definitions.
// @retail 0x21cf80
long looping_sound_index_by_definition_and_identifier(long definition_index, long identifier)
{
	s_record_pool *pool = LOOPING_SOUNDS;
	long index = next_sound_datum(pool, NONE);
	while (index != NONE)
	{
		s_looping_sound_instance *sound = (s_looping_sound_instance *)pool->data + (index & k_record_pool_index_mask);
		if (sound->definition_index == definition_index && sound->identifier == identifier)
			break;
		long start = index == NONE ? 0 : (index & k_record_pool_index_mask) + 1;
		index = data_datum_index(pool, data_next_absolute_index_inlined(pool, start));
	}
	return index;
}

// Copies the loop's source to a sound on one of its tracks and returns true. If the loop is gone or its pooled
// controller has cleared synch_playback, returns false without writing. Playback then stops a sound in a looping
// state. Some one-shots survive this loss of source.
// Each decrease in the waiting count clears synch_playback. Shared loops use speaker gains in place of a position.
// @retail 0x21bf00
bool __stdcall looping_sound_track_get_source(long looping_sound_index, long definition_index,
	s_sound_marker const *marker, s_sound_source_location *source)
{
	bool result = false;
	s_looping_sound_instance *sound = (s_looping_sound_instance *)datum_get_inlined(LOOPING_SOUNDS, looping_sound_index);
	if (sound)
	{
		c_looping_sound_control *controller = controller_get(sound->controller_index);
		if (sound->controller_index == NONE || controller->synch_playback)
		{
			*source = sound->source;
			result = true;
			if (sound->identifier == (sound->definition_index | _sound_owner_shared_tag_mark))
				source->spatialization = _sound_spatialization_none;
		}
	}
	return result;
}

// What a track plays: the normal version, the alternate version that a source can ask for, or a way between them.
enum e_looping_track_phase
{
	_looping_track_start,
	_looping_track_loop,
	_looping_track_end,
	_looping_track_alternate_start,
	_looping_track_alternate_loop,
	_looping_track_alternate_transition,	/* back to the normal loop */
	_looping_track_alternate_end,
	k_looping_track_phase_count,
	k_looping_track_alternate_mask = (1 << _looping_track_alternate_start) | (1 << _looping_track_alternate_loop) |
		(1 << _looping_track_alternate_end)
};

// The phase after each phase while the source wants the normal version of a track, and while it wants the alternate.
// A phase that points to itself ends the search.
long const g_looping_sound_normal_transition_table[k_looping_track_phase_count] =
{
	_looping_track_loop, _looping_track_loop, _looping_track_end,
	_looping_track_alternate_transition, _looping_track_alternate_transition, _looping_track_loop,
	_looping_track_alternate_end
};
long const g_looping_sound_alternate_transition_table[k_looping_track_phase_count] =
{
	_looping_track_alternate_start, _looping_track_alternate_start, _looping_track_end,
	_looping_track_alternate_loop, _looping_track_alternate_loop, _looping_track_alternate_start,
	_looping_track_alternate_end
};

// The sound references in a track tag are stored in a different order from the phases.
// Each offset selects the group and tag index pair for one phase.
long const g_looping_sound_reference_offset_table[k_looping_track_phase_count] =
{
	offsetof(s_looping_track_definition, start_sound),
	offsetof(s_looping_track_definition, loop_sound),
	offsetof(s_looping_track_definition, end_sound),
	offsetof(s_looping_track_definition, alternate_start_sound),
	offsetof(s_looping_track_definition, alternate_loop_sound),
	offsetof(s_looping_track_definition, alternate_transition_sound),
	offsetof(s_looping_track_definition, alternate_end_sound)
};

// The phase table gives a byte offset because speaker_mode separates the two sets of references.
#define LOOPING_TRACK_REFERENCE(track, offset) ((s_tag_reference const *)((byte const *)(track) + (offset)))

// Returns true if another phase is selected as the track's next and its tag has a sound for that phase.
// Whether the track can change to it yet is for the caller to test.
// @retail 0x21a050
inline long looping_sound_track_has_next_sound(s_looping_track_state const *track, s_looping_track_definition const *definition)
{
	if (track->playback_phase != track->next_phase)
	{
		long offset = g_looping_sound_reference_offset_table[track->next_phase];
		if (LOOPING_TRACK_REFERENCE(definition, offset)->tag_index != NONE)
			return true;
	}
	return false;
}

// Returns true if a marked chunk boundary must not end the current phase early. The mark is transition_boundary in
// s_sound_chunk. It lets a loop go on to its next phase after that chunk.
// This holds for an intro or the transition back to the normal loop if the next phase is the one that follows it in
// either transition table above, even if the table is for the other version of the track.
static inline bool looping_sound_track_must_finish_permutation(s_looping_track_state const *track)
{
	if ((1 << track->playback_phase) & ((1 << _looping_track_start) | (1 << _looping_track_alternate_start) |
		(1 << _looping_track_alternate_transition)))
	{
		if (g_looping_sound_alternate_transition_table[track->playback_phase] == track->next_phase ||
			g_looping_sound_normal_transition_table[track->playback_phase] == track->next_phase)
			return true;
	}
	return false;
}

// Returns true if the current and next phase allow a switch before the current permutation finishes.
// The switch also needs a next sound and a marked chunk boundary, which the caller tests.
// @retail 0x21a080
bool looping_sound_track_can_transition_early(s_looping_track_state const *track)
{
	return !looping_sound_track_must_finish_permutation(track);
}

// Returns true if the two detail offsets differ by less than k_real_epsilon on each axis.
// The voice sharing test uses this comparison.
// @retail 0x21c140
bool __stdcall looping_sound_positions_equal(point3f const *first_offset, point3f const *second_offset)
{
	return fabs(first_offset->x - second_offset->x) < k_real_epsilon &&
		fabs(first_offset->y - second_offset->y) < k_real_epsilon &&
		fabs(first_offset->z - second_offset->z) < k_real_epsilon;
}

// These are the first eight flag bits of s_sound_source_location. The overrides_* fields here
// correspond to its override_* fields. ignores_obstruction has the same name in both.
// Details inherit the loop's distance and cone overrides and set ignores_obstruction.
// Details that follow the loop refresh these overrides while it has a position.
// Using the full location changes the generated code.
struct s_looping_source_flags
{
	word is_ambient : 1;
	word has_no_position : 1;
	word overrides_minimum_distance : 1;
	word overrides_maximum_distance : 1;
	word overrides_inner_cone_angle : 1;
	word overrides_outer_cone_angle : 1;
	word overrides_outer_cone_gain : 1;
	word ignores_obstruction : 1;
	word other_flags : 8;
};

// Defined in sound_playback.cpp, which declares it inline too.
inline long sound_definition_get_gain(void const *definition, long gain_bits, real scale);

// Adds one to the track's voice_notification_count when playback reports a new or retained voice.
// A sound that is fading out no longer counts.
// @retail 0x21ac30
void __stdcall looping_sound_track_notify(long looping_sound_index, long definition_index, long sound_index, long source_marker)
{
	s_looping_track_sound *playing = track_sound_get(g_sound_sources, sound_index);
	if (!TEST_FIELD_BIT(playing->fading) || playing->fade_start_time <= playing->fade_end_time)
	{
		s_looping_sound_instance *sound = (s_looping_sound_instance *)datum_get_inlined(LOOPING_SOUNDS, looping_sound_index);
		if (sound)
		{
			// For a track sound the source marker points to its links in the track.
			// Reading playing->loop.track_index through the callback argument keeps the original load.
			s_looping_track_links const *links = (s_looping_track_links const *)source_marker;
			byte *voice_notifications = &(sound->tracks + links->track_index)->voice_notification_count;
			++*voice_notifications;
		}
	}
}

// Sets the four speaker gains for a shared loop and returns true to keep the changes to the mix.
// The gains combine the loop's sources and account for the sound definition, scale and source gain.
// Returns false for a missing loop or a loop that is not shared.
// @retail 0x21acc0
bool __stdcall looping_sound_track_spatialize(long looping_sound_index, long definition_index,
	s_sound_marker_gains_view const *marker, s_sound_spatialization_view *spatialization)
{
	bool result = false;
	s_looping_sound_instance *sound = (s_looping_sound_instance *)datum_get_inlined(LOOPING_SOUNDS, looping_sound_index);
	if (sound && sound->identifier == (sound->definition_index | _sound_owner_shared_tag_mark))
	{
		void const *definition = g_tag_instances[definition_index & k_tag_index_mask].bytes;
		s_sound_channel_spatialization *output = (s_sound_channel_spatialization *)spatialization;
		for (short i = 0; i < k_sound_corner_speaker_count; ++i)
		{
			long gain_bits = sound_gain_to_decibels(sound->speaker_gains[i]);
			long scaled_gain_bits = sound_definition_get_gain(definition, gain_bits, sound->source.scale);
			output->speaker_gains[i] = decibels_add(sound->source.gain, scaled_gain_bits);
		}
		output->output_flags |= _sound_output_speaker_gains_flag;
		result = true;
	}
	return result;
}

// Takes a stopped sound out of its track's ring, even if its loop is gone. If it was the track's primary sound,
// the next sound in the ring takes over, or the track becomes empty.
// A controller that still counts the sound among those it waits for stops doing so.
// @retail 0x21adb0
void __stdcall looping_sound_track_stopped(long looping_sound_index, long sound_index, long reason)
{
	s_looping_sound_instance *sound = (s_looping_sound_instance *)datum_get_inlined(LOOPING_SOUNDS, looping_sound_index);
	s_looping_track_links *links = &track_sound_get(g_sound_sources, sound_index)->loop;
	long track_index = links->track_index;
	long next = NONE;
	if (links->next_sound_index != sound_index)
	{
		s_looping_track_links *previous = &track_sound_get(g_sound_sources, links->previous_sound_index)->loop;
		s_looping_track_links *following = &track_sound_get(g_sound_sources, links->next_sound_index)->loop;
		previous->next_sound_index = links->next_sound_index;
		following->previous_sound_index = links->previous_sound_index;
		next = links->next_sound_index;
	}
	if (sound)
	{
		--sound->playing_sound_count;
		s_looping_track_state *track = sound->tracks + track_index;
		if (track->primary_sound_index == sound_index)
			track->primary_sound_index = next;
	}
	if (links->controller_index != NONE)
	{
		c_looping_sound_control *controller = looping_sound_controller_try_and_get(links->controller_index);
		if (controller && links->synch_state == NONE && controller->owner_handle != NONE)
		{
			controller->synch_count--; /* The controller stops waiting for this sound. */
			controller->synch_playback = false;
		}
	}
}

// Updates the source of a detail that follows its loop and returns true if the loop still exists.
// A detail in world space adds the offset in its marker to the loop's position. Any other takes the offset itself as
// its position.
// @retail 0x21bfb0
bool __stdcall looping_sound_detail_get_source(long looping_sound_index, long definition_index,
	s_sound_marker const *source_marker, s_sound_source_location *source)
{
	s_looping_sound_instance *sound = (s_looping_sound_instance *)datum_get_inlined(LOOPING_SOUNDS, looping_sound_index);
	bool result = false;
	if (sound)
	{
		if (sound->source.spatialization)
		{
			source->spatial.velocity = sound->source.spatial.velocity;
			source->spatial.compressed_forward = sound->source.spatial.compressed_forward;
			source->spatial.location = sound->source.spatial.location;
			// The detail copies each distance and cone override of the loop, both flag and value.
			// Where the flag is clear, the detail's own definition sets the limit.
			if (TEST_FIELD_BIT(((s_looping_source_flags *)&sound->source)->overrides_minimum_distance))
				((s_looping_source_flags *)source)->overrides_minimum_distance = true;
			else
				((s_looping_source_flags *)source)->overrides_minimum_distance = false;
			s_sound_spatial_overrides const *input = &sound->source.spatial_overrides;
			s_sound_spatial_overrides *output = &source->spatial_overrides;
			output->minimum_distance = input->minimum_distance;
			if (TEST_FIELD_BIT(((s_looping_source_flags *)&sound->source)->overrides_maximum_distance))
				((s_looping_source_flags *)source)->overrides_maximum_distance = true;
			else
				((s_looping_source_flags *)source)->overrides_maximum_distance = false;
			output->maximum_distance = input->maximum_distance;
			if (TEST_FIELD_BIT(((s_looping_source_flags *)&sound->source)->overrides_inner_cone_angle))
				((s_looping_source_flags *)source)->overrides_inner_cone_angle = true;
			else
				((s_looping_source_flags *)source)->overrides_inner_cone_angle = false;
			output->inner_cone_angle = input->inner_cone_angle;
			if (TEST_FIELD_BIT(((s_looping_source_flags *)&sound->source)->overrides_outer_cone_angle))
				((s_looping_source_flags *)source)->overrides_outer_cone_angle = true;
			else
				((s_looping_source_flags *)source)->overrides_outer_cone_angle = false;
			output->outer_cone_angle = input->outer_cone_angle;
			if (TEST_FIELD_BIT(((s_looping_source_flags *)&sound->source)->overrides_outer_cone_gain))
				((s_looping_source_flags *)source)->overrides_outer_cone_gain = true;
			else
				((s_looping_source_flags *)source)->overrides_outer_cone_gain = false;
			output->outer_cone_gain_bits = input->outer_cone_gain_bits;
		}
		else
		{
			source->spatial.compressed_forward = vector3d_compress(g_real_math_forward3d);
			source->spatial.velocity = *g_real_math_zero_vector3d;
		}
		// The first three reals of the marker hold the detail's offset.
		source->spatial.position = *(point3f const *)source_marker;
		if (source->spatialization == _sound_spatialization_in_world)
		{
			source->spatial.position.x += sound->source.spatial.position.x;
			source->spatial.position.y += sound->source.spatial.position.y;
			source->spatial.position.z += sound->source.spatial.position.z;
		}
		result = true;
	}
	return result;
}

/* Always returns true. Track sounds ignore tracking data when sharing voices.
   Details that follow a loop compare offsets instead. */
static bool __stdcall looping_sound_tracking_data_equal(void const *, void const *)
{
	return true;
}

// What playback calls for a sound on a track.
extern s_sound_source_callbacks const g_looping_sound_track_callback_table =
{
	looping_sound_track_get_source, looping_sound_track_notify, NULL,
	(bool (__stdcall *)(long, long, s_sound_marker_gains_view const *, s_sound_spatialization_view *))looping_sound_track_spatialize,
	looping_sound_track_stopped, NULL, looping_sound_tracking_data_equal, NULL
};

// What playback calls for a detail that follows its loop.
extern s_sound_source_callbacks const g_looping_sound_detail_callback_table =
{
	looping_sound_detail_get_source, NULL, NULL, NULL, NULL, NULL,
	(bool (__stdcall *)(void const *, void const *))looping_sound_positions_equal, NULL
};

// Returns the mask of used permutations for the track or its pitch range.
// A track has its own mask only if it requests and gets a controller. clear resets that mask after the read
// and has no effect on a pitch range's.
// The pitch range gives zero if it has at most one permutation or the sound's class keeps a separate history.
// @retail 0x21cb90
dword looping_sound_get_permutations(s_sound_definition *played_definition, s_looping_sound_instance *sound,
	s_looping_sound_tag *definition, long track_index, short pitch_range_index, bool clear)
{
	dword result;
	if (((definition->flags & _looping_sound_object_controller_flag) ||
		(definition->flags & _looping_sound_synchronized_flag)) && sound->controller_index != NONE)
	{
		dword *used_permutations = &(sound->tracks + track_index)->used_permutations;
		result = *used_permutations;
		if (clear)
			*used_permutations = 0;
	}
	else
		result = sound_permutation_get_used_mask(played_definition,
			&g_sound_globals_definition->pitch_ranges[played_definition->pitch_range_base + pitch_range_index]);
	return result;
}

// Records permutation history to avoid repeats. A track with its own mask saves only that.
// Otherwise the pitch range saves the last choice and, for multiple permutations, the mask.
// Classes with separate history skip the pitch range update.
// @retail 0x21cbe0
void looping_sound_set_permutations(s_looping_sound_instance *sound, s_looping_sound_tag *definition,
	s_sound_definition *played_definition, long track_index, short pitch_range_index, dword used_permutations,
	short permutation)
{
	if (((definition->flags & _looping_sound_object_controller_flag) ||
		(definition->flags & _looping_sound_synchronized_flag)) && sound->controller_index != NONE)
		(sound->tracks + track_index)->used_permutations = used_permutations;
	else
	{
		s_sound_pitch_range *pitch_range =
			&g_sound_globals_definition->pitch_ranges[played_definition->pitch_range_base + pitch_range_index];
		sound_permutation_set_used_mask(pitch_range, played_definition, used_permutations);
		pitch_range->sound_set_previous_permutation(played_definition, (byte)permutation);
	}
}

// Returns the pitch range's previous permutation or NONE if unknown.
// Separate history or a controller request gives NONE even if no controller was available.
// @retail 0x21cc30
long looping_sound_get_previous_permutation(s_looping_sound_tag *definition, s_sound_definition *played_definition,
	long pitch_range_index)
{
	if (!(definition->flags & k_looping_sound_needs_controller_flags))
		return (short)sound_get_previous_permutation(&g_sound_globals_definition->pitch_ranges[
			played_definition->pitch_range_base + pitch_range_index], played_definition);
	return NONE;
}

// Starts a sound on the track and returns its index. Returns NONE if the sound cannot play, no listener is found or
// the pool is full.
// Chooses a listener and a permutation and requests the first chunk before linking the sound to the track's ring.
// If the track has no primary sound, the new one stays in a ring of its own. The caller can make it primary.
// playback_state is the e_sound_playback_state in which the sound starts.
// @retail 0x21b940
long looping_sound_track_start_sound(long looping_sound_index, long definition_index, long pitch_range_index,
	short track_index, short playback_state, dword *seed)
{
	s_looping_sound_instance *sound = (s_looping_sound_instance *)LOOPING_SOUNDS->data + (looping_sound_index & k_record_pool_index_mask);
	s_looping_sound_tag *definition = (s_looping_sound_tag *)g_tag_instances[sound->definition_index & k_tag_index_mask].bytes;
	s_looping_track_definition *track_definition = &definition->tracks[track_index];
	long result = NONE;
	s_sound_source_location *source = &sound->source;

	// Reserve a sound only if a listener is found.
	if ((byte)sound_definition_can_play(definition_index))
	{
		s_sound_definition *played_definition =
			(s_sound_definition *)g_tag_instances[definition_index & k_tag_index_mask].bytes;
		real maximum_distance = sound_get_maximum_distance((s_sound_location_overrides const *)source, definition_index);
		long listener_index = sound_source_find_listener(source, maximum_distance, NULL);
		if (listener_index != NONE)
		{
			result = record_pool_allocate(g_sound_sources);
			if (result != NONE)
			{
				s_sound_globals *tables = g_sound_globals_definition;
				s_sound_playback_bounds *playback_bounds = &tables->playback_bounds[played_definition->playback_bounds_index];
				s_looping_track_state *track = sound->tracks + track_index;
				s_looping_track_sound *playing = track_sound_get(g_sound_sources, result);

				// Copy the source and reset any voice, buffer and fade state.
				playing->listener_index = (char)listener_index;
				playing->voice_index = NONE;
				playing->flags = 0;
				// Both bounds use the lower pitch. The draw still advances the seed.
				playing->pitch = random_real_between(seed, __FILE__, __LINE__, (real)playback_bounds->pitch.lower,
					(real)playback_bounds->pitch.lower);
				playing->gain = track_definition->base_gain;
				playing->seed = *seed;
				playing->looping_sound_index = looping_sound_index;
				playing->location = *source;
				playing->state = (char)playback_state;
				playing->sound_flags = sound->sound_flags;
				playing->start_time = ((s_looping_sound_system *)g_sound_system_globals)->time;
				playing->source = &g_looping_sound_track_callback_table;
				playing->fade_end_time = 0;
				playing->fade_start_time = 0;
				playing->requested_buffer_index = NONE;
				memset(&playing->mixbin, k_sound_no_mixbin_byte, sizeof(playing->mixbin));
				playing->one_shot_controller_index = NONE;

				// Start a ring of one and remember the track's permutation choices.
				s_looping_track_links *links = &playing->loop;
				links->track_index = (char)track_index;
				playing->loop.flags = 0;
				links->permutation_generator_state = track->permutation_generator_state;
				links->used_permutations = track->used_permutations;
				links->next_sound_index = result;
				links->previous_sound_index = result;
				if (playing->state == _sound_plays_loop &&
					(played_definition->flags & _sound_definition_overlaps_pitch_ranges_flag))
					links->flags |= _looping_track_link_overlaps_pitch_ranges_flag;

				// The controller waits for looping voices to queue their first chunk or stop and for one-shots to stop.
				// The fallback ignores the addition.
				if (definition->flags & _looping_sound_synchronized_flag)
				{
					looping_sound_controller_from_index(sound->controller_index)->add_unstarted_sounds(1);
					links->controller_index = sound->controller_index;
					links->synch_state = NONE;
				}
				else
					links->controller_index = NONE;

				// Without a requested range, the current pitch selects one.
				short chosen_range;
				if (pitch_range_index != NONE)
					chosen_range = (short)pitch_range_index;
				else
				{
					s_short_bounds *bounds = &tables->playback_parameters[played_definition->playback_index].pitch;
					real lower = (real)bounds->lower;
					real pitch = ((real)bounds->upper - lower) * track->pitch_scale + playing->pitch + lower;
					chosen_range = sound_definition_choose_pitch_range(played_definition, NONE, pitch);
				}

				// The track or the pitch range records the choice. Neither does if the class keeps a separate history
				// and the track has no mask of its own.
				dword used_permutations = looping_sound_get_permutations(played_definition, sound, definition, track_index,
					chosen_range, playback_state == _sound_plays_loop);
				short previous = (short)looping_sound_get_previous_permutation(definition, played_definition, chosen_range);
				short permutation = sound_choose_unused_permutation(played_definition, chosen_range, &used_permutations,
					previous, seed, NULL, false);
				looping_sound_set_permutations(sound, definition, played_definition, track_index, chosen_range,
					used_permutations, permutation);
				sound_playback_set_chunk(result, definition_index, chosen_range, permutation, k_sound_first_chunk);
				sound_playback_request_chunk(playing);
				looping_sound_link_sound(looping_sound_index, track_index, result);
				++sound->playing_sound_count;
			}
		}
	}
	return result;
}

// Returns the track's sound with this definition and pitch range, starting one if there is none, or NONE on failure.
// A pitch range of NONE matches any range. Only a new sound uses playback_state, as above.
// @retail 0x21b910
inline long looping_sound_track_find_or_start_sound(long looping_sound_index, long definition_index,
	long pitch_range_index, short track_index, short playback_state, dword *seed)
{
	long result = looping_sound_find_sound(looping_sound_index, definition_index, pitch_range_index, track_index);
	if (result == NONE)
		result = looping_sound_track_start_sound(looping_sound_index, definition_index, pitch_range_index, track_index,
			playback_state, seed);
	return result;
}

real g_looping_sound_pitch_fade_gain = 0.0f;	/* the full gain, in decibels, of the fades below */

// Returns the pitch range's gain change in decibels as the bits of a real.
// Only overlapping ranges attenuate. Beyond the inner bounds and their epsilon tolerance,
// gain falls to silence at the outer bounds, abruptly if the bounds coincide.
// @retail 0x219f80
long looping_sound_pitch_attenuation(s_sound_definition const *definition,
	s_sound_pitch_range const *pitch_range, real pitch)
{
	long result = 0;
	if (definition->flags & _sound_definition_overlaps_pitch_ranges_flag)
	{
		s_sound_pitch_bounds *bounds = &g_sound_globals_definition->pitch_bounds[
			pitch_range->bounds_index];
		real lower = (real)bounds->inner.lower;
		if (!(fabs(pitch - lower) < k_real_epsilon) && pitch < lower)
			result = sound_gain_from_silence(_sound_gain_curve_square_root, g_looping_sound_pitch_fade_gain,
				real_inverse_lerp_clamped((real)bounds->outer.lower, lower, pitch, true));
		else
		{
			real upper = (real)bounds->inner.upper;
			if (!(fabs(pitch - upper) < k_real_epsilon) && pitch > upper)
				result = sound_gain_from_silence(_sound_gain_curve_square_root, g_looping_sound_pitch_fade_gain,
					real_inverse_lerp_clamped((real)bounds->outer.upper, upper, pitch, false));
		}
	}
	return result;
}

/* Fades out every sound in the ring that starts with first_sound_index over the given duration in seconds.
   A sound started while the track had no primary sound can remain in a separate ring that this fade does not reach.
   Each sound's class determines its fade curve. NONE does nothing. */
// @retail 0x21bd00
void __stdcall looping_sound_fade_out(real duration, long first_sound_index)
{
	if (first_sound_index != NONE)
	{
		s_track_sound_iterator iterator;
		long index;
		s_tag_instance *instances = g_tag_instances;
		track_sound_iterator_new(&iterator, first_sound_index);
		while ((index = track_sound_iterator_next(&iterator)) != NONE)
		{
			s_sound_playback *playing = SOUND_PLAYBACK_GET(index);
			s_sound_definition *definition =
				(s_sound_definition *)instances[playing->definition_index & k_tag_index_mask].bytes;
			long sound_class_index = definition->sound_class_index;
			s_sound_class_settings *sound_class = sound_class_definition_get((short)sound_class_index);
			/* _sound_fade_linear if the class asks for it, else _sound_fade_square_root */
			bool curve = !(sound_class->flags & _sound_class_fades_linearly_flag);
			sound_playbacks_crossfade(curve, NONE, index, duration);
		}
	}
}

// Fades in each sound in the ring whose state is _sound_plays_loop over the given duration in seconds.
// Sounds in any other state, such as an intro or an ending, keep their gain and any fade they have.
// @retail 0x21be20
void looping_sound_fade_in(long first_sound_index, short curve, real duration)
{
	if (first_sound_index != NONE)
	{
		s_track_sound_iterator iterator;
		long index;
		track_sound_iterator_new(&iterator, first_sound_index);
		while ((index = track_sound_iterator_next(&iterator)) != NONE)
		{
			if (SOUND_PLAYBACK_GET(index)->state == _sound_plays_loop)
				sound_playbacks_crossfade(curve, index, NONE, duration);
		}
	}
}

/* Chooses a random offset for a detail sound within the limits in its tag. Zero distance gives the zero vector.
   A nonzero distance needs two more random draws for pitch and yaw in radians. */
// @retail 0x21ce60
void looping_sound_choose_offset(s_looping_detail_definition const *detail, vector3f *offset)
{
	real distance = random_real_between(&g_random_seeds->local_seed, __FILE__, __LINE__, detail->distance_lower,
		detail->distance_upper);
	if (distance != 0.f)
	{
		real pitch = random_real_between(&g_random_seeds->local_seed, __FILE__, __LINE__, detail->pitch_lower, detail->pitch_upper);
		real yaw = random_real_between(&g_random_seeds->local_seed, __FILE__, __LINE__, detail->yaw_lower, detail->yaw_upper);
		direction_from_angles(offset, yaw, pitch);
		vector3f_scale(offset, distance, offset);
	}
	else
		*offset = *g_real_math_zero_vector3d;
}

// The request that starts a detail sound, laid out as s_sound_play_state in sound_playback.h.
// Details that follow a loop store their offset in the play state's source data.
// Camera details use the location alone.
struct s_looping_detail_request
{
	long flags;
	long sound_flags;
	long playback_flags;
	s_sound_source_location source;
	long looping_sound_index;
	long controller_owner_key;
	s_sound_source_callbacks const *callbacks;
	vector3f offset;
	byte unused_source_data[0x8c - 0x68];	/* the rest of source_data */
	short tracking_data_size;
	byte unused_play_options[0xa0 - 0x8e];	/* requested_buffer_index through permutation_index */
};

// Builds a detail sound request and returns true if it finds a place to play the sound.
// The detail follows a loop positioned in the world or plays at a random offset from a local player's
// camera. Without a world position or a local player, the function returns false.
// @retail 0x21cc60
bool looping_sound_prepare_detail(s_looping_detail_definition const *detail, long looping_sound_index,
	s_looping_detail_request *request)
{
	bool result = false;
	s_looping_sound_instance *sound = (s_looping_sound_instance *)LOOPING_SOUNDS->data + (looping_sound_index & k_record_pool_index_mask);
	s_sound_definition const *definition = (s_sound_definition const *)g_tag_instances[detail->sound_definition_index & k_tag_index_mask].bytes;
	s_sound_source_location *source = &request->source;
	*source = sound->source;
	source->distance_mode = _sound_distance_from_point;
	request->sound_flags = definition->type != _sound_channel_type_mono ? 0 : _sound_flag_positional;
	request->playback_flags = 1 << _sound_playback_waits_for_chunk_bit;
	// The detail keeps its random offset as the loop moves.
	if (sound->source.spatialization == _sound_spatialization_in_world)
	{
		source->spatialization = _sound_spatialization_in_world;
		vector3f offset;
		looping_sound_choose_offset(detail, &offset);
		looping_sound_detail_get_source(looping_sound_index, detail->sound_definition_index,
			(s_sound_marker const *)&offset, source);
		request->flags = k_sound_play_state_common_flags | _sound_play_state_has_flags_flag |
			_sound_play_state_has_object_flag | _sound_play_state_has_source_flag;
		request->looping_sound_index = looping_sound_index;
		request->callbacks = &g_looping_sound_detail_callback_table;
		request->offset = offset;
		request->tracking_data_size = sizeof(request->offset);
		result = true;
	}
	else if (sound->source.spatialization != _sound_spatialization_in_world)
	{
		// The second test always holds here. A random local player supplies the camera position.
		long user_count = g_local_player_assignments->user_count;
		if (user_count > 0)
		{
			long skip = random_index(&g_random_seeds->local_seed, (short)user_count);
			long user_index = first_user_with_a_player();
			while (skip > 0)
			{
				user_index = local_player_next_inline(user_index);
				--skip;
			}
			s_local_camera *camera = local_camera_get(user_index);
			source->spatialization = _sound_spatialization_in_world;
			vector3f offset;
			looping_sound_choose_offset(detail, &offset);
			vector3f_add(&offset, (vector3f const *)&camera->position, (vector3f *)&source->spatial.position);
			location_find_for_position(&source->spatial.location, &camera->position);
			source->spatial.compressed_forward = vector3d_compress(g_real_math_forward3d);
			source->spatial.velocity = *g_real_math_zero_vector3d;
			request->flags = k_sound_play_state_common_flags | _sound_play_state_has_flags_flag;
			result = true;
		}
	}
	source->requested_spatialization = source->spatialization;
	((s_looping_source_flags *)source)->ignores_obstruction = true;
	return result;
}

bool g_looping_sound_range_debug_enabled;

/* Reads the distance limits of a loop in the world when range debugging is enabled. Nothing sets
   g_looping_sound_range_debug_enabled. The track search only ever looks at the first track. A nonzero minimum distance
   there ends the function. Otherwise, and without a track or a loop sound, it goes on to look for a detail with a
   sound. Nothing uses what it finds.
   The repeated test and separate distance calls match the original's code. */
// @retail 0x21d060
void looping_sound_inspect_ranges(long definition_index, s_sound_source_location const *source)
{
	if (g_looping_sound_range_debug_enabled && source->spatialization == _sound_spatialization_in_world)
	{
		s_looping_sound_tag *definition = (s_looping_sound_tag *)g_tag_instances[definition_index & k_tag_index_mask].bytes;
		short i = 0;
		while (i < definition->track_count)
		{
			s_looping_track_definition *track = definition->tracks;
			if (track->loop_sound.tag_index != NONE)
			{
				real minimum = sound_get_minimum_distance((s_sound_location_overrides const *)source, track->loop_sound.tag_index);
				sound_get_maximum_distance((s_sound_location_overrides const *)source, track->loop_sound.tag_index);
				if (minimum != 0.f)
					return;
				break;
			}
			++i;
		}
		for (long i = 0; i < definition->detail_sound_count; ++i)
		{
			if (definition->detail_sounds[i].sound_definition_index != NONE)
				break;
		}
	}
}

/* This file's view of an entry in g_sound_voices, which is an s_sound_voice in sound_playback.cpp. */
struct s_looping_voice_view
{
	long sound_index;
	long driver_voice_index;
	byte channel_type;
	bool stream_paused;
	byte output_flags;
	byte previous_output_flags;
	short channel_index;
	short buffer_index;
	byte unused_voice_state[0x24 - 0x10];	/* playback time, crossfade, chunks and permutations */
};

/* Stops a playing sound for a reason in e_sound_stop_reason. */
__declspec(noinline) void __stdcall sound_playback_stop(long sound_index, long reason);

/* The original inlines these helpers when a track advances and calls them when a sound starts.
   The PC build omits these declarations because Clang rejects them after the definitions. */
#ifndef __clang__
inline dword looping_sound_get_permutations(s_sound_definition *played_definition, s_looping_sound_instance *sound,
	s_looping_sound_tag *definition, long track_index, short pitch_range_index, bool clear);
inline void looping_sound_set_permutations(s_looping_sound_instance *sound, s_looping_sound_tag *definition,
	s_sound_definition *played_definition, long track_index, short pitch_range_index, dword used_permutations,
	short permutation);
inline long looping_sound_get_previous_permutation(s_looping_sound_tag *definition,
	s_sound_definition *played_definition, long pitch_range_index);
#endif

// Advances the track to its next phase and returns true only if a voice limit stops this sound.
// If another voice gives way or no voice needs to stop, the caller can keep feeding this voice.
// @retail 0x21c190
bool looping_sound_track_advance_state(s_looping_sound_instance *sound, s_looping_track_state *track, long sound_index,
	dword *seed)
{
	s_looping_track_sound *playing = track_sound_get(g_sound_sources, sound_index);
	s_looping_sound_tag *definition = (s_looping_sound_tag *)g_tag_instances[sound->definition_index & k_tag_index_mask].bytes;
	long offset = g_looping_sound_reference_offset_table[track->next_phase];
	s_looping_track_definition *track_definition = &definition->tracks[playing->loop.track_index];
	long definition_index = LOOPING_TRACK_REFERENCE(track_definition, offset)->tag_index;
	s_sound_definition *played_definition = (s_sound_definition *)g_tag_instances[definition_index & k_tag_index_mask].bytes;
	word_flags_set(&playing->flags, _sound_playback_transition_pending_bit, true);
	bool result = false;

	// The previous permutation below is looked up with the old range's index, not the new one's.
	// The lookup gives NONE for a definition that requests a controller.
	short pitch_range_index = sound_definition_choose_pitch_range(played_definition, playing->pitch_range_index, playing->pitch);

	dword used_permutations = looping_sound_get_permutations(played_definition, sound, definition, playing->loop.track_index,
		pitch_range_index, true);
	short permutation = sound_choose_unused_permutation(played_definition, pitch_range_index, &used_permutations,
		(short)looping_sound_get_previous_permutation(definition, played_definition, playing->pitch_range_index), seed,
		NULL, false);
	looping_sound_set_permutations(sound, definition, played_definition, playing->loop.track_index, pitch_range_index,
		used_permutations, permutation);

	sound_playback_set_chunk(sound_index, definition_index, pitch_range_index, permutation, k_sound_first_chunk);
	if (playing->voice_index != NONE)
	{
		// Check the per-source limit before the limit for the whole definition.
		s_sound_voice_counts counts;
		sound_playback_count_matching_voices(sound_index, &counts);
		short count;
		short const *indices;
		long reason;
		if (counts.source.count >= counts.source.limit)
		{
			count = counts.source.count;
			reason = _sound_stop_source_voice_limit;
			indices = counts.source.voice_indices;
		}
		else if (counts.definition.count >= counts.definition.limit)
		{
			count = counts.definition.count;
			reason = _sound_stop_definition_voice_limit;
			indices = counts.definition.voice_indices;
		}
		else
			count = 0;

		// If no other voice can give way, stop this sound.
		if (count > 0)
		{
			short voice_index = sound_playback_choose_preempted_voice(sound_index, count, indices);
			long stopped_sound = voice_index == NONE ? sound_index :
				((s_looping_voice_view *)g_sound_voices)[voice_index].sound_index;
			if (stopped_sound != NONE)
			{
				sound_playback_stop(stopped_sound, reason);
				result = stopped_sound == sound_index;
			}
		}
	}
	track->playback_phase = track->next_phase;
	return result;
}

// Updates playing loops. Tracks with a primary sound follow the source's scale until an end request.
// Tries to play due details when the request and the selected version allow them.
// Only a source update drops stale loops, selects pitch ranges and adjusts the gains of overlapping ranges.
// @retail 0x21b0e0
void looping_sounds_update(bool sources_updated)
{
	long index = next_sound_datum(LOOPING_SOUNDS, NONE);
	while (index != NONE)
	{
		s_looping_sound_instance *sound = (s_looping_sound_instance *)LOOPING_SOUNDS->data + (index & k_record_pool_index_mask);

		// A source that missed this update may still have sounds allowed to finish.
		if (sources_updated && sound->last_source_update_count != SOURCE_UPDATE_COUNT &&
			(!(sound->flags & _looping_sound_finishes_alone_flag) || sound->playing_sound_count == 0))
		{
			looping_sound_remove_datum(index);
		}
		else
		{
			s_looping_sound_tag *definition = (s_looping_sound_tag *)g_tag_instances[sound->definition_index & k_tag_index_mask].bytes;
			for (long track_index = 0; track_index < definition->track_count; ++track_index)
			{
				s_looping_track_definition *track_definition = &definition->tracks[track_index];
				s_looping_track_state *track = sound->tracks + track_index;
				track->voice_notification_count = 0;
				if (sound->state == _looping_sound_request_end)
					continue;

				// The playback bounds limit how fast the pitch scale follows the source scale. At a rate of nearly zero it
				// follows at once.
				if (track->primary_sound_index != NONE)
				{
					s_looping_track_sound *playing = track_sound_get(g_sound_sources, track->primary_sound_index);
					s_sound_definition *played_definition =
						(s_sound_definition *)g_tag_instances[playing->definition_index & k_tag_index_mask].bytes;
					s_sound_playback_bounds *playback_bounds =
						&g_sound_globals_definition->playback_bounds[played_definition->playback_bounds_index];
					if (!(fabs(playback_bounds->pitch_scale_change_rate) < k_real_epsilon))
					{
						real step = ((s_looping_sound_system *)g_sound_system_globals)->elapsed_time *
							playback_bounds->pitch_scale_change_rate;
						sound_apply_limited_delta(&track->pitch_scale, sound->source.scale - track->pitch_scale, step);
					}
					else
						track->pitch_scale = sound->source.scale;
				}

				// A change in the track's scale can move the pitch into another range.
				if (sources_updated && track->primary_sound_index != NONE)
				{
					s_looping_track_sound *playing = track_sound_get(g_sound_sources, track->primary_sound_index);
					long definition_index = playing->definition_index;
					s_sound_definition *played_definition =
						(s_sound_definition *)g_tag_instances[definition_index & k_tag_index_mask].bytes;
					s_short_bounds *pitch_bounds = &g_sound_globals_definition->playback_parameters[
						played_definition->playback_index].pitch;
					real lower = (real)pitch_bounds->lower;
					real pitch = (((real)pitch_bounds->upper - lower) * track->pitch_scale + playing->pitch) + lower;
					c_looping_sound_control *controller = controller_get(sound->controller_index);
					if (controller->owner_handle == NONE)
						random_next(&controller->generator_state);
					dword seed = controller->generator_state;
					short previous_pitch_range = playing->pitch_range_index;
					short selected = sound_definition_choose_pitch_range(played_definition, previous_pitch_range, pitch);
					if (played_definition->flags & _sound_definition_overlaps_pitch_ranges_flag)
					{
						long sounds[k_maximum_overlapping_pitch_ranges];
						dword active_mask = 0;
						memset(sounds, NONE, sizeof(sounds));
						long gains[k_maximum_overlapping_pitch_ranges] =
						{
							k_sound_silence_bits, k_sound_silence_bits, k_sound_silence_bits,
							k_sound_silence_bits, k_sound_silence_bits, k_sound_silence_bits,
							k_sound_silence_bits, k_sound_silence_bits, k_sound_silence_bits
						};

						// Index the sounds already playing so matching ranges can keep their voices.
						s_track_sound_iterator iterator;
						long current;
						track_sound_iterator_new(&iterator, track->primary_sound_index);
						while ((current = track_sound_iterator_next(&iterator)) != NONE)
						{
							s_looping_track_sound *entry = track_sound_get(g_sound_sources, current);
							if (entry->definition_index == definition_index && entry->state == _sound_plays_loop)
								sounds[entry->pitch_range_index] = current;
						}

						// Several ranges may contain the pitch. Compute their gains independently.
						for (long i = 0, count = played_definition->pitch_range_count; i < count; ++i)
						{
							s_sound_pitch_range *pitch_range =
								&g_sound_globals_definition->pitch_ranges[played_definition->pitch_range_base + i];
							// The pitch limits are indexed from the lower limit to match the original's code.
							short const *range = &g_sound_globals_definition->pitch_bounds[
								pitch_range->bounds_index].outer.lower;
							gains[i] = looping_sound_pitch_attenuation(played_definition, pitch_range, pitch);
							real clamped = pitch < (real)range[0] ? (real)range[0] :
								pitch > (real)range[1] ? (real)range[1] : pitch;
							if (clamped == pitch)
								active_mask |= 1 << i;
						}

						// Retire ranges that no longer fit and start any missing ones.
						for (long i = 0, count = played_definition->pitch_range_count; i < count; ++i)
						{
							if (!(active_mask & (1 << i)) && sounds[i] != NONE)
							{
								sound_playback_stop(sounds[i], _sound_stop_pitch_range_left);
								sounds[i] = NONE;
							}
							if ((active_mask & (1 << i)) && sounds[i] == NONE)
							{
								long created = looping_sound_track_start_sound(index, definition_index, i,
									(short)track_index, _sound_plays_loop, &seed);
								if (created != NONE)
								{
									if (selected == i)
										track->primary_sound_index = created;
									track_sound_get(g_sound_sources, created)->gain = k_sound_silence_bits;
									sounds[i] = created;
								}
							}
							long sound_index = sounds[i];
							if (sound_index != NONE)
							{
								s_looping_track_sound *entry = track_sound_get(g_sound_sources, sound_index);
								long gain_bits = gains[i];
								real gain = *(real *)&track_definition->base_gain + *(real *)&gain_bits;
								track_sound_get(g_sound_sources, sounds[i])->gain = *(dword *)&gain;
								entry->loop.unused_overlap_byte = NONE;
							}
						}
					}
					else if (selected != previous_pitch_range)
					{
						// Crossfade to a single replacement, reusing a sound in the ring if possible.
						long replacement = looping_sound_find_sound(playing->looping_sound_index,
							playing->definition_index, selected, (short)track_index);
						if (replacement == NONE)
							replacement = looping_sound_track_start_sound(playing->looping_sound_index,
								playing->definition_index, selected, (short)track_index, _sound_plays_loop, &seed);
						if (replacement != NONE)
						{
							track_sound_get(g_sound_sources, replacement)->pitch = playing->pitch;
							sound_playbacks_crossfade(_sound_fade_square_root, replacement, track->primary_sound_index,
								k_pitch_range_crossfade_seconds);
							track->primary_sound_index = replacement;
						}
					}
				}
			}

			// Play due details only if the requested version allows them.
			if (sound->state != _looping_sound_request_end && !(sound->flags & _looping_sound_no_details_flag))
			{
				for (long i = 0; i < definition->detail_sound_count; ++i)
				{
					s_looping_detail_definition *detail = &definition->detail_sounds[i];
					if (detail->sound_definition_index != NONE &&
						sound->detail_sound_times[i] < ((s_looping_sound_system *)g_sound_system_globals)->time &&
						(!(detail->flags & _looping_detail_not_with_alternate_flag) ||
							!(sound->flags & _looping_sound_alternate_flag)) &&
						(!(detail->flags & _looping_detail_only_with_alternate_flag) ||
							(sound->flags & _looping_sound_alternate_flag)))
					{
						s_looping_detail_request request;
						request.source.flags = 0;
						if (looping_sound_prepare_detail(detail, index, &request))
						{
							long reason;
							// A random skip also starts a new delay.
							if (sound_playback_start(detail->sound_definition_index, (s_sound_play_state *)&request, &reason) != NONE ||
								reason == _sound_start_failure_skipped)
							{
								real delay = random_real_between(&g_random_seeds->local_seed, __FILE__, __LINE__,
									detail->period_lower, detail->period_upper);
								sound->detail_sound_times[i] = (long)((double)(delay *
									k_sound_milliseconds_per_second_real) +
									((s_looping_sound_system *)g_sound_system_globals)->time);
							}
						}
					}
				}
			}
		}
		long start = index == NONE ? 0 : (index & k_record_pool_index_mask) + 1;
		index = data_datum_index(LOOPING_SOUNDS, data_next_absolute_index_inlined(LOOPING_SOUNDS, start));
	}
}

// The second part of a channel's settings: the routing, the speaker gains, the effects and the impulse, a curve that
// the driver plays when the sound starts.
struct s_sound_channel_effects
{
	dword routing_flags;	/* e_channel_property_flag */
	short speaker_mode;	/* e_sound_speaker_mode */
	byte unknown06[2];
	long speaker_gains[k_sound_corner_speaker_count];
	s_looping_effect_playback playback_effects;
	s_looping_impulse_parameters impulse_parameters;
};

// The whole of a channel's settings. The unnamed part and the effects are separate, as looping_sound_feed_voice clears
// one after the other. sound_driver_channel_properties.cpp reads the start of this record under the name
// s_driver_channel_properties, which the macro gives it here as well. For one-shots sound_playback.cpp has the same
// record as s_sound_channel_settings and clears the two ranges by offset.
#define s_sound_channel_properties_view s_driver_channel_properties
struct s_sound_channel_properties_view
{
	struct
	{
		dword unknown00;	/* cleared, and read by nothing */
		long sample_rate_index;	/* e_sound_sample_rate */
		real pitch;
		long gain;	/* bits of a real in decibels */
		short sound_class;
		short mixbin;
		long level_offset;
		long nonspatial_gain;
		long left_gain;
		long right_gain;
		short output_voice_index;
		byte unknown26[2];
		long voice_gain;
		long controller_index;
	};
	s_sound_channel_effects effects;
};
#undef s_sound_channel_properties_view

CHECK_SIZE(s_looping_voice_view, 0x24);
CHECK_OFFSET(s_looping_voice_view, buffer_index, 0xe);
CHECK_SIZE(s_driver_channel_properties, 0x478);
CHECK_OFFSET(s_driver_channel_properties, sound_class, 0x10);
CHECK_OFFSET(s_driver_channel_properties, output_voice_index, 0x24);
CHECK_OFFSET(s_driver_channel_properties, voice_gain, 0x28);
CHECK_OFFSET(s_driver_channel_properties, effects, 0x30);
CHECK_OFFSET(s_sound_channel_effects, speaker_gains, 8);
CHECK_OFFSET(s_sound_channel_effects, playback_effects, 0x18);

// These routing bits and send_mode have the same names in s_sound_class_settings.
// Keep the routing bits separate. Using the full sound class changes the generated code.
struct s_sound_class_routing_view
{
	byte fields_before_routing_flags[0xa];
	word plays_through_pause : 1;
	word uses_direct_speaker_bins : 1;
	word ignores_obstruction : 1;
	word uses_equal_front_levels : 1;
	word unknown0a_4 : 1;
	word uses_separate_history : 1;
	word skips_collision_traces : 1;
	word adds_nonspatial_output : 1;
	word unknown0a_8 : 1;
	word uses_unity_send_gain : 1;
	word fades_linearly : 1;
	word stops_on_source_death : 1;
	word unknown0a_12 : 4;
	byte fields_before_send_mode[0x4c - 0xc];
	char send_mode;	/* e_sound_class_send_mode */
};

// Sets or clears the bits of mask in flags.
static inline void mask_bits_assign(dword *flags, dword mask, bool enabled)
{
	if (enabled)
		*flags |= mask;
	else
		*flags &= ~mask;
}

// Fills in the channel settings and effects common to one-shots and looping tracks.
// The caller clears both first and sets the pitch, gain, speaker mode and controller.
// The class sets speaker routing. The effects depend on the sound's age in whole seconds, its scale, its position gain
// and its position relative to the listener.
// @retail 0x12a1b0
void sound_voice_build_channel_properties(short voice_index, s_looping_track_sound *sound,
	s_sound_channel_spatialization const *spatialization, s_driver_channel_properties *properties)
{
	long definition_index = sound->definition_index;
	s_looping_voice_view *voice = &((s_looping_voice_view *)g_sound_voices)[voice_index];
	s_sound_definition *definition = sound_definition_get(definition_index);
	s_sound_class_routing_view *sound_class =
		(s_sound_class_routing_view *)sound_class_definition_get(definition->sound_class_index);
	// The byte pointers preserve the stack layout to match the original's code.
	byte *property_bytes = (byte *)properties;
	byte const *output_flags_byte = (byte const *)spatialization;	/* the first byte of output_flags */
	properties->sample_rate_index = (char)definition->sample_rate_index;
	*(short *)(property_bytes + offsetof(s_driver_channel_properties, sound_class)) = definition->sound_class_index;
	properties->mixbin = sound->mixbin;
	properties->output_voice_index = voice->buffer_index;
	properties->level_offset = sound_class_definition_get(definition->sound_class_index)->base_reverb_gain_bits;
	properties->nonspatial_gain = spatialization->nonspatial_gain;
	properties->voice_gain = spatialization->voice_gain;
	properties->left_gain = spatialization->left_gain;
	properties->right_gain = spatialization->right_gain;

	// The class controls routing. A mix bin collects the sound for a speaker or an effect. Direct bins feed the
	// speakers without the effects. The class or the sound can ask for them, but the driver heeds only the class.
	bool asks_direct_bins = (bool)(((byte)sound->sound_flags >> (long)_sound_direct_bins_bit) & 1);
	if (TEST_FIELD_BIT(sound_class->uses_equal_front_levels))
		properties->effects.routing_flags |= _channel_equal_front_levels_flag;
	else
		properties->effects.routing_flags &= ~_channel_equal_front_levels_flag;
	if (TEST_FIELD_BIT(sound_class->uses_direct_speaker_bins))
		properties->effects.routing_flags |= _channel_direct_speaker_bins_flag;
	else
		properties->effects.routing_flags &= ~_channel_direct_speaker_bins_flag;
	if (sound_class->send_mode == _sound_class_send_split)
		properties->effects.routing_flags |= _channel_split_sends_flag;
	else
		properties->effects.routing_flags &= ~_channel_split_sends_flag;
	mask_bits_assign(&properties->effects.routing_flags, _channel_direct_bins_requested_flag,
		TEST_FIELD_BIT(sound_class->uses_direct_speaker_bins) || asks_direct_bins);
	if (TEST_FIELD_BIT(sound_class->uses_unity_send_gain))
		properties->effects.routing_flags |= _channel_unity_send_gain_flag;
	else
		properties->effects.routing_flags &= ~_channel_unity_send_gain_flag;

	// Shared loops supply separate gains for the four corner speakers.
	if (*output_flags_byte & _sound_output_speaker_gains_flag)
	{
		properties->effects.routing_flags |= _channel_speaker_gains_flag;
		memcpy(properties->effects.speaker_gains, spatialization->speaker_gains, sizeof(properties->effects.speaker_gains));
	}
	if (properties->mixbin != NONE)
		properties->effects.routing_flags |= _channel_source_mixed_flag;

	// Integer division advances effect time in whole seconds.
	s_effect_inputs inputs;
	inputs.values[_effect_input_none] = 0.0f;
	inputs.values[_effect_input_time] = (real)((((s_looping_sound_system *)g_sound_system_globals)->time - sound->start_time) /
		k_milliseconds_per_second);
	inputs.values[_effect_input_scale] = sound->location.scale;
	inputs.values[_effect_input_position_gain] = spatialization->position_gain;
	inputs.direction = spatialization->relative_position;
	sound_playback_build_effects(definition_index, sound->platform_playback, &inputs,
		(s_sound_playback_effects *)&properties->effects.playback_effects);
	sound_effect_get_impulse_parameters(definition_index, sound->platform_playback, &properties->effects.impulse_parameters);
	properties->effects.playback_effects.seed = sound->seed;
	// This scale blends the effect settings. For a sound that is forced audible it falls to zero as the position gain
	// nears one.
	real scale;
	// Only the high byte of the location flags is tested to match the original's code.
	if (*((byte *)sound + offsetof(s_looping_track_sound, location.flags) + 1) &
		(1 << (_sound_location_forces_audibility_bit - 8)))
		scale = (real)(sqrt(1.0f - spatialization->position_gain) * sound->location.scale);
	else
		scale = sound->location.scale;
	properties->effects.playback_effects.interpolation = scale;
}

// Returns the pitch range that the sound has selected.
static __forceinline s_sound_pitch_range *track_sound_pitch_range(s_looping_track_sound const *playing)
{
	s_sound_definition *played_definition =
		(s_sound_definition *)g_tag_instances[playing->definition_index & k_tag_index_mask].bytes;

	return &g_sound_globals_definition->pitch_ranges[played_definition->pitch_range_base + playing->pitch_range_index];
}

// Returns the permutation that the sound has selected. Its voice can still be playing an earlier one.
static __forceinline s_sound_permutation *track_sound_permutation(s_looping_track_sound const *playing)
{
	return &g_sound_globals_definition->permutations[track_sound_pitch_range(playing)->first_permutation +
		playing->permutation_index];
}

/* Feeds a track's voice one chunk at a time and updates its pitch, gain and effects.
   Only the primary sound can advance the phase here, and only if its pitch range overlap flag is clear.
   Advancing the phase can free this voice.
   Other sounds can finish their own permutations during a crossfade or pitch range overlap. */
// @retail 0x21c400
void looping_sound_feed_voice(short voice_index, real gain, s_sound_channel_spatialization const *spatialization)
{
	s_looping_voice_view *voice = &((s_looping_voice_view *)g_sound_voices)[voice_index];
	long sound_index = voice->sound_index;
	s_looping_track_sound *playing = track_sound_get(g_sound_sources, sound_index);
	s_sound_definition *played_definition =
		(s_sound_definition *)g_tag_instances[playing->definition_index & k_tag_index_mask].bytes;
	s_sound_pitch_range *pitch_range = track_sound_pitch_range(playing);
	s_looping_sound_instance *sound = (s_looping_sound_instance *)LOOPING_SOUNDS->data + (playing->looping_sound_index & k_record_pool_index_mask);
	s_looping_track_state *track = sound->tracks + playing->loop.track_index;
	s_looping_sound_tag *definition = (s_looping_sound_tag *)g_tag_instances[sound->definition_index & k_tag_index_mask].bytes;
	s_looping_track_definition *track_definition = &definition->tracks[playing->loop.track_index];
	c_looping_sound_control *controller = controller_get(sound->controller_index);

	// Read the scale and track gain before clearing the settings to match the original's code.
	real scale = playing->location.scale;
	s_short_bounds *pitch_bounds = &g_sound_globals_definition->playback_parameters[
		played_definition->playback_index].pitch;
	real lower = (real)pitch_bounds->lower;
	real pitch = ((real)pitch_bounds->upper - lower) * track->pitch_scale + playing->pitch + lower;
	// The track and source store decibels as raw bits. The casts let their gains add as decibels.
	s_decibels track_gain = *(s_decibels *)&playing->gain;
	bool primary = track->primary_sound_index == sound_index;
	// Clear the channel settings and effects separately to match the original's code.
	s_driver_channel_properties properties = {{0}, {0}};
	s_decibels gain_sum = *(s_decibels *)&playing->location.gain + (track_gain + *(s_decibels *)&gain);
	properties.gain = sound_definition_get_gain(played_definition, *(long *)&gain_sum, scale);
	// Byte addressing keeps the original load order for the speaker mode.
	properties.effects.speaker_mode = *(short *)((byte *)track_definition + offsetof(s_looping_track_definition, speaker_mode));
	if (properties.effects.speaker_mode)
		properties.effects.routing_flags |= _channel_source_mixed_flag;
	properties.controller_index = definition->flags & _looping_sound_synchronized_flag ? sound->controller_index : NONE;
	// Reading the index through bytes keeps the order of the loads.
	s_sound_pitch_bounds *bounds = &g_sound_globals_definition->pitch_bounds[
		*(short const *)((byte const *)pitch_range + offsetof(s_sound_pitch_range, bounds_index))];
	properties.pitch = pitch - (real)bounds->natural_pitch;
	if (playing->sound_flags & _sound_flag_positional)
	{
		// The sounds of a controller share the Doppler shift for this listener.
		s_sound_class_settings const *sound_class = sound_class_by_index(played_definition->sound_class_index);
		real doppler;
		if (sound->controller_index != NONE)
		{
			c_looping_sound_control *source_controller = controller_get(sound->controller_index);
			doppler = source_controller->owner_handle != NONE ? source_controller->doppler_pitches[playing->listener_index] : 0.f;
		}
		else
			doppler = sound_listener_get_doppler_pitch(playing->listener_index, &playing->location.spatial);
		properties.pitch += sound_class->doppler_scale * spatialization->doppler_scale * doppler;
	}
	sound_voice_build_channel_properties(voice_index, playing, spatialization, &properties);

	// On the first chunk, prepare the channel and trigger any impulse.
	if (!TEST_FIELD_BIT(playing->channel_initialized))
	{
		s_sound_permutation *permutation = &g_sound_globals_definition->permutations[
			pitch_range->first_permutation + playing->permutation_index];
		*(real *)&properties.gain += (real)permutation->gain;
		sound_driver_channel_prepare(((s_looping_voice_view *)g_sound_voices)[voice_index].channel_index, &properties,
			&properties.effects.playback_effects);
		sound_driver_trigger_impulse(&properties.effects.impulse_parameters);
		sound_voice_queue_chunk(voice_index, permutation, playing->chunk_index);
		if (definition->flags & _looping_sound_synchronized_flag)
		{
			// The first queued chunk makes this voice ready. A pooled controller counts it off, and its streams start
			// together once none is waiting. The fallback has no count and no common start.
			char synch_count = NONE;
			if (controller->owner_handle != NONE)
			{
				synch_count = controller->synch_count;
				--controller->synch_count;
				controller->synch_playback = false;
			}
			playing->loop.synch_state = synch_count;
		}
		playing->channel_initialized = true;
	}
	else
	{
		if (playing->state == _sound_plays_loop || playing->state == _sound_plays_loop_end ||
			playing->state == _sound_plays_loop_start)
		{
			// Choose a chunk only if none is pending. Even a full stream can choose one if the track
			// is changing to a phase that has a sound. The chunk waits until a slot opens.
			short channel = ((s_looping_voice_view *)g_sound_voices)[playing->voice_index].channel_index;
			short channel_state = SOUND_DRIVER_GLOBALS->channels[channel].state;
			if (!TEST_FIELD_BIT(playing->transition_pending) &&
				(channel_state != _sound_stream_two_chunks || (byte)looping_sound_track_has_next_sound(track, track_definition)))
			{
				dword *seed = &g_random_seeds->local_seed;
				if (definition->flags & k_looping_sound_needs_controller_flags)
					seed = primary ? &track->permutation_generator_state : &playing->loop.permutation_generator_state;

				// Find the next chunk before deciding whether to change phase.
				short permutation_index = playing->permutation_index;
				long next_chunk;
				// The repeated permutation lookups match the original's code.
				if (track_sound_permutation(playing) && playing->chunk_index < track_sound_permutation(playing)->chunk_count - 1)
					next_chunk = playing->chunk_index + 1;
				else
					next_chunk = NONE;
				bool last_chunk = (short)next_chunk == NONE;
				if (!(playing->loop.flags & _looping_track_link_overlaps_pitch_ranges_flag) && primary &&
					(byte)looping_sound_track_has_next_sound(track, track_definition))
				{
					// A marked boundary can allow an early phase change.
					if (last_chunk || (looping_sound_track_can_transition_early(track) &&
						TEST_FIELD_BIT(g_sound_globals_definition->chunks[
							track_sound_permutation(playing)->first_chunk + playing->chunk_index].transition_boundary)))
					{
						if (looping_sound_track_advance_state(sound, track, voice->sound_index, seed))
							return;
						pitch_range = track_sound_pitch_range(playing);
						playing->transition_pending = true;
						goto prepare_chunk;
					}
				}
				else if (last_chunk)
				{
					// At the end of a permutation the next one follows, or this sound ends.
					if (!(definition->flags & _looping_sound_plays_once_flag))
					{
						dword used_permutations = primary ? looping_sound_get_permutations(played_definition, sound, definition,
							playing->loop.track_index, playing->pitch_range_index, false) : playing->loop.used_permutations;
						permutation_index = sound_choose_unused_permutation(played_definition,
							playing->pitch_range_index, &used_permutations, playing->permutation_index, seed, NULL, false);
						if (primary)
							looping_sound_set_permutations(sound, definition, played_definition, playing->loop.track_index,
								playing->pitch_range_index, used_permutations, permutation_index);
						else
							playing->loop.used_permutations = used_permutations;
						next_chunk = k_sound_first_chunk;
					}
					else
					{
						playing->state = _sound_plays_loop_last_chunks;
						if (primary)
							sound->flags |= _looping_sound_ended_flag;
						// NONE marks the current chunk as the last one.
						permutation_index = NONE;
					}
				}

				// Leave a pending chunk for the queue or tell the driver to drain the stream.
				if (permutation_index != NONE)
				{
					sound_playback_set_chunk(voice->sound_index, playing->definition_index, playing->pitch_range_index,
						(short)permutation_index, (short)next_chunk);
					playing->transition_pending = true;
				}
				else
				{
					word_flags_set(&playing->flags, _sound_playback_stop_requested_bit, true);
					sound_voice_mark_last_chunk(voice_index);
				}
			}
prepare_chunk:
			// The chosen chunk stays pending until the stream has room and its read finishes. A short read counts as
			// finished.
			if (TEST_FIELD_BIT(playing->transition_pending))
			{
				s_sound_permutation *permutation = &g_sound_globals_definition->permutations[
					pitch_range->first_permutation + playing->permutation_index];
				// Keep this second lookup through the voice for the original compiler.
				s_looping_track_sound *voice_sound = track_sound_get(g_sound_sources, voice->sound_index);
				if ((byte)sound_playback_request_chunk(voice_sound) && channel_state != _sound_stream_two_chunks)
				{
					sound_voice_queue_chunk(voice_index, permutation, playing->chunk_index);
					playing->transition_pending = false;
					if (primary && !(byte)looping_sound_track_has_next_sound(track, track_definition) &&
						(short)sound_permutation_next_chunk(permutation, playing->chunk_index) == NONE)
					{
						// The last chunk of the permutation is queued, though it may not play yet. An intro goes on
						// as the loop, and an ending has nothing more to queue.
						if (playing->state == _sound_plays_loop_start)
							playing->state = _sound_plays_loop;
						else if (playing->state == _sound_plays_loop_end)
							playing->state = _sound_plays_loop_last_chunks;
					}
				}
			}
		}
		else
		{
			word_flags_set(&playing->flags, _sound_playback_stop_requested_bit, true);
			sound_voice_mark_last_chunk(voice_index);
		}

		// Apply the selected permutation's gain even if its next chunk is still waiting for
		// data or a place in the queue. The voice can still be playing the previous permutation.
		s_sound_permutation *permutation = &g_sound_globals_definition->permutations[
			pitch_range->first_permutation + playing->permutation_index];
		*(real *)&properties.gain += (real)permutation->gain;
		sound_driver_channel_update(((s_looping_voice_view *)g_sound_voices)[voice_index].channel_index, &properties,
			&properties.effects.playback_effects, false);
	}
	if (primary)
	{
		// The sound saves the track's seed and permutation mask in case another sound takes over as primary.
		playing->loop.permutation_generator_state = track->permutation_generator_state;
		playing->loop.used_permutations = track->used_permutations;
	}
}

// Returns true for the start, loop and end of the alternate version. The transition back to the normal loop is not one.
static inline bool looping_track_phase_is_alternate(long phase)
{
	return ((1 << phase) & k_looping_track_alternate_mask) != 0;
}

// Handles a request to start, continue or end a loop and returns true when the source can stop updating it.
// The request is an e_looping_sound_request. A stop can take several updates while the tracks play their
// endings or fade out.
// @retail 0x21a250
bool looping_sound_start_or_continue(long definition_index, dword sound_flags, long identifier, long controller_owner_key,
	s_sound_source_location *source, long state, dword flags, real fade_duration)
{
	bool result = state == _looping_sound_request_end;
	if (definition_index != NONE)
	{
		bool alternate = (flags & _looping_sound_request_alternate_flag) != 0;
		if (looping_sound_system_available())
		{
			s_looping_sound_tag *definition = (s_looping_sound_tag *)g_tag_instances[definition_index & k_tag_index_mask].bytes;

			// Use one instance for all spatial sources of a shared loop.
			bool shared = source->spatialization && (definition->flags & _looping_sound_shared_flag);
			long loop_identifier = shared ? definition_index | _sound_owner_shared_tag_mark : identifier;
			long looping_sound_index = looping_sound_index_by_definition_and_identifier(definition_index, loop_identifier);
			bool created = false;
			result = true;
			if (looping_sound_index != NONE)
			{
				// Detached sources can repeat a start request without replaying the intro.
				if ((flags & _looping_sound_request_detached_flag) && state == _looping_sound_request_begin)
					state = _looping_sound_request_go_on;
			}
			else if ((1 << state) & ((1 << _looping_sound_request_begin) | (1 << _looping_sound_request_go_on)))
			{
				looping_sound_index = looping_sound_create_instance(definition_index, (short)sound_flags,
					loop_identifier, controller_owner_key);
				created = true;
				/* The repeated check of the new index matches the original's code. */
				if (looping_sound_index == NONE)
					result = false;
			}
			else
				goto done;
			if (looping_sound_index != NONE)
			{
				s_looping_sound_instance *sound = (s_looping_sound_instance *)LOOPING_SOUNDS->data +
					(looping_sound_index & k_record_pool_index_mask);
				// A source without a position leaves the loop's previous source, or the zeros of a new loop.
				sound->sound_flags = (short)sound_flags;
				if (!TEST_FIELD_BIT(source->has_no_position))
					sound->source = *source;
				looping_sound_inspect_ranges(definition_index, &sound->source);
				if (shared)
				{
					// Speaker gains accumulate over one source update.
					if (sound->last_source_update_count != SOURCE_UPDATE_COUNT)
					{
						for (short i = 0; i < k_sound_corner_speaker_count; i++)
							sound->speaker_gains[i] = 0.0f;
					}
					real maximum = TEST_FIELD_BIT(sound->source.override_maximum_distance) ?
						sound->source.spatial_overrides.maximum_distance :
						definition->maximum_distance;
					real distance;
					long listener_index = sound_source_find_listener(&sound->source, maximum, &distance);
					if (listener_index != NONE)
					{
						// Measure the source in the chosen listener's frame.
						real minimum = TEST_FIELD_BIT(sound->source.override_minimum_distance) ?
							sound->source.spatial_overrides.minimum_distance :
							definition->minimum_distance;
						if (!(minimum > k_minimum_sound_distance))
							minimum = k_minimum_sound_distance;
						real gain = sound_distance_get_gain(minimum, maximum, distance);
						point3f position;
						real gains[k_sound_corner_speaker_count];
						sound_source_get_position((s_sound_location_source const *)&sound->source, listener_index, &position);
						if (sound->source.spatialization == _sound_spatialization_in_world)
							matrix4x3_unapply_point(LISTENER_MATRIX(listener_index), &position, &position);
						if (distance > minimum)
							vector3f_normalize_get_length((vector3f *)&position);
						sound_get_four_speaker_gains(&position, gains, true);
						real scale = 1.0f;
						real sum = 0.0f;
						// The reversed loop tests match the original's code.
						for (long i = 0; k_sound_corner_speaker_count > i; i++)
						{
							real speaker_gain = gains[i] * gain;
							sum += speaker_gain * speaker_gain;
						}
						// A loud source scales down by the full sum of squared gains.
						if (sum > 1.0f)
							scale = 1.0f / sum;
						for (long i = 0; k_sound_corner_speaker_count > i; i++)
							sound->speaker_gains[i] += gains[i] * scale * gain;
					}

					// A shared loop has no single source velocity for the Doppler shift.
					sound->sound_flags &= ~_sound_flag_positional;
				}

				// A stopping loop stays alive until its last sound has finished.
				sound->last_source_update_count = SOURCE_UPDATE_COUNT;
				if ((state == _looping_sound_request_end || (sound->flags & _looping_sound_ended_flag)) &&
					sound->playing_sound_count == 0)
					looping_sound_remove_datum(looping_sound_index);
				else
				{
					result = false;

					// Choose the version per track. Only definitions that ask for a controller use per-track seeds.
					for (long track_index = 0; track_index < definition->track_count; track_index++)
					{
						s_looping_track_definition *track_definition = &definition->tracks[track_index];
						s_looping_track_state *track = sound->tracks + track_index;
						/* Indirect writes here match the original's code. */
						char *playback_phase = &track->playback_phase;
						dword *seed = &g_random_seeds->local_seed;
						if (definition->flags & k_looping_sound_needs_controller_flags)
							seed = &track->permutation_generator_state;

						// The track has an alternate version if it has any alternate sound, or if it crossfades to the
						// alternate or overlaps its ending. Either flag is enough without an alternate sound.
						bool use_alternate = alternate;
						if (track_definition->alternate_start_sound.tag_index == NONE &&
							track_definition->alternate_loop_sound.tag_index == NONE &&
							track_definition->alternate_end_sound.tag_index == NONE &&
							track_definition->alternate_transition_sound.tag_index == NONE &&
							!(track_definition->flags & (_looping_track_crossfades_alternate_flag |
								_looping_track_overlaps_alternate_end_flag)))
							use_alternate = false;
						if (created)
						{
							track->pitch_scale = sound->source.scale;
							track->voice_notification_count = 0;
						}
						if (created || track->primary_sound_index == NONE)
						{
							track->primary_sound_index = NONE;
							track->next_phase = track->playback_phase = use_alternate ? _looping_track_alternate_start :
								_looping_track_start;
						}

						// The intro plays as the primary sound. If it overlaps, it plays as a one-shot instead, while a
						// previous ending fades out and the loop fades in.
						if (state == _looping_sound_request_begin && track_definition->start_sound.tag_index != NONE)
						{
							long start_tag_index = track_definition->start_sound.tag_index;
							long previous_ending = looping_sound_find_sound(looping_sound_index,
								track_definition->end_sound.tag_index, NONE, (short)track_index);
							if (!(track_definition->flags & _looping_track_overlaps_start_flag))
								track->primary_sound_index = looping_sound_track_start_sound(looping_sound_index,
									start_tag_index, NONE, (short)track_index, _sound_plays_loop_start, seed);
							else
							{
								looping_sound_track_start_sound(looping_sound_index, start_tag_index, NONE,
									(short)track_index, _sound_plays_once, seed);
								if (previous_ending != NONE)
									sound_playbacks_crossfade(_sound_fade_square_root, NONE, previous_ending,
										track_definition->fade_in_duration);
								looping_sound_fade_in(track->primary_sound_index, _sound_fade_square_root,
									track_definition->fade_in_duration);
							}
							*playback_phase = _looping_track_start;
							track->next_phase = track->playback_phase;
						}
						if (state != _looping_sound_request_end && !(sound->flags & _looping_sound_ended_flag))
						{
							long next_tag_index = NONE;
							long transition_tag_index = NONE;

							// Mark the phases that can play over the primary sound. Only the alternate start and the
							// alternate transition matter. The walk below never reaches the start or either end.
							dword overlap_mask = 0;
							mask_bits_assign(&overlap_mask, 1 << _looping_track_start,
								TEST_FIELD_BIT((track_definition->flags >> _looping_track_overlaps_start_bit) & 1));
							mask_bits_assign(&overlap_mask, 1 << _looping_track_end,
								TEST_FIELD_BIT((track_definition->flags >> _looping_track_overlaps_end_bit) & 1));
							mask_bits_assign(&overlap_mask, 1 << _looping_track_alternate_end,
								TEST_FIELD_BIT((track_definition->flags >> _looping_track_overlaps_end_bit) & 1));
							mask_bits_assign(&overlap_mask, 1 << _looping_track_alternate_start,
								TEST_FIELD_BIT((track_definition->flags >> _looping_track_crossfades_alternate_bit) & 1));
							mask_bits_assign(&overlap_mask, 1 << _looping_track_alternate_transition,
								TEST_FIELD_BIT((track_definition->flags >> _looping_track_crossfades_alternate_bit) & 1));
							if (!(byte)looping_sound_track_has_next_sound(track, track_definition) ||
								use_alternate != looping_track_phase_is_alternate(track->playback_phase))
							{
								long current = track->playback_phase;
								long next = use_alternate ? g_looping_sound_alternate_transition_table[current] :
									g_looping_sound_normal_transition_table[current];

								// Follow the transition table past empty phases and remember any overlay.
								while (next != current)
								{
									long offset = g_looping_sound_reference_offset_table[next];
									s_tag_reference const *reference = offset == NONE ? NULL :
										LOOPING_TRACK_REFERENCE(track_definition, offset);
									if (reference && reference->tag_index != NONE)
									{
										if (!(overlap_mask & (1 << next)))
										{
											next_tag_index = reference->tag_index;
											break;
										}
										transition_tag_index = reference->tag_index;
									}
									current = next;
									next = use_alternate ? g_looping_sound_alternate_transition_table[current] :
										g_looping_sound_normal_transition_table[current];
								}
								track->next_phase = (char)next;
								if (transition_tag_index != NONE)
									looping_sound_track_start_sound(looping_sound_index, transition_tag_index, NONE,
										(short)track_index, _sound_plays_once, seed);
							}

							// A playing track can crossfade here to a different sound, or to silence if the new version
							// has no loop sound. Otherwise looping_sound_feed_voice can advance to next_phase if it has
							// a sound and the primary sound's pitch range overlap flag is clear.
							// An idle track, or one under an overlapping intro, starts its loop.
							if (next_tag_index != NONE || use_alternate != looping_track_phase_is_alternate(track->playback_phase))
							{
								bool overlap = state == _looping_sound_request_begin &&
									(track_definition->flags & _looping_track_overlaps_start_flag);
								if (track->primary_sound_index != NONE && !overlap)
								{
									if (track_sound_get(g_sound_sources,
										track->primary_sound_index)->definition_index != next_tag_index &&
										use_alternate != looping_track_phase_is_alternate(track->playback_phase) &&
											(track_definition->flags & _looping_track_crossfades_alternate_flag))
									{
										long new_sound_index = next_tag_index != NONE ?
											looping_sound_track_find_or_start_sound(looping_sound_index, next_tag_index, NONE,
												(short)track_index, _sound_plays_loop, seed) : NONE;
										if (next_tag_index == NONE || new_sound_index != NONE)
										{
											sound_playbacks_crossfade(_sound_fade_square_root, new_sound_index,
												track->primary_sound_index, track_definition->crossfade_duration);
											track->primary_sound_index = new_sound_index;
											*playback_phase = use_alternate ? _looping_track_alternate_loop : _looping_track_loop;
											track->next_phase = track->playback_phase;
										}
									}
								}
								else if (next_tag_index != NONE)
								{
									s_sound_globals *tables = g_sound_globals_definition;
									// Choose a range before starting so a matching sound can be reused.
									s_sound_definition *played_definition =
										(s_sound_definition *)g_tag_instances[next_tag_index & k_tag_index_mask].bytes;
									s_sound_playback_bounds *playback_bounds = &tables->playback_bounds[
										played_definition->playback_bounds_index];
									s_short_bounds *bounds = &tables->playback_parameters[played_definition->playback_index].pitch;
									real lower = (real)bounds->lower;
									real pitch = ((real)bounds->upper - lower) * track->pitch_scale +
										(real)playback_bounds->pitch.lower + lower;
									short pitch_range_index = sound_definition_choose_pitch_range(played_definition, NONE, pitch);
									long new_sound_index = looping_sound_track_find_or_start_sound(looping_sound_index,
										next_tag_index, pitch_range_index, (short)track_index, _sound_plays_loop, seed);
									if (new_sound_index != NONE)
									{
										if (state == _looping_sound_request_begin)
										{
											if (track_definition->flags & _looping_track_overlaps_start_flag)
												sound_playbacks_crossfade(_sound_fade_square_root, new_sound_index, NONE,
													track_definition->fade_in_duration);
										}
										else
											sound_playbacks_crossfade(_sound_fade_square_root, new_sound_index, NONE,
												k_loop_resume_fade_seconds);
										track->primary_sound_index = new_sound_index;
										track->playback_phase = track->next_phase;
									}
								}
							}
						}
						else if (sound->state != _looping_sound_request_end)
						{
							// A loop asked to end, or one that played once, ends its tracks. A repeated end request
							// leaves
							// the choice of ending alone. A nonzero fade duration in seconds replaces the usual ending.
							if (fade_duration != 0.0f)
							{
								if (track->primary_sound_index != NONE)
									looping_sound_fade_out(fade_duration, track->primary_sound_index);
							}
							else
							{
								// An alternate track can have its own ending and fade duration.
								bool alternate_end = looping_track_phase_is_alternate(track->playback_phase) &&
									((track_definition->flags & _looping_track_overlaps_alternate_end_flag) ||
										track_definition->alternate_end_sound.tag_index != NONE);
								bool overlap_end = alternate_end ?
									TEST_FIELD_BIT((track_definition->flags >> _looping_track_overlaps_alternate_end_bit) & 1) :
									TEST_FIELD_BIT((track_definition->flags >> _looping_track_overlaps_end_bit) & 1);
								long end_tag_index = alternate_end ? track_definition->alternate_end_sound.tag_index :
									track_definition->end_sound.tag_index;
								if (track->primary_sound_index != NONE && (overlap_end || (end_tag_index == NONE &&
									!(definition->flags & _looping_sound_plays_once_flag))))
									looping_sound_fade_out(looping_track_phase_is_alternate(track->playback_phase) &&
										(track_definition->flags & _looping_track_overlaps_alternate_end_flag) ?
										track_definition->alternate_fade_out_duration : track_definition->fade_out_duration,
											track->primary_sound_index);
								if (end_tag_index != NONE)
								{
									// An overlapping ending is requested as a separate one-shot. Otherwise, if the
									// primary sound has a voice, request the ending as its next phase.
									if (overlap_end)
										looping_sound_track_start_sound(looping_sound_index, end_tag_index, NONE,
											(short)track_index, _sound_plays_once, seed);
									else if (track->primary_sound_index != NONE)
									{
										s_looping_track_sound *playing = track_sound_get(g_sound_sources, track->primary_sound_index);
										if (playing->voice_index != NONE)
										{
											track->next_phase = alternate_end ? _looping_track_alternate_end : _looping_track_end;
											playing->state = _sound_plays_loop_end;
										}
									}
								}
							}
						}
					}

					// A loop with no sounds playing goes if no listener can hear its source within the maximum distance.
					// The result stays false, so the source can start it again later.
					s_sound_source_location *loop_source = &sound->source;
					if (sound->playing_sound_count == 0 && sound_source_find_listener(loop_source,
						TEST_FIELD_BIT(loop_source->override_maximum_distance) ?
							loop_source->spatial_overrides.maximum_distance :
							((s_looping_sound_tag *)g_tag_instances[sound->definition_index & k_tag_index_mask].bytes)->maximum_distance,
						NULL) == NONE)
						looping_sound_remove_datum(looping_sound_index);
					else
					{
						// Save the request for the next source update and the detail scheduler.
						byte_flags_set(&sound->flags, _looping_sound_alternate_bit, alternate);
						byte_flags_set(&sound->flags, _looping_sound_finishes_alone_bit,
							TEST_FIELD_BIT((flags >> _looping_sound_finishes_alone_bit) & 1));
						byte_flags_set(&sound->flags, _looping_sound_no_details_bit,
							TEST_FIELD_BIT((flags >> _looping_sound_no_details_bit) & 1));
						sound->state = (byte)state;
					}
				}
			}
			else
				result = false;
		}
	}
	else
		result = true;
done:
	return result;
}
