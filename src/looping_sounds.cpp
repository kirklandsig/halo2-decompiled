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
#include "sound_playback.h"
#include "vector_products.h"
#include "bit_vector.h"
#include <string.h>
#include <math.h>

class c_synchronized_sound_group
{
public:
	short salt;
	byte reference_count : 7;
	byte source_updated : 1;
	byte synch_count : 7;
	byte synch_playback : 1;
	long definition_index;
	dword generator_state;
	real listener_values[4];

	void initialize(long definition_index, dword field_8_4, bool source_updated);
	void add_unstarted_sounds(long count);
	void update_listener_doppler(s_sound_source_location const *source, bool source_updated);
	inline char controller_add_reference(void) { return ++reference_count; }
};

struct s_looping_sound_instance
{
	short salt;
	short sound_class;
	long definition_index;
	long identifier;
	s_sound_source_location source;
	byte flags;
	byte playing_sound_count;
	byte state; /* The source requests a start (0), continued playback (1) or a stop (2). */
	byte update_phase;
	long controller_index;
	long detail_sound_times[12]; /* Each time is a deadline in milliseconds on the sound clock. */
	byte track_storage[0xc4 - 0x88];
	real listener_gains[4];
};

/* The playback system keeps the fallback controller outside the pool of 64 controllers. */
extern void *g_looping_sound_controllers;
extern void *g_sound_playback_fallback_controller;
extern void *g_looping_sounds;

#define CONTROLLERS ((s_record_pool *)g_looping_sound_controllers)
#define LOOPING_SOUNDS ((s_record_pool *)g_looping_sounds)

struct s_looping_sound_system
{
	byte unknown00[0x78];
	bool initialized;
	bool hardware_available;
	bool enabled;
	byte unknown7b[4];
	byte source_update_phase : 1;
	byte unknown7f : 7;
	byte unknown80[4];
	long time;
	byte unknown88[0x1e0 - 0x88];
	real elapsed_time;
};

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

static inline long next_sound_datum(s_record_pool *data, long index)
{
	long start = index == NONE ? 0 : (index & 0xffff) + 1;
	return data_datum_index(data, record_pool_get_next_used_index(data, start));
}

// Sounds without a controller index use the shared fallback.
// @retail 0x2198f0
c_synchronized_sound_group *looping_sound_controller_from_index(long index)
{
	return controller_get(index);
}

// @retail 0x219910
c_synchronized_sound_group *looping_sound_controller_try_and_get(long index)
{
	c_synchronized_sound_group *result = (c_synchronized_sound_group *)g_sound_playback_fallback_controller;
	if (index != NONE)
		result = (c_synchronized_sound_group *)datum_get_inlined(CONTROLLERS, index);
	return result;
}

// A controller's definition_index identifies its owner, which can be an object or a sound effect.
// @retail 0x219960
long looping_sound_controller_index_of_owner(long definition_index)
{
	long result = NONE;
	if (looping_sound_system_available() && definition_index != NONE)
	{
		s_record_pool *data = CONTROLLERS;
		for (result = next_sound_datum(data, NONE); result != NONE; result = next_sound_datum(data, result))
		{
			if (controller_get(result)->definition_index == definition_index)
				break;
		}
	}
	return result;
}

// @retail 0x219a30
long looping_sound_controller_find_and_reference(long definition_index)
{
	long result = NONE;
	if (looping_sound_system_available() && definition_index != NONE)
	{
		result = looping_sound_controller_index_of_owner(definition_index);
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
	s_record_pool *data = CONTROLLERS;
	long index = next_sound_datum(data, NONE);
	while (index != NONE)
	{
		c_synchronized_sound_group *controller = controller_get(index);
		controller->generator_state = controller->generator_state * 1664525 + 1013904223;
		long start = index == NONE ? 0 : (index & 0xffff) + 1;
		index = data_datum_index(data, data_next_absolute_index_inlined(data, start));
	}
}

static inline void controller_initialize(c_synchronized_sound_group *controller, long definition_index, dword field_8_4, bool source_updated)
{
	controller->definition_index = definition_index;
	controller->generator_state = field_8_4; /* The caller supplies the random seed. */
	controller->source_updated = !source_updated; /* The first update computes Doppler shifts. */
	controller->synch_count = 0;
	controller->synch_playback = true;
	memset(controller->listener_values, 0, sizeof(controller->listener_values));
}

// @retail 0x219e90
void c_synchronized_sound_group::initialize(long definition_index, dword field_8_4, bool source_updated)
{
	controller_initialize(this, definition_index, field_8_4, source_updated);
}

// The controller waits for every counted sound to queue its first chunk or stop.
// @retail 0x219f60
void c_synchronized_sound_group::add_unstarted_sounds(long count)
{
	if (definition_index != NONE)
		synch_count += count;
}

s_record_pool *record_pool_new_in_static_memory(long maximum_count, const char *name, long size);

// The playback pool holds up to 128 active loops across all sources.
// @retail 0x21a0c0
bool looping_sounds_initialize(void)
{
	g_looping_sounds = record_pool_new_in_static_memory(128, "looping sounds", sizeof(s_looping_sound_instance));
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
	s_record_pool *data = LOOPING_SOUNDS;
	if (data)
	{
		s_record_pool_iterator iterator = { data, NONE, NONE };
		while (data_iterator_next_inlined(&iterator))
		{
			looping_sound_remove_datum(iterator.datum_index);
		}
	}
}

dword random_seed_generate(void);
long players_first_active_local_player(void);
long players_next_active_local_player(long index);
real sound_listener_get_doppler_pitch(long listener_index, s_sound_position const *position);
void __stdcall sound_driver_synchronize_controller_streams(long controller_index);

// Loops with the same owner share one controller. Only the first user seeds its random sequence.
// @retail 0x219a90
long looping_sound_controller_find_or_new(long definition_index)
{
	s_looping_sound_system *system = (s_looping_sound_system *)g_sound_system_globals;
	long result = NONE;
	if (system->initialized && system->hardware_available && system->enabled && definition_index != NONE)
	{
		result = looping_sound_controller_index_of_owner(definition_index);
		if (result == NONE)
			result = record_pool_allocate(CONTROLLERS);
		if (result != NONE)
		{
			c_synchronized_sound_group *controller = (c_synchronized_sound_group *)g_sound_playback_fallback_controller;
			if (result != NONE)
				controller = (c_synchronized_sound_group *)CONTROLLERS->data + (result & 0xffff);
			if (controller->controller_add_reference() == 1)
				controller->initialize(definition_index, random_seed_generate(), system->source_update_phase);
		}
	}
	return result;
}

// Reserve a separate fallback in game state so loops can still play without a pooled controller.
// Include its alignment padding in the size added to the game state checksum.
// @retail 0x219b40
bool looping_sound_controllers_initialize(void)
{
	g_looping_sound_controllers = record_pool_new_in_static_memory(64, "sound playback controllers", sizeof(c_synchronized_sound_group));
	byte *top = (byte *)(g_game_state_block.size + g_game_state_block.base);
	byte *memory = (byte *)(((dword)top + 3) & ~3);
	long aligned_size = (memory - top) + sizeof(c_synchronized_sound_group);
	g_game_state_block.size += aligned_size;
	crc32_add_bytes(&g_game_state_block.checksum, &aligned_size, sizeof(aligned_size));
	g_sound_playback_fallback_controller = memory;
	if (g_looping_sound_controllers && g_sound_playback_fallback_controller)
	{
		CONTROLLERS->valid = true;
		record_pool_release_all(CONTROLLERS);
		byte phase = *((byte *)g_sound_system_globals + 0x7f);
		dword seed = random_seed_generate();
		c_synchronized_sound_group *controller = (c_synchronized_sound_group *)g_sound_playback_fallback_controller;
		controller->definition_index = NONE;
		controller->generator_state = seed;
		controller->source_updated = ~phase;
		controller->synch_count = 0;
		controller->synch_playback = true;
		memset(controller->listener_values, 0, sizeof(controller->listener_values));
	}
	return g_looping_sound_controllers && g_sound_playback_fallback_controller;
}

// The first source update in each phase sets the Doppler shift for every active local listener.
// @retail 0x219ed0
void c_synchronized_sound_group::update_listener_doppler(s_sound_source_location const *source, bool source_updated)
{
	if (definition_index != NONE && this->source_updated != source_updated)
	{
		if (source->audible == 1)
		{
			for (long index = players_first_active_local_player(); index != NONE; index = players_next_active_local_player(index))
				listener_values[index] = sound_listener_get_doppler_pitch(index, &source->spatial);
		}
		else
		{
			memset(listener_values, 0, sizeof(listener_values));
		}
		this->source_updated = source_updated;
	}
}

// @retail 0x219c30
void looping_sound_controller_update_source(long definition_index, s_sound_source_location const *source)
{
	s_looping_sound_system *system = (s_looping_sound_system *)g_sound_system_globals;
	if (system->initialized && system->hardware_available && system->enabled && definition_index != NONE)
	{
		long index = looping_sound_controller_index_of_owner(definition_index);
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
		if (initial_playback ? (controller->synch_playback && controller->definition_index != NONE && controller->synch_count == 0) :
			(!controller->synch_playback && controller->definition_index != NONE && controller->synch_count == 0))
		{
			sound_driver_synchronize_controller_streams(index);
			if (!initial_playback)
				controller->synch_playback = true;
		}
		long start = index == NONE ? 0 : (index & 0xffff) + 1;
		index = data_datum_index(CONTROLLERS, data_next_absolute_index_inlined(CONTROLLERS, start));
	}
}

void location_find_for_position(s_location *location, point3f const *point);

// When the loaded structure changes, look up the new leaf and cluster for each spatial loop.
// @retail 0x21a100
void looping_sound_update_locations(void)
{
	s_record_pool *data = LOOPING_SOUNDS;
	long index = next_sound_datum(data, NONE);
	while (index != NONE)
	{
		s_looping_sound_instance *sound = (s_looping_sound_instance *)data->data + (index & 0xffff);
		if (sound->source.audible == 1)
		{
			// This call stays out of line to match the original's code.
#pragma inline_depth(0)
			location_find_for_position(&sound->source.spatial.location, &sound->source.spatial.position);
#pragma inline_depth()
		}
		long start = index == NONE ? 0 : (index & 0xffff) + 1;
		index = data_datum_index(data, data_next_absolute_index_inlined(data, start));
	}
}

/* Each loop has space for three track states starting at offset 0x88. */
struct s_looping_track_state
{
	long sound_index;
	dword permutations;
	dword permutation_generator_state;
	char playback_phase;
	char next_state;
	byte completed_count;
	byte unknown0f;
	real gain;
	inline byte notify_completion(void) { return ++completed_count; }
};

struct s_looping_detail_definition
{
	byte unknown00[8];
	long sound_definition_index;
	real period_lower;
	real period_upper;
	byte unknown14[4];
	dword flags;
	real yaw_lower;
	real yaw_upper;
	real pitch_lower;
	real pitch_upper;
	real distance_lower;
	real distance_upper;
};

struct looping_sound_track_definition
{
	long unknown00;
	dword flags;
	dword base_gain;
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
	short effect;
	short unknown3e;
	long alternate_start_group;
	long alternate_start_sound_index;
	long alternate_transition_group;
	long alternate_transition_sound_index;
	real crossfade_duration;
	real alternate_fade_out_duration;
};

struct looping_sound_definition
{
	dword flags;
	byte unknown04[8];
	real minimum_distance;
	real maximum_distance;
	byte unknown14[8];
	long track_count;
	looping_sound_track_definition *tracks;
	long detail_sound_count;
	s_looping_detail_definition *detail_sounds;
};

/* Each playing sound links to the others on its track through the loop data at offset 0x5c. */
struct s_looping_track_links
{
	long controller_index;
	char track_index;
	byte flags;
	char synch_state;
	char unknown07;
	dword permutation_generator_state;
	dword permutations;
	long next_sound_index;
	long previous_sound_index;
};

struct s_looping_track_sound
{
	short salt;
	char state; /* A sound can play once (0), start (1), loop (2), end (3) or finish (4). */
	byte unknown03;
	union
	{
		word flags;
		struct
		{
			word unknown04 : 3;
			word transition_pending : 1;
			word unknown04mid : 2;
			word stop_requested : 1; /* Bit 6 requests a stop after this chunk. */
			word looping : 1; /* This is the fading bit in s_sound_playback. */
			word unknown04bit8 : 1;
			word channel_initialized : 1;
			word unknown04hi : 6;
		};
	};
	short sound_class;
	byte platform_playback_index[4];
	long definition_index;
	long looping_sound_index;
	s_sound_source_callbacks const *callbacks;
	s_sound_source_location source;
	s_looping_track_links loop;
	byte unknown74[0x8c - 0x74];
	long time;
	real pitch;
	dword track_value;
	dword effect_generator_state;
	char pitch_range_index;
	char permutation_index;
	short current_chunk_index;
	byte priority;
	char listener_index;
	short chunk_index;
	char mixbin_index;
	byte unknowna5[3];
	long handle;
	short channel_index;
	short fade_curve;
	long fade_gain_bits;
	long fade_start_time;
	long fade_end_time;
};

static inline s_looping_track_state *looping_track_get(long index, short track_index)
{
	s_looping_sound_instance *sound = (s_looping_sound_instance *)LOOPING_SOUNDS->data + (index & 0xffff);
	return (s_looping_track_state *)sound->track_storage + track_index;
}

static inline s_looping_track_sound *track_sound_get(s_record_pool *data, long index)
{
	return (s_looping_track_sound *)data->data + (index & 0xffff);
}

// Schedule the first detail sounds. Flags 0x10 and 0x20 each enable a random seed per track.
// Tracks share the owner's seed when available. The fallback advances its seed for each track.
// @retail 0x21aeb0
long looping_sound_create_instance(long definition_index, short sound_class, long identifier, long controller_definition_index)
{
	long result = NONE;
	if (looping_sound_system_available())
	{
		result = record_pool_allocate(LOOPING_SOUNDS);
		if (result == NONE)
			goto done;
		{
			s_looping_sound_instance *sound = (s_looping_sound_instance *)LOOPING_SOUNDS->data + (result & 0xffff);
			sound->sound_class = sound_class;
			sound->definition_index = definition_index;
			sound->identifier = identifier;
			sound->controller_index = looping_sound_controller_find_or_new(controller_definition_index);
			sound->playing_sound_count = 0;
			sound->flags = 0;
			looping_sound_definition *definition = (looping_sound_definition *)g_tag_instances[definition_index & 0xffff].bytes;
			for (long i = 0; i < definition->detail_sound_count; i++)
			{
				s_looping_detail_definition *detail = &definition->detail_sounds[i];
				real delay;
				if (detail->flags & 4) /* Bit 2 skips the first random delay. */
					delay = 0;
				else
					delay = random_real_between(&g_random_seeds->seed, __FILE__, __LINE__, detail->period_lower, detail->period_upper);
				sound->detail_sound_times[i] = (long)(delay * 1000.f + (real)((s_looping_sound_system *)g_sound_system_globals)->time);
			}
			if (definition->flags & 0x30)
			{
				c_synchronized_sound_group *controller = controller_get(sound->controller_index);
				s_looping_track_state *track = (s_looping_track_state *)sound->track_storage;
				for (long i = 0; i < definition->track_count; i++, track++)
				{
					if (controller->definition_index == NONE)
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

// @retail 0x21cf80
long looping_sound_index_of_owner(long definition_index, long identifier)
{
	s_record_pool *data = LOOPING_SOUNDS;
	long index = next_sound_datum(data, NONE);
	while (index != NONE)
	{
		s_looping_sound_instance *sound = (s_looping_sound_instance *)data->data + (index & 0xffff);
		if (sound->definition_index == definition_index && sound->identifier == identifier)
			break;
		long start = index == NONE ? 0 : (index & 0xffff) + 1;
		index = data_datum_index(data, data_next_absolute_index_inlined(data, start));
	}
	return index;
}

// Once the controller allows playback, shared loops use speaker gains in place of a source position.
// @retail 0x21bf00
bool __stdcall looping_sound_track_get_source(long looping_sound_index, long definition_index, s_sound_marker const *marker, s_sound_source_location *source)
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
			if (sound->identifier == (sound->definition_index | 0x6000))
				source->audible = 0;
		}
	}
	return result;
}

/* Phases 0, 1 and 2 play the normal start, loop and end. Phases 3, 4 and 6 play their alternates.
   Phase 5 leads back to the normal loop. Each byte offset selects a sound reference in the track. */
long const g_looping_sound_normal_transition_table[7] = { 1, 1, 2, 5, 5, 1, 6 };
long const g_looping_sound_alternate_transition_table[7] = { 3, 3, 2, 4, 4, 3, 6 };
long const g_looping_sound_reference_offset_table[7] = { 20, 28, 36, 64, 44, 72, 52 };

// @retail 0x21a050
inline long looping_sound_track_has_next_sound(s_looping_track_state const *track, looping_sound_track_definition const *definition)
{
	if (track->playback_phase != track->next_state)
	{
		long offset = g_looping_sound_reference_offset_table[track->next_state];
		if (*(long const *)((byte const *)definition + offset + 4) != NONE)
			return true;
	}
	return false;
}

static inline bool looping_sound_track_transition_is_immediate(s_looping_track_state const *track)
{
	if ((1 << track->playback_phase) & 0x29)
	{
		if (g_looping_sound_alternate_transition_table[track->playback_phase] == track->next_state ||
			g_looping_sound_normal_transition_table[track->playback_phase] == track->next_state)
			return true;
	}
	return false;
}

// @retail 0x21a080
bool looping_sound_track_transition_requires_stop(s_looping_track_state const *track)
{
	return !looping_sound_track_transition_is_immediate(track);
}

// @retail 0x21c140
bool __stdcall looping_sound_positions_equal(point3f const *a, point3f const *b)
{
	return fabs(a->x - b->x) < 0.0001f && fabs(a->y - b->y) < 0.0001f && fabs(a->z - b->z) < 0.0001f;
}

struct s_looping_source_flags
{
	word flag0 : 1;
	word flag1 : 1;
	word overrides_minimum_distance : 1;
	word overrides_maximum_distance : 1;
	word overrides_inner_cone_angle : 1;
	word overrides_outer_cone_angle : 1;
	word overrides_outer_cone_gain : 1;
	word skips_obstruction_tests : 1;
	word unknown : 8;
};

struct s_looping_source_tail
{
	long unknown30;
	real minimum_distance;
	real maximum_distance;
	short inner_cone_angle;
	short outer_cone_angle;
	long outer_cone_gain;
};

struct s_looping_spatialization
{
	dword flags;
	byte unknown04[0x24];
	long listener_gains[4]; /* Each speaker gain holds the bits of a floating-point decibel value. */
};

long sound_gain_to_decibels(real gain);
inline long sound_definition_get_gain(void const *definition, long gain_bits, real scale);
dword vector3d_compress(vector3f const *vector);

// Voice assignment counts sounds on the track except those fading out.
// @retail 0x21ac30
void __stdcall looping_sound_track_notify(long looping_sound_index, long definition_index, long sound_index, long source_marker)
{
	s_looping_track_sound *playing = track_sound_get(g_sound_sources, sound_index);
	if (!TEST_FIELD_BIT(playing->looping) || playing->fade_start_time <= playing->fade_end_time)
	{
		s_looping_sound_instance *sound = (s_looping_sound_instance *)datum_get_inlined(LOOPING_SOUNDS, looping_sound_index);
		if (sound)
		{
			s_looping_track_links const *tracking = (s_looping_track_links const *)source_marker;
			byte *completed = &((s_looping_track_state *)sound->track_storage)[tracking->track_index].completed_count;
			++*completed;
		}
	}
}

// Shared loops use the four speaker gains accumulated from their sources. Bit 4 tells the
// channel to use these gains after adjustment for the sound definition, scale and source gain.
// @retail 0x21acc0
bool __stdcall looping_sound_track_spatialize(long looping_sound_index, long definition_index, s_sound_source_view const *source, s_sound_spatialization_view *spatialization)
{
	bool result = false;
	s_looping_sound_instance *sound = (s_looping_sound_instance *)datum_get_inlined(LOOPING_SOUNDS, looping_sound_index);
	if (sound && sound->identifier == (sound->definition_index | 0x6000))
	{
		void const *definition = g_tag_instances[definition_index & 0xffff].bytes;
		s_looping_spatialization *output = (s_looping_spatialization *)spatialization;
		for (short i = 0; i < 4; ++i)
		{
			long gain_bits = sound_gain_to_decibels(sound->listener_gains[i]);
			long value_bits = sound_definition_get_gain(definition, gain_bits, sound->source.scale);
			output->listener_gains[i] = decibels_add(sound->source.gain, value_bits);
		}
		output->flags |= 0x10;
		result = true;
	}
	return result;
}

// Unlink the stopped sound even if its loop is gone. If it was the track's primary sound,
// the next sound in the ring takes over, or the track becomes empty.
// @retail 0x21adb0
void __stdcall looping_sound_track_stopped(long looping_sound_index, long sound_index, long unused)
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
		if (controller && tracking->synch_state == NONE && controller->definition_index != NONE)
		{
			controller->synch_count--; /* The group can stop waiting for this sound. */
			controller->synch_playback = false;
		}
	}
}

// A spatial detail sound follows its loop at the offset stored in source_marker.
// @retail 0x21bfb0
bool __stdcall looping_sound_detail_get_source(long looping_sound_index, long definition_index, s_sound_marker const *source_marker, s_sound_source_location *source)
{
	s_looping_sound_instance *sound = (s_looping_sound_instance *)datum_get_inlined(LOOPING_SOUNDS, looping_sound_index);
	bool result = false;
	if (sound)
	{
		if (sound->source.audible)
		{
			source->spatial.velocity = sound->source.spatial.velocity;
			source->spatial.compressed_forward = sound->source.spatial.compressed_forward;
			source->spatial.location = sound->source.spatial.location;
			if (TEST_FIELD_BIT(((s_looping_source_flags *)&sound->source)->overrides_minimum_distance))
				((s_looping_source_flags *)source)->overrides_minimum_distance = true;
			else
				((s_looping_source_flags *)source)->overrides_minimum_distance = false;
			s_looping_source_tail const *input = (s_looping_source_tail const *)sound->source.spatial_overrides;
			s_looping_source_tail *output = (s_looping_source_tail *)source->spatial_overrides;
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
			output->outer_cone_gain = input->outer_cone_gain;
		}
		else
		{
			source->spatial.compressed_forward = vector3d_compress(g_real_math_forward3d);
			source->spatial.velocity = *g_real_math_zero_vector3d;
		}
		source->spatial.position = *(point3f const *)source_marker;
		if (source->audible == 1)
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

extern s_sound_source_callbacks const g_looping_sound_track_callback_table = {
	looping_sound_track_get_source, looping_sound_track_notify, NULL,
	(bool (__stdcall *)(long, long, s_sound_source_view const *, s_sound_spatialization_view *))looping_sound_track_spatialize,
	looping_sound_track_stopped, NULL, looping_sound_tracking_data_equal, NULL
};
extern s_sound_source_callbacks const g_looping_sound_detail_callback_table = {
	looping_sound_detail_get_source, NULL, NULL, NULL, NULL, NULL,
	(bool (__stdcall *)(void const *, void const *))looping_sound_positions_equal, NULL
};

struct s_animation_ref;
struct s_animation_state
{
	byte unknown00[4];
	char a;
	char b;
	word c;
	void sound_set_previous_permutation(s_animation_ref *ref, byte value);
	void sound_set_pending_permutation(s_animation_ref *ref, short value);
};
struct s_packed_value;
struct s_set_ref;
struct s_sound;

struct s_looping_playback_definition
{
	word flags;
	byte promotion_and_format[4];
	short sound_class;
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

struct s_looping_sound_class
{
	byte unknown00[0xc];
	real gain_change_rate;
	byte unknown10[8];
	short pitch;
	byte unknown1a[0x38 - 0x1a];
};

struct s_looping_sound_tables
{
	byte unknown00[4];
	s_looping_sound_class *classes;
	byte unknown08[4];
	s_looping_pitch_modifier *pitch_modifiers;
};

dword sound_permutation_get_used_mask(s_animation_ref *ref, s_packed_value *value);
void sound_permutation_set_used_mask(s_packed_value *value, s_animation_ref *ref, dword data);
short sound_get_previous_permutation(s_animation_state *state, s_animation_ref *ref);

// With a controller, flags 0x10 and 0x20 each give the track its own mask of used permutations.
// @retail 0x21cb90
dword looping_sound_get_permutations(s_looping_playback_definition *playback, s_looping_sound_instance *sound, looping_sound_definition *definition, long track_index, short permutation_set, bool clear)
{
	dword result;
	if (((definition->flags & 0x10) || (definition->flags & 0x20)) && sound->controller_index != NONE)
	{
		dword *permutations = &((s_looping_track_state *)sound->track_storage)[track_index].permutations;
		result = *permutations;
		if (clear)
			*permutations = 0;
	}
	else
		result = sound_permutation_get_used_mask((s_animation_ref *)playback, (s_packed_value *)&g_sound_globals_definition->sets[playback->pitch_range_base + permutation_set]);
	return result;
}

// @retail 0x21cbe0
void looping_sound_set_permutations(s_looping_sound_instance *sound, looping_sound_definition *definition, s_looping_playback_definition *playback, long track_index, short permutation_set, dword permutations, short permutation)
{
	if (((definition->flags & 0x10) || (definition->flags & 0x20)) && sound->controller_index != NONE)
		((s_looping_track_state *)sound->track_storage)[track_index].permutations = permutations;
	else
	{
		s_permutation_set *set = &g_sound_globals_definition->sets[playback->pitch_range_base + permutation_set];
		sound_permutation_set_used_mask((s_packed_value *)set, (s_animation_ref *)playback, permutations);
		((s_animation_state *)set)->sound_set_previous_permutation((s_animation_ref *)playback, (byte)permutation);
	}
}

// Either flag in 0x30 suppresses the previous choice even when the loop has no pooled controller.
// @retail 0x21cc30
long looping_sound_get_previous_permutation(looping_sound_definition *definition, s_looping_playback_definition *playback, long permutation_set)
{
	if (!(definition->flags & 0x30))
		return (short)sound_get_previous_permutation((s_animation_state *)&g_sound_globals_definition->sets[playback->pitch_range_base + permutation_set], (s_animation_ref *)playback);
	return NONE;
}

long sound_definition_can_play(long definition_index);
real sound_get_maximum_distance(s_sound const *sound, long definition_index);
long __stdcall sound_source_find_listener(s_sound_source_location const *source, real maximum_distance, real *distance);
short sound_definition_choose_pitch_range(s_looping_playback_definition *definition, short previous, real pitch);
short sound_choose_unused_permutation(s_set_ref *ref, short offset, dword *used_mask, short previous, dword *seed, bool *all_used, bool mirror);
void sound_playback_set_chunk(long sound_index, long definition_index, short pitch_range_index, short permutation_index, short chunk_index);
long __stdcall sound_playback_request_chunk(s_looping_track_sound *sound);

// Find a listener, choose a permutation and request its first chunk before linking the sound to the track.
// @retail 0x21b940
long looping_sound_track_start_sound(long looping_sound_index, long definition_index, long pitch_range_index, short track_index, short state, dword *seed)
{
	s_looping_sound_instance *sound = (s_looping_sound_instance *)LOOPING_SOUNDS->data + (looping_sound_index & 0xffff);
	looping_sound_definition *definition = (looping_sound_definition *)g_tag_instances[sound->definition_index & 0xffff].bytes;
	looping_sound_track_definition *track_definition = &definition->tracks[track_index];
	long result = NONE;
	s_sound_source_location *source = &sound->source;
	if ((byte)sound_definition_can_play(definition_index))
	{
		s_looping_playback_definition *playback = (s_looping_playback_definition *)g_tag_instances[definition_index & 0xffff].bytes;
		real maximum_distance = sound_get_maximum_distance((s_sound const *)source, definition_index);
		long listener_index = sound_source_find_listener(source, maximum_distance, NULL);
		if (listener_index != NONE)
		{
			result = record_pool_allocate(g_sound_sources);
			if (result != NONE)
			{
				s_looping_sound_tables *tables = (s_looping_sound_tables *)g_sound_globals_definition;
				s_looping_sound_class *sound_class = &tables->classes[playback->sound_class];
				s_looping_track_state *track = (s_looping_track_state *)sound->track_storage + track_index;
				s_looping_track_sound *playing = track_sound_get(g_sound_sources, result);
				playing->listener_index = (char)listener_index;
				playing->channel_index = NONE;
				playing->flags = 0;
				playing->pitch = random_real_between(seed, __FILE__, __LINE__, (real)sound_class->pitch, (real)sound_class->pitch);
				playing->track_value = track_definition->base_gain;
				playing->effect_generator_state = *seed;
				playing->looping_sound_index = looping_sound_index;
				playing->source = *source;
				playing->state = (char)state;
				playing->sound_class = sound->sound_class;
				playing->time = ((s_looping_sound_system *)g_sound_system_globals)->time;
				playing->callbacks = &g_looping_sound_track_callback_table;
				playing->fade_end_time = 0;
				playing->fade_start_time = 0;
				playing->chunk_index = NONE;
				memset(&playing->mixbin_index, 0xff, sizeof(playing->mixbin_index));
				playing->handle = NONE;
				s_looping_track_links *links = &playing->loop;
				links->track_index = (char)track_index;
				playing->loop.flags = 0;
				links->permutation_generator_state = track->permutation_generator_state;
				links->permutations = track->permutations;
				links->next_sound_index = result;
				links->previous_sound_index = result;
				if (playing->state == 2 && (playback->flags & 0x2000))
					links->flags |= 1;
				if (definition->flags & 0x20)
				{
					looping_sound_controller_from_index(sound->controller_index)->add_unstarted_sounds(1);
					links->controller_index = sound->controller_index;
					links->synch_state = NONE;
				}
				else
					links->controller_index = NONE;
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
				dword permutations = looping_sound_get_permutations(playback, sound, definition, track_index, chosen_range, state == 2);
				short previous = (short)looping_sound_get_previous_permutation(definition, playback, chosen_range);
				short permutation = sound_choose_unused_permutation((s_set_ref *)playback, chosen_range, &permutations, previous, seed, NULL, false);
				looping_sound_set_permutations(sound, definition, playback, track_index, chosen_range, permutations, permutation);
				sound_playback_set_chunk(result, definition_index, chosen_range, permutation, 0);
				sound_playback_request_chunk(playing);
				looping_sound_link_sound(looping_sound_index, track_index, result);
				++sound->playing_sound_count;
			}
		}
	}
	return result;
}

// @retail 0x21b910
inline long looping_sound_track_find_or_start_sound(long looping_sound_index, long definition_index, long pitch_range_index, short track_index, short state, dword *seed)
{
	long result = looping_sound_find_sound(looping_sound_index, definition_index, pitch_range_index, track_index);
	if (result == NONE)
		result = looping_sound_track_start_sound(looping_sound_index, definition_index, pitch_range_index, track_index, state, seed);
	return result;
}

struct s_looping_pitch_bounds
{
	short natural_pitch;
	short minimum;
	short maximum;
	short natural_minimum;
	short natural_maximum;
};

struct s_looping_pitch_tables
{
	byte unknown00[0x1c];
	s_looping_pitch_bounds *bounds;
};

real real_inverse_lerp_clamped(real a, real b, real c, bool flag);
long __stdcall sound_gain_from_silence(long curve, real gain, real scale);
long sound_playback_get_fade_gain(long sound_index);
real g_looping_sound_pitch_fade_gain = 0.0f;

// Overlapping pitch ranges taper from full gain at the natural limits to silence at the outer limits.
// @retail 0x219f80
long looping_sound_pitch_attenuation(s_looping_playback_definition const *definition, s_permutation_set const *permutation_set, real pitch)
{
	long result = 0;
	if (definition->flags & 0x2000)
	{
		s_looping_pitch_bounds *bounds = &((s_looping_pitch_tables *)g_sound_globals_definition)->bounds[*(short const *)((byte const *)permutation_set + 2)];
		real lower = (real)bounds->natural_minimum;
		if (!(fabs(pitch - lower) < 0.0001f) && pitch < lower)
			result = sound_gain_from_silence(2, g_looping_sound_pitch_fade_gain, real_inverse_lerp_clamped((real)bounds->minimum, lower, pitch, true));
		else
		{
			real upper = (real)bounds->natural_maximum;
			if (!(fabs(pitch - upper) < 0.0001f) && pitch > upper)
				result = sound_gain_from_silence(2, g_looping_sound_pitch_fade_gain, real_inverse_lerp_clamped((real)bounds->maximum, upper, pitch, false));
		}
	}
	return result;
}

struct s_looping_promotion
{
	byte unknown00[0xa];
	word flags;
	byte unknown0c[0x5c - 0xc];
};

struct s_looping_promotion_table
{
	long count;
	s_looping_promotion *entries;
};

void sound_playbacks_crossfade(short curve, long new_sound, long old_sound, real duration);

/* Fade times are in seconds. Every sound on a track can fade out, but only loops in state 2 fade in. */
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
			s_looping_playback_definition *definition = (s_looping_playback_definition *)instances[playing->definition_index & 0xffff].bytes;
			long promotion_index = (char)definition->promotion_and_format[0];
			s_looping_promotion *promotion = (s_looping_promotion *)sound_class_definition_get((short)promotion_index);
			bool curve = !(promotion->flags & 0x400);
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
			if (SOUND_PLAYBACK_GET(index)->state == 2)
				sound_playbacks_crossfade(curve, index, NONE, duration);
		}
	}
}

/* A nonzero distance needs two more random draws for pitch and yaw in radians. */
// @retail 0x21ce60
void looping_sound_choose_offset(s_looping_detail_definition const *detail, vector3f *offset)
{
	real distance = random_real_between(&g_random_seeds->seed, __FILE__, __LINE__, detail->distance_lower, detail->distance_upper);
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

struct s_looping_detail_request
{
	long flags;
	long mode;
	long type;
	s_sound_source_location source;
	long looping_sound_index;
	long unknown54;
	s_sound_source_callbacks const *callbacks;
	vector3f offset;
	byte unknown68[0x8c - 0x68];
	short tracking_data_size;
	byte unknown8e[0xa0 - 0x8e];
};

// A detail follows its spatial source or plays at a random offset from a local player's camera.
// @retail 0x21cc60
bool looping_sound_prepare_detail(s_looping_detail_definition const *detail, long looping_sound_index, s_looping_detail_request *request)
{
	bool result = false;
	s_looping_sound_instance *sound = (s_looping_sound_instance *)LOOPING_SOUNDS->data + (looping_sound_index & 0xffff);
	byte const *definition = g_tag_instances[detail->sound_definition_index & 0xffff].bytes;
	s_sound_source_location *source = &request->source;
	*source = sound->source;
	source->distance_mode = 0;
	request->mode = definition[4] ? 0 : 2;
	request->type = 0x10;
	if (sound->source.audible == 1)
	{
		source->audible = 1;
		vector3f offset;
		looping_sound_choose_offset(detail, &offset);
		looping_sound_detail_get_source(looping_sound_index, detail->sound_definition_index, (s_sound_marker const *)&offset, source);
		request->flags = 0x2f;
		request->looping_sound_index = looping_sound_index;
		request->callbacks = &g_looping_sound_detail_callback_table;
		request->offset = offset;
		request->tracking_data_size = sizeof(request->offset);
		result = true;
	}
	else if (sound->source.audible != 1)
	{
		long player_count = *(short *)&g_local_player_assignments->local_player_header[8];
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
			source->audible = 1;
			vector3f offset;
			looping_sound_choose_offset(detail, &offset);
			vector3f_add(&offset, (vector3f const *)&camera->position, (vector3f *)&source->spatial.position);
			location_find_for_position(&source->spatial.location, &camera->position);
			source->spatial.compressed_forward = vector3d_compress(g_real_math_forward3d);
			source->spatial.velocity = *g_real_math_zero_vector3d;
			request->flags = 7;
			result = true;
		}
	}
	source->requested_audible = source->audible;
	((s_looping_source_flags *)source)->skips_obstruction_tests = true;
	return result;
}

bool g_looping_sound_range_debug_enabled;
real sound_get_minimum_distance(s_sound const *sound, long definition_index);

/* The range check always examines the first track and discards the maximum distance.
   The repeated test and separate distance calls match the original's code. */
// @retail 0x21d060
void looping_sound_inspect_ranges(long definition_index, s_sound_source_location const *source)
{
	if (g_looping_sound_range_debug_enabled && source->audible == 1)
	{
		looping_sound_definition *definition = (looping_sound_definition *)g_tag_instances[definition_index & 0xffff].bytes;
		short i = 0;
		while (i < definition->track_count)
		{
			looping_sound_track_definition *track = definition->tracks;
			if (track->loop_sound_index != NONE)
			{
				real minimum = sound_get_minimum_distance((s_sound const *)source, track->loop_sound_index);
				sound_get_maximum_distance((s_sound const *)source, track->loop_sound_index);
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
	short voice_indices[16];
	short limit;
	bool started_this_tick;
	byte unknown25;
};

struct s_looping_voice_counts
{
	s_looping_voice_group definition;
	s_looping_voice_group source;
};

struct s_sound_playback;
struct s_sound_voice;
extern s_sound_voice *g_sound_voices;

struct s_looping_voice_view
{
	long sound_index;
	byte unknown04[8];
	short channel_index;
	byte unknown0e[0x24 - 0xe];
};

void sound_playback_release_reference(s_sound_playback *sound);
__declspec(noinline) void __stdcall sound_playback_stop(long datum, long count);
void sound_playback_count_matching_voices(long sound_index, s_looping_voice_counts *counts);
short sound_playback_choose_preempted_voice(long sound_index, short count, short const *voice_indices);

/* The original inlines these helpers when a track advances and calls them when a sound starts.
   The PC build omits these declarations because Clang rejects them after the definitions. */
#ifndef __clang__
inline dword looping_sound_get_permutations(s_looping_playback_definition *playback, s_looping_sound_instance *sound, looping_sound_definition *definition, long track_index, short permutation_set, bool clear);
inline void looping_sound_set_permutations(s_looping_sound_instance *sound, looping_sound_definition *definition, s_looping_playback_definition *playback, long track_index, short permutation_set, dword permutations, short permutation);
inline long looping_sound_get_previous_permutation(looping_sound_definition *definition, s_looping_playback_definition *playback, long permutation_set);
#endif

// Switch the playing sound to the next phase. Return true if a voice limit stops this sound.
// @retail 0x21c190
bool looping_sound_track_advance_state(s_looping_sound_instance *sound, s_looping_track_state *track, long sound_index, dword *seed)
{
	s_looping_track_sound *playing = track_sound_get(g_sound_sources, sound_index);
	looping_sound_definition *definition = (looping_sound_definition *)g_tag_instances[sound->definition_index & 0xffff].bytes;
	long offset = g_looping_sound_reference_offset_table[track->next_state];
	looping_sound_track_definition *track_definition = &definition->tracks[playing->loop.track_index];
	long definition_index = *(long *)((byte *)track_definition + offset + 4);
	s_looping_playback_definition *playback = (s_looping_playback_definition *)g_tag_instances[definition_index & 0xffff].bytes;
	word_flags_set(&playing->flags, 3, true);
	bool result = false;
	short permutation_set = sound_definition_choose_pitch_range(playback, playing->pitch_range_index, playing->pitch);

	dword permutations = looping_sound_get_permutations(playback, sound, definition, playing->loop.track_index, permutation_set, true);
	short permutation = sound_choose_unused_permutation((s_set_ref *)playback, permutation_set, &permutations,
		(short)looping_sound_get_previous_permutation(definition, playback, playing->pitch_range_index), seed, NULL, false);
	looping_sound_set_permutations(sound, definition, playback, playing->loop.track_index, permutation_set, permutations, permutation);

	sound_playback_set_chunk(sound_index, definition_index, permutation_set, permutation, 0);
	if (playing->channel_index != NONE)
	{
		s_looping_voice_counts counts;
		sound_playback_count_matching_voices(sound_index, &counts);
		short count;
		short const *indices;
		long reason;
		if (counts.source.count >= counts.source.limit)
		{
			count = counts.source.count;
			reason = 5; /* The source has reached its voice limit. */
			indices = counts.source.voice_indices;
		}
		else if (counts.definition.count >= counts.definition.limit)
		{
			count = counts.definition.count;
			reason = 6; /* The sound definition has reached its voice limit. */
			indices = counts.definition.voice_indices;
		}
		else
			count = 0;
		if (count > 0)
		{
			short voice_index = sound_playback_choose_preempted_voice(sound_index, count, indices);
			long stopped_sound = voice_index == NONE ? sound_index : ((s_looping_voice_view *)g_sound_voices)[voice_index].sound_index;
			if (stopped_sound != NONE)
			{
				sound_playback_stop(stopped_sound, reason);
				result = stopped_sound == sound_index;
			}
		}
	}
	track->playback_phase = track->next_state;
	return result;
}

long sound_playback_start(long definition_index, s_looping_detail_request *request, long *reason);

// Gain and detail sounds follow the sound clock. Only a source update drops stale loops
// and selects new pitch ranges.
// @retail 0x21b0e0
void looping_sounds_update(bool update)
{
	long index = next_sound_datum(LOOPING_SOUNDS, NONE);
	while (index != NONE)
	{
		s_looping_sound_instance *sound = (s_looping_sound_instance *)LOOPING_SOUNDS->data + (index & 0xffff);
		if (update && sound->update_phase != *((byte *)g_sound_system_globals + 0x7f) &&
			(!(sound->flags & 2) || sound->playing_sound_count == 0))
		{
			looping_sound_remove_datum(index);
		}
		else
		{
			looping_sound_definition *definition = (looping_sound_definition *)g_tag_instances[sound->definition_index & 0xffff].bytes;
			for (long track_index = 0; track_index < definition->track_count; ++track_index)
			{
				looping_sound_track_definition *track_definition = &definition->tracks[track_index];
				s_looping_track_state *track = (s_looping_track_state *)sound->track_storage + track_index;
				track->completed_count = 0;
				if (sound->state == 2)
					continue;
				if (track->sound_index != NONE)
				{
					s_looping_track_sound *playing = track_sound_get(g_sound_sources, track->sound_index);
					s_looping_playback_definition *playback = (s_looping_playback_definition *)g_tag_instances[playing->definition_index & 0xffff].bytes;
					s_looping_sound_class *sound_class = &((s_looping_sound_tables *)g_sound_globals_definition)->classes[playback->sound_class];
					if (!(fabs(sound_class->gain_change_rate) < 0.0001f))
					{
						real step = ((s_looping_sound_system *)g_sound_system_globals)->elapsed_time * sound_class->gain_change_rate;
						sound_apply_limited_delta(&track->gain, sound->source.scale - track->gain, step);
					}
					else
						track->gain = sound->source.scale;
				}
				if (update && track->sound_index != NONE)
				{
					s_looping_track_sound *playing = track_sound_get(g_sound_sources, track->sound_index);
					long definition_index = playing->definition_index;
					s_looping_playback_definition *playback = (s_looping_playback_definition *)g_tag_instances[definition_index & 0xffff].bytes;
					s_short_bounds *pitch_bounds = &((s_looping_sound_tables *)g_sound_globals_definition)->pitch_modifiers[playback->playback_index].pitch_bounds;
					real lower = (real)pitch_bounds->lower;
					real pitch = (((real)pitch_bounds->upper - lower) * track->gain + playing->pitch) + lower;
					c_synchronized_sound_group *controller = controller_get(sound->controller_index);
					if (controller->definition_index == NONE)
						random_next(&controller->generator_state);
					dword seed = controller->generator_state;
					short previous_pitch_range = playing->pitch_range_index;
					short selected = sound_definition_choose_pitch_range(playback, previous_pitch_range, pitch);
					// Bit 13 allows all matching pitch ranges to play at once.
					if (playback->flags & 0x2000)
					{
						long sounds[9];
						dword active_mask = 0;
						memset(sounds, NONE, sizeof(sounds));
						long gains[9] = { 0xc2800000, 0xc2800000, 0xc2800000, 0xc2800000, 0xc2800000, 0xc2800000, 0xc2800000, 0xc2800000, 0xc2800000 };
						s_track_sound_iterator iterator;
						long current;
						track_sound_iterator_new(&iterator, track->sound_index);
						while ((current = track_sound_iterator_next(&iterator)) != NONE)
						{
							s_looping_track_sound *entry = track_sound_get(g_sound_sources, current);
							if (entry->definition_index == definition_index && entry->state == 2)
								sounds[entry->pitch_range_index] = current;
						}
						for (long i = 0, count = playback->pitch_range_count; i < count; ++i)
						{
							s_permutation_set *set = &g_sound_globals_definition->sets[playback->pitch_range_base + i];
							short const *range = &((s_looping_pitch_tables *)g_sound_globals_definition)->bounds[*(short *)((byte *)set + 2)].minimum;
							gains[i] = looping_sound_pitch_attenuation(playback, set, pitch);
							real clamped = pitch < (real)range[0] ? (real)range[0] :
								pitch > (real)range[1] ? (real)range[1] : pitch;
							if (clamped == pitch)
								active_mask |= 1 << i;
						}
						for (long i = 0, count = playback->pitch_range_count; i < count; ++i)
						{
							if (!(active_mask & (1 << i)) && sounds[i] != NONE)
							{
								sound_playback_stop(sounds[i], 8);
								sounds[i] = NONE;
							}
							if ((active_mask & (1 << i)) && sounds[i] == NONE)
							{
								long created = looping_sound_track_start_sound(index, definition_index, i, (short)track_index, 2, &seed);
								if (created != NONE)
								{
									if (selected == i)
										track->sound_index = created;
									track_sound_get(g_sound_sources, created)->track_value = 0xc2800000;
									sounds[i] = created;
								}
							}
							long sound_index = sounds[i];
							if (sound_index != NONE)
							{
								s_looping_track_sound *entry = track_sound_get(g_sound_sources, sound_index);
								long gain_bits = gains[i];
								real gain = *(real *)&track_definition->base_gain + *(real *)&gain_bits;
								track_sound_get(g_sound_sources, sounds[i])->track_value = *(dword *)&gain;
								entry->loop.unknown07 = NONE;
							}
						}
					}
					else if (selected != previous_pitch_range)
					{
						long replacement = looping_sound_find_sound(playing->looping_sound_index, playing->definition_index, selected, (short)track_index);
						if (replacement == NONE)
							replacement = looping_sound_track_start_sound(playing->looping_sound_index, playing->definition_index, selected, (short)track_index, 2, &seed);
						if (replacement != NONE)
						{
							track_sound_get(g_sound_sources, replacement)->pitch = playing->pitch;
							sound_playbacks_crossfade(1, replacement, track->sound_index, 0.75f);
							track->sound_index = replacement;
						}
					}
				}
			}
			if (sound->state != 2 && !(sound->flags & 4))
			{
				for (long i = 0; i < definition->detail_sound_count; ++i)
				{
					s_looping_detail_definition *detail = &definition->detail_sounds[i];
					if (detail->sound_definition_index != NONE && sound->detail_sound_times[i] < ((s_looping_sound_system *)g_sound_system_globals)->time &&
						(!(detail->flags & 1) || !(sound->flags & 1)) && (!(detail->flags & 2) || (sound->flags & 1)))
					{
						s_looping_detail_request request;
						*(word *)&request.source = 0;
						if (looping_sound_prepare_detail(detail, index, &request))
						{
							long reason;
							// A random skip (reason 1) also starts a new delay.
							if (sound_playback_start(detail->sound_definition_index, &request, &reason) != NONE || reason == 1)
							{
								real delay = random_real_between(&g_random_seeds->seed, __FILE__, __LINE__, detail->period_lower, detail->period_upper);
								sound->detail_sound_times[i] = (long)((double)(delay * 1000.f) + ((s_looping_sound_system *)g_sound_system_globals)->time);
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

/* The channel has 0x30 bytes of basic settings followed by 0x448 bytes of effect and impulse
   state. The two parts are cleared separately to match the original's code. */
struct s_looping_effect_playback
{
	byte data[0x420];
};

struct s_looping_impulse_parameters
{
	short type;
	short index;
	real lower;
	real upper;
	long identifier;
};

struct s_looping_channel_effects
{
	dword flags;
	short effect;
	byte unknown06[0x18 - 6];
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
		byte unknown10[0x2c - 0x10];
		long controller_index;
	};
	s_looping_channel_effects effects;
};

struct s_looping_channel_spatialization
{
	byte unknown00[0x14];
	real doppler_scale;
	byte unknown18[0x38 - 0x18];
};

struct s_effect_inputs
{
	real values[4];
	vector3f direction;
};
struct s_sound_playback_effects;
void sound_playback_build_effects(long tag_index, long handle, s_effect_inputs const *inputs, s_sound_playback_effects *effects);
void sound_effect_get_impulse_parameters(long tag_index, long handle, s_looping_impulse_parameters *parameters);

struct s_channel_class_flags
{
	byte unknown00[0xa];
	word bit0 : 1;
	word uses_direct_speaker_bins : 1;
	word bit2 : 1;
	word uses_equal_front_levels : 1;
	word unknown_bits : 5;
	word uses_unity_send_gain : 1;
	word remaining : 6;
	byte unknown0c[0x40];
	char mode;
};

static inline void mask_bits_assign(dword *flags, dword mask, bool value)
{
	if (value) *flags |= mask;
	else *flags &= ~mask;
}

// The sound class sets the speaker routing. A shared loop supplies its own four speaker gains.
// The effect takes the sound's age in whole seconds along with its scale and direction.
// @retail 0x12a1b0
void sound_voice_build_channel_properties(short voice_index, s_looping_track_sound *sound, s_looping_channel_spatialization const *spatialization, s_looping_channel_properties *properties)
{
	long definition_index = sound->definition_index;
	s_looping_voice_view *voice = &((s_looping_voice_view *)g_sound_voices)[voice_index];
	s_sound_definition *definition = sound_definition_get(definition_index);
	s_channel_class_flags *sound_class = (s_channel_class_flags *)sound_class_definition_get(definition->promotion_index);
	byte *output = (byte *)properties;
	byte const *spatial = (byte const *)spatialization;
	properties->format = (char)definition->sample_rate_index;
	*(short *)(output + 0x10) = definition->promotion_index;
	*(short *)(output + 0x12) = sound->mixbin_index;
	*(short *)(output + 0x24) = *(short *)((byte *)voice + 0xe);
	*(long *)(output + 0x14) = *(long *)((byte *)sound_class_definition_get(definition->promotion_index) + 0x10);
	*(long *)(output + 0x18) = *(long const *)(spatial + 8);
	*(long *)(output + 0x28) = *(long const *)(spatial + 4);
	*(long *)(output + 0x1c) = *(long const *)(spatial + 0xc);
	*(long *)(output + 0x20) = *(long const *)(spatial + 0x10);
	bool flag = (bool)(((byte)sound->sound_class >> 3) & 1);
	if (TEST_FIELD_BIT(sound_class->uses_equal_front_levels)) properties->effects.flags |= 2;
	else properties->effects.flags &= ~2;
	if (TEST_FIELD_BIT(sound_class->uses_direct_speaker_bins)) properties->effects.flags |= 8;
	else properties->effects.flags &= ~8;
	if (sound_class->mode == 1) properties->effects.flags |= 0x10;
	else properties->effects.flags &= ~0x10;
	mask_bits_assign(&properties->effects.flags, 4, TEST_FIELD_BIT(sound_class->uses_direct_speaker_bins) || flag);
	if (TEST_FIELD_BIT(sound_class->uses_unity_send_gain)) properties->effects.flags |= 0x40;
	else properties->effects.flags &= ~0x40;
	if (*spatial & 0x10)
	{
		properties->effects.flags |= 0x20;
		memcpy(output + 0x38, spatial + 0x28, 0x10);
	}
	if (*(short *)(output + 0x12) != NONE)
		properties->effects.flags |= 1;
	s_effect_inputs inputs;
	inputs.values[0] = 0.0f;
	inputs.values[1] = (real)((((s_looping_sound_system *)g_sound_system_globals)->time - sound->time) / 1000);
	inputs.values[2] = *(real *)((byte *)sound + 0x1c);
	inputs.values[3] = *(real const *)(spatial + 0x18);
	inputs.direction = *(vector3f const *)(spatial + 0x1c);
	sound_playback_build_effects(definition_index, *(long *)sound->platform_playback_index, &inputs, (s_sound_playback_effects *)&properties->effects.playback);
	sound_effect_get_impulse_parameters(definition_index, *(long *)sound->platform_playback_index, &properties->effects.impulse);
	*(dword *)(output + 0x48) = sound->effect_generator_state;
	real scale;
	if (*((byte *)sound + 0x19) & 1)
		scale = (real)(sqrt(1.0f - *(real const *)(spatial + 0x18)) * *(real *)((byte *)sound + 0x1c));
	else
		scale = *(real *)((byte *)sound + 0x1c);
	*(real *)(output + 0x4c) = scale;
}

struct s_looping_driver_channel
{
	byte unknown00[0xd];
	signed char state : 3;
	byte unknown0d : 5;
	byte unknown0e[0x34 - 0xe];
};

struct s_looping_permutation
{
	byte unknown00[4];
	char gain;
	byte unknown05[7];
	short first_chunk;
	short chunk_count;
};

struct s_looping_chunk
{
	byte unknown00[4];
	dword unknown04 : 31;
	dword transition_boundary : 1;
	byte unknown08[4];
};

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
	return &((s_looping_permutation *)g_sound_globals_definition->chances)[track_sound_pitch_range(playing)->first_index + playing->permutation_index];
}

struct s_unknown_5c;
struct s_sound_permutation;
struct s_permutation_group;
struct s_bink_sound_settings;
extern s_bink_sound_settings *g_sound_driver_globals;

s_unknown_5c *sound_class_by_index(short index);
long sound_permutation_next_chunk(s_permutation_group *group, short index);
void sound_voice_mark_last_chunk(short voice_index);
void sound_voice_queue_chunk(short voice_index, s_sound_permutation const *permutation, short chunk_index);
void sound_voice_build_channel_properties(short voice_index, s_looping_track_sound *sound, s_looping_channel_spatialization const *spatialization, s_looping_channel_properties *properties);
void sound_driver_channel_prepare(long channel_index, s_looping_channel_properties const *properties, s_looping_effect_playback const *effects);
void __stdcall sound_driver_trigger_impulse(s_looping_impulse_parameters const *parameters);
void sound_driver_channel_update(long channel_index, s_looping_channel_properties const *properties, s_looping_effect_playback const *effects, bool force);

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
	looping_sound_definition *definition = (looping_sound_definition *)g_tag_instances[sound->definition_index & 0xffff].bytes;
	looping_sound_track_definition *track_definition = &definition->tracks[playing->loop.track_index];
	c_synchronized_sound_group *controller = controller_get(sound->controller_index);
	// The scale and track gain are read before clearing the settings to match the original's code.
	real scale = playing->source.scale;
	s_short_bounds *pitch_bounds = &((s_looping_sound_tables *)g_sound_globals_definition)->pitch_modifiers[playback->playback_index].pitch_bounds;
	real lower = (real)pitch_bounds->lower;
	real pitch = ((real)pitch_bounds->upper - lower) * track->gain + playing->pitch + lower;
	s_decibels track_value = *(s_decibels *)&playing->track_value;
	bool primary = track->sound_index == sound_index;
	s_looping_channel_properties properties = {{0}, {0}};
	s_decibels gain_sum = *(s_decibels *)&playing->source.gain + (track_value + *(s_decibels *)&gain);
	properties.gain_bits = sound_definition_get_gain(playback, *(long *)&gain_sum, scale);
	properties.effects.effect = *(short *)((byte *)track_definition + 0x3c);
	if (properties.effects.effect)
		properties.effects.flags |= 1;
	properties.controller_index = definition->flags & 0x20 ? sound->controller_index : NONE;
	s_looping_pitch_bounds *bounds = &((s_looping_pitch_tables *)g_sound_globals_definition)->bounds[*(short *)((byte *)permutation_set + 2)];
	properties.pitch = pitch - (real)bounds->natural_pitch;
	if (playing->sound_class & 2)
	{
		// Sounds in a group share the Doppler shift for this listener.
		byte const *promotion = (byte const *)sound_class_by_index((char)playback->promotion_and_format[0]);
		real doppler;
		if (sound->controller_index != NONE)
		{
			c_synchronized_sound_group *source_controller = controller_get(sound->controller_index);
			doppler = source_controller->definition_index != NONE ? source_controller->listener_values[playing->listener_index] : 0.f;
		}
		else
			doppler = sound_listener_get_doppler_pitch(playing->listener_index, &playing->source.spatial);
		properties.pitch += *(real const *)(promotion + 0x48) * spatialization->doppler_scale * doppler;
	}
	sound_voice_build_channel_properties(voice_index, playing, spatialization, &properties);
	if (!TEST_FIELD_BIT(playing->channel_initialized))
	{
		s_looping_permutation *permutation = &((s_looping_permutation *)g_sound_globals_definition->chances)[permutation_set->first_index + playing->permutation_index];
		*(real *)&properties.gain_bits += (real)permutation->gain;
		sound_driver_channel_prepare(((s_looping_voice_view *)g_sound_voices)[voice_index].channel_index, &properties, &properties.effects.playback);
		sound_driver_trigger_impulse(&properties.effects.impulse);
		sound_voice_queue_chunk(voice_index, (s_sound_permutation const *)permutation, playing->current_chunk_index);
		if (definition->flags & 0x20)
		{
			// The first queued chunk makes this voice ready for the group's synchronized start.
			char synch_count = NONE;
			if (controller->definition_index != NONE)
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
		if (playing->state == 2 || playing->state == 3 || playing->state == 1)
		{
			short channel = ((s_looping_voice_view *)g_sound_voices)[playing->channel_index].channel_index;
			short channel_state = ((s_looping_driver_channel *)g_sound_driver_globals)[channel].state;
			if (!TEST_FIELD_BIT(playing->transition_pending) &&
				(channel_state != 3 || (byte)looping_sound_track_has_next_sound(track, track_definition)))
			{
				dword *seed = &g_random_seeds->seed;
				if (definition->flags & 0x30)
					seed = primary ? &track->permutation_generator_state : &playing->loop.permutation_generator_state;
				short permutation_index = playing->permutation_index;
				long next_chunk;
				// The repeated permutation lookups match the original's code.
				if (track_sound_permutation(playing) && playing->current_chunk_index < track_sound_permutation(playing)->chunk_count - 1)
					next_chunk = playing->current_chunk_index + 1;
				else
					next_chunk = NONE;
				bool last_chunk = (short)next_chunk == NONE;
				if (!(playing->loop.flags & 1) && primary && (byte)looping_sound_track_has_next_sound(track, track_definition))
				{
					// A marked boundary can allow an early phase change.
					if (last_chunk || (looping_sound_track_transition_requires_stop(track) &&
						TEST_FIELD_BIT(((s_looping_chunk_tables *)g_sound_globals_definition)->chunks[track_sound_permutation(playing)->first_chunk + playing->current_chunk_index].transition_boundary)))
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
					if (!(definition->flags & 2))
					{
						dword permutations = primary ? looping_sound_get_permutations(playback, sound, definition, playing->loop.track_index, playing->pitch_range_index, false) : playing->loop.permutations;
						permutation_index = sound_choose_unused_permutation((s_set_ref *)playback, playing->pitch_range_index, &permutations, playing->permutation_index, seed, NULL, false);
						if (primary)
							looping_sound_set_permutations(sound, definition, playback, playing->loop.track_index, playing->pitch_range_index, permutations, permutation_index);
						else
							playing->loop.permutations = permutations;
						next_chunk = 0;
					}
					else
					{
						playing->state = 4;
						if (primary)
							sound->flags |= 8;
						// NONE marks the current chunk as the last one.
						permutation_index = NONE;
					}
				}
				if (permutation_index != NONE)
				{
					sound_playback_set_chunk(voice->sound_index, playing->definition_index, playing->pitch_range_index, (short)permutation_index, (short)next_chunk);
					playing->transition_pending = true;
				}
				else
				{
					word_flags_set(&playing->flags, 6, true);
					sound_voice_mark_last_chunk(voice_index);
				}
			}
prepare_chunk:
			// A pending transition survives until the data and the channel are both ready.
			if (TEST_FIELD_BIT(playing->transition_pending))
			{
				s_looping_permutation *permutation = &((s_looping_permutation *)g_sound_globals_definition->chances)[permutation_set->first_index + playing->permutation_index];
				s_looping_track_sound *voice_sound = track_sound_get(g_sound_sources, voice->sound_index);
				if ((byte)sound_playback_request_chunk(voice_sound) && channel_state != 3)
				{
					sound_voice_queue_chunk(voice_index, (s_sound_permutation const *)permutation, playing->current_chunk_index);
					playing->transition_pending = false;
					if (primary && !(byte)looping_sound_track_has_next_sound(track, track_definition) &&
						(short)sound_permutation_next_chunk((s_permutation_group *)permutation, playing->current_chunk_index) == NONE)
					{
						if (playing->state == 1)
							playing->state = 2;
						else if (playing->state == 3)
							playing->state = 4;
					}
				}
			}
		}
		else
		{
			word_flags_set(&playing->flags, 6, true);
			sound_voice_mark_last_chunk(voice_index);
		}
		s_looping_permutation *permutation = &((s_looping_permutation *)g_sound_globals_definition->chances)[permutation_set->first_index + playing->permutation_index];
		*(real *)&properties.gain_bits += (real)permutation->gain;
		sound_driver_channel_update(((s_looping_voice_view *)g_sound_voices)[voice_index].channel_index, &properties, &properties.effects.playback, false);
	}
	if (primary)
	{
		// Keep a copy of the track's choices in case another sound takes over as primary.
		playing->loop.permutation_generator_state = track->permutation_generator_state;
		playing->loop.permutations = track->permutations;
	}
}

struct s_sound_location_source;
void sound_source_get_position(s_sound_location_source const *source, long listener_index, point3f *position);
real sound_distance_get_gain(real minimum, real maximum, real distance);
point3f *matrix4x3_unapply_point(transform4x3f const *matrix, point3f const *point, point3f *out);
real vector3f_normalize_get_length(vector3f *vector);
void sound_get_four_speaker_gains(point3f const *direction, real *gains, bool linear);

struct s_looping_tag_reference
{
	long group;
	long index;
};

static inline bool looping_track_state_is_alternate(long state)
{
	return ((1 << state) & 0x58) != 0;
}

// State 0 starts a loop, 1 continues it and 2 requests a stop. A stop can take several
// updates while the tracks play their endings or fade out. A true result tells the source
// it can stop updating this loop.
// @retail 0x21a250
bool looping_sound_start_or_continue(long definition_index, dword sound_flags, long identifier, long controller_definition_index,
	s_sound_source_location *source, long state, dword flags, real fade_duration)
{
	bool result = state == 2;
	if (definition_index != NONE)
	{
		bool alternate = (flags & 1) != 0;
		if (looping_sound_system_available())
		{
			looping_sound_definition *definition = (looping_sound_definition *)g_tag_instances[definition_index & 0xffff].bytes;
			// Bit 7 lets spatial sources with this tag contribute to a single loop.
			// Its identifier is the tag index with the bits in 0x6000 set.
			bool shared = source->audible && (definition->flags & 0x80);
			long group_identifier = shared ? definition_index | 0x6000 : identifier;
			long looping_sound_index = looping_sound_index_of_owner(definition_index, group_identifier);
			bool created = false;
			result = true;
			if (looping_sound_index != NONE)
			{
				// Detached sources can repeat a start request without replaying the intro.
				if ((flags & 0x10) && state == 0)
					state = 1;
			}
			else if ((1 << state) & 3)
			{
				looping_sound_index = looping_sound_create_instance(definition_index, (short)sound_flags, group_identifier, controller_definition_index);
				created = true;
				/* The repeated check of the new index matches the original's code. */
				if (looping_sound_index == NONE)
					result = false;
			}
			else
				goto done;
			if (looping_sound_index != NONE)
			{
				s_looping_sound_instance *sound = (s_looping_sound_instance *)LOOPING_SOUNDS->data + (looping_sound_index & 0xffff);
				sound->sound_class = (short)sound_flags;
				if (!TEST_FIELD_BIT(source->has_no_position))
					sound->source = *source;
				looping_sound_inspect_ranges(definition_index, &sound->source);
				if (shared)
				{
					// Speaker gains accumulate over one source update.
					if (sound->update_phase != *((byte *)g_sound_system_globals + 0x7f))
					{
						for (short i = 0; i < 4; i++)
							sound->listener_gains[i] = 0.0f;
					}
					real maximum = TEST_FIELD_BIT(sound->source.override_maximum_distance) ? ((s_looping_source_tail *)sound->source.spatial_overrides)->maximum_distance :
						definition->maximum_distance;
					real distance;
					long listener_index = sound_source_find_listener(&sound->source, maximum, &distance);
					if (listener_index != NONE)
					{
						real minimum = TEST_FIELD_BIT(sound->source.override_minimum_distance) ? ((s_looping_source_tail *)sound->source.spatial_overrides)->minimum_distance :
							definition->minimum_distance;
						if (!(minimum > 0.001f))
							minimum = 0.001f;
						real gain = sound_distance_get_gain(minimum, maximum, distance);
						point3f position;
						real gains[4];
						sound_source_get_position((s_sound_location_source const *)&sound->source, listener_index, &position);
						if (sound->source.audible == 1)
							matrix4x3_unapply_point((transform4x3f const *)((byte *)g_sound_system_globals + 0x90 + listener_index * 0x48), &position, &position);
						if (distance > minimum)
							vector3f_normalize_get_length((vector3f *)&position);
						sound_get_four_speaker_gains(&position, gains, true);
						real scale = 1.0f;
						real sum = 0.0f;
						// The reversed loop tests match the original's code.
						for (long i = 0; 4 > i; i++)
						{
							real value = gains[i] * gain;
							sum += value * value;
						}
						// A loud source scales down by the full sum of squared gains.
						if (sum > 1.0f)
							scale = 1.0f / sum;
						for (long i = 0; 4 > i; i++)
							sound->listener_gains[i] += gains[i] * scale * gain;
					}
					// A shared loop has no single source velocity for the Doppler shift.
					sound->sound_class &= ~2;
				}
				sound->update_phase = *((byte *)g_sound_system_globals + 0x7f);
				if ((state == 2 || (sound->flags & 8)) && sound->playing_sound_count == 0)
					looping_sound_remove_datum(looping_sound_index);
				else
				{
					result = false;
					for (long track_index = 0; track_index < definition->track_count; track_index++)
					{
						looping_sound_track_definition *track_definition = &definition->tracks[track_index];
						s_looping_track_state *track = (s_looping_track_state *)sound->track_storage + track_index;
						/* Indirect writes here match the original's code. */
						char *state_byte = &track->playback_phase;
						dword *seed = &g_random_seeds->seed;
						if (definition->flags & 0x30)
							seed = &track->permutation_generator_state;
						bool use_alternate = alternate;
						if (track_definition->alternate_start_sound_index == NONE && track_definition->alternate_loop_sound_index == NONE &&
							track_definition->alternate_end_sound_index == NONE && track_definition->alternate_transition_sound_index == NONE &&
							!(track_definition->flags & 0x14))
							use_alternate = false;
						if (created)
						{
							track->gain = sound->source.scale;
							track->completed_count = 0;
						}
						if (created || track->sound_index == NONE)
						{
							track->sound_index = NONE;
							track->next_state = track->playback_phase = use_alternate ? 3 : 0;
						}
						if (state == 0 && track_definition->start_sound_index != NONE)
						{
							// Bit 0 lets the intro overlap the main loop.
							long start_sound_index = track_definition->start_sound_index;
							long previous = looping_sound_find_sound(looping_sound_index, track_definition->end_sound_index, NONE, (short)track_index);
							if (!(track_definition->flags & 1))
								track->sound_index = looping_sound_track_start_sound(looping_sound_index, start_sound_index, NONE, (short)track_index, 1, seed);
							else
							{
								looping_sound_track_start_sound(looping_sound_index, start_sound_index, NONE, (short)track_index, 0, seed);
								if (previous != NONE)
									sound_playbacks_crossfade(1, NONE, previous, track_definition->fade_in_duration);
								looping_sound_fade_in(track->sound_index, 1, track_definition->fade_in_duration);
							}
							*state_byte = 0;
							track->next_state = track->playback_phase;
						}
						if (state != 2 && !(sound->flags & 8))
						{
							long next_sound_index = NONE;
							long transition_sound_index = NONE;
							// Masked phases play over the main track.
							dword interrupt_mask = 0;
							mask_bits_assign(&interrupt_mask, 1, TEST_FIELD_BIT((track_definition->flags >> 0) & 1));
							mask_bits_assign(&interrupt_mask, 4, TEST_FIELD_BIT((track_definition->flags >> 1) & 1));
							mask_bits_assign(&interrupt_mask, 0x40, TEST_FIELD_BIT((track_definition->flags >> 1) & 1));
							mask_bits_assign(&interrupt_mask, 8, TEST_FIELD_BIT((track_definition->flags >> 2) & 1));
							mask_bits_assign(&interrupt_mask, 0x20, TEST_FIELD_BIT((track_definition->flags >> 2) & 1));
							if (!(byte)looping_sound_track_has_next_sound(track, track_definition) ||
								use_alternate != looping_track_state_is_alternate(track->playback_phase))
							{
								long current = track->playback_phase;
								long next = use_alternate ? g_looping_sound_alternate_transition_table[current] : g_looping_sound_normal_transition_table[current];
								// Skip phases with no sound.
								while (next != current)
								{
									long offset = g_looping_sound_reference_offset_table[next];
									s_looping_tag_reference const *reference = offset == NONE ? NULL :
										(s_looping_tag_reference const *)((byte const *)track_definition + offset);
									if (reference && reference->index != NONE)
									{
										if (!(interrupt_mask & (1 << next)))
										{
											next_sound_index = reference->index;
											break;
										}
										transition_sound_index = reference->index;
									}
									current = next;
									next = use_alternate ? g_looping_sound_alternate_transition_table[current] : g_looping_sound_normal_transition_table[current];
								}
								track->next_state = (char)next;
								if (transition_sound_index != NONE)
									looping_sound_track_start_sound(looping_sound_index, transition_sound_index, NONE, (short)track_index, 0, seed);
							}
							if (next_sound_index != NONE || use_alternate != looping_track_state_is_alternate(track->playback_phase))
							{
								bool overlap = state == 0 && (track_definition->flags & 1);
								if (track->sound_index != NONE && !overlap)
								{
									if (track_sound_get(g_sound_sources, track->sound_index)->definition_index != next_sound_index &&
										use_alternate != looping_track_state_is_alternate(track->playback_phase) && (track_definition->flags & 4))
									{
										long new_sound_index = next_sound_index != NONE ?
											looping_sound_track_find_or_start_sound(looping_sound_index, next_sound_index, NONE, (short)track_index, 2, seed) : NONE;
										if (next_sound_index == NONE || new_sound_index != NONE)
										{
											sound_playbacks_crossfade(1, new_sound_index, track->sound_index, track_definition->crossfade_duration);
											track->sound_index = new_sound_index;
											*state_byte = use_alternate ? 4 : 1;
											track->next_state = track->playback_phase;
										}
									}
								}
								else if (next_sound_index != NONE)
								{
									s_looping_sound_tables *tables = (s_looping_sound_tables *)g_sound_globals_definition;
									s_looping_playback_definition *playback = (s_looping_playback_definition *)g_tag_instances[next_sound_index & 0xffff].bytes;
									s_looping_sound_class *sound_class = &tables->classes[playback->sound_class];
									s_short_bounds *bounds = &tables->pitch_modifiers[playback->playback_index].pitch_bounds;
									real lower = (real)bounds->lower;
									real pitch = ((real)bounds->upper - lower) * track->gain + (real)sound_class->pitch + lower;
									short pitch_range_index = sound_definition_choose_pitch_range(playback, NONE, pitch);
									long new_sound_index = looping_sound_track_find_or_start_sound(looping_sound_index, next_sound_index, pitch_range_index, (short)track_index, 2, seed);
									if (new_sound_index != NONE)
									{
										if (state == 0)
										{
											if (track_definition->flags & 1)
												sound_playbacks_crossfade(1, new_sound_index, NONE, track_definition->fade_in_duration);
										}
										else
											sound_playbacks_crossfade(1, new_sound_index, NONE, 0.5f);
										track->sound_index = new_sound_index;
										track->playback_phase = track->next_state;
									}
								}
							}
						}
						else if (sound->state != 2)
						{
							// A fade in seconds overrides the usual ending.
							if (fade_duration != 0.0f)
							{
								if (track->sound_index != NONE)
									looping_sound_fade_out(fade_duration, track->sound_index);
							}
							else
							{
								bool alternate_end = looping_track_state_is_alternate(track->playback_phase) &&
									((track_definition->flags & 0x10) || track_definition->alternate_end_sound_index != NONE);
								bool interrupt = alternate_end ? TEST_FIELD_BIT((track_definition->flags >> 4) & 1) :
									TEST_FIELD_BIT((track_definition->flags >> 1) & 1);
								long end_sound_index = alternate_end ? track_definition->alternate_end_sound_index :
									track_definition->end_sound_index;
								if (track->sound_index != NONE && (interrupt || (end_sound_index == NONE && !(definition->flags & 2))))
									looping_sound_fade_out(looping_track_state_is_alternate(track->playback_phase) && (track_definition->flags & 0x10) ?
										track_definition->alternate_fade_out_duration : track_definition->fade_out_duration, track->sound_index);
								if (end_sound_index != NONE)
								{
									// An interrupt lets the ending
									// play on a separate voice.
									if (interrupt)
										looping_sound_track_start_sound(looping_sound_index, end_sound_index, NONE, (short)track_index, 0, seed);
									else if (track->sound_index != NONE)
									{
										s_looping_track_sound *playing = track_sound_get(g_sound_sources, track->sound_index);
										if (playing->channel_index != NONE)
										{
											track->next_state = alternate_end ? 6 : 2;
											playing->state = 3;
										}
									}
								}
							}
						}
					}
					s_sound_source_location *loop_source = &sound->source;
					if (sound->playing_sound_count == 0 && sound_source_find_listener(loop_source, TEST_FIELD_BIT(loop_source->override_maximum_distance) ?
							((s_looping_source_tail *)loop_source->spatial_overrides)->maximum_distance :
							((looping_sound_definition *)g_tag_instances[sound->definition_index & 0xffff].bytes)->maximum_distance, NULL) == NONE)
						looping_sound_remove_datum(looping_sound_index);
					else
					{
						byte_flags_set(&sound->flags, 0, alternate);
						byte_flags_set(&sound->flags, 1, TEST_FIELD_BIT((flags >> 1) & 1));
						byte_flags_set(&sound->flags, 2, TEST_FIELD_BIT((flags >> 2) & 1));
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
