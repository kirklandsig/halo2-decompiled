// @flags /O2 /Ob1 /arch:SSE /Gr
/* A looping sound plays tracks and occasional detail sounds. Loops with the same owner can
   share a controller to coordinate their start times, sound choices and Doppler shifts. */

#include "pool_storage.h"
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
#include "game_time_and_random.h"
#include "player_lifecycle.h"
#include "sound_driver_channels.h"
#include "structure_location.h"
#include "sound_gain_curves.h"
#include "vector3d_compression.h"
#include "sound_permutation_selection.h"
#include "biped_airborne.h"
#include "sound_transmission_and_effects.h"
#include "sound_driver.h"
#include "sound_effect_impulses.h"
#include "tag_links.h"
#include "looping_sounds.h"
#include "sound_driver_channel_properties.h"
#include "matrix_products.h"
#include "render_light_setup.h"

class c_synchronized_sound_group
{
public:
	short salt;
	byte reference_count : 7;
	byte source_updated : 1;
	byte synch_count : 7;
	byte synch_playback : 1;
	long owner_handle;
	dword generator_state;
	real doppler_pitches[k_sound_listener_count];	/* cents */

	void initialize(long owner_handle, dword seed, bool source_updated);
	void add_unstarted_sounds(long count);
	void update_listener_doppler(s_sound_source_location const *source, bool source_updated);
	inline char controller_add_reference(void)
	{
		return ++reference_count;
	}
};
CHECK_SIZE(c_synchronized_sound_group, 0x1c);

enum
{
	k_maximum_looping_sounds = 128,
	k_maximum_looping_sound_controllers = 64,
	k_maximum_looping_tracks = 3,
	k_maximum_looping_details = 12,
	k_maximum_overlapping_pitch_ranges = 9,
	k_maximum_matching_voices = 16,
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

// The primary sound drives phase changes. Other sounds can still be fading out.
struct s_looping_track_state
{
	long sound_index;
	dword permutations;
	dword permutation_generator_state;
	char playback_phase;	/* e_looping_track_phase */
	char next_phase;
	byte voice_start_count;	/* includes sounds that kept their voice */
	byte unknown0f;
	real gain;	/* follows the source scale and sets the pitch */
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
	_looping_sound_ended_flag = 0x8	/* a track has played its only permutation */
};

struct s_looping_sound_instance
{
	short salt;
	short sound_flags;	/* e_sound_flag */
	long definition_index;
	long identifier;
	s_sound_source_location source;
	byte flags;	/* e_looping_sound_instance_flag */
	byte playing_sound_count;
	byte state;	/* the last request, e_looping_sound_request */
	byte update_phase;	/* source update count at the last request */
	long controller_index;
	long detail_sound_times[k_maximum_looping_details];	/* when each may play next, in milliseconds on the sound clock */
	byte track_storage[k_maximum_looping_tracks * sizeof(s_looping_track_state)];
	real speaker_gains[k_sound_corner_speaker_count];
};
CHECK_OFFSET(s_looping_sound_instance, track_storage, 0x88);
CHECK_OFFSET(s_looping_sound_instance, speaker_gains, 0xc4);
CHECK_SIZE(s_looping_sound_instance, 0xd4);

#define CONTROLLERS ((s_record_pool *)g_looping_sound_controllers)
#define LOOPING_SOUNDS ((s_record_pool *)g_looping_sounds)

// Each local player hears the world in the frame stored by sound_playback.cpp.
struct s_looping_listener
{
	long leaf_index;
	short cluster_index;
	bool active;
	byte is_in_cluster_zone;
	transform4x3f matrix;
	vector3f velocity;
};
CHECK_SIZE(s_looping_listener, sizeof(s_local_camera));
CHECK_OFFSET(s_looping_listener, matrix, 8);

struct s_looping_sound_system
{
	byte unknown00[0x78];
	bool initialized;
	bool hardware_available;
	bool enabled;
	byte unknown7b[3];
	byte sources_updated;
	union
	{
		byte source_update_count;
		struct
		{
			byte source_update_phase : 1;
			byte unknown7f : 7;
		};
	};
	dword last_update_ticks;
	long time;	/* milliseconds on the sound clock */
	s_looping_listener listeners[k_sound_listener_count];
	byte unknown1a8[0x1e0 - 0x1a8];
	real elapsed_time;
};
CHECK_OFFSET(s_looping_sound_system, source_update_count, 0x7f);
CHECK_OFFSET(s_looping_sound_system, listeners, 0x88);
CHECK_OFFSET(s_looping_sound_system, elapsed_time, 0x1e0);

#define LISTENER_MATRIX(listener_index) \
	(&((s_looping_sound_system *)g_sound_system_globals)->listeners[listener_index].matrix)

// Loops remember the full update count. Controllers need only its low bit.
#define SOURCE_UPDATE_COUNT (*((byte *)g_sound_system_globals + offsetof(s_looping_sound_system, source_update_count)))

static inline bool looping_sound_system_available(void)
{
	s_looping_sound_system *system = (s_looping_sound_system *)g_sound_system_globals;
	return system->initialized && system->hardware_available && system->enabled;
}

static inline c_synchronized_sound_group *controller_get(long index)
{
	c_synchronized_sound_group *result = (c_synchronized_sound_group *)g_sound_playback_fallback_controller;
	if (index != NONE)
		result = (c_synchronized_sound_group *)CONTROLLERS->data + (index & 0xffff);
	return result;
}

static inline long next_sound_datum(s_record_pool *pool, long index)
{
	long start = index == NONE ? 0 : (index & 0xffff) + 1;
	return data_datum_index(pool, record_pool_get_next_used_index(pool, start));
}

// Sounds without a controller index use the shared fallback.
// @retail 0x2198f0
c_synchronized_sound_group *looping_sound_controller_from_index(long index)
{
	return controller_get(index);
}

// Validate a pooled handle before using it. NONE still selects the fallback.
// @retail 0x219910
c_synchronized_sound_group *looping_sound_controller_try_and_get(long index)
{
	c_synchronized_sound_group *result = (c_synchronized_sound_group *)g_sound_playback_fallback_controller;
	if (index != NONE)
		result = (c_synchronized_sound_group *)datum_get_inlined(CONTROLLERS, index);
	return result;
}

// A synchronized group can belong to an object or a sound effect.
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

// @retail 0x219a30
long looping_sound_controller_find_and_reference(long owner_handle)
{
	long result = NONE;
	if (looping_sound_system_available() && owner_handle != NONE)
	{
		result = looping_sound_controller_index_of_owner(owner_handle);
		if (result != NONE)
			((c_synchronized_sound_group *)CONTROLLERS->data)[result & 0xffff].controller_add_reference();
	}
	return result;
}

// @retail 0x219c80
inline void looping_sound_controller_release(long index)
{
	if (index != NONE)
	{
		c_synchronized_sound_group *controller = (c_synchronized_sound_group *)CONTROLLERS->data + (index & 0xffff);
		if (--controller->reference_count == 0)
			record_pool_release(CONTROLLERS, index);
	}
}

// Advance the shared random sequence once per sound update for each controller in the pool.
// @retail 0x219cc0
void looping_sound_controllers_update(void)
{
	s_record_pool *pool = CONTROLLERS;
	long index = next_sound_datum(pool, NONE);
	while (index != NONE)
	{
		c_synchronized_sound_group *controller = controller_get(index);
		controller->generator_state = controller->generator_state * k_random_multiplier + k_random_increment;
		long start = index == NONE ? 0 : (index & 0xffff) + 1;
		index = data_datum_index(pool, data_next_absolute_index_inlined(pool, start));
	}
}

static inline void controller_initialize(c_synchronized_sound_group *controller, long owner_handle, dword seed,
	bool source_updated)
{
	controller->owner_handle = owner_handle;
	controller->generator_state = seed;
	controller->source_updated = !source_updated; /* The first update computes Doppler shifts. */
	controller->synch_count = 0;
	controller->synch_playback = true;
	memset(controller->doppler_pitches, 0, sizeof(controller->doppler_pitches));
}

// @retail 0x219e90
void c_synchronized_sound_group::initialize(long owner_handle, dword seed, bool source_updated)
{
	controller_initialize(this, owner_handle, seed, source_updated);
}

// The controller waits for every counted sound to queue its first chunk or stop.
// @retail 0x219f60
void c_synchronized_sound_group::add_unstarted_sounds(long count)
{
	if (owner_handle != NONE)
		synch_count += count;
}

// All sources share one pool of active loops.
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

// @retail 0x21b070
void looping_sound_remove_datum(long index)
{
	s_looping_sound_instance *sound = (s_looping_sound_instance *)LOOPING_SOUNDS->data + (index & 0xffff);
	looping_sound_controller_release(sound->controller_index);
	record_pool_release(LOOPING_SOUNDS, index);
}

/* Removing the old map's loops individually releases each controller when its last user goes away. */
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

// Loops with the same owner share one controller. Only the first user seeds its random sequence.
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
			c_synchronized_sound_group *controller = (c_synchronized_sound_group *)g_sound_playback_fallback_controller;
			if (result != NONE)
				controller = (c_synchronized_sound_group *)CONTROLLERS->data + (result & 0xffff);
			if (controller->controller_add_reference() == 1)
				controller->initialize(owner_handle, random_seed_generate(), system->source_update_phase);
		}
	}
	return result;
}

// Reserve a separate fallback in game state so loops can still play without a pooled controller.
// Include its alignment padding in the size added to the game state checksum.
// @retail 0x219b40
bool looping_sound_controllers_initialize(void)
{
	g_looping_sound_controllers = record_pool_new_in_static_memory(k_maximum_looping_sound_controllers,
		"sound playback controllers", sizeof(c_synchronized_sound_group));
	byte *top = (byte *)(g_game_state_block.size + g_game_state_block.base);
	byte *memory = (byte *)(((dword)top + k_sound_allocation_mask) & ~k_sound_allocation_mask);
	long aligned_size = (memory - top) + sizeof(c_synchronized_sound_group);
	g_game_state_block.size += aligned_size;
	crc32_add_bytes(&g_game_state_block.checksum, &aligned_size, sizeof(aligned_size));
	g_sound_playback_fallback_controller = memory;
	if (g_looping_sound_controllers && g_sound_playback_fallback_controller)
	{
		CONTROLLERS->valid = true;
		record_pool_release_all(CONTROLLERS);
		byte phase = SOURCE_UPDATE_COUNT;
		dword seed = random_seed_generate();
		c_synchronized_sound_group *controller = (c_synchronized_sound_group *)g_sound_playback_fallback_controller;
		controller->owner_handle = NONE;
		controller->generator_state = seed;
		controller->source_updated = ~phase;
		controller->synch_count = 0;
		controller->synch_playback = true;
		memset(controller->doppler_pitches, 0, sizeof(controller->doppler_pitches));
	}
	return g_looping_sound_controllers && g_sound_playback_fallback_controller;
}

// The first source update in each phase sets the Doppler shift for every active local listener.
// @retail 0x219ed0
void c_synchronized_sound_group::update_listener_doppler(s_sound_source_location const *source, bool source_updated)
{
	if (owner_handle != NONE && this->source_updated != source_updated)
	{
		if (source->spatialization == _sound_spatialization_in_world)
		{
			for (long index = players_first_active_local_player(); index != NONE; index = players_next_active_local_player(index))
				doppler_pitches[index] = sound_listener_get_doppler_pitch(index, &source->spatial);
		}
		else
		{
			memset(doppler_pitches, 0, sizeof(doppler_pitches));
		}
		this->source_updated = source_updated;
	}
}

// A moving source updates the Doppler shift for all loops with this owner.
// @retail 0x219c30
void looping_sound_controller_update_source(long owner_handle, s_sound_source_location const *source)
{
	s_looping_sound_system *system = (s_looping_sound_system *)g_sound_system_globals;
	if (system->initialized && system->hardware_available && system->enabled && owner_handle != NONE)
	{
		long index = looping_sound_controller_index_of_owner(owner_handle);
		if (index != NONE)
		{
			c_synchronized_sound_group *controller = looping_sound_controller_try_and_get(index);
			if (controller)
				controller->update_listener_doppler(source, system->source_update_phase);
		}
	}
}

// Resuming playback synchronizes groups that were playing before the pause. At the end
// of a frame, a new group can start as soon as all its sounds are ready.
// @retail 0x219d90
void looping_sound_controllers_synchronize(bool initial_playback)
{
	long index = next_sound_datum(CONTROLLERS, NONE);
	while (index != NONE)
	{
		c_synchronized_sound_group *controller = controller_get(index);
		if (initial_playback ? (controller->synch_playback && controller->owner_handle != NONE && controller->synch_count == 0) :
			(!controller->synch_playback && controller->owner_handle != NONE && controller->synch_count == 0))
		{
			sound_driver_synchronize_controller_streams(index);
			if (!initial_playback)
				controller->synch_playback = true;
		}
		long start = index == NONE ? 0 : (index & 0xffff) + 1;
		index = data_datum_index(CONTROLLERS, data_next_absolute_index_inlined(CONTROLLERS, start));
	}
}

// When the loaded structure changes, look up the new leaf and cluster for each spatial loop.
// @retail 0x21a100
void looping_sound_update_locations(void)
{
	s_record_pool *pool = LOOPING_SOUNDS;
	long index = next_sound_datum(pool, NONE);
	while (index != NONE)
	{
		s_looping_sound_instance *sound = (s_looping_sound_instance *)pool->data + (index & 0xffff);
		if (sound->source.spatialization == _sound_spatialization_in_world)
		{
			// This call stays out of line to match the original's code.
#pragma inline_depth(0)
			location_find_for_position(&sound->source.spatial.location, &sound->source.spatial.position);
#pragma inline_depth()
		}
		long start = index == NONE ? 0 : (index & 0xffff) + 1;
		index = data_datum_index(pool, data_next_absolute_index_inlined(pool, start));
	}
}

enum e_looping_detail_flag
{
	_looping_detail_not_with_alternate_flag = 0x1,
	_looping_detail_only_with_alternate_flag = 0x2,
	_looping_detail_starts_at_once_flag = 0x4	/* without the first random delay */
};

struct s_looping_detail_definition
{
	byte unknown00[8];
	long sound_definition_index;
	real period_lower;
	real period_upper;
	byte unknown14[4];
	dword flags;	/* e_looping_detail_flag */
	real yaw_lower;
	real yaw_upper;
	real pitch_lower;
	real pitch_upper;
	real distance_lower;
	real distance_upper;
};

// A track can play a transition on a separate voice while the loop continues.
enum e_looping_track_flag
{
	_looping_track_overlaps_start_bit = 0,
	_looping_track_overlaps_end_bit = 1,
	_looping_track_crossfades_alternate_bit = 2,
	_looping_track_overlaps_alternate_end_bit = 4,
	_looping_track_overlaps_start_flag = 1 << _looping_track_overlaps_start_bit,
	_looping_track_crossfades_alternate_flag = 1 << _looping_track_crossfades_alternate_bit,
	_looping_track_overlaps_alternate_end_flag = 1 << _looping_track_overlaps_alternate_end_bit
};

struct s_looping_track_definition
{
	long unknown00;
	dword flags;	/* e_looping_track_flag */
	dword base_gain;	/* decibels, stored as the bits of a real */
	real fade_in_duration;
	real fade_out_duration;
	long start_group;
	long start_sound_index;
	long loop_group;
	long loop_sound_index;
	long end_group;
	long end_sound_index;
	long alternate_loop_group;
	long alternate_loop_sound_index;
	long alternate_end_group;
	long alternate_end_sound_index;
	short speaker_mode;	/* c_sound_effects::add_source_mixbins */
	short unknown3e;
	long alternate_start_group;
	long alternate_start_sound_index;
	long alternate_transition_group;
	long alternate_transition_sound_index;
	real crossfade_duration;
	real alternate_fade_out_duration;
};
CHECK_OFFSET(s_looping_track_definition, speaker_mode, 0x3c);
CHECK_SIZE(s_looping_track_definition, 0x58);

struct s_looping_sound_tag
{
	dword flags;	/* e_looping_sound_definition_flag */
	real duration;	/* seconds for a detached loop */
	byte unknown08[4];
	real minimum_distance;
	real maximum_distance;
	byte unknown14[8];
	long track_count;
	s_looping_track_definition *tracks;
	long detail_sound_count;
	s_looping_detail_definition *detail_sounds;
};
CHECK_OFFSET(s_looping_sound_tag, tracks, 0x20);
CHECK_OFFSET(s_looping_sound_tag, detail_sounds, 0x28);

enum
{
	_looping_track_overlaps_pitch_ranges_flag = 0x1	/* several pitch ranges play at once */
};

// A track uses the space for a sound marker to link the sounds in a ring.
struct s_looping_track_links
{
	long controller_index;
	char track_index;
	byte flags;
	char synch_state;	/* NONE until the first chunk is queued */
	char unknown07;
	dword permutation_generator_state;
	dword permutations;
	long next_sound_index;
	long previous_sound_index;
};

struct s_looping_track_sound
{
	short identifier;
	char state;	/* e_sound_playback_state */
	byte synch_count;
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
	byte platform_playback[sizeof(long)];
	long definition_index;
	long looping_sound_index;
	s_sound_source_callbacks const *source;
	s_sound_source_location location;
	s_looping_track_links loop;
	byte unknown74[0x8c - 0x74];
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
	long controller_index;
	short voice_index;
	short fade_curve;
	long fade_gain;
	long fade_start_time;
	long fade_end_time;
};
CHECK_SIZE(s_looping_track_sound, sizeof(s_sound_playback));
CHECK_OFFSET(s_looping_track_sound, loop, offsetof(s_sound_playback, marker));

static inline s_looping_track_state *looping_track_get(long index, short track_index)
{
	s_looping_sound_instance *sound = (s_looping_sound_instance *)LOOPING_SOUNDS->data + (index & 0xffff);
	return (s_looping_track_state *)sound->track_storage + track_index;
}

static inline s_looping_track_sound *track_sound_get(s_record_pool *pool, long index)
{
	return (s_looping_track_sound *)pool->data + (index & 0xffff);
}

// Reserve a loop, schedule its first detail sounds and seed its tracks.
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
			s_looping_sound_instance *sound = (s_looping_sound_instance *)LOOPING_SOUNDS->data + (result & 0xffff);
			sound->sound_flags = sound_flags;
			sound->definition_index = definition_index;
			sound->identifier = identifier;
			sound->controller_index = looping_sound_controller_find_or_new(controller_owner_key);
			sound->playing_sound_count = 0;
			sound->flags = 0;
			s_looping_sound_tag *definition = (s_looping_sound_tag *)g_tag_instances[definition_index & 0xffff].bytes;

			// Set the first deadline for each occasional sound.
			for (long i = 0; i < definition->detail_sound_count; i++)
			{
				s_looping_detail_definition *detail = &definition->detail_sounds[i];
				real delay;
				if (detail->flags & _looping_detail_starts_at_once_flag)
					delay = 0;
				else
					delay = random_real_between(&g_random_seeds->seed, __FILE__, __LINE__, detail->period_lower,
						detail->period_upper);
				sound->detail_sound_times[i] = (long)(delay * k_sound_milliseconds_per_second_real +
					(real)((s_looping_sound_system *)g_sound_system_globals)->time);
			}

			// Owned tracks start from the same seed. The fallback steps its seed for each track.
			if (definition->flags & k_looping_sound_needs_controller_flags)
			{
				c_synchronized_sound_group *controller = controller_get(sound->controller_index);
				s_looping_track_state *track = (s_looping_track_state *)sound->track_storage;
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

static inline void track_sound_iterator_new(s_track_sound_iterator *iterator, long first)
{
	iterator->first = first;
	iterator->index = first;
	iterator->count = 0;
}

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

// A pitch range of NONE matches any playing sound on this track with the requested definition.
// @retail 0x21b870
long looping_sound_find_sound(long looping_sound_index, long definition_index, long pitch_range_index, short track_index)
{
	s_track_sound_iterator iterator;
	long index;
	track_sound_iterator_new(&iterator, looping_track_get(looping_sound_index, track_index)->sound_index);
	while ((index = track_sound_iterator_next(&iterator)) != NONE)
	{
		s_looping_track_sound *sound = track_sound_get(g_sound_sources, index);
		if (sound->definition_index == definition_index &&
			(pitch_range_index == NONE || sound->pitch_range_index == pitch_range_index))
			return index;
	}
	return NONE;
}

// A new sound starts in a ring of its own. Insert it after the primary if one exists.
// @retail 0x21bc80
void looping_sound_link_sound(long looping_sound_index, short track_index, long sound_index)
{
	s_looping_track_state *track = looping_track_get(looping_sound_index, track_index);
	s_looping_track_links *sound = &track_sound_get(g_sound_sources, sound_index)->loop;
	if (track->sound_index != NONE)
	{
		s_looping_track_links *first = &track_sound_get(g_sound_sources, track->sound_index)->loop;
		sound->next_sound_index = first->next_sound_index;
		sound->previous_sound_index = track->sound_index;
		first->next_sound_index = sound_index;
		track_sound_get(g_sound_sources, sound->next_sound_index)->loop.previous_sound_index = sound_index;
	}
}

// The same source can have separate loops for different definitions.
// @retail 0x21cf80
long looping_sound_index_of_owner(long definition_index, long identifier)
{
	s_record_pool *pool = LOOPING_SOUNDS;
	long index = next_sound_datum(pool, NONE);
	while (index != NONE)
	{
		s_looping_sound_instance *sound = (s_looping_sound_instance *)pool->data + (index & 0xffff);
		if (sound->definition_index == definition_index && sound->identifier == identifier)
			break;
		long start = index == NONE ? 0 : (index & 0xffff) + 1;
		index = data_datum_index(pool, data_next_absolute_index_inlined(pool, start));
	}
	return index;
}

// Once the controller allows playback, shared loops use speaker gains in place of a source position.
// @retail 0x21bf00
bool __stdcall looping_sound_track_get_source(long looping_sound_index, long definition_index,
	s_sound_marker const *marker, s_sound_source_location *source)
{
	bool result = false;
	s_looping_sound_instance *sound = (s_looping_sound_instance *)datum_get_inlined(LOOPING_SOUNDS, looping_sound_index);
	if (sound)
	{
		c_synchronized_sound_group *controller = controller_get(sound->controller_index);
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

// Index each table by the current phase. A phase that points to itself ends the search.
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
long const g_looping_sound_reference_offset_table[k_looping_track_phase_count] =
{
	offsetof(s_looping_track_definition, start_group),
	offsetof(s_looping_track_definition, loop_group),
	offsetof(s_looping_track_definition, end_group),
	offsetof(s_looping_track_definition, alternate_start_group),
	offsetof(s_looping_track_definition, alternate_loop_group),
	offsetof(s_looping_track_definition, alternate_transition_group),
	offsetof(s_looping_track_definition, alternate_end_group)
};

// A phase change needs a sound of its own in the track tag.
// @retail 0x21a050
inline long looping_sound_track_has_next_sound(s_looping_track_state const *track, s_looping_track_definition const *definition)
{
	if (track->playback_phase != track->next_phase)
	{
		long offset = g_looping_sound_reference_offset_table[track->next_phase];
		if (*(long const *)((byte const *)definition + offset + offsetof(s_tag_reference, tag_index)) != NONE)
			return true;
	}
	return false;
}

static inline bool looping_sound_track_transition_is_immediate(s_looping_track_state const *track)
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

// @retail 0x21a080
bool looping_sound_track_transition_requires_stop(s_looping_track_state const *track)
{
	return !looping_sound_track_transition_is_immediate(track);
}

// Detail sounds can share a voice when their offsets agree on all three axes.
// @retail 0x21c140
bool __stdcall looping_sound_positions_equal(point3f const *first_offset, point3f const *second_offset)
{
	return fabs(first_offset->x - second_offset->x) < k_real_epsilon &&
		fabs(first_offset->y - second_offset->y) < k_real_epsilon &&
		fabs(first_offset->z - second_offset->z) < k_real_epsilon;
}

// Keep a separate view of the flag word. Using the full location changes the generated code.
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

struct s_looping_spatialization
{
	dword flags;
	byte unknown04[0x24];
	long speaker_gains[k_sound_corner_speaker_count];	/* decibels, as the bits of a real */
};

inline long sound_definition_get_gain(void const *definition, long gain_bits, real scale);

// Count voice assignments, including retained voices. A sound fading out no longer counts.
// @retail 0x21ac30
void __stdcall looping_sound_track_notify(long looping_sound_index, long definition_index, long sound_index, long source_marker)
{
	s_looping_track_sound *playing = track_sound_get(g_sound_sources, sound_index);
	if (!TEST_FIELD_BIT(playing->fading) || playing->fade_start_time <= playing->fade_end_time)
	{
		s_looping_sound_instance *sound = (s_looping_sound_instance *)datum_get_inlined(LOOPING_SOUNDS, looping_sound_index);
		if (sound)
		{
			s_looping_track_links const *tracking = (s_looping_track_links const *)source_marker;
			byte *voice_starts = &((s_looping_track_state *)sound->track_storage)[tracking->track_index].voice_start_count;
			++*voice_starts;
		}
	}
}

// Shared loops use the four speaker gains accumulated from their sources, adjusted for the sound definition,
// scale and source gain.
// @retail 0x21acc0
bool __stdcall looping_sound_track_spatialize(long looping_sound_index, long definition_index,
	s_sound_source_view const *source, s_sound_spatialization_view *spatialization)
{
	bool result = false;
	s_looping_sound_instance *sound = (s_looping_sound_instance *)datum_get_inlined(LOOPING_SOUNDS, looping_sound_index);
	if (sound && sound->identifier == (sound->definition_index | _sound_owner_shared_tag_mark))
	{
		void const *definition = g_tag_instances[definition_index & 0xffff].bytes;
		s_looping_spatialization *output = (s_looping_spatialization *)spatialization;
		for (short i = 0; i < k_sound_corner_speaker_count; ++i)
		{
			long gain_bits = sound_gain_to_decibels(sound->speaker_gains[i]);
			long scaled_gain_bits = sound_definition_get_gain(definition, gain_bits, sound->source.scale);
			output->speaker_gains[i] = decibels_add(sound->source.gain, scaled_gain_bits);
		}
		output->flags |= _sound_output_speaker_gains_flag;
		result = true;
	}
	return result;
}

// Unlink the stopped sound even if its loop is gone. If it was the track's primary sound,
// the next sound in the ring takes over, or the track becomes empty.
// @retail 0x21adb0
void __stdcall looping_sound_track_stopped(long looping_sound_index, long sound_index, long reason)
{
	s_looping_sound_instance *sound = (s_looping_sound_instance *)datum_get_inlined(LOOPING_SOUNDS, looping_sound_index);
	s_looping_track_links *tracking = &track_sound_get(g_sound_sources, sound_index)->loop;
	long track_index = tracking->track_index;
	long next = NONE;
	if (tracking->next_sound_index != sound_index)
	{
		s_looping_track_links *previous = &track_sound_get(g_sound_sources, tracking->previous_sound_index)->loop;
		s_looping_track_links *following = &track_sound_get(g_sound_sources, tracking->next_sound_index)->loop;
		previous->next_sound_index = tracking->next_sound_index;
		following->previous_sound_index = tracking->previous_sound_index;
		next = tracking->next_sound_index;
	}
	if (sound)
	{
		--sound->playing_sound_count;
		s_looping_track_state *track = (s_looping_track_state *)sound->track_storage + track_index;
		if (track->sound_index == sound_index)
			track->sound_index = next;
	}
	if (tracking->controller_index != NONE)
	{
		c_synchronized_sound_group *controller = looping_sound_controller_try_and_get(tracking->controller_index);
		if (controller && tracking->synch_state == NONE && controller->owner_handle != NONE)
		{
			controller->synch_count--; /* The group can stop waiting for this sound. */
			controller->synch_playback = false;
		}
	}
}

// A spatial detail sound follows its loop at the offset stored in source_marker.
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
			if (TEST_FIELD_BIT(((s_looping_source_flags *)&sound->source)->overrides_minimum_distance))
				((s_looping_source_flags *)source)->overrides_minimum_distance = true;
			else
				((s_looping_source_flags *)source)->overrides_minimum_distance = false;
			s_looping_source_tail const *input = &sound->source.spatial_overrides;
			s_looping_source_tail *output = &source->spatial_overrides;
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

/* Track sounds ignore differences in tracking data. Detail sounds compare their offsets. */
static bool __stdcall looping_sound_tracking_data_equal(void const *, void const *)
{
	return true;
}

extern s_sound_source_callbacks const g_looping_sound_track_callback_table =
{
	looping_sound_track_get_source, looping_sound_track_notify, NULL,
	(bool (__stdcall *)(long, long, s_sound_source_view const *, s_sound_spatialization_view *))looping_sound_track_spatialize,
	looping_sound_track_stopped, NULL, looping_sound_tracking_data_equal, NULL
};

extern s_sound_source_callbacks const g_looping_sound_detail_callback_table =
{
	looping_sound_detail_get_source, NULL, NULL, NULL, NULL, NULL,
	(bool (__stdcall *)(void const *, void const *))looping_sound_positions_equal, NULL
};

struct s_sound_pitch_range_history
{
	byte unknown00[4];
	char previous_permutation;
	char pending_permutation;
	word history_bit_offset;
	void sound_set_previous_permutation(s_sound_history_tag_view *definition, byte permutation_index);
};

// The prefix of s_sound_definition passed to sound_definition_choose_pitch_range.
struct s_looping_playback_definition
{
	word flags;
	char sound_class_index;
	byte sample_rate_index;
	byte type;
	byte format;
	short playback_bounds_index;
	short pitch_range_base;
	char pitch_range_count;
	char playback_index;
};

struct s_short_bounds
{
	short lower;
	short upper;
};

struct s_looping_pitch_modifier
{
	byte unknown00[8];
	s_short_bounds pitch_bounds;
	byte unknown0c[8];
};

struct s_looping_playback_bounds
{
	byte unknown00[0xc];
	real gain_change_rate;
	byte unknown10[8];
	short pitch_lower;
	short pitch_upper;
	byte unknown1c[0x38 - 0x1c];
};
CHECK_SIZE(s_looping_playback_bounds, sizeof(s_sound_playback_bounds));

struct s_looping_sound_tables
{
	byte unknown00[4];
	s_looping_playback_bounds *playback_bounds;
	byte unknown08[4];
	s_looping_pitch_modifier *pitch_modifiers;
};

// With a controller, the track has its own mask of used permutations.
// @retail 0x21cb90
dword looping_sound_get_permutations(s_looping_playback_definition *playback, s_looping_sound_instance *sound,
	s_looping_sound_tag *definition, long track_index, short permutation_set, bool clear)
{
	dword result;
	if (((definition->flags & _looping_sound_object_controller_flag) ||
		(definition->flags & _looping_sound_synchronized_flag)) && sound->controller_index != NONE)
	{
		dword *permutations = &((s_looping_track_state *)sound->track_storage)[track_index].permutations;
		result = *permutations;
		if (clear)
			*permutations = 0;
	}
	else
		result = sound_permutation_get_used_mask((s_sound_history_tag_view *)playback,
			(s_packed_value *)&g_sound_globals_definition->sets[playback->pitch_range_base + permutation_set]);
	return result;
}

// Without a controller, update the pitch range shared by all sounds using this tag.
// @retail 0x21cbe0
void looping_sound_set_permutations(s_looping_sound_instance *sound, s_looping_sound_tag *definition,
	s_looping_playback_definition *playback, long track_index, short permutation_set, dword permutations, short permutation)
{
	if (((definition->flags & _looping_sound_object_controller_flag) ||
		(definition->flags & _looping_sound_synchronized_flag)) && sound->controller_index != NONE)
		((s_looping_track_state *)sound->track_storage)[track_index].permutations = permutations;
	else
	{
		s_permutation_set *set = &g_sound_globals_definition->sets[playback->pitch_range_base + permutation_set];
		sound_permutation_set_used_mask((s_packed_value *)set, (s_sound_history_tag_view *)playback, permutations);
		((s_sound_pitch_range_history *)set)->sound_set_previous_permutation((s_sound_history_tag_view *)playback,
			(byte)permutation);
	}
}

// A definition that asks for a controller has no previous choice, even when the loop has no pooled controller.
// @retail 0x21cc30
long looping_sound_get_previous_permutation(s_looping_sound_tag *definition, s_looping_playback_definition *playback,
	long permutation_set)
{
	if (!(definition->flags & k_looping_sound_needs_controller_flags))
		return (short)sound_get_previous_permutation((s_sound_pitch_range_history *)&g_sound_globals_definition->sets[
			playback->pitch_range_base + permutation_set], (s_sound_history_tag_view *)playback);
	return NONE;
}

// Find a listener, choose a permutation and request its first chunk before linking the sound to the track.
// @retail 0x21b940
long looping_sound_track_start_sound(long looping_sound_index, long definition_index, long pitch_range_index,
	short track_index, short state, dword *seed)
{
	s_looping_sound_instance *sound = (s_looping_sound_instance *)LOOPING_SOUNDS->data + (looping_sound_index & 0xffff);
	s_looping_sound_tag *definition = (s_looping_sound_tag *)g_tag_instances[sound->definition_index & 0xffff].bytes;
	s_looping_track_definition *track_definition = &definition->tracks[track_index];
	long result = NONE;
	s_sound_source_location *source = &sound->source;

	// Reserve a sound only if a listener is in range.
	if ((byte)sound_definition_can_play(definition_index))
	{
		s_looping_playback_definition *playback = (s_looping_playback_definition *)g_tag_instances[definition_index & 0xffff].bytes;
		real maximum_distance = sound_get_maximum_distance((s_sound_location_overrides const *)source, definition_index);
		long listener_index = sound_source_find_listener(source, maximum_distance, NULL);
		if (listener_index != NONE)
		{
			result = record_pool_allocate(g_sound_sources);
			if (result != NONE)
			{
				s_looping_sound_tables *tables = (s_looping_sound_tables *)g_sound_globals_definition;
				s_looping_playback_bounds *playback_bounds = &tables->playback_bounds[playback->playback_bounds_index];
				s_looping_track_state *track = (s_looping_track_state *)sound->track_storage + track_index;
				s_looping_track_sound *playing = track_sound_get(g_sound_sources, result);

				// Copy the source and reset any voice, buffer and fade state.
				playing->listener_index = (char)listener_index;
				playing->voice_index = NONE;
				playing->flags = 0;
				// Both bounds use the lower pitch. The draw still advances the seed.
				playing->pitch = random_real_between(seed, __FILE__, __LINE__, (real)playback_bounds->pitch_lower,
					(real)playback_bounds->pitch_lower);
				playing->gain = track_definition->base_gain;
				playing->seed = *seed;
				playing->looping_sound_index = looping_sound_index;
				playing->location = *source;
				playing->state = (char)state;
				playing->sound_flags = sound->sound_flags;
				playing->start_time = ((s_looping_sound_system *)g_sound_system_globals)->time;
				playing->source = &g_looping_sound_track_callback_table;
				playing->fade_end_time = 0;
				playing->fade_start_time = 0;
				playing->requested_buffer_index = NONE;
				memset(&playing->mixbin, k_sound_no_mixbin_byte, sizeof(playing->mixbin));
				playing->controller_index = NONE;

				// Start a ring of one and remember the track's permutation choices.
				s_looping_track_links *links = &playing->loop;
				links->track_index = (char)track_index;
				playing->loop.flags = 0;
				links->permutation_generator_state = track->permutation_generator_state;
				links->permutations = track->permutations;
				links->next_sound_index = result;
				links->previous_sound_index = result;
				if (playing->state == _sound_plays_loop && (playback->flags & _sound_definition_overlaps_pitch_ranges_flag))
					links->flags |= _looping_track_overlaps_pitch_ranges_flag;

				// A synchronized group waits for this sound to queue its first chunk.
				if (definition->flags & _looping_sound_synchronized_flag)
				{
					looping_sound_controller_from_index(sound->controller_index)->add_unstarted_sounds(1);
					links->controller_index = sound->controller_index;
					links->synch_state = NONE;
				}
				else
					links->controller_index = NONE;

				// Use the requested range or choose one from the current track gain.
				short chosen_range;
				if (pitch_range_index != NONE)
					chosen_range = (short)pitch_range_index;
				else
				{
					s_short_bounds *bounds = &tables->pitch_modifiers[playback->playback_index].pitch_bounds;
					real lower = (real)bounds->lower;
					real pitch = ((real)bounds->upper - lower) * track->gain + playing->pitch + lower;
					chosen_range = sound_definition_choose_pitch_range(playback, NONE, pitch);
				}

				// Remember the choice before requesting the data and joining the track.
				dword permutations = looping_sound_get_permutations(playback, sound, definition, track_index,
					chosen_range, state == _sound_plays_loop);
				short previous = (short)looping_sound_get_previous_permutation(definition, playback, chosen_range);
				short permutation = sound_choose_unused_permutation((s_set_ref *)playback, chosen_range, &permutations,
					previous, seed, NULL, false);
				looping_sound_set_permutations(sound, definition, playback, track_index, chosen_range, permutations, permutation);
				sound_playback_set_chunk(result, definition_index, chosen_range, permutation, k_sound_first_chunk);
				sound_playback_request_chunk(playing);
				looping_sound_link_sound(looping_sound_index, track_index, result);
				++sound->playing_sound_count;
			}
		}
	}
	return result;
}

// @retail 0x21b910
inline long looping_sound_track_find_or_start_sound(long looping_sound_index, long definition_index,
	long pitch_range_index, short track_index, short state, dword *seed)
{
	long result = looping_sound_find_sound(looping_sound_index, definition_index, pitch_range_index, track_index);
	if (result == NONE)
		result = looping_sound_track_start_sound(looping_sound_index, definition_index, pitch_range_index, track_index,
			state, seed);
	return result;
}

real g_looping_sound_pitch_fade_gain = 0.0f;

// Outside the playback interval, taper the gain toward silence at the outer limits.
// @retail 0x219f80
long looping_sound_pitch_attenuation(s_looping_playback_definition const *definition,
	s_permutation_set const *permutation_set, real pitch)
{
	long result = 0;
	if (definition->flags & _sound_definition_overlaps_pitch_ranges_flag)
	{
		s_sound_pitch_bounds *bounds = &SOUND_GLOBALS_DEFINITIONS->pitch_bounds[
			((s_sound_pitch_range const *)permutation_set)->bounds_index];
		real lower = (real)bounds->playback_lower;
		if (!(fabs(pitch - lower) < k_real_epsilon) && pitch < lower)
			result = sound_gain_from_silence(_sound_gain_curve_square_root, g_looping_sound_pitch_fade_gain,
				real_inverse_lerp_clamped((real)bounds->lower, lower, pitch, true));
		else
		{
			real upper = (real)bounds->playback_upper;
			if (!(fabs(pitch - upper) < k_real_epsilon) && pitch > upper)
				result = sound_gain_from_silence(_sound_gain_curve_square_root, g_looping_sound_pitch_fade_gain,
					real_inverse_lerp_clamped((real)bounds->upper, upper, pitch, false));
		}
	}
	return result;
}

/* Fade times are in seconds. Every sound on a track can fade out, but only those of the loop itself fade in. */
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
			s_looping_playback_definition *definition =
				(s_looping_playback_definition *)instances[playing->definition_index & 0xffff].bytes;
			long sound_class_index = definition->sound_class_index;
			s_sound_class_settings *sound_class = sound_class_definition_get((short)sound_class_index);
			/* _sound_fade_linear if the class asks for it, else _sound_fade_square_root */
			bool curve = !(sound_class->flags & _sound_class_fades_linearly_flag);
			sound_playbacks_crossfade(curve, NONE, index, duration);
		}
	}
}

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

/* A nonzero distance needs two more random draws for pitch and yaw in radians. */
// @retail 0x21ce60
void looping_sound_choose_offset(s_looping_detail_definition const *detail, vector3f *offset)
{
	real distance = random_real_between(&g_random_seeds->seed, __FILE__, __LINE__, detail->distance_lower,
		detail->distance_upper);
	if (distance != 0.f)
	{
		real pitch = random_real_between(&g_random_seeds->seed, __FILE__, __LINE__, detail->pitch_lower, detail->pitch_upper);
		real yaw = random_real_between(&g_random_seeds->seed, __FILE__, __LINE__, detail->yaw_lower, detail->yaw_upper);
		direction_from_angles(offset, yaw, pitch);
		vector3f_scale(offset, distance, offset);
	}
	else
		*offset = *g_real_math_zero_vector3d;
}

// A detail uses the source data in s_sound_play_state to hold its offset.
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
	byte unknown68[0x8c - 0x68];
	short tracking_data_size;
	byte unknown8e[0xa0 - 0x8e];
};

// A detail follows its spatial source or plays at a random offset from a local player's camera.
// @retail 0x21cc60
bool looping_sound_prepare_detail(s_looping_detail_definition const *detail, long looping_sound_index,
	s_looping_detail_request *request)
{
	bool result = false;
	s_looping_sound_instance *sound = (s_looping_sound_instance *)LOOPING_SOUNDS->data + (looping_sound_index & 0xffff);
	s_sound_definition const *definition = (s_sound_definition const *)g_tag_instances[detail->sound_definition_index & 0xffff].bytes;
	s_sound_source_location *source = &request->source;
	*source = sound->source;
	source->distance_mode = _sound_distance_from_point;
	request->sound_flags = definition->type != _sound_channel_type_mono ? 0 : _sound_flag_positional;
	request->playback_flags = 1 << _sound_playback_waits_for_chunk_bit;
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
		long player_count = g_local_player_assignments->user_count;
		if (player_count > 0)
		{
			long skip = random_index(&g_random_seeds->seed, (short)player_count);
			long player = players_first_active_local_player();
			while (skip > 0)
			{
				player = local_player_next_inline(player);
				--skip;
			}
			s_local_camera *camera = local_camera_get(player);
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

/* The range check always examines the first track and discards the maximum distance.
   The repeated test and separate distance calls match the original's code. */
// @retail 0x21d060
void looping_sound_inspect_ranges(long definition_index, s_sound_source_location const *source)
{
	if (g_looping_sound_range_debug_enabled && source->spatialization == _sound_spatialization_in_world)
	{
		s_looping_sound_tag *definition = (s_looping_sound_tag *)g_tag_instances[definition_index & 0xffff].bytes;
		short i = 0;
		while (i < definition->track_count)
		{
			s_looping_track_definition *track = definition->tracks;
			if (track->loop_sound_index != NONE)
			{
				real minimum = sound_get_minimum_distance((s_sound_location_overrides const *)source, track->loop_sound_index);
				sound_get_maximum_distance((s_sound_location_overrides const *)source, track->loop_sound_index);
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

struct s_looping_voice_group
{
	short count;
	short voice_indices[k_maximum_matching_voices];
	short limit;
	bool started_this_tick;
	byte unknown25;
};

struct s_looping_voice_counts
{
	s_looping_voice_group definition;
	s_looping_voice_group source;
};

struct s_looping_voice_view
{
	long sound_index;
	long driver_voice_index;
	byte definition_type;
	bool stream_reset;
	byte output_flags;
	byte previous_output_flags;
	short channel_index;
	short buffer_index;
	byte unknown10[0x24 - 0x10];
};

__declspec(noinline) void __stdcall sound_playback_stop(long sound_index, long reason);

/* The original inlines these helpers when a track advances and calls them when a sound starts.
   The PC build omits these declarations because Clang rejects them after the definitions. */
#ifndef __clang__
inline dword looping_sound_get_permutations(s_looping_playback_definition *playback, s_looping_sound_instance *sound,
	s_looping_sound_tag *definition, long track_index, short permutation_set, bool clear);
inline void looping_sound_set_permutations(s_looping_sound_instance *sound, s_looping_sound_tag *definition,
	s_looping_playback_definition *playback, long track_index, short permutation_set, dword permutations, short permutation);
inline long looping_sound_get_previous_permutation(s_looping_sound_tag *definition,
	s_looping_playback_definition *playback, long permutation_set);
#endif

// Switch the playing sound to the next phase. Return true if a voice limit stops this sound.
// @retail 0x21c190
bool looping_sound_track_advance_state(s_looping_sound_instance *sound, s_looping_track_state *track, long sound_index,
	dword *seed)
{
	s_looping_track_sound *playing = track_sound_get(g_sound_sources, sound_index);
	s_looping_sound_tag *definition = (s_looping_sound_tag *)g_tag_instances[sound->definition_index & 0xffff].bytes;
	// Select the reference for the new phase even if the previous sound had a different pitch range.
	long offset = g_looping_sound_reference_offset_table[track->next_phase];
	s_looping_track_definition *track_definition = &definition->tracks[playing->loop.track_index];
	long definition_index = *(long *)((byte *)track_definition + offset + offsetof(s_tag_reference, tag_index));
	s_looping_playback_definition *playback = (s_looping_playback_definition *)g_tag_instances[definition_index & 0xffff].bytes;
	word_flags_set(&playing->flags, _sound_playback_transition_pending_bit, true);
	bool result = false;

	// Carry the pitch into the new phase and choose an unused permutation.
	short permutation_set = sound_definition_choose_pitch_range(playback, playing->pitch_range_index, playing->pitch);

	dword permutations = looping_sound_get_permutations(playback, sound, definition, playing->loop.track_index,
		permutation_set, true);
	short permutation = sound_choose_unused_permutation((s_set_ref *)playback, permutation_set, &permutations,
		(short)looping_sound_get_previous_permutation(definition, playback, playing->pitch_range_index), seed, NULL, false);
	looping_sound_set_permutations(sound, definition, playback, playing->loop.track_index, permutation_set, permutations,
		permutation);

	sound_playback_set_chunk(sound_index, definition_index, permutation_set, permutation, k_sound_first_chunk);
	if (playing->voice_index != NONE)
	{
		// Check the per-source limit before the limit for the whole definition.
		s_looping_voice_counts counts;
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

// Gain and detail sounds follow the sound clock. Only a source update drops stale loops
// and selects new pitch ranges.
// @retail 0x21b0e0
void looping_sounds_update(bool sources_updated)
{
	long index = next_sound_datum(LOOPING_SOUNDS, NONE);
	while (index != NONE)
	{
		s_looping_sound_instance *sound = (s_looping_sound_instance *)LOOPING_SOUNDS->data + (index & 0xffff);

		// A source that missed this update may still have sounds allowed to finish.
		if (sources_updated && sound->update_phase != SOURCE_UPDATE_COUNT &&
			(!(sound->flags & _looping_sound_finishes_alone_flag) || sound->playing_sound_count == 0))
		{
			looping_sound_remove_datum(index);
		}
		else
		{
			s_looping_sound_tag *definition = (s_looping_sound_tag *)g_tag_instances[sound->definition_index & 0xffff].bytes;
			for (long track_index = 0; track_index < definition->track_count; ++track_index)
			{
				s_looping_track_definition *track_definition = &definition->tracks[track_index];
				s_looping_track_state *track = (s_looping_track_state *)sound->track_storage + track_index;
				track->voice_start_count = 0;
				if (sound->state == _looping_sound_request_end)
					continue;

				// Limit how quickly the gain can follow a change in source scale.
				if (track->sound_index != NONE)
				{
					s_looping_track_sound *playing = track_sound_get(g_sound_sources, track->sound_index);
					s_looping_playback_definition *playback =
						(s_looping_playback_definition *)g_tag_instances[playing->definition_index & 0xffff].bytes;
					s_looping_playback_bounds *playback_bounds =
						&((s_looping_sound_tables *)g_sound_globals_definition)->playback_bounds[playback->playback_bounds_index];
					if (!(fabs(playback_bounds->gain_change_rate) < k_real_epsilon))
					{
						real step = ((s_looping_sound_system *)g_sound_system_globals)->elapsed_time *
							playback_bounds->gain_change_rate;
						sound_apply_limited_delta(&track->gain, sound->source.scale - track->gain, step);
					}
					else
						track->gain = sound->source.scale;
				}

				// A change in gain can move the pitch into another range.
				if (sources_updated && track->sound_index != NONE)
				{
					s_looping_track_sound *playing = track_sound_get(g_sound_sources, track->sound_index);
					long definition_index = playing->definition_index;
					s_looping_playback_definition *playback =
						(s_looping_playback_definition *)g_tag_instances[definition_index & 0xffff].bytes;
					s_short_bounds *pitch_bounds = &((s_looping_sound_tables *)g_sound_globals_definition)->pitch_modifiers[
						playback->playback_index].pitch_bounds;
					real lower = (real)pitch_bounds->lower;
					real pitch = (((real)pitch_bounds->upper - lower) * track->gain + playing->pitch) + lower;
					c_synchronized_sound_group *controller = controller_get(sound->controller_index);
					if (controller->owner_handle == NONE)
						random_next(&controller->generator_state);
					dword seed = controller->generator_state;
					short previous_pitch_range = playing->pitch_range_index;
					short selected = sound_definition_choose_pitch_range(playback, previous_pitch_range, pitch);
					if (playback->flags & _sound_definition_overlaps_pitch_ranges_flag)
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
						track_sound_iterator_new(&iterator, track->sound_index);
						while ((current = track_sound_iterator_next(&iterator)) != NONE)
						{
							s_looping_track_sound *entry = track_sound_get(g_sound_sources, current);
							if (entry->definition_index == definition_index && entry->state == _sound_plays_loop)
								sounds[entry->pitch_range_index] = current;
						}

						// Several ranges may contain the pitch. Compute their gains independently.
						for (long i = 0, count = playback->pitch_range_count; i < count; ++i)
						{
							s_permutation_set *set = &g_sound_globals_definition->sets[playback->pitch_range_base + i];
							// Keep the pointer to the adjacent lower and upper limits.
							short const *range = &SOUND_GLOBALS_DEFINITIONS->pitch_bounds[
								((s_sound_pitch_range *)set)->bounds_index].lower;
							gains[i] = looping_sound_pitch_attenuation(playback, set, pitch);
							real clamped = pitch < (real)range[0] ? (real)range[0] :
								pitch > (real)range[1] ? (real)range[1] : pitch;
							if (clamped == pitch)
								active_mask |= 1 << i;
						}

						// Retire ranges that no longer fit and start any missing ones.
						for (long i = 0, count = playback->pitch_range_count; i < count; ++i)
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
										track->sound_index = created;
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
								entry->loop.unknown07 = NONE;
							}
						}
					}
					else if (selected != previous_pitch_range)
					{
						// Crossfade to a single replacement, reusing a sound already in the ring.
						long replacement = looping_sound_find_sound(playing->looping_sound_index,
							playing->definition_index, selected, (short)track_index);
						if (replacement == NONE)
							replacement = looping_sound_track_start_sound(playing->looping_sound_index,
								playing->definition_index, selected, (short)track_index, _sound_plays_loop, &seed);
						if (replacement != NONE)
						{
							track_sound_get(g_sound_sources, replacement)->pitch = playing->pitch;
							sound_playbacks_crossfade(_sound_fade_square_root, replacement, track->sound_index,
								k_pitch_range_crossfade_seconds);
							track->sound_index = replacement;
						}
					}
				}
			}

			// Play due details only if the current version of the track allows them.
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
							if (sound_playback_start(detail->sound_definition_index, &request, &reason) != NONE ||
								reason == _sound_start_failure_skipped)
							{
								real delay = random_real_between(&g_random_seeds->seed, __FILE__, __LINE__,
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
		long start = index == NONE ? 0 : (index & 0xffff) + 1;
		index = data_datum_index(LOOPING_SOUNDS, data_next_absolute_index_inlined(LOOPING_SOUNDS, start));
	}
}

// A channel keeps its effect playback state between the speaker gains and the impulse.
struct s_looping_effect_playback
{
	dword seed;
	real scale;
	byte unknown08[0x420 - 8];
};

struct s_looping_channel_effects
{
	dword flags;	/* e_channel_property_flag */
	short speaker_mode;
	byte unknown06[2];
	long speaker_gains[k_sound_corner_speaker_count];
	s_looping_effect_playback playback;
	s_looping_impulse_parameters impulse;
};

struct s_looping_channel_properties
{
	struct
	{
		dword flags;
		long format;
		real pitch;
		long gain_bits;
		short sound_class;
		short mixbin;
		long level_offset;
		long nonspatial_gain;
		long left_gain;
		long right_gain;
		short buffer_index;
		byte unknown26[2];
		long voice_gain;
		long controller_index;
	};
	s_looping_channel_effects effects;
};

struct s_looping_channel_spatialization
{
	dword output_flags;	/* e_sound_output_flag */
	long voice_gain;
	long nonspatial_gain;
	long left_gain;
	long right_gain;
	real doppler_scale;
	real position_gain;
	vector3f relative_position;
	long speaker_gains[k_sound_corner_speaker_count];
};
CHECK_SIZE(s_looping_voice_view, 0x24);
CHECK_OFFSET(s_looping_voice_view, buffer_index, 0xe);
CHECK_SIZE(s_looping_channel_properties, 0x478);
CHECK_OFFSET(s_looping_channel_properties, sound_class, 0x10);
CHECK_OFFSET(s_looping_channel_properties, buffer_index, 0x24);
CHECK_OFFSET(s_looping_channel_properties, voice_gain, 0x28);
CHECK_OFFSET(s_looping_channel_properties, effects, 0x30);
CHECK_OFFSET(s_looping_channel_effects, speaker_gains, 8);
CHECK_OFFSET(s_looping_channel_effects, playback, 0x18);
CHECK_SIZE(s_looping_effect_playback, 0x420);
CHECK_OFFSET(s_looping_effect_playback, scale, 4);
CHECK_SIZE(s_looping_channel_spatialization, 0x38);
CHECK_OFFSET(s_looping_channel_spatialization, position_gain, 0x18);
CHECK_OFFSET(s_looping_channel_spatialization, relative_position, 0x1c);
CHECK_OFFSET(s_looping_channel_spatialization, speaker_gains, 0x28);

// Keep the routing bits separate. Using the full sound class changes the generated code.
struct s_sound_class_routing_view
{
	byte unknown00[0xa];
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
	byte unknown0c[0x4c - 0xc];
	char send_mode;	/* e_sound_class_send_mode */
};

static inline void mask_bits_assign(dword *flags, dword mask, bool enabled)
{
	if (enabled)
		*flags |= mask;
	else
		*flags &= ~mask;
}

// The sound class sets the speaker routing. A shared loop supplies its own four speaker gains.
// The effect takes the sound's age in whole seconds along with its scale and direction.
// @retail 0x12a1b0
void sound_voice_build_channel_properties(short voice_index, s_looping_track_sound *sound,
	s_looping_channel_spatialization const *spatialization, s_looping_channel_properties *properties)
{
	long definition_index = sound->definition_index;
	s_looping_voice_view *voice = &((s_looping_voice_view *)g_sound_voices)[voice_index];
	s_sound_definition *definition = sound_definition_get(definition_index);
	s_sound_class_routing_view *sound_class = (s_sound_class_routing_view *)sound_class_definition_get(definition->sound_class_index);
	// Keep the byte pointer for the class store to preserve the original stack layout.
	byte *output = (byte *)properties;
	byte const *spatial = (byte const *)spatialization;	/* the first byte of output_flags */
	properties->format = (char)definition->sample_rate_index;
	*(short *)(output + offsetof(s_looping_channel_properties, sound_class)) = definition->sound_class_index;
	properties->mixbin = sound->mixbin;
	properties->buffer_index = voice->buffer_index;
	properties->level_offset = sound_class_definition_get(definition->sound_class_index)->base_reverb_gain_bits;
	properties->nonspatial_gain = spatialization->nonspatial_gain;
	properties->voice_gain = spatialization->voice_gain;
	properties->left_gain = spatialization->left_gain;
	properties->right_gain = spatialization->right_gain;

	// Route the voice according to its class and any explicit request for speaker bins.
	bool asks_direct_bins = (bool)(((byte)sound->sound_flags >> (long)_sound_direct_bins_bit) & 1);
	if (TEST_FIELD_BIT(sound_class->uses_equal_front_levels))
		properties->effects.flags |= _channel_equal_front_levels_flag;
	else
		properties->effects.flags &= ~_channel_equal_front_levels_flag;
	if (TEST_FIELD_BIT(sound_class->uses_direct_speaker_bins))
		properties->effects.flags |= _channel_direct_speaker_bins_flag;
	else
		properties->effects.flags &= ~_channel_direct_speaker_bins_flag;
	if (sound_class->send_mode == _sound_class_send_split)
		properties->effects.flags |= _channel_split_sends_flag;
	else
		properties->effects.flags &= ~_channel_split_sends_flag;
	mask_bits_assign(&properties->effects.flags, _channel_unread_flag,
		TEST_FIELD_BIT(sound_class->uses_direct_speaker_bins) || asks_direct_bins);
	if (TEST_FIELD_BIT(sound_class->uses_unity_send_gain))
		properties->effects.flags |= _channel_unity_send_gain_flag;
	else
		properties->effects.flags &= ~_channel_unity_send_gain_flag;

	// Shared loops supply separate gains for the four corner speakers.
	if (*spatial & _sound_output_speaker_gains_flag)
	{
		properties->effects.flags |= _channel_speaker_gains_flag;
		memcpy(properties->effects.speaker_gains, spatialization->speaker_gains, sizeof(properties->effects.speaker_gains));
	}
	if (properties->mixbin != NONE)
		properties->effects.flags |= _channel_source_mixed_flag;

	// Divide before converting to real so effect time advances in whole seconds.
	s_effect_inputs inputs;
	inputs.values[_effect_input_none] = 0.0f;
	inputs.values[_effect_input_time] = (real)((((s_looping_sound_system *)g_sound_system_globals)->time - sound->start_time) /
		k_milliseconds_per_second);
	inputs.values[_effect_input_scale] = sound->location.scale;
	inputs.values[_effect_input_position_gain] = spatialization->position_gain;
	inputs.direction = spatialization->relative_position;
	sound_playback_build_effects(definition_index, *(long *)sound->platform_playback, &inputs,
		(s_sound_playback_effects *)&properties->effects.playback);
	sound_effect_get_impulse_parameters(definition_index, *(long *)sound->platform_playback, &properties->effects.impulse);
	properties->effects.playback.seed = sound->seed;
	real scale;
	// Test just the high byte of the location flags, as the original compiler does.
	if (*((byte *)sound + offsetof(s_looping_track_sound, location.flags) + 1) &
		(1 << (_sound_location_forces_audibility_bit - 8)))
		scale = (real)(sqrt(1.0f - spatialization->position_gain) * sound->location.scale);
	else
		scale = sound->location.scale;
	properties->effects.playback.scale = scale;
}

struct s_looping_permutation
{
	byte unknown00[2];
	word chance;
	char gain;
	char entry_index;
	word cooperative_duration_ms;
	long byte_count;
	short first_chunk;
	short chunk_count;
};
CHECK_SIZE(s_looping_permutation, sizeof(s_permutation_chance));

// The high bit of s_sound_chunk::size_flags allows a track to change phase here.
struct s_looping_chunk
{
	dword file_offset;
	dword size : 30;
	dword unknown04_30 : 1;
	dword transition_boundary : 1;
	long cache_index;
};
CHECK_SIZE(s_looping_chunk, sizeof(s_sound_chunk));

struct s_looping_chunk_tables
{
	byte unknown00[0x44];
	s_looping_chunk *chunks;
};

static __forceinline s_permutation_set *track_sound_pitch_range(s_looping_track_sound const *playing)
{
	s_looping_playback_definition *playback = (s_looping_playback_definition *)g_tag_instances[playing->definition_index & 0xffff].bytes;

	return &g_sound_globals_definition->sets[playback->pitch_range_base + playing->pitch_range_index];
}

static __forceinline s_looping_permutation *track_sound_permutation(s_looping_track_sound const *playing)
{
	return &((s_looping_permutation *)g_sound_globals_definition->chances)[track_sound_pitch_range(playing)->first_index +
		playing->permutation_index];
}

/* Feed a track's voice one chunk at a time and update its pitch, gain and effects.
   The primary sound drives phase changes. Other sounds on the track can finish their
   own permutations while a crossfade or an overlapping pitch range keeps them playing. */
// @retail 0x21c400
void looping_sound_feed_voice(short voice_index, real gain, s_looping_channel_spatialization const *spatialization)
{
	s_looping_voice_view *voice = &((s_looping_voice_view *)g_sound_voices)[voice_index];
	long sound_index = voice->sound_index;
	s_looping_track_sound *playing = track_sound_get(g_sound_sources, sound_index);
	s_looping_playback_definition *playback = (s_looping_playback_definition *)g_tag_instances[playing->definition_index & 0xffff].bytes;
	s_permutation_set *permutation_set = track_sound_pitch_range(playing);
	s_looping_sound_instance *sound = (s_looping_sound_instance *)LOOPING_SOUNDS->data + (playing->looping_sound_index & 0xffff);
	s_looping_track_state *track = (s_looping_track_state *)sound->track_storage + playing->loop.track_index;
	s_looping_sound_tag *definition = (s_looping_sound_tag *)g_tag_instances[sound->definition_index & 0xffff].bytes;
	s_looping_track_definition *track_definition = &definition->tracks[playing->loop.track_index];
	c_synchronized_sound_group *controller = controller_get(sound->controller_index);

	// Read the scale and track gain before clearing the settings to match the original's code.
	real scale = playing->location.scale;
	s_short_bounds *pitch_bounds = &((s_looping_sound_tables *)g_sound_globals_definition)->pitch_modifiers[
		playback->playback_index].pitch_bounds;
	real lower = (real)pitch_bounds->lower;
	real pitch = ((real)pitch_bounds->upper - lower) * track->gain + playing->pitch + lower;
	s_decibels track_gain = *(s_decibels *)&playing->gain;
	bool primary = track->sound_index == sound_index;
	// Clear the channel settings and effects separately to match the original's code.
	s_looping_channel_properties properties = {{0}, {0}};
	s_decibels gain_sum = *(s_decibels *)&playing->location.gain + (track_gain + *(s_decibels *)&gain);
	properties.gain_bits = sound_definition_get_gain(playback, *(long *)&gain_sum, scale);
	// Byte addressing keeps the original load order for the speaker mode.
	properties.effects.speaker_mode = *(short *)((byte *)track_definition + offsetof(s_looping_track_definition, speaker_mode));
	if (properties.effects.speaker_mode)
		properties.effects.flags |= _channel_source_mixed_flag;
	properties.controller_index = definition->flags & _looping_sound_synchronized_flag ? sound->controller_index : NONE;
	s_sound_pitch_bounds *bounds = &SOUND_GLOBALS_DEFINITIONS->pitch_bounds[
		((s_sound_pitch_range *)permutation_set)->bounds_index];
	properties.pitch = pitch - (real)bounds->natural_pitch;
	if (playing->sound_flags & _sound_flag_positional)
	{
		// Sounds in a group share the Doppler shift for this listener.
		s_sound_class_settings const *sound_class = sound_class_by_index(playback->sound_class_index);
		real doppler;
		if (sound->controller_index != NONE)
		{
			c_synchronized_sound_group *source_controller = controller_get(sound->controller_index);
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
		s_looping_permutation *permutation = &((s_looping_permutation *)g_sound_globals_definition->chances)[
			permutation_set->first_index + playing->permutation_index];
		*(real *)&properties.gain_bits += (real)permutation->gain;
		sound_driver_channel_prepare(((s_looping_voice_view *)g_sound_voices)[voice_index].channel_index, &properties,
			&properties.effects.playback);
		sound_driver_trigger_impulse(&properties.effects.impulse);
		sound_voice_queue_chunk(voice_index, (s_sound_permutation const *)permutation, playing->chunk_index);
		if (definition->flags & _looping_sound_synchronized_flag)
		{
			// The first queued chunk makes this voice ready for the group's synchronized start.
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
			// A full stream can still change phase at a marked boundary.
			short channel = ((s_looping_voice_view *)g_sound_voices)[playing->voice_index].channel_index;
			short channel_state = SOUND_DRIVER_GLOBALS->channels[channel].state;
			if (!TEST_FIELD_BIT(playing->transition_pending) &&
				(channel_state != _sound_stream_two_chunks || (byte)looping_sound_track_has_next_sound(track, track_definition)))
			{
				dword *seed = &g_random_seeds->seed;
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
				if (!(playing->loop.flags & _looping_track_overlaps_pitch_ranges_flag) && primary &&
					(byte)looping_sound_track_has_next_sound(track, track_definition))
				{
					// A marked boundary can allow an early phase change.
					if (last_chunk || (looping_sound_track_transition_requires_stop(track) &&
						TEST_FIELD_BIT(((s_looping_chunk_tables *)g_sound_globals_definition)->chunks[
							track_sound_permutation(playing)->first_chunk + playing->chunk_index].transition_boundary)))
					{
						if (looping_sound_track_advance_state(sound, track, voice->sound_index, seed))
							return;
						permutation_set = track_sound_pitch_range(playing);
						playing->transition_pending = true;
						goto prepare_chunk;
					}
				}
				else if (last_chunk)
				{
					// At the end of a permutation the next one follows, or the track ends.
					if (!(definition->flags & _looping_sound_plays_once_flag))
					{
						dword permutations = primary ? looping_sound_get_permutations(playback, sound, definition,
							playing->loop.track_index, playing->pitch_range_index, false) : playing->loop.permutations;
						permutation_index = sound_choose_unused_permutation((s_set_ref *)playback,
							playing->pitch_range_index, &permutations, playing->permutation_index, seed, NULL, false);
						if (primary)
							looping_sound_set_permutations(sound, definition, playback, playing->loop.track_index,
								playing->pitch_range_index, permutations, permutation_index);
						else
							playing->loop.permutations = permutations;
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
			// A pending transition survives until the data and the channel are both ready.
			if (TEST_FIELD_BIT(playing->transition_pending))
			{
				s_looping_permutation *permutation = &((s_looping_permutation *)g_sound_globals_definition->chances)[
					permutation_set->first_index + playing->permutation_index];
				// Keep this second lookup through the voice for the original compiler.
				s_looping_track_sound *voice_sound = track_sound_get(g_sound_sources, voice->sound_index);
				if ((byte)sound_playback_request_chunk(voice_sound) && channel_state != _sound_stream_two_chunks)
				{
					sound_voice_queue_chunk(voice_index, (s_sound_permutation const *)permutation, playing->chunk_index);
					playing->transition_pending = false;
					if (primary && !(byte)looping_sound_track_has_next_sound(track, track_definition) &&
						(short)sound_permutation_next_chunk((s_permutation_group *)permutation, playing->chunk_index) == NONE)
					{
						// The last queued chunk finishes this start or ending.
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

		// Apply the current permutation's gain even while waiting for more data.
		s_looping_permutation *permutation = &((s_looping_permutation *)g_sound_globals_definition->chances)[
			permutation_set->first_index + playing->permutation_index];
		*(real *)&properties.gain_bits += (real)permutation->gain;
		sound_driver_channel_update(((s_looping_voice_view *)g_sound_voices)[voice_index].channel_index, &properties,
			&properties.effects.playback, false);
	}
	if (primary)
	{

		// Keep a copy of the track's choices in case another sound takes over as primary.
		playing->loop.permutation_generator_state = track->permutation_generator_state;
		playing->loop.permutations = track->permutations;
	}
}

static inline bool looping_track_phase_is_alternate(long phase)
{
	return ((1 << phase) & k_looping_track_alternate_mask) != 0;
}

// Starts a loop, keeps it going or lets it end (e_looping_sound_request). A stop can take several updates while
// the tracks play their endings or fade out. A true result tells the source it can stop updating this loop.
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
			s_looping_sound_tag *definition = (s_looping_sound_tag *)g_tag_instances[definition_index & 0xffff].bytes;

			// Use one instance for all spatial sources of a shared loop.
			bool shared = source->spatialization && (definition->flags & _looping_sound_shared_flag);
			long group_identifier = shared ? definition_index | _sound_owner_shared_tag_mark : identifier;
			long looping_sound_index = looping_sound_index_of_owner(definition_index, group_identifier);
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
					group_identifier, controller_owner_key);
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
					(looping_sound_index & 0xffff);
				// Keep the previous source when a request supplies no position.
				sound->sound_flags = (short)sound_flags;
				if (!TEST_FIELD_BIT(source->has_no_position))
					sound->source = *source;
				looping_sound_inspect_ranges(definition_index, &sound->source);
				if (shared)
				{
					// Speaker gains accumulate over one source update.
					if (sound->update_phase != SOURCE_UPDATE_COUNT)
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

				// Keep a stopping loop alive until its last sound has finished.
				sound->update_phase = SOURCE_UPDATE_COUNT;
				if ((state == _looping_sound_request_end || (sound->flags & _looping_sound_ended_flag)) &&
					sound->playing_sound_count == 0)
					looping_sound_remove_datum(looping_sound_index);
				else
				{
					result = false;

					// Choose each track's version and random sequence independently.
					for (long track_index = 0; track_index < definition->track_count; track_index++)
					{
						s_looping_track_definition *track_definition = &definition->tracks[track_index];
						s_looping_track_state *track = (s_looping_track_state *)sound->track_storage + track_index;
						/* Indirect writes here match the original's code. */
						char *playback_phase = &track->playback_phase;
						dword *seed = &g_random_seeds->seed;
						if (definition->flags & k_looping_sound_needs_controller_flags)
							seed = &track->permutation_generator_state;

						// Keep the normal version unless the track supplies alternate sounds or transitions.
						bool use_alternate = alternate;
						if (track_definition->alternate_start_sound_index == NONE &&
							track_definition->alternate_loop_sound_index == NONE &&
							track_definition->alternate_end_sound_index == NONE &&
								track_definition->alternate_transition_sound_index == NONE &&
							!(track_definition->flags & (_looping_track_crossfades_alternate_flag | _looping_track_overlaps_alternate_end_flag)))
							use_alternate = false;
						if (created)
						{
							track->gain = sound->source.scale;
							track->voice_start_count = 0;
						}
						if (created || track->sound_index == NONE)
						{
							track->sound_index = NONE;
							track->next_phase = track->playback_phase = use_alternate ? _looping_track_alternate_start :
								_looping_track_start;
						}

						// A separate intro can play over the loop while the previous ending fades.
						if (state == _looping_sound_request_begin && track_definition->start_sound_index != NONE)
						{
							long start_sound_index = track_definition->start_sound_index;
							long previous_ending = looping_sound_find_sound(looping_sound_index,
								track_definition->end_sound_index, NONE, (short)track_index);
							if (!(track_definition->flags & _looping_track_overlaps_start_flag))
								track->sound_index = looping_sound_track_start_sound(looping_sound_index,
									start_sound_index, NONE, (short)track_index, _sound_plays_loop_start, seed);
							else
							{
								looping_sound_track_start_sound(looping_sound_index, start_sound_index, NONE,
									(short)track_index, _sound_plays_once, seed);
								if (previous_ending != NONE)
									sound_playbacks_crossfade(_sound_fade_square_root, NONE, previous_ending,
										track_definition->fade_in_duration);
								looping_sound_fade_in(track->sound_index, _sound_fade_square_root,
									track_definition->fade_in_duration);
							}
							*playback_phase = _looping_track_start;
							track->next_phase = track->playback_phase;
						}
						if (state != _looping_sound_request_end && !(sound->flags & _looping_sound_ended_flag))
						{
							long next_sound_index = NONE;
							long transition_sound_index = NONE;

							// Mark the phases that can play over the main track.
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
										(s_tag_reference const *)((byte const *)track_definition + offset);
									if (reference && reference->tag_index != NONE)
									{
										if (!(overlap_mask & (1 << next)))
										{
											next_sound_index = reference->tag_index;
											break;
										}
										transition_sound_index = reference->tag_index;
									}
									current = next;
									next = use_alternate ? g_looping_sound_alternate_transition_table[current] :
										g_looping_sound_normal_transition_table[current];
								}
								track->next_phase = (char)next;
								if (transition_sound_index != NONE)
									looping_sound_track_start_sound(looping_sound_index, transition_sound_index, NONE,
										(short)track_index, _sound_plays_once, seed);
							}

							// Switch versions by crossfading or start a loop on an idle track.
							if (next_sound_index != NONE || use_alternate != looping_track_phase_is_alternate(track->playback_phase))
							{
								bool overlap = state == _looping_sound_request_begin &&
									(track_definition->flags & _looping_track_overlaps_start_flag);
								if (track->sound_index != NONE && !overlap)
								{
									if (track_sound_get(g_sound_sources,
										track->sound_index)->definition_index != next_sound_index &&
										use_alternate != looping_track_phase_is_alternate(track->playback_phase) &&
											(track_definition->flags & _looping_track_crossfades_alternate_flag))
									{
										long new_sound_index = next_sound_index != NONE ?
											looping_sound_track_find_or_start_sound(looping_sound_index, next_sound_index, NONE,
												(short)track_index, _sound_plays_loop, seed) : NONE;
										if (next_sound_index == NONE || new_sound_index != NONE)
										{
											sound_playbacks_crossfade(_sound_fade_square_root, new_sound_index, track->sound_index,
												track_definition->crossfade_duration);
											track->sound_index = new_sound_index;
											*playback_phase = use_alternate ? _looping_track_alternate_loop : _looping_track_loop;
											track->next_phase = track->playback_phase;
										}
									}
								}
								else if (next_sound_index != NONE)
								{
									s_looping_sound_tables *tables = (s_looping_sound_tables *)g_sound_globals_definition;
									// Choose a range before starting so a matching sound can be reused.
									s_looping_playback_definition *playback =
										(s_looping_playback_definition *)g_tag_instances[next_sound_index & 0xffff].bytes;
									s_looping_playback_bounds *playback_bounds = &tables->playback_bounds[
										playback->playback_bounds_index];
									s_short_bounds *bounds = &tables->pitch_modifiers[playback->playback_index].pitch_bounds;
									real lower = (real)bounds->lower;
									real pitch = ((real)bounds->upper - lower) * track->gain +
										(real)playback_bounds->pitch_lower + lower;
									short pitch_range_index = sound_definition_choose_pitch_range(playback, NONE, pitch);
									long new_sound_index = looping_sound_track_find_or_start_sound(looping_sound_index,
										next_sound_index, pitch_range_index, (short)track_index, _sound_plays_loop, seed);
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
										track->sound_index = new_sound_index;
										track->playback_phase = track->next_phase;
									}
								}
							}
						}
						else if (sound->state != _looping_sound_request_end)
						{
							// Let the track end. A fade in seconds overrides the usual ending.
							if (fade_duration != 0.0f)
							{
								if (track->sound_index != NONE)
									looping_sound_fade_out(fade_duration, track->sound_index);
							}
							else
							{
								// An alternate track can have its own ending and fade duration.
								bool alternate_end = looping_track_phase_is_alternate(track->playback_phase) &&
									((track_definition->flags & _looping_track_overlaps_alternate_end_flag) ||
										track_definition->alternate_end_sound_index != NONE);
								bool overlap_end = alternate_end ?
									TEST_FIELD_BIT((track_definition->flags >> _looping_track_overlaps_alternate_end_bit) & 1) :
									TEST_FIELD_BIT((track_definition->flags >> _looping_track_overlaps_end_bit) & 1);
								long end_sound_index = alternate_end ? track_definition->alternate_end_sound_index :
									track_definition->end_sound_index;
								if (track->sound_index != NONE && (overlap_end || (end_sound_index == NONE &&
									!(definition->flags & _looping_sound_plays_once_flag))))
									looping_sound_fade_out(looping_track_phase_is_alternate(track->playback_phase) &&
										(track_definition->flags & _looping_track_overlaps_alternate_end_flag) ?
										track_definition->alternate_fade_out_duration : track_definition->fade_out_duration,
											track->sound_index);
								if (end_sound_index != NONE)
								{
									// An overlapping ending plays on a separate voice.
									if (overlap_end)
										looping_sound_track_start_sound(looping_sound_index, end_sound_index, NONE,
											(short)track_index, _sound_plays_once, seed);
									else if (track->sound_index != NONE)
									{
										s_looping_track_sound *playing = track_sound_get(g_sound_sources, track->sound_index);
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

					// Drop a silent loop if no listener is in range to hear it restart.
					s_sound_source_location *loop_source = &sound->source;
					if (sound->playing_sound_count == 0 && sound_source_find_listener(loop_source,
						TEST_FIELD_BIT(loop_source->override_maximum_distance) ?
							loop_source->spatial_overrides.maximum_distance :
							((s_looping_sound_tag *)g_tag_instances[sound->definition_index & 0xffff].bytes)->maximum_distance, NULL) == NONE)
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
