// @flags /O2 /Ob1 /arch:SSE /Gr
#include "pool_storage.h"
/* UNKNOWN_12A1B0.CPP: controllers and looping playback. */

#include "unknown_11c920.h"
#include "normalize3d.h"
#include "vector_angles.h"
#include "data_array.h"
#include "local_cameras.h"
#include "sound_sources.h"
#include "crc.h"
#include "unknown_218ac0.h"
#include "unknown_221810.h"
#include "unknown_21e230.h"
#include "unknown_124f90.h"
#include "vector_products.h"
#include "bit_vector.h"
#include <string.h>
#include <math.h>

class c_class_219e90
{
public:
	short salt;
	byte reference_count : 7;
	byte source_updated : 1;
	byte synch_count : 7;
	byte synch_playback : 1;
	long definition_index;
	dword field_8_4;
	real listener_values[4];

	void initialize(long definition_index, dword field_8_4, bool source_updated);
	void function_219f60(long count);
	void function_219ed0(s_type_99c531 const *source, bool source_updated);
	inline char function_xfd77ec(void) { return ++reference_count; }
};

struct s_type_5ef569
{
	short salt;
	short sound_class;
	long definition_index;
	long identifier;
	s_type_99c531 source;
	byte flags;
	byte playing_sound_count;
	byte state;
	byte update_phase;
	long controller_index;
	long detail_sound_times[12];
	byte track_storage[0xc4 - 0x88];
	real listener_gains[4];
};

/* These globals are owned by unknown_124f90.cpp. */
extern void *g_51ebd8;
extern void *g_51ebdc;
extern void *g_502110;

#define CONTROLLERS ((s_record_pool *)g_51ebd8)
#define LOOPING_SOUNDS ((s_record_pool *)g_502110)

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
	s_looping_sound_system *system = (s_looping_sound_system *)g_4e6380;
	return system->initialized && system->hardware_available && system->enabled;
}

static inline c_class_219e90 *controller_get(long index)
{
	c_class_219e90 *result = (c_class_219e90 *)g_51ebdc;
	if (index != NONE)
		result = (c_class_219e90 *)CONTROLLERS->data + (index & 0xffff);
	return result;
}

static inline long next_sound_datum(s_record_pool *data, long index)
{
	long start = index == NONE ? 0 : (index & 0xffff) + 1;
	return data_datum_index(data, function_16bc00(data, start));
}

// @retail 0x2198f0
c_class_219e90 *function_2198f0(long index)
{
	return controller_get(index);
}

// @retail 0x219910
c_class_219e90 *looping_sound_controller_try_and_get(long index)
{
	c_class_219e90 *result = (c_class_219e90 *)g_51ebdc;
	if (index != NONE)
		result = (c_class_219e90 *)datum_get_inlined(CONTROLLERS, index);
	return result;
}

// @retail 0x219960
long function_219960(long definition_index)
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
		result = function_219960(definition_index);
		if (result != NONE)
			((c_class_219e90 *)CONTROLLERS->data)[result & 0xffff].function_xfd77ec();
	}
	return result;
}

// @retail 0x219c80
inline void looping_sound_controller_release(long index)
{
	if (index != NONE)
	{
		c_class_219e90 *controller = (c_class_219e90 *)CONTROLLERS->data + (index & 0xffff);
		if (--controller->reference_count == 0)
			record_pool_release(CONTROLLERS, index);
	}
}

// @retail 0x219cc0
void looping_sound_controllers_update(void)
{
	s_record_pool *data = CONTROLLERS;
	long index = next_sound_datum(data, NONE);
	while (index != NONE)
	{
		c_class_219e90 *controller = controller_get(index);
		controller->field_8_4 = controller->field_8_4 * 1664525 + 1013904223;
		long start = index == NONE ? 0 : (index & 0xffff) + 1;
		index = data_datum_index(data, data_next_absolute_index_inlined(data, start));
	}
}

static inline void controller_initialize(c_class_219e90 *controller, long definition_index, dword field_8_4, bool source_updated)
{
	controller->definition_index = definition_index;
	controller->field_8_4 = field_8_4;
	controller->source_updated = !source_updated;
	controller->synch_count = 0;
	controller->synch_playback = true;
	memset(controller->listener_values, 0, sizeof(controller->listener_values));
}

// @retail 0x219e90
void c_class_219e90::initialize(long definition_index, dword field_8_4, bool source_updated)
{
	controller_initialize(this, definition_index, field_8_4, source_updated);
}

// @retail 0x219f60
void c_class_219e90::function_219f60(long count)
{
	if (definition_index != NONE)
		synch_count += count;
}

s_record_pool *function_11cc20(long maximum_count, const char *name, long size);

// @retail 0x21a0c0
bool function_21a0c0(void)
{
	g_502110 = function_11cc20(128, "looping sounds", sizeof(s_type_5ef569));
	if (g_502110)
	{
		LOOPING_SOUNDS->valid = true;
		record_pool_release_all(LOOPING_SOUNDS);
	}
	return g_502110 != NULL;
}

// @retail 0x21b070
void function_21b070(long index)
{
	s_type_5ef569 *sound = (s_type_5ef569 *)LOOPING_SOUNDS->data + (index & 0xffff);
	looping_sound_controller_release(sound->controller_index);
	record_pool_release(LOOPING_SOUNDS, index);
}

/* Dispose the looping sounds from the old map; retain the shared declaration. */
// @retail 0x21a1e0
void function_21a1e0(void)
{
	s_record_pool *data = LOOPING_SOUNDS;
	if (data)
	{
		s_record_pool_iterator iterator = { data, NONE, NONE };
		while (data_iterator_next_inlined(&iterator))
		{
			function_21b070(iterator.datum_index);
		}
	}
}

/* Existing helpers retain their upstream declarations. */
dword function_1462b0(void);
long players_first_active_local_player(void);
long function_14de10(long index);
real function_12a9d0(long listener_index, s_sound_position const *position);
void __stdcall function_21f430(long controller_index);


// @retail 0x219a90
long function_219a90(long definition_index)
{
	s_looping_sound_system *system = (s_looping_sound_system *)g_4e6380;
	long result = NONE;
	if (system->initialized && system->hardware_available && system->enabled && definition_index != NONE)
	{
		result = function_219960(definition_index);
		if (result == NONE)
			result = record_pool_allocate(CONTROLLERS);
		if (result != NONE)
		{
			c_class_219e90 *controller = (c_class_219e90 *)g_51ebdc;
			if (result != NONE)
				controller = (c_class_219e90 *)CONTROLLERS->data + (result & 0xffff);
			if (controller->function_xfd77ec() == 1)
				controller->initialize(definition_index, function_1462b0(), system->source_update_phase);
		}
	}
	return result;
}

// @retail 0x219b40
bool looping_sound_controllers_initialize(void)
{
	g_51ebd8 = function_11cc20(64, "sound playback controllers", sizeof(c_class_219e90));
	byte *top = (byte *)(g_510804_pool_size + g_510800_pool_base);
	byte *memory = (byte *)(((dword)top + 3) & ~3);
	long aligned_size = (memory - top) + sizeof(c_class_219e90);
	g_510804_pool_size += aligned_size;
	function_163ba0(&g_510808_pool_checksum, &aligned_size, sizeof(aligned_size));
	g_51ebdc = memory;
	if (g_51ebd8 && g_51ebdc)
	{
		CONTROLLERS->valid = true;
		record_pool_release_all(CONTROLLERS);
		byte phase = *((byte *)g_4e6380 + 0x7f);
		dword seed = function_1462b0();
		c_class_219e90 *controller = (c_class_219e90 *)g_51ebdc;
		controller->definition_index = NONE;
		controller->field_8_4 = seed;
		controller->source_updated = ~phase;
		controller->synch_count = 0;
		controller->synch_playback = true;
		memset(controller->listener_values, 0, sizeof(controller->listener_values));
	}
	return g_51ebd8 && g_51ebdc;
}

// @retail 0x219ed0
void c_class_219e90::function_219ed0(s_type_99c531 const *source, bool source_updated)
{
	if (definition_index != NONE && this->source_updated != source_updated)
	{
		if (source->audible == 1)
		{
			for (long index = players_first_active_local_player(); index != NONE; index = function_14de10(index))
				listener_values[index] = function_12a9d0(index, &source->spatial);
		}
		else
		{
			memset(listener_values, 0, sizeof(listener_values));
		}
		this->source_updated = source_updated;
	}
}

// @retail 0x219c30
void function_219c30(long definition_index, s_type_99c531 const *source)
{
	s_looping_sound_system *system = (s_looping_sound_system *)g_4e6380;
	if (system->initialized && system->hardware_available && system->enabled && definition_index != NONE)
	{
		long index = function_219960(definition_index);
		if (index != NONE)
		{
			c_class_219e90 *controller = looping_sound_controller_try_and_get(index);
			if (controller)
				controller->function_219ed0(source, system->source_update_phase);
		}
	}
}

// @retail 0x219d90
void looping_sound_controllers_synchronize(bool initial_playback)
{
	long index = next_sound_datum(CONTROLLERS, NONE);
	while (index != NONE)
	{
		c_class_219e90 *controller = controller_get(index);
		if (initial_playback ? (controller->synch_playback && controller->definition_index != NONE && controller->synch_count == 0) :
			(!controller->synch_playback && controller->definition_index != NONE && controller->synch_count == 0))
		{
			function_21f430(index);
			if (!initial_playback)
				controller->synch_playback = true;
		}
		long start = index == NONE ? 0 : (index & 0xffff) + 1;
		index = data_datum_index(CONTROLLERS, data_next_absolute_index_inlined(CONTROLLERS, start));
	}
}

void function_11bed0(s_location *location, point3f const *point);

// score 0 (was 77): matches retail. The body is 0x219d90's datum walk over LOOPING_SOUNDS. Retail calls 0x11bed0 here
// and our link expands it in the loop (148), so the call has a statement-level inline_depth pair, as matched 0x16f120
// has around its call to the same function. The maintainer ruled on it (2026-12-17) as an exception for this function
// only to DECOMPILING.md's rule against pragmas inside a body, as for 0x203bf0.
// @retail 0x21a100
void looping_sound_update_locations(void)
{
	s_record_pool *data = LOOPING_SOUNDS;
	long index = next_sound_datum(data, NONE);
	while (index != NONE)
	{
		s_type_5ef569 *sound = (s_type_5ef569 *)data->data + (index & 0xffff);
		if (sound->source.audible == 1)
		{
#pragma inline_depth(0)
			function_11bed0(&sound->source.spatial.location, &sound->source.spatial.position);
#pragma inline_depth()
		}
		long start = index == NONE ? 0 : (index & 0xffff) + 1;
		index = data_datum_index(data, data_next_absolute_index_inlined(data, start));
	}
}

/* Runtime track storage starts at +0x88. Keep the tail as a byte view until
   all of the retail array bounds have been recovered. */
struct s_type_06b94f
{
	long sound_index;
	dword permutations;
	dword field_8_4;
	char field_c_4;
	char next_state;
	byte completed_count;
	byte unknown0f;
	real gain;
	inline byte notify_completion(void) { return ++completed_count; }
};

struct s_type_a82d9f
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
	dword value08;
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
	s_type_a82d9f *detail_sounds;
};

/* A playing sound's list links are inside its loop state at +0x5c. */
struct s_looping_track_links
{
	long controller_index;
	char track_index;
	byte flags;
	char synch_state;
	char unknown07;
	dword field_8_4;
	dword permutations;
	long next_sound_index;
	long previous_sound_index;
};

struct s_looping_track_sound
{
	short salt;
	char state;
	byte unknown03;
	union
	{
		word flags;
		struct
		{
			word unknown04 : 3;
			word transition_pending : 1;
			word unknown04mid : 2;
			word stop_requested : 1;
			word looping : 1;
			word unknown04bit8 : 1;
			word channel_initialized : 1;
			word unknown04hi : 6;
		};
	};
	short sound_class;
	byte unknown08[4];
	long definition_index;
	long looping_sound_index;
	s_sound_source_callbacks const *callbacks;
	s_type_99c531 source;
	s_looping_track_links loop;
	byte unknown74[0x8c - 0x74];
	long time;
	real pitch;
	dword track_value;
	dword field_8_4;
	char pitch_range_index;
	char permutation_index;
	short current_chunk_index;
	byte priority;
	char listener_index;
	short chunk_index;
	char unknowna4;
	byte unknowna5[3];
	long handle;
	short channel_index;
	short fade_curve;
	long fade_gain_bits;
	long fade_start_time;
	long fade_end_time;
};

static inline s_type_06b94f *looping_track_get(long index, short track_index)
{
	s_type_5ef569 *sound = (s_type_5ef569 *)LOOPING_SOUNDS->data + (index & 0xffff);
	return (s_type_06b94f *)sound->track_storage + track_index;
}

static inline s_looping_track_sound *track_sound_get(s_record_pool *data, long index)
{
	return (s_looping_track_sound *)data->data + (index & 0xffff);
}

// @retail 0x21aeb0
long function_21aeb0(long definition_index, short sound_class, long identifier, long controller_definition_index)
{
	long result = NONE;
	if (looping_sound_system_available())
	{
		result = record_pool_allocate(LOOPING_SOUNDS);
		if (result == NONE)
			goto done;
		{
			s_type_5ef569 *sound = (s_type_5ef569 *)LOOPING_SOUNDS->data + (result & 0xffff);
			sound->sound_class = sound_class;
			sound->definition_index = definition_index;
			sound->identifier = identifier;
			sound->controller_index = function_219a90(controller_definition_index);
			sound->playing_sound_count = 0;
			sound->flags = 0;
			looping_sound_definition *definition = (looping_sound_definition *)g_4e3b44[definition_index & 0xffff].bytes;
			for (long i = 0; i < definition->detail_sound_count; i++)
			{
				s_type_a82d9f *detail = &definition->detail_sounds[i];
				real delay;
				if (detail->flags & 4)
					delay = 0;
				else
					delay = function_259d0(&g_4e7408->seed, __FILE__, __LINE__, detail->period_lower, detail->period_upper);
				sound->detail_sound_times[i] = (long)(delay * 1000.f + (real)((s_looping_sound_system *)g_4e6380)->time);
			}
			if (definition->flags & 0x30)
			{
				c_class_219e90 *controller = controller_get(sound->controller_index);
				s_type_06b94f *track = (s_type_06b94f *)sound->track_storage;
				for (long i = 0; i < definition->track_count; i++, track++)
				{
					if (controller->definition_index == NONE)
						random_next(&controller->field_8_4);
					track->field_8_4 = controller->field_8_4;
				}
			}
		}
	}
done:
	return result;
}

/* walks a track's ring of playing sounds once, from its first sound */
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
		s_looping_track_links *links = &track_sound_get(g_4e637c, iterator->index)->loop;
		iterator->index = links->next_sound_index;
		if (links->next_sound_index == iterator->first)
			iterator->index = NONE;
	}
	iterator->count++;
	return iterator->index;
}

// @retail 0x21b870
long looping_sound_find_sound(long looping_sound_index, long definition_index, long pitch_range_index, short track_index)
{
	s_track_sound_iterator iterator;
	long index;
	track_sound_iterator_new(&iterator, looping_track_get(looping_sound_index, track_index)->sound_index);
	while ((index = track_sound_iterator_next(&iterator)) != NONE)
	{
		s_looping_track_sound *sound = track_sound_get(g_4e637c, index);
		if (sound->definition_index == definition_index &&
			(pitch_range_index == NONE || sound->pitch_range_index == pitch_range_index))
			return index;
	}
	return NONE;
}

// @retail 0x21bc80
void looping_sound_link_sound(long looping_sound_index, short track_index, long sound_index)
{
	s_type_06b94f *track = looping_track_get(looping_sound_index, track_index);
	s_looping_track_links *sound = &track_sound_get(g_4e637c, sound_index)->loop;
	if (track->sound_index != NONE)
	{
		s_looping_track_links *first = &track_sound_get(g_4e637c, track->sound_index)->loop;
		sound->next_sound_index = first->next_sound_index;
		sound->previous_sound_index = track->sound_index;
		first->next_sound_index = sound_index;
		track_sound_get(g_4e637c, sound->next_sound_index)->loop.previous_sound_index = sound_index;
	}
}

// @retail 0x21cf80
long function_21cf80(long definition_index, long identifier)
{
	s_record_pool *data = LOOPING_SOUNDS;
	long index = next_sound_datum(data, NONE);
	while (index != NONE)
	{
		s_type_5ef569 *sound = (s_type_5ef569 *)data->data + (index & 0xffff);
		if (sound->definition_index == definition_index && sound->identifier == identifier)
			break;
		long start = index == NONE ? 0 : (index & 0xffff) + 1;
		index = data_datum_index(data, data_next_absolute_index_inlined(data, start));
	}
	return index;
}

// @retail 0x21bf00
bool __stdcall function_21bf00(long looping_sound_index, long definition_index, s_sound_marker const *marker, s_type_99c531 *source)
{
	bool result = false;
	s_type_5ef569 *sound = (s_type_5ef569 *)datum_get_inlined(LOOPING_SOUNDS, looping_sound_index);
	if (sound)
	{
		c_class_219e90 *controller = controller_get(sound->controller_index);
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

long const g_44a150[7] = { 1, 1, 2, 5, 5, 1, 6 };
long const g_44a16c[7] = { 3, 3, 2, 4, 4, 3, 6 };
long const g_44a188[7] = { 20, 28, 36, 64, 44, 72, 52 };

// @retail 0x21a050
inline long looping_sound_track_has_next_sound(s_type_06b94f const *track, looping_sound_track_definition const *definition)
{
	if (track->field_c_4 != track->next_state)
	{
		long offset = g_44a188[track->next_state];
		if (*(long const *)((byte const *)definition + offset + 4) != NONE)
			return true;
	}
	return false;
}

static inline bool looping_sound_track_transition_is_immediate(s_type_06b94f const *track)
{
	if ((1 << track->field_c_4) & 0x29)
	{
		if (g_44a16c[track->field_c_4] == track->next_state ||
			g_44a150[track->field_c_4] == track->next_state)
			return true;
	}
	return false;
}

// @retail 0x21a080
bool looping_sound_track_transition_requires_stop(s_type_06b94f const *track)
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
	word flag2 : 1;
	word flag3 : 1;
	word flag4 : 1;
	word flag5 : 1;
	word flag6 : 1;
	word flag7 : 1;
	word unknown : 8;
};

struct s_looping_source_tail
{
	long unknown30;
	real value34;
	real value38;
	short value3c;
	short value3e;
	long value40;
};

struct s_looping_spatialization
{
	dword flags;
	byte unknown04[0x24];
	long listener_gains[4]; /* decibels, as real bits */
};

long function_2197f0(real gain);
inline long function_1251e0(void const *definition, long gain_bits, real scale);
dword vector3d_compress(vector3f const *vector);

// @retail 0x21ac30
void __stdcall looping_sound_track_notify(long looping_sound_index, long definition_index, long sound_index, long arg_dc61a6)
{
	s_looping_track_sound *playing = track_sound_get(g_4e637c, sound_index);
	if (!TEST_FIELD_BIT(playing->looping) || playing->fade_start_time <= playing->fade_end_time)
	{
		s_type_5ef569 *sound = (s_type_5ef569 *)datum_get_inlined(LOOPING_SOUNDS, looping_sound_index);
		if (sound)
		{
			s_looping_track_links const *tracking = (s_looping_track_links const *)arg_dc61a6;
			byte *completed = &((s_type_06b94f *)sound->track_storage)[tracking->track_index].completed_count;
			++*completed;
		}
	}
}

// @retail 0x21acc0
bool __stdcall looping_sound_track_spatialize(long looping_sound_index, long definition_index, s_sound_source_view const *source, s_sound_spatialization_view *spatialization)
{
	bool result = false;
	s_type_5ef569 *sound = (s_type_5ef569 *)datum_get_inlined(LOOPING_SOUNDS, looping_sound_index);
	if (sound && sound->identifier == (sound->definition_index | 0x6000))
	{
		void const *definition = g_4e3b44[definition_index & 0xffff].bytes;
		s_looping_spatialization *output = (s_looping_spatialization *)spatialization;
		for (short i = 0; i < 4; ++i)
		{
			long gain_bits = function_2197f0(sound->listener_gains[i]);
			long value_bits = function_1251e0(definition, gain_bits, sound->source.scale);
			output->listener_gains[i] = decibels_add(sound->source.unknown08, value_bits);
		}
		output->flags |= 0x10;
		result = true;
	}
	return result;
}

// @retail 0x21adb0
void __stdcall looping_sound_track_stopped(long looping_sound_index, long sound_index, long unused)
{
	s_type_5ef569 *sound = (s_type_5ef569 *)datum_get_inlined(LOOPING_SOUNDS, looping_sound_index);
	s_looping_track_links *tracking = &track_sound_get(g_4e637c, sound_index)->loop;
	long track_index = tracking->track_index;
	long next = NONE;
	if (tracking->next_sound_index != sound_index)
	{
		s_looping_track_links *previous = &track_sound_get(g_4e637c, tracking->previous_sound_index)->loop;
		s_looping_track_links *following = &track_sound_get(g_4e637c, tracking->next_sound_index)->loop;
		previous->next_sound_index = tracking->next_sound_index;
		following->previous_sound_index = tracking->previous_sound_index;
		next = tracking->next_sound_index;
	}
	if (sound)
	{
		--sound->playing_sound_count;
		s_type_06b94f *track = (s_type_06b94f *)sound->track_storage + track_index;
		if (track->sound_index == sound_index)
			track->sound_index = next;
	}
	if (tracking->controller_index != NONE)
	{
		c_class_219e90 *controller = looping_sound_controller_try_and_get(tracking->controller_index);
		if (controller && tracking->synch_state == NONE && controller->definition_index != NONE)
		{
			controller->synch_count--;
			controller->synch_playback = false;
		}
	}
}

// @retail 0x21bfb0
bool __stdcall function_21bfb0(long looping_sound_index, long definition_index, s_sound_marker const *arg_dc61a6, s_type_99c531 *source)
{
	s_type_5ef569 *sound = (s_type_5ef569 *)datum_get_inlined(LOOPING_SOUNDS, looping_sound_index);
	bool result = false;
	if (sound)
	{
		if (sound->source.audible)
		{
			source->spatial.velocity = sound->source.spatial.velocity;
			source->spatial.compressed_forward = sound->source.spatial.compressed_forward;
			source->spatial.location = sound->source.spatial.location;
			if (TEST_FIELD_BIT(((s_looping_source_flags *)&sound->source)->flag2))
				((s_looping_source_flags *)source)->flag2 = true;
			else
				((s_looping_source_flags *)source)->flag2 = false;
			s_looping_source_tail const *input = (s_looping_source_tail const *)sound->source.unknown30;
			s_looping_source_tail *output = (s_looping_source_tail *)source->unknown30;
			output->value34 = input->value34;
			if (TEST_FIELD_BIT(((s_looping_source_flags *)&sound->source)->flag3))
				((s_looping_source_flags *)source)->flag3 = true;
			else
				((s_looping_source_flags *)source)->flag3 = false;
			output->value38 = input->value38;
			if (TEST_FIELD_BIT(((s_looping_source_flags *)&sound->source)->flag4))
				((s_looping_source_flags *)source)->flag4 = true;
			else
				((s_looping_source_flags *)source)->flag4 = false;
			output->value3c = input->value3c;
			if (TEST_FIELD_BIT(((s_looping_source_flags *)&sound->source)->flag5))
				((s_looping_source_flags *)source)->flag5 = true;
			else
				((s_looping_source_flags *)source)->flag5 = false;
			output->value3e = input->value3e;
			if (TEST_FIELD_BIT(((s_looping_source_flags *)&sound->source)->flag6))
				((s_looping_source_flags *)source)->flag6 = true;
			else
				((s_looping_source_flags *)source)->flag6 = false;
			output->value40 = input->value40;
		}
		else
		{
			source->spatial.compressed_forward = vector3d_compress(g_4687a8);
			source->spatial.velocity = *g_4687a4;
		}
		source->spatial.position = *(point3f const *)arg_dc61a6;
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

/* Retail folds this always-true callback with other identical functions
   at 0xa5750, already marked in unknown_09a9f0.cpp. */
static bool __stdcall looping_sound_tracking_data_equal(void const *, void const *)
{
	return true;
}

extern s_sound_source_callbacks const g_44a110 = {
	function_21bf00, looping_sound_track_notify, NULL,
	(bool (__stdcall *)(long, long, s_sound_source_view const *, s_sound_spatialization_view *))looping_sound_track_spatialize,
	looping_sound_track_stopped, NULL, looping_sound_tracking_data_equal, NULL
};

extern s_sound_source_callbacks const g_44a130 = {
	function_21bfb0, NULL, NULL, NULL, NULL, NULL,
	(bool (__stdcall *)(void const *, void const *))looping_sound_positions_equal, NULL
};

struct s_animation_ref;

struct s_animation_state
{
	byte unknown00[4];
	char a;
	char b;
	word c;

	void function_2192b0(s_animation_ref *ref, byte value);
	void function_219310(s_animation_ref *ref, short value);
};
struct s_packed_value;
struct s_set_ref;
struct s_sound;

struct s_looping_playback_definition
{
	word flags;
	byte unknown02[4];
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

dword function_2194c0(s_animation_ref *ref, s_packed_value *value);
void function_219560(s_packed_value *value, s_animation_ref *ref, dword data);
short function_219370(s_animation_state *state, s_animation_ref *ref);

// score 0 (was 16): fallback argument scheduling and final alignment byte differ;
// common result 10; sound/playback reorder 16, with common result 10; fallback guard 16;
// reordered direct fields 16, reused track 22, common direct fields 10; named range sum 10; set pointer 10;
// long set-index local 10; fallback arm first with common result 10; inline set accessor 10;
// function_2194c0 parameters as (ref, value) at its definition and every call 0 (callee not ours, held).
// Lane 17 round 2: parameters as (playback, sound, definition, ...), the order retail's callers set up
// (edx sound, then ecx playback, at 0x21b940 and 0x21c400): 10 here, 0x21b940 16 -> 14 (kept).
// Lane 13 round 66: the shared-state test as two bit tests 10 here (same code), 0x21c190 50 -> 35 (kept); a named
// set pointer in the fallback arm 10; 0x2194c0's parameters as (ref, value) everywhere (diagnostic, held) 0 again.
// Round 98 (m3 lane 16, plain; APPLIED 11-10 by the m3 coordinator, full check 0 lost, owners still matched), build/r98/held-21c190.patch: 0x2194c0 as (ref, value)
// at its definition and both calls is a byte match here (10 -> 0) with 0x2194c0 itself still matched.
// @retail 0x21cb90
dword looping_sound_get_permutations(s_looping_playback_definition *playback, s_type_5ef569 *sound, looping_sound_definition *definition, long track_index, short arg_58ecd0, bool clear)
{
	dword result;
	if (((definition->flags & 0x10) || (definition->flags & 0x20)) && sound->controller_index != NONE)
	{
		dword *permutations = &((s_type_06b94f *)sound->track_storage)[track_index].permutations;
		result = *permutations;
		if (clear)
			*permutations = 0;
	}
	else
		result = function_2194c0((s_animation_ref *)playback, (s_packed_value *)&g_51ebd4->sets[playback->pitch_range_base + arg_58ecd0]);
	return result;
}

// @retail 0x21cbe0
void looping_sound_set_permutations(s_type_5ef569 *sound, looping_sound_definition *definition, s_looping_playback_definition *playback, long track_index, short arg_58ecd0, dword permutations, short permutation)
{
	if (((definition->flags & 0x10) || (definition->flags & 0x20)) && sound->controller_index != NONE)
		((s_type_06b94f *)sound->track_storage)[track_index].permutations = permutations;
	else
	{
		s_permutation_set *set = &g_51ebd4->sets[playback->pitch_range_base + arg_58ecd0];
		function_219560((s_packed_value *)set, (s_animation_ref *)playback, permutations);
		((s_animation_state *)set)->function_2192b0((s_animation_ref *)playback, (byte)permutation);
	}
}

// @retail 0x21cc30
long looping_sound_get_previous_permutation(looping_sound_definition *definition, s_looping_playback_definition *playback, long arg_58ecd0)
{
	if (!(definition->flags & 0x30))
		return (short)function_219370((s_animation_state *)&g_51ebd4->sets[playback->pitch_range_base + arg_58ecd0], (s_animation_ref *)playback);
	return NONE;
}

long function_126bd0(long definition_index);
real sound_get_maximum_distance(s_sound const *sound, long definition_index);
long __stdcall function_127d00(s_type_99c531 const *source, real maximum_distance, real *distance);
short function_218f50(s_looping_playback_definition *definition, short previous, real pitch);
short function_219110(s_set_ref *ref, short offset, dword *used_mask, short previous, dword *seed, bool *all_used, bool mirror);
void sound_playback_set_chunk(long sound_index, long definition_index, short pitch_range_index, short permutation_index, short chunk_index);
long __stdcall function_125e60(s_looping_track_sound *sound);

// Creates one looping track sound; byte-matched at 832 bytes.
// @retail 0x21b940
long function_21b940(long looping_sound_index, long definition_index, long pitch_range_index, short track_index, short state, dword *seed)
{
	s_type_5ef569 *sound = (s_type_5ef569 *)LOOPING_SOUNDS->data + (looping_sound_index & 0xffff);
	looping_sound_definition *definition = (looping_sound_definition *)g_4e3b44[sound->definition_index & 0xffff].bytes;
	looping_sound_track_definition *track_definition = &definition->tracks[track_index];
	long result = NONE;
	s_type_99c531 *source = &sound->source;
	if ((byte)function_126bd0(definition_index))
	{
		s_looping_playback_definition *playback = (s_looping_playback_definition *)g_4e3b44[definition_index & 0xffff].bytes;
		real maximum_distance = sound_get_maximum_distance((s_sound const *)source, definition_index);
		long listener_index = function_127d00(source, maximum_distance, NULL);
		if (listener_index != NONE)
		{
			result = record_pool_allocate(g_4e637c);
			if (result != NONE)
			{
				s_looping_sound_tables *tables = (s_looping_sound_tables *)g_51ebd4;
				s_looping_sound_class *sound_class = &tables->classes[playback->sound_class];
				s_type_06b94f *track = (s_type_06b94f *)sound->track_storage + track_index;
				s_looping_track_sound *playing = track_sound_get(g_4e637c, result);
				playing->listener_index = (char)listener_index;
				playing->channel_index = NONE;
				playing->flags = 0;
				playing->pitch = function_259d0(seed, __FILE__, __LINE__, (real)sound_class->pitch, (real)sound_class->pitch);
				playing->track_value = track_definition->value08;
				playing->field_8_4 = *seed;
				playing->looping_sound_index = looping_sound_index;
				playing->source = *source;
				playing->state = (char)state;
				playing->sound_class = sound->sound_class;
				playing->time = ((s_looping_sound_system *)g_4e6380)->time;
				playing->callbacks = &g_44a110;
				playing->fade_end_time = 0;
				playing->fade_start_time = 0;
				playing->chunk_index = NONE;
				memset(&playing->unknowna4, 0xff, sizeof(playing->unknowna4));
				playing->handle = NONE;
				s_looping_track_links *links = &playing->loop;
				links->track_index = (char)track_index;
				playing->loop.flags = 0;
				links->field_8_4 = track->field_8_4;
				links->permutations = track->permutations;
				links->next_sound_index = result;
				links->previous_sound_index = result;
				if (playing->state == 2 && (playback->flags & 0x2000))
					links->flags |= 1;
				if (definition->flags & 0x20)
				{
					function_2198f0(sound->controller_index)->function_219f60(1);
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
					chosen_range = function_218f50(playback, NONE, pitch);
				}
				dword permutations = looping_sound_get_permutations(playback, sound, definition, track_index, chosen_range, state == 2);
				short previous = (short)looping_sound_get_previous_permutation(definition, playback, chosen_range);
				short permutation = function_219110((s_set_ref *)playback, chosen_range, &permutations, previous, seed, NULL, false);
				looping_sound_set_permutations(sound, definition, playback, track_index, chosen_range, permutations, permutation);
				sound_playback_set_chunk(result, definition_index, chosen_range, permutation, 0);
				function_125e60(playing);
				looping_sound_link_sound(looping_sound_index, track_index, result);
				++sound->playing_sound_count;
			}
		}
	}
	return result;
}

// @retail 0x21b910
inline long function_21b910(long looping_sound_index, long definition_index, long pitch_range_index, short track_index, short state, dword *seed)
{
	long result = looping_sound_find_sound(looping_sound_index, definition_index, pitch_range_index, track_index);
	if (result == NONE)
		result = function_21b940(looping_sound_index, definition_index, pitch_range_index, track_index, state, seed);
	return result;
}

struct s_looping_pitch_bounds
{
	short unknown00;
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

real function_12aff0(real a, real b, real c, bool flag);
long __stdcall function_2197b0(long curve, real gain, real scale);
long function_12a810(long sound_index);
real g_44a0f0 = 0.0f;

// @retail 0x219f80
long looping_sound_pitch_attenuation(s_looping_playback_definition const *definition, s_permutation_set const *arg_58ecd0, real pitch)
{
	long result = 0;
	if (definition->flags & 0x2000)
	{
		s_looping_pitch_bounds *bounds = &((s_looping_pitch_tables *)g_51ebd4)->bounds[*(short const *)((byte const *)arg_58ecd0 + 2)];
		real lower = (real)bounds->natural_minimum;
		if (!(fabs(pitch - lower) < 0.0001f) && pitch < lower)
			result = function_2197b0(2, g_44a0f0, function_12aff0((real)bounds->minimum, lower, pitch, true));
		else
		{
			real upper = (real)bounds->natural_maximum;
			if (!(fabs(pitch - upper) < 0.0001f) && pitch > upper)
				result = function_2197b0(2, g_44a0f0, function_12aff0((real)bounds->maximum, upper, pitch, false));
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

void function_126df0(short curve, long new_sound, long old_sound, real duration);

/* fades out every playing sound of a track's ring over a duration in seconds */
// score 0 (was 2): matches again (m3 lane 14 r205; the form is the last paragraph of this note). Earlier header:
// 2 (was 0): matched until 2026-11-24, when the ring's shared step became store-then-test (the user's trade:
// 0x21be20, 0x21b870 and 0x21b0e0 match with it). Left: the two reloads after the 0x12a810 call, ours the first index
// (`mov ecx, [esp + 0x24]`) then the count (`mov edx, [esp + 0x18]`), retail the count then the first index.
// M3 lane 14 r154 (reduced image with 0x126df0, 0x12a810, 0x21be20 and 0x21b870; the three ring users MATCH at every
// run). Cause: the count and the first index both lose their registers across the call and are split around it; each
// split piece takes the next free candidate number, and the two reloads come out in piece-number order. The free
// numbers are those of values that died before allocation: the float constant and the duration, the fade's inlined
// index copy, the step's next-link value and the fade's element. With the old one-store step the next-link value
// stayed a value of its own, so the pieces were 14 for the first index and 12 for the count; with this step it is
// merged into the index and its number (21) is handed to the count ahead of 12. Three constants (NONE, zero and the
// 0xffff mask) are split ahead of the first index and take the first three free numbers; one of those more or less,
// one short-lived constant or float more or less, or the next-link number freed in another place would give
// retail's order. Forms on this step, 2 with the same piece numbers unless noted: the promotion pointer, the
// definition or the playing element unnamed 2/2/2; `short` promotion index 9 (287 B); the flags word named 2; the
// curve as a conditional expression 2, preset true and cleared under the flag 29; the definition index named 2; the
// element through the track view 2; the curve cast at the call 2; the index declared ahead of the iterator 2; a
// const promotion pointer 2; the promotion index unnamed 43; the duration copied to a local 2, read through its own
// address 2; the promotion accessor written out, with or without its table local 2/2; a named copy of the index for
// the fade call 2; the iterator built from a named copy of the first index 2; an early-return guard 2; the loop on
// the step's result with the body's index read from the iterator 2; `long` curve 44; the flag test as a shift and
// mask (four spellings), as `== 0` or through a bitfield member (two spellings) 2 each; no index local 2; the call or
// the lookup alone through `iterator.index` 2/2; the index declared in the loop body 2. In the index forms only the
// fade's index copy moves in the free order, never the next-link number. Later the same round: the curve converted
// into a named short for the call 2; the promotion index narrowed into a named short for the lookup 9 (287 B), with
// the named curve 9; the fade call's index or the looked-up index copied from the iterator inside the loop 2/2; the
// promotion byte named as a char and then widened 2 (each named copy moves one free number, the count's piece stays
// 21). The shared step with the wrap test in a bool ahead of the store, or with a copy of the index returned ahead of
// the count step: 2 with the same pieces (0x21be20 and 0x21b870 MATCH); the next link read through `long const &`
// (from the links pointer or straight from the lookup) 13/13 (0x21b870 7, 0x21be20 10); the compare written `first ==
// next` 3 (0x21b870 1, 0x21be20 1).
// Earlier rounds' forms on this step, moved here from the notes of 0x21be20 and 0x21b0e0 when those matched (in the
// first four paragraphs "this" is 0x21be20, in the last two "this body" is 0x21b0e0):
// M3 lane 6 r232 (h2m fast with 0x126df0, 0x12a810, 0x21bd00 and 0x21b870; control 24): the shared step spelled `index = next;
// if (next == first) index = NONE;` (one helper for all four users) gives this function MATCH and 0x21b870 MATCH, but 0x21bd00 2
// (its two latch reloads, count then first in retail, come out first then count). On that step, 0x21bd00's score: the step
// `index = NONE; if (next != first) index = next;` 64 (this 45, 0x21b870 33); 0x21bd00 without its duration pointer 2, with an
// early return 2, reading `iterator.index` in the body 2, without the guard 96; its parameter or the iterator's count or first
// field renamed to sort first or last 2 each; the step's two tests nested 2, `NONE != index` 2, `count = count + 1` 2; its body
// with the header lookup first 55, the curve written at the call 28, the playback lookup folded into the definition lookup 2;
// 0x126df0's fade-out half with `1000.0f * duration` 2, the curve and start stores swapped 4, the start and end stores
// swapped 4 (0x126df0 2 each); `__assume(first_sound_index != NONE)` inside 0x21bd00's guard 2; its guard as `NONE !=` 2; the
// iterator initialised count, index, first 4 (this 2, 0x21b870 2); the iterator laid out count, first, index or first, count,
// index 3/3 (this 2: only the count slot's displacements move, the reload order stays first then count). Restored.
// M3 lane 3 r300 (h2m fast with 0x126df0, 0x12a810, 0x21bd00 and 0x21b870; control 24). On round 232's shared step S1
// (`index = links->next; if (links->next == first) index = NONE;`: this MATCH, 0x21bd00 2, its count and first-index reloads
// after the fade-out call swapped), this / 0x21bd00: the compare written `first == next` 1/3; the step as an if/else (`== first`
// arm NONE) 24/MATCH; the stored field compared 47 (201 B)/71; a whole-sound pointer read twice 47 (208 B)/52; a copy of the
// index returned ahead of the count step MATCH/2; the wrap test in a bool ahead of the store MATCH/2; an early return in the
// stepped arm MATCH/2; `count++ > 0` 34/57; the index tested ahead of the count 4/6; the first field typed `dword` MATCH/2;
// iterator set-up orders index-first-count 2, index-count-first 2, count-first-index 4, first-count-index 4, a chained
// `index = first = ...` 2 (0x21bd00 each). 0x21bd00 bodies on S1: index declared first 2; the duration pointer inside the
// guard 2; iterator and index at function scope 2; `short curve` 28; the playing lookup through iterator.index 2; the curve
// test passed straight 28; the curve as `(flags & 0x400) == 0` 2; the call given `*reference` 2; `char` promotion index 10;
// the header as an if-set local 43; the playing lookup folded into the definition lookup 2; the promotion read at the
// curve 2; diagnostics 1-4 dead longs 2 each and 1-3 paren pairs on the curve 2 each (not a phase). 0x21b0e0 305 -> 418 on
// S1. LEAD, HELD (twin form): S1's step written out by hand in this body (`for (;;)` with the step, then `break` on NONE),
// the shared helper unchanged: this, 0x21bd00, 0x21b870, 0x126df0 and 0x12a810 all MATCH (check.py --fast too), 0x21b0e0
// 305 unchanged; not kept, a per-site spelling of the shared step.
// M3 lane 4 r255 (h2m fast with 0x21bd00, 0x21b870, 0x126df0 and 0x12a810; control 24). S1 re-measured: this MATCH,
// 0x21b870 MATCH, 0x21bd00 2 (only the latch's two reloads after the 0x12a810 call: retail the count `[esp+0x18]` then
// the first index from the parameter's home `[esp+0x24]`, ours the reverse), 0x21b0e0 305 -> 418 (so S1 alone also
// raises that user). On S1: the next index named first (`next = ...; index = next; if (next == first) ...`) 47 (201 B;
// 0x21bd00 71, 0x21b870 32); 0x21bd00's guard on the iterator's own first field after it is built 0x21bd00 77 (this and
// 0x21b870 MATCH); the count stepped first (`long count = iterator->count++; if (count > 0 && ...)`) 23 (213 B; 0x21bd00
// 51, 0x21b870 16). In 0x126df0 (file free this round) the fade-in gain as one conditional expression 37 (205 B;
// 0x126df0 15). Restored.
// M3 lane 4 r257 (h2m fast with 0x126df0, 0x12a810, 0x21bd00, 0x21b870 and 0x21b0e0; control 24). Measured ranking:
// the allocator colours the index ahead of the element, 166 against 144, and the first one coloured takes ESI. 120 of
// the index's 166 come from the shared step's stepped arm (five references to it in a block that touches six values:
// the mask and the multiply are done on the index itself); the element has 80 from the stores after the gain's join
// and 40 from the lookup block. On equal weight the element (created later) would go first, so 22 more for the
// element or 22 less for the index is the whole difference; one more value referenced in the post-join block would
// give exactly 164 each. The store-then-overwrite step gives the index 98 (three references in the stepped arm, the
// lookup done on a copy), which is why this function matches with it. On that step 0x21bd00's two rows are a
// scheduling tie: its two latch reloads have equal height and come out in the order of their split pieces' numbers;
// with main's step the count's piece takes the lower free number, with the other step the first index's does
// (main's next-link temporary keeps one number busy that the other step frees), and no spelling below moves that.
// Forms: the store-then-overwrite step with the lookup written without the by-value helper MATCH (0x21bd00 2, same
// code as with the helper), main's step with it 24; on the store-then-overwrite step, 0x21bd00's body with the
// promotion index unnamed 43, the promotion-table accessor written out without its table local 2, a for loop whose init and
// step are the next call 116 (318 B), an endless loop with its own exit 2, a do-while around a guarded body 2, no
// index local outside the loop (a body copy of iterator.index) 2. Main's conditional step with no links local 54
// (207 B; 0x21bd00 71, 0x21b870 32), with a named next link 54 (same code), with a whole-sound pointer 46 (208 B;
// 0x21bd00 52, 0x21b870 8, 0x21b0e0 418), the compare written `first != next` 24 (0x21bd00 1, 0x21b870 1), a named
// next link and no links local 54. 0x21b0e0 with the store-then-overwrite step: 418, aligned rows 167 -> 153. Restored.
// M3 lane 3 r293 (h2m fast with round 139's sixteen addresses; control 305). With the file's one ring step (the second
// step spelling is a held twin), round 139's natural parts alone: the sounds array by memset 335; the request's view at
// 0xa0 305 (frame 0x12c); the pitch through a bounds pointer and `lower` 304; a count local per pitch-range for-init 368;
// the active bit at each use 442; the char NONE store 426 (1907 B); memset + 0xa0 335, + lower 410, + counts and the bit
// 442, + the char store 331 (frame 0x128, first +0x39). The shared step itself respelled (`index = next; if (next ==
// first) index = NONE;`, all four users): 0x21be20 MATCH, 0x21b870 MATCH, 0x21bd00 2 (its latch reloads count and first
// in the other order), this body 418, with the natural parts 268 (1907 B), 311 without the char store. 0x21bd00's two
// reloads on that step, 2 unless noted: the iterator's fields in the five other orders 3/2/3/3/3, `0 < count`,
// `++count`, `count += 1`, the compare written `first == next` 3, a named next 71, the initialiser in three other orders
// 2/4/2, and three placements of its own locals: none restores its order.
// M3 lane 5 r238 (h2m fast with 0x21bd00, 0x21be20, 0x21b870, 0x21b940, 0x126df0, 0x128020 and 0x125b40; control 305).
// The blocker is still the shared ring step: written `index = next; if (next == first) index = NONE;` it gives 0x21be20
// MATCH, 0x21b870 MATCH, this body 418 and matched 0x21bd00 2 (its latch reloads the first index and then the count,
// retail the count and then the first index). 0x21bd00 on that step, all 2 (same code): without its address-of line,
// with an early-return guard, the existing sound_class_definition_get accessor fed a named long index
// (fed the char read directly 43), no index local (`iterator.index` at both uses), no `__stdcall` keyword; the permuter
// cannot search it (its reduced image reads 79 for the full image's 2). The step as `index = NONE; if (next != first)
// index = next;` 452 here (1939 B; 0x21b870 33, 0x21bd00 64, 0x21be20 45). Lane 14 r139's recipe rebuilt on this file
// with the shared step: 455 (1939 B; aligned 103 exact / 18 register-masked); on it the ring walk with no index local
// (`while (track_sound_iterator_next(&iterator) != NONE)` and `iterator.index` at both uses) 295 at retail's 1923 B and
// 535 instructions (aligned 97 / 14: the walk and the approach block are then retail's but for the index in EAX for
// ECX); with the entry looked up at each use too 358 / 428; the four setup statements in all 24 orders on that form
// 295..307, none with the mask store ahead of the gains. Not kept: the recipe is a stack of match-only forms.
// M3 lane 3 r308 (h2m fast with 0x126df0 and 0x12a810; this body reads 87 without them). The two reloads tie in the
// scheduler (equal height and successors) and follow their split pieces' numbers. The split pass takes NONE, zero and
// the 0xffff mask, then the first index, then the count, and hands out free numbers in the order 4, 19, 15, 14, 21,
// 12, 22 (19 and 15 are the duration and the 1000.0f constant). So the first index gets 14 and the count 21. One
// split value more or fewer below the count, or one float or dead value more or fewer ahead of 14, would give
// retail's order. Forms, 2 unless given: the definition through the existing sound_definition_get 2 (same code), with
// the playing element unnamed 2, with no index local (`long index = iterator.index;` in the body) 2; the promotion lookup
// through the out-of-line 0x221810 116 (236 B, a call); `long index = NONE;` 2 (removed before allocation).
// M3 lane 4 r261 (fast screen with 0x21be20, 0x21b870, 0x126df0, 0x12a810 and 0x21b0e0; control 2). The allocator's
// split pass: the integer candidates numbered below the first index are the NONE, zero, 0xffff and 0x80 constants; the
// pieces draw numbers in candidate order from the freed list 4, 19, 15, 14, 21, 12, 22 (19 and 15 are the float
// duration and 1000.0f), the 0x80 constant draws none, so the first index gets 14 and the count 21. Forms, 2 unless
// given: 0x126df0's fade-out arm with a named `long milliseconds` 2 (0x126df0 MATCH); 0x126df0 with one sound pointer
// declared at its top for both arms 2; its fade-out gain named ahead of the lookup 64, the lookup after the gain call
// 64 (0x126df0 45 each); one milliseconds local at 0x126df0's top for both arms 2 (0x126df0 52, 0x21be20 63); the
// definition through sound_definition_get with its promotion_index field 2 (same code). Diagnostics: the call's
// duration `* 1.0f` 2, `* 2.0f` 26 (294 B), `(real)(double)duration` 2. All restored.
// M3 lane 3 r310 (fast screen with 0x126df0, 0x12a810, 0x21be20 and 0x21b870; control 2). The integer pieces draw from
// the numbers no integer candidate holds: the dropped AND-1 constant of the curve test (4), the two float
// loop-invariant loads (19 the 1000.0f constant, 15 the duration), then 14, 21, 12, 22. 1000.0f as a file-scope named
// constant in 0x126df0 2 (same pieces: it folds); the iterator set-up as the for-init 2. The ring step as one
// conditional expression (`index = next == first ? NONE : next`, either compare) gives this function MATCH and
// 0x21b870 MATCH but 0x21be20 24 (its index and element pointer swap ESI and EDI: the allocator ranks the index 166
// against the element's 144, 120 of it from five index references in the stepped block; a forced-ranking search
// gives a byte match with the index at 143). On that step: a named next with no links local 71 (0x21be20 54,
// 0x21b870 32), as an if/else 71, with the links local kept 71; `first == next` 1 (0x21b870 1, 0x21be20 24); the
// if/else step re-measured 0 (0x21be20 24); 0x21be20's element named ahead of its state test 24, its state test as
// an early `continue` 24; 0x126df0's fade-in end time named 24. 0x21be20 needs one more candidate referenced in its
// post-join store block (164 each, the element then wins the tie) or 22 fewer index points. All restored.
// M3 lane 1 r170 (h2m fast with 0x21be20, 0x21b870, 0x126df0, 0x12a810 and 0x21b0e0; control 2; 0x126df0's file was held
// by another lane, so only this body was respelled): the curve as `(flags & 0x400) != 0x400` 22 (293 B); const
// definition and promotion pointers 2 (same code); a `dword` index 85 (298 B); the curve as `== 0 ? true : false` 2
// (same code); the definition looked up by `(word)` index 49. By the free-number reading above, the order flips if the
// curve's dropped AND-1 constant or the fade's index copy were not freed ahead of the first index.
// M3 lane 7 r232 (h2m fast with 0x126df0, 0x12a810, 0x21be20 and 0x21b870; control 2). The two reloads are an equal
// height tie in the post-call block and come out in code-generation order (first index, then count). The split pass
// draws pieces for NONE, zero, 0xffff, the first index, the count, then the two hoisted global loads; the 0x80 constant
// draws none. Forms: const-qualified parameters 2; the curve as a `short` from `? 0 : 1` 28; the promotion index named
// `class_index` 2; the ring index named `sound_index` 2; the curve as `(~flags & 0x400) != 0` 4. Diagnostic: five, six or
// seven dead longs 2 each (no symbol-count phase).
// M3 lane 3 r316 (fast screen with 0x21be20, 0x21b870 and 0x126df0, MATCH each time; control 2). The split pass draws
// pieces in candidate order (NONE, zero, 0xffff, the 0x80 constant drawing none, the first index, the count) from a free
// list topped by the dropped AND-1 constant and the two float loads, then the last two numbers freed before allocation
// (14, then 21); the reloads follow the pieces, so retail's order needs the fourth entry above the fifth. Forms: `short
// curve` 28 and the curve passed straight 28 (both listed, re-measured); a const playing element 2; the iterator as an
// aggregate initialiser `{ first, first, 0 }` 2 (first index 15, count 21); the walk on the step's result with
// `iterator.index` at both uses 2 (15/21); the duration copied to a local at the call 2; 0x126df0's parameters named
// `new_sound`/`old_sound` 2; the playing element named `sound` 2. All restored.
// M3 lane 6 r252 (fast screen with 0x126df0, 0x12a810, 0x21be20 and 0x21b870, MATCH each run; control 2). The second
// split pass splits NONE, zero, 0xffff, the 0x80 constant (no piece), the first index, the count and the two table
// globals, in that order. Forms: the curve in a `byte` local 2; `bool const curve` 2; the promotion index passed without
// its `(short)` cast 2 (same code each); the iterator built ahead of the guard 77; diagnostic: the lookup chain in an
// inline helper returning the curve 161 (191 B). All restored.
// M3 lane 12 r198 (h2m fast with 0x21be20, 0x21b870, 0x126df0 and 0x12a810, MATCH each run; control 2): an unread
// trailing `long` parameter passed 0 at both calls 2 (0x21a250 597 unchanged), the same parameter leading 2; the promotion byte as a typed `char`
// field at +2 of the playback definition (0x21c400 MATCH) 2, the same field passed straight to the class lookup 43;
// the curve as `!TEST_FIELD_BIT((flags >> 10) & 1)` 2 and `!TEST_FIELD_BIT(flags & 0x400)` 2. The split list read
// again: free numbers 4, 19, 15, 14, 21, 12, 22, pieces for NONE, zero, 0xffff, then the first index (14) and the
// count (21); one free number or one split constant ahead of them more or fewer gives retail's order. All restored.
// M3 lane 5 r257 (h2m fast with 0x21be20, 0x21b870, 0x126df0 and 0x12a810, MATCH each run; control 2). The split
// pass marks the 0x80 constant of the flag set too, but it draws no piece (it is referenced only in the store block);
// so the pieces stay NONE, zero, 0xffff, first index, count. Forms, 2 each (same code): the iterator laid out index,
// first, count (the count keeps its slot); `register` on the walk's index; the curve as `(bool)(~(flags >> 10) & 1)`;
// the playing element declared at the guard's scope and assigned in the loop; all five loop-body locals declared at
// the guard's scope and assigned in the loop. All restored.
// M3 lane 8 r250 (fast screen with 0x126df0, 0x12a810, 0x21be20 and 0x21b870, MATCH each run; control 2). Reading of the
// split pass: the pieces are handed out in candidate order from a free list whose fourth and fifth entries are the last
// two values freed before allocation, the inlined fade's index-parameter copy (freed last) and the step's next-link
// value (freed just before it); the first index takes the fourth, the count the fifth (21, the next link) in every
// natural form, so retail's order needs the copy numbered above the next link. Forms, 2 unless given (first index /
// count pieces): the playing element through the existing track_sound_get 2 (14/21; the count renumbered); the
// definition through sound_definition_get with the record's promotion_index field 43, through sound_definition_get
// with the char read 2; the fade given `iterator.index` 2 (15/21); the walk on the step's result with the index read
// from the iterator in the body 2 (15/21); all 22 combinations of those four 2 or 43, the count 21 in each; the
// duration through a `real const *` to the parameter 2 (13/21); the curve as `== 0 ? true : false` 2; the definition
// index as `(word)` 49; in 0x126df0's fade-out arm (MATCH each) the gain, the milliseconds or the index in a named
// local 2 each (removed before numbering, like every named copy here). Diagnostics, reverted at once: a volatile read
// of the duration at the call 49 (298 B; first index 21, count 11: the copy is then numbered above the next link);
// `duration + 0.0f` 2 (folded; 13/21); an unrelated volatile local 19 (numbering unchanged, 14/21); a second fade call
// with NONE for both sounds 2 (folds; 13/21). Restored.
// M3 lane 12 r202 (h2m fast with 0x21be20, 0x21b870, 0x126df0 and 0x12a810, MATCH each run; control 2; first index /
// count pieces): the promotion index as a `char` local passed straight to the lookup 10 (14/21, code changes at +0xc);
// the curve as a `short` set by `(flags & 0x400) ? 0 : 1` 28 (15/21); the guard as an early return 2 (14/21); the
// playing element unnamed, its definition index read inline 2 (14/21); the curve passed with a `(short)` cast 2 (14/21).
// Split reading: the second split pass marks three constants, an unpieced one (the 0x80 constant), the first index, the
// count and two others; any one-step shift ahead of the first index (one float split fewer, one constant piece fewer,
// or the 0x80 constant drawing a piece) gives retail's order. All restored.
// M3 lane 14 r171 (fast screen with 0x21be20, 0x21b870, 0x126df0, 0x12a810, 0x21b0e0 and 0x127e20, MATCH each run; control
// 2): the promotion index bound as `long const &` to its widened read 2; the curve bound as `bool const &` 14; the
// playing, definition, promotion and curve lookups in an inner block that leaves only the curve live at the call 2;
// the playback's definition index bound as `long const &` and used for the definition lookup 2; the index declared
// ahead of the iterator with the loop test written `NONE != (index = ...)` 2. All restored.
// M3 lane 11 r184 (fast screen with 0x21be20, 0x21b870, 0x126df0 and 0x12a810, MATCH each run; control 2): the two
// loop pieces are the uncoloured first index and count, reloaded at the latch in piece order. Forms, 2 each (same
// code): `__assume(index != NONE)` at the loop body's top; the fade's duration through a `real const &` bound at the
// guard; the walk's index declared `= NONE`; the iterator built in a `for` initialiser with the step in its test; the
// playback definition pointer const-qualified. Body unchanged.
// M3 lane 8 r255 (fast screen with 0x21be20, 0x21b870, 0x126df0 and 0x12a810, MATCH each run; control 2). A
// forced-ranking search over the scheduler gives a byte match with one decision: the count's latch reload raised from
// height 2 to 3 (or the first index's lowered from 2 to 1); the two reloads tie at height 2 and come out in node
// order. The conditional ring step re-measured: this MATCH, 0x21b870 MATCH, 0x21be20 24 (its index ranks 158 against
// the element's 152: +120 from the stepped block, the element +84 from the post-join store block with seven
// candidates referenced, so one more candidate there would give 164 against 156; 0x21b0e0 not re-measured). On that
// step 0x21be20's state test through track_sound_get 24, that pointer named 24, the walk as a `for` with the set-up in
// its initialiser 24, the loop on the step's result with `iterator.index` at both uses 24, a body copy of
// `iterator.index` 24. On main's step: the promotion flags' bit 10 as a one-bit field overlaying the flags word, read
// `!field` 2, through TEST_FIELD_BIT 2, as `field ? false : true` 2, as `field == 0` 2 (same code each); the promotion
// index as a `short` local passed straight 9 (287 B). Restored.
// M3 lane 13 r176 (fast screen with 0x21be20, 0x21b870, 0x126df0 and 0x12a810, MATCH each run unless noted; control 2).
// Split pass re-read: it marks NONE, zero, 0xffff, the 0x80 constant (no piece), the first index, the count and two
// globals and draws pieces from the free list 4, 19, 15, 14, 21, 12, 22, where 4 is the single-block AND-1 constant
// (dropped after the first pass), 19 and 15 the two float loop-invariant loads (freed by the float pass) and the rest
// values removed before allocation; the first index draws the fourth and the count the fifth. Forms: the curve preset
// true and cleared by an `if` 29 (listed, re-measured); the fade's index through a `(long)(dword)` round trip 2; the
// curve from the flags word's high byte (`& 4`) 28; the curve declared with the iterator and assigned in the loop 2;
// the duration in a `real const` local in the guard 2; the fade's NONE as `(short)NONE` 2; the walk as a first step,
// an `if` and a do-while on the step 116 (318 B); in 0x126df0's fade-out arm the flag bit set directly 8 (0x126df0 6),
// an early `return` for NONE 2, the flags address in a named pointer 2, the gain in a named local 2, the end-time
// store ahead of the start-time store 4 (0x126df0 2), the time through a double product 13 (0x126df0 9). Diagnostic
// (reverted): a file-local identity inline around each of twelve values (the fade's four arguments, the playing
// lookup's index, the promotion index, the set-up's first index, the guard, the three looked-up pointers and a doubled
// identity on the fade's index) 2 each, same code, so a by-value inline copy is gone before the allocator numbers
// anything. Body unchanged.
// M3 lane 5 r266 (fast screen with 0x21be20, 0x21b870, 0x126df0 and 0x12a810, MATCH each run; control 2). Split pass
// re-read: the pieces go NONE 4, zero 19, 0xffff 15, first index 14, count 21, from the free numbers 4, 19, 15, 14, 21,
// 12, 22; four numbers lie above the next link's 21 (the dropped AND-1 constant, the two float loads and the fade's
// index copy) and three constants draw ahead of the first index, so one number fewer or more above 21, or one piece
// more between the first index and the count, gives retail's order. Forms: the fade-out half of 0x126df0 written in
// place on the loop's element (no index copy), with the flag through 0xbfe40, 32 (first difference +0xc: the element
// and the table global trade registers), with the flag as `|= 0x80` 34, through this file's own view of the element as
// the track restart code below writes it 16 (first difference +0xbb); three more unread long parameters after the
// first index, passed at both calls, 2 (same code: unread parameters get no number); the walk's index as a `long &`
// bound to the iterator's index with the loop on the step's result 2 (same code). All restored.
// M3 lane 1 r189 (fast screen with 0x21be20, 0x21b870, 0x126df0 and 0x12a810, MATCH each run; control 2). Split pass
// as before (first index piece 14, count 21). Forms: the iterator declared at the function's top and built in the guard
// 2; the promotion entry's flag word read through the table's typed entries (header lookup in place) 2; the walk as a `for`
// with the step as its initialiser and increment 116 (318 B); the promotion index and the curve unnamed 45; the
// playing element unnamed with the promotion byte passed straight 43; the loop on the step's result with the index
// read once from the iterator and the curve passed straight 28. All restored.
// M3 lane 2 r192 (fast screen with 0x21be20, 0x21b870, 0x21b0e0, 0x126df0, 0x12a810, 0x128020, 0x1257b0 and 0x126360,
// MATCH each run unless given; control 2). Split pass re-read with the fade's flag set respelled: the number the first
// index draws (14) belongs to the inlined word setter's pointer parameter (the address of the sound's flags word), not
// to a copy of the fade's index. It leaves the list when the fade sets the flag without the setter, and comes back as
// 13 when a named pointer or a member's object pointer carries the address. Every such pointer is a symbol, numbered
// below the step's next-link temporary (21) and freed after it, so the first index always draws the lower number. With
// the flag set as a field store in place the address is a late temporary numbered above the next link and the two
// reloads come out in retail's order (first index 21, count 20), but that store no longer waits for the fade's four
// stores and is emitted ahead of them (retail keeps it last, as the setter's pointer store does). Forms, 0x21bd00 2
// with the same code unless given: an unread fifth parameter on 0x126df0 at each of the five positions (long), and a
// trailing bool, real and long passed NONE; the ring iterator's two helpers as members of the iterator defined in its
// body, as members defined after it, with reference parameters, as `__forceinline`, as plain `inline`; in 0x126df0 the
// flag as `sound->fading = true` in both arms 8 (0x126df0 11, 0x21be20 5, 0x1257b0 7), in the fade-out arm 8
// (0x126df0 6, 0x1257b0 7), in the fade-in arm 2 (0x126df0 5, 0x21be20 5), as `sound->flags |= 0x80` in both 8
// (0x126df0 11, 0x21be20 5, 0x1257b0 7), as `sound->fading = 1` in both 8 (same code as `true`); the setter 0xbfe40
// with a plain `if (value)` 2 (0xbfe40 18, 0x1c35f0 21), with the value read through `bool const &` 2, without its two
// `(word)` casts 2 (plain test: 0xbfe40 18, 0x1c35f0 21; with the address read: all MATCH), with the mask in a named
// word 2 (0xbfe40 11, 0x1c35f0 10); the fade's flag through that file's own three-parameter inline setter in both
// arms, the fade-out arm or the fade-in arm 2; the flag as a one-bit field store through that file's pointer view of
// the flags word (the view given the bit), the pointer named at the arm's top, fade-out arm or both 2 (first index 13,
// count 21), with the cast written at the store 8 (fade-out arm: 0x126df0 6, 0x1257b0 7; both: 0x126df0 11, 0x21be20
// 5, 0x1257b0 7); the flags address in a named `word *` handed to the setter, declared at the arm's top, at the call,
// or in both arms 2 (13/21); the setter as a member of a one-word flags record called on the flags word, fade-out arm
// or both 2 (13/21; diagnostic). All restored; body unchanged. Next: a setter whose pointer is a compiler temporary
// rather than a symbol (so it numbers above the next link) while its store still waits for the earlier stores, or one
// more value freed between the pointer and the next link.
// M3 lane 2 r193 (fast screen with 0x21be20, 0x21b870 and 0x21b0e0, MATCH each run; control 2; 0x126df0's file was held
// by another lane, so only this body was respelled, looking for a pointer value in the loop body numbered above the next
// link): the curve through a file-local inline taking the flags word's address and the mask 2; the definition looked up
// through a file-local inline taking the address of the playback's definition index 2; the promotion flags bound by
// `word const &` 2; the promotion flags through a `word const *` local 2; a pointer to the iterator passed to both ring
// helpers 2 (all five the same code: the pointer parameters and locals are gone before the split pass, unlike the
// inlined setter's). Body unchanged.
// M3 lane 1 r209 (fast screen with 0x21be20, 0x21b870, 0x126df0, 0x12a810, 0xbfe40 and 0x1c35f0, MATCH each run unless
// given; control 2; 0x126df0's file was held by another lane): the first index read once through its own address for
// the iterator set-up 2; the playing element bound by const reference 2 (both the same code); in 0xbfe40 (inlined
// here through the fade) one conditional store expression 2 (0xbfe40 19, 0x1c35f0 10), the arms swapped on the negated
// value 2 (0xbfe40 6), the flags read into a word local and stored back once 26 (297 B; 0x126df0 53, 0x21be20 35,
// 0xbfe40 33, 0x1c35f0 65). All restored; body unchanged.
// M3 lane 3 r355 (fast screen with 0x126df0, 0x12a810, 0x21be20 and 0x21b870, MATCH each run; control 2): the curve
// as `word` 28 (first difference +0xc), as `char` 3 (movsx for movzx at the curve's widening, the two reloads
// unchanged); the walk's index declared after the iterator's set-up 2; the masked flag named as a word ahead of the
// curve 2; the definition as a raw byte pointer with the promotion byte read at +2 2 (the same code each). Body
// unchanged.
// M3 lane 8 r280 (fast screen with 0x126df0, 0x12a810, 0x21be20 and 0x21b870, MATCH each run, and 0x21b0e0, which
// now matches too; control 2; split pass as before: first index piece 14, count 21). Forms: in 0x126df0's fade-in arm
// (the constant NONE arm here) the index copied into a named local for the lookup and the gain call 2 (same code);
// the duration converted once at 0x126df0's top into a named real used by both arms 2 (0x126df0 45, 0x21be20 46);
// diagnostic, reverted: 0xbfe40's bit argument read through its own address 2 (0xbfe40 16, 0x1c35f0 11); the
// fade-out arm's flag set ahead of its curve and time stores 7 (0x126df0 5); the shared step's links pointer
// const-qualified 2 (same code, all four users MATCH). All restored; body unchanged.
// M3 lane 14 r205 (fast screen with 0x126df0, 0x21be20, 0x21b870 and 0x12a810, MATCH each run unless given; control
// 2). Split pass read again: when the table global takes EBP, eight uncoloured candidates are marked for splitting in
// number order (NONE, zero, 0xffff, the 0x80 constant drawing no piece, the first index, the count and two more); the
// pieces draw 4, 19, 15, 14, 21, 12, 22, so retail's order needs the first index and the count in the third and fourth
// places (one constant fewer in the set) or the fifth and sixth (one piece more ahead of them). The zero constant's
// uses are the shared step's count and the definition accessor's NULL arm; NONE's and 0xffff's are the shared step, the
// lookup macros and 0x126df0's fade, none in a spelling of this body's own. Forms: 0x126df0's fade-out setter given a
// fresh lookup of the element's flags word 88 (297 B; 0x126df0 79); re-measured: the lookups in a nested block that
// assigns the curve 2, the duration in a `real const` local at the top 2, the flags pointer named between the fade-out
// arm's stores 2, the curve passed straight as `== 0` 28. Then five forms not in this note: the playback array read
// into a local ahead of the walk 90 (298 B), with the tag-instance table local below as well 90; the tag instance
// named before the definition's cast 2; the instance by pointer arithmetic 2 (same code each); the tag-instance table
// read into a local ahead of the walk (`instances = g_4e3b44`, indexed in the body): MATCH, with 0x126df0, 0x21be20,
// 0x21b870 and 0x12a810 MATCH (fast check and plain check the same). Why: the named local takes number 7, after the
// first index, and is folded into the global's load before allocation, so its freed number is the fifth in the free
// list in place of the next link's; the pieces draw 4, 20, 16, 15, 7, 22, 13, the count's piece (7) now sorts below
// the first index's (15), and the two latch reloads come out count first, as retail's. Kept: a named local.
// @retail 0x21bd00
void __stdcall looping_sound_fade_out(real duration, long first_sound_index)
{
	if (first_sound_index != NONE)
	{
		s_track_sound_iterator iterator;
		long index;
		s_tag_instance *instances = g_4e3b44;
		track_sound_iterator_new(&iterator, first_sound_index);
		while ((index = track_sound_iterator_next(&iterator)) != NONE)
		{
			s_sound_playback *playing = SOUND_PLAYBACK_GET(index);
			s_looping_playback_definition *definition = (s_looping_playback_definition *)instances[playing->definition_index & 0xffff].bytes;
			long promotion_index = (char)definition->unknown02[0];
			s_looping_promotion *promotion = (s_looping_promotion *)sound_class_definition_get((short)promotion_index);
			bool curve = !(promotion->flags & 0x400);
			function_126df0(curve, NONE, index, duration);
		}
	}
}

// Matches (2026-11-24) with the ring step stored and then tested; with one conditional store the index and the
// element pointer take ESI and EDI the other way round (24).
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
				function_126df0(curve, index, NONE, duration);
		}
	}
}

/* a detail sound's random offset: a random distance along a random yaw and pitch */
// @retail 0x21ce60
void function_21ce60(s_type_a82d9f const *detail, vector3f *offset)
{
	real distance = function_259d0(&g_4e7408->seed, __FILE__, __LINE__, detail->distance_lower, detail->distance_upper);
	if (distance != 0.f)
	{
		real pitch = function_259d0(&g_4e7408->seed, __FILE__, __LINE__, detail->pitch_lower, detail->pitch_upper);
		real yaw = function_259d0(&g_4e7408->seed, __FILE__, __LINE__, detail->yaw_lower, detail->yaw_upper);
		direction_from_angles(offset, yaw, pitch);
		vector3f_scale(offset, distance, offset);
	}
	else
		*offset = *g_4687a4;
}

struct s_looping_detail_request
{
	long flags;
	long mode;
	long type;
	s_type_99c531 source;
	long looping_sound_index;
	long unknown54;
	s_sound_source_callbacks const *callbacks;
	vector3f offset;
	byte unknown68[0x8c - 0x68];
	short tracking_data_size;
	byte unknown8e[0xa0 - 0x8e];
};

// MiniMax I (11-16): no new form, no lower score (110): retail calls the first-player query 0x14dde0 out of
// line where this build expands it, and retail's audible arm holds the offset in a stack temporary that is copied
// into the request after the 0x21bfb0 call where this build writes the request's storage directly; the query's
// declaration lives in another file this lane may not edit.
// MiniMax E (11-16): no new form, no lower score (110): retail calls the first-player query 0x14dde0 out of line
// where this build expands it, and retail's audible arm holds the offset in a stack temporary that is copied
// into the request after the 0x21bfb0 call where this build writes the request's storage directly (that arm
// measures 134); the query's body sits in a file this lane may not edit. The source permuter refuses to search
// this function: on the reduced image the original reads 117 differing instructions against the full build's
// 110, so its fast search is invalid here and only a full-build search would do, which does not fit the time
// budget.
// MiniMax S (11-16): matches (was 110): the audible arm holds the offset in the stack temporary and copies
// it into the request after the 0x21bfb0 call, the first-player query stays out of line as retail's 0x14dde0
// (the redundant second test on the audible byte is what keeps the query from being expanded), the camera
// lookup comes before the audible byte is set again, and the copy into the request sits after the flags, index
// and callbacks stores with the result flag set last.
// score 110 (was 110): frame 0xc and entry copy agree; audible offset uses request storage
// instead of retail's temporary/copy, and the first-player query still expands.
// MiniMax E (11-14): no new form, no lower score (110, was 110): retail calls the first-player query out of line
// where this build expands it, and retail's audible arm holds the offset in a stack temporary that is copied into the
// request after the 0x21bfb0 call; that arm measures 127 to 134. The query's declaration is in another file.
// MiniMax B (11-12): no new form, no lower score (110, was 110): retail calls the first-player query 0x14dde0 out of
// line where this build expands it, and retail's audible arm keeps the offset in a stack temporary that is copied into
// the request after the 0x21bfb0 call (that arm scores 127-134). Marking the query noinline gives 25 at 509 bytes but
// costs three matched callers, and the declaration of the query is not ours to change.
// MiniMax I (11-09): no new form, no lower score (110); retail calls the first-player query out of line where our
// build expands it, and retail's audible arm keeps the offset in a stack temporary that is copied into the request
// after the 0x21bfb0 call (that form scores 127-130, worse than the kept 110).
// MiniMax S (11-06): no new form, no lower score: the source copy is still scheduled differently from retail's and the first-player query is still expanded instead of called; the frame and the entry copy agree.
// MiniMax S (11-06): no new form, no lower score: the source copy is still scheduled differently from retail's and the first-player query is still expanded instead of called; the frame and the entry copy agree.
// Lane 14 r57 (plain): the audible arm through a local offset copied into the request after the 0x21bfb0 call
// (retail's [esp+0x10] temporary; the arm is then retail's but for detail held in EDI) 130 at 534 bytes, with the
// copy after the callbacks 127, the offset declared once at the top for both arms 127, `result = true` last 132,
// a definition-index local for the lookup and the call 159. Diagnostic: noinline on this file's declaration of
// the query leaves it inlined (127). The query's expansion still costs the else arm 26 bytes.
// Round 28 (lane G): what still differs is the first-player query: retail calls 0x14dde0 out of line
// and our build inlines it, and the audible arm's detail then stays in EDI where retail reloads it;
// the rest of the body is retail's. The out-of-line forms are the implied-test ones the 2026-10-30
// ruling rejects, so the body stands.
// Round 8: the first-player query stays inlined whatever the else arm's shape: the next-player step
// through the out-of-line 0x14de10 (diagnostic) 97 with the query still inlined; the skip loop as a
// for, `while (skip-- > 0)`, an inverted count test and a guarded do-while all unchanged (154 fast).
// Shared offset 170f; direct source 192f; memcpy 170f; tag first 192f; mode arms/type last 168f;
// offset publication last 167f; camera-position receiver 169f. Fast control 170, result first 154f/138 plain.
// Round 178: native short selection/count/both and unsigned selection 146/140/147/146;
// shared position add 138, with native count 140; preparation noinline/inline 138/138.
// Original body and interfaces restored; source-copy scheduling and first-player expansion remain.
// Round 396: result initialization after copy/clear/mode 154/154/176; success-default 183;
// admission result 186; result homes prepared/request_ready/success 138 each.
// Existing first-player query noinline 25 at 509/508, plain; rejected for three matched-caller losses.
// Round 398: input-source pointer/reference/value/const-value 157/157/194/194;
// const pool receiver with source pointer 157; direct destination with input pointer/value/const-value
// 188/184/184. Original complete source observations and body restored.
// Round 186: caller-only query noinline/inline 138/138; mode predicate 138;
// destination after copy/reference 138/138; offset workspace name 138;
// caller noinline with later destination 138; mode with later destination 138.
// Round 77: a noinline first-player query plus a header copy for its three inlining callers matched,
// but DECOMPILING.md rules out added noinline, so it was reverted; mode before type, audible stores in
// struct order, vector3f_add for the position and the camera taken first in the else arm 133 (under the
// keep bar, restored).
// Round 166: a third conditional level above the query keeps it out of line (LTCG's static profile counts
// tests the optimizer later drops): `else if (sound->source.audible != 1)` 25 at 509/508, and with round 77's
// three forms a byte match, not kept (the test is implied by the `if` above). Plain else with the struct-order
// stores, vector3f_add and the camera first 133 (under the keep bar); vector3f_add alone 138, kept.
// Round 108 (plain checks): player count read before the audible test with `else if (player_count > 0)` 153;
// the skip loop as a for with the query in its init 138; the arms swapped (`!= 1` first) 155; camera fetched
// before the audible store alone 139 (535 bytes); then-arm stores in struct order alone 136. The query stays
// inlined in all five. Original body restored.
// Round 319: Enclosing player-count lifetime with test-produced result, inactive-first
// arm and native publication-order subsets 165/210/173/208/164/210/172/208
// (reduced control 141, full 138). All restored; query expansion remains.
// Lane 17 round 5 (plain): out-of-line 0x14de10 for the skip step 97 at 495 bytes (retail inlines that step; not
// kept); counted-up skip loop 138; camera looked up at each use 157; flags before result in the else arm 138;
// type before the source clear 137; mode before type 134 (prefix exact to +0x7c); with it, detail address taken
// 134 (diagnostic); offset copy after the callbacks 132, between flags and index 133; with that, the position sum as
// offset + camera 132 (retail's operand order); with that, size before flags 132, result before the request stores
// 127 (kept: mode before type, offset after callbacks, offset + camera, result first), audible after the camera 133.
// Lane 5 round 113 (previous note 127, was 138; fast with 0x21b0e0, agrees with plain): the existing
// sound_definition_get with the named type field 127 (same code); the mode as `!definition[4] ? 2 : 0` 127 (same code);
// the else arm as `else if (count > 0)` reading the count in the condition 129; a short skip 137; the query called
// before the random draw 137 (still inlined); a colder call site in 0x21b0e0 (diagnostic, folded pointer tests) 127:
// the caller's site does not decide the query's inlining here.
// Lane 10 round 34 (fast): count through a table pointer local 139; camera after the offset call 152; skip loop as a
// counted for 139; result set before the random draw 197; diagnostic: a real extra test on the count makes the query
// a call (124 with the extra compare), so the cause is still the call site's static frequency.
// Round 254: Reduced common finalization with unavailable-player/completed-request exit and
// bool/byte/char/long result carriers 139/168/168/185/139/168/168/185. All restored.
// Lane 9 round 67 (from 127; fast alone with 0x21cc60 controls 139 at 543 bytes, the reduced image differs from the
// one built with 0x21b0e0): the existing 0x20b100 for the draw 127 plain (inlined to the same code); the count read
// at each use 141 fast; the draw through _random with file and line 139 fast (same code); `player_count != 0` 139 fast;
// `while (skip != 0)` 139 fast. The query stays inlined in all five. Diagnostic: an extra inlined vector add in the
// audible arm leaves it inlined too (607 bytes), so it is the call site's static frequency, not an inline budget.
// Round 48 (m3 lane 11, plain): the file is already /Ob1 and 0x11b350 (an /Ob1 file) inlines the query in retail,
// so the caller's flags are not the lever. The player count through a small inline accessor (one more inlined call
// site) 127; the audible test through a named bool 127; the test as a two-arm switch on the mode field 164 (540
// bytes, query still inlined); accessor and bool together 127; the accessor returning short into a short count 129.
// Lane 18 round 17 (an LTCG link of this file's generated unit, 85 objects, equal to the full listing): the skip
// loop as `while (skip-- != 0)` 127; the count test `!= 0` 127; `player` declared before the draw 127 (all three
// identical, the query stays inlined); the skip as the for's own counter harness 121 against the control's 110
// (533 bytes); `result = true` at the arm's top harness 177. The query's body (0x14dde0) sits in a file another
// lane holds this round, so its inline cost was not tried from the callee side.
// Round 128 (m3 lane 6, plain): retail calls 0x14dde0 from seven sites (0x1132f0, 0x125b40, 0x1391ed, 0x1df3e0,
// 0x219ed0, 0x240820 and this one) and inlines it at four (0x11b350, 0x13c250, 0x15c150, 0x225730); only this
// site differs. 0x14dde0's body as `return local_player_next_inline(NONE);` (same bytes, larger before folding)
// 127, every caller unchanged; the count test as `>= 1` 128, as `!= 0` (diagnostic) 127, the query still
// inlined; the definition index named once for the lookup and the audible arm's call 159; the camera position
// as one pointer local for the add and 0x11bed0 125 (two points, not kept).
// Round 226: caller/helper expanded control 127 (narrow control 139); native flag 127, offset setter
// 151, flag/offset 151, velocity setter 132, flag/velocity 132, both setters 156, all three 156,
// shared word flag writer 127. Original body restored; query expansion and detail retention remain.
// Round 48 (m3 lane 11, plain): the file is already /Ob1 and 0x11b350 (an /Ob1 file) inlines the query in retail,
// so the caller's flags are not the lever. The player count through a small inline accessor (one more inlined call
// site) 127; the audible test through a named bool 127; the test as a two-arm switch on the mode field 164 (540
// bytes, query still inlined); accessor and bool together 127; the accessor returning short into a short count 129.
// Round 69 (lane 16, fast with 0x21b0e0, which agrees with the plain check here; with 0x14dde0 alone the reduced image
// gives 139 at 543 bytes): `__assume(skip < player_count)` before the query 127 (same code); the random draw, the
// query and the skip loop in one forceinline helper taking the count 127 (same code); skip and player declared at
// the top of the else arm 127 (same code); the audible test on the request's copy 170; one offset vector shared by
// both arms 127 (same code). The query stays inlined in all five.
// Round 290: Shared offset/outer selected-player/outer camera workspace subsets 1-7 all 127;
// complete workspace with native signed count 129. Original declarations and count restored;
// entry frame/copy agree, detail retention and first-player expansion remain.
// Round 289: signed-byte selected player, with native count/skip and shared offset
// workspace subsets: 132/134/148/149/132/134/148/149. Original carriers and complete body
// restored; detail retention and unwanted first-player expansion remain.
// Round 291: Source/offset/velocity overlap-safe CRT copies, subsets 1/2/4/3/5/6/7,
// then all with native flag, 190/180/123/193/185/174/186/186. Four-point best rejected; original copies restored.
// Round 247: Native request-offset output workspace with four complete publication orders and
// early/late success: 110/110/110/110/110/110/110/110. Keep original field order and early success,
// 110 plain at 508/508; detail retention, offset publication and first-player expansion remain.
// Round 251: Complete two-use camera-position value, mutable/const with original/audible-done/no-player-done
// finalization, 168 in all six forms; native short count on the final two graphs 169/169 (reduced control
// 124). Original whole body restored at full score 110; query expansion and detail retention remain.
// Round 253: Final-position offset production with native count, source flag member and byte-result
// subsets 0-7: 161/161/161/161/164/164/164/164. All original storage and source restored;
// frame ownership regresses and the first-player query still expands.
// DL241: Counted actual first/next-query dispatch, long/short/word/dword visits with
// native/temporary audible output: 195/199/199/194/217/222/222/216. All regress; original two-
// stage selection and body restored. Entry frame/copy agree; first-player expansion and detail
// retention remain.
// Round 469: One counted first/next-player traversal, short/word/long/dword visit counter, then enclosing selected-player lifetime: 121/121/129/131/121/121/129/131. Original two-stage selection restored; query expansion remains.
// Round 473: Complete failure-valued bool/byte/short/long completion, with
// request/native-local audible offsets: 144/144/143/142/168/168/168/167.
// All restored; first-player expansion and detail/offset homes remain.
// N322: Original positive byte/char/short/word/long/dword completion carriers:
// 131/131/135/135/134/134; native long/byte admission-produced results 176/159.
// Original common tail, result, native offset and complete body restored; first-player expansion remains.
// Round 368: Uniform direct request/source/tag roots, seven subsets, then all with native count/skip:
// 154/173/155/162/136/169/151/149; original complete body restored.
// DL247: Coordinated ordinary-inline first-player contract with native offset, CRT source
// copy and repeated definition index: 110/134/110/134/141/165/141/165. All provider users
// retain their preview scores; query still expands. Original contracts and body restored.
// DH301: Whole detail-input native/immutable/assignment/memcpy ownership, each with
// original or twice-used definition-index ownership: 167 in all eight forms. All regress;
// original complete input observations and body restored. Detail/offset transport and
// first-player expansion remain; frame 0xc agrees on the original body.
// Round 345: existing bounded-draw/next-player/camera forceinline declarations, seven subsets; all with
// nested generator: 110/110/110/110/110/110/110/110. Original body and contracts restored. Detail/offset
// transport and first-player expansion remain.
// J241: Shared offset generation with native aggregate/vector-setter/CRT publication and
// early/late completion 188/190, 197/199, 188/190; native short-count pair 188/190. Frame
// grows from 0xc to 0x10; first-player query remains expanded and the shared graph has four
// static calls versus six in retail. Original entire body and all offset/camera observation
// points restored; detail/offset transport and query expansion remain.
// DL251: Zero/nonzero first-player initialization, aggregate publication before or after request
// metadata, retail camera order, then existing vector setter: NOT kept even at 10 because the
// redundant guard requires a byte match; original query expansion and offset publication remain:
// 129/26/25/26/11/10/114/114.
// Original complete source restored; no eligible gain.
// B389: Positive branch-assigned completion without an entry default, bool/byte/short/long,
// with original then early audible completion: 152/159/174/176/152/159/174/176. All regress;
// original completion and full body restored; first-player call and detail/offset homes remain.
// Y560: Complete camera const-pointer/reference/const-reference/value at the lookup,
// original audible output then temporary/copy: 124/124/124/137/137/137/137/150. NOT kept:
// no byte match; original camera and complete body restored; first-player expansion remains.
// M343: One admitted-request graph from the reused attached-source outcome, bool/byte/short/long,
// with native audible offset 154/154/156/156, with temporary/copy 182/182/183/183. Original
// complete body restored; query expansion and detail/offset homes remain.
// NOT kept: unmatched admission outcomes; every form regresses.
// J246: Actual mode value reused for admission/publication, char/byte/short/long:
// request output 131/131/132/132; native temporary/copy 158/158/160/160.
// NOT kept: sign extension replaces the native mask, lengths grow to 518/540,
// and the first-player query still expands. Original whole body restored.
// B406: Final output-mode completion, bool/byte/short/long positive 146/146/146/146;
// complementary output-mode completion 145/145/145/145. Original carried AL result
// and entire body restored; native first-player call and offset/detail homes remain.
// B410: Native input-detail/pooled-sound/output-source lexical homes, seven subsets,
// then the complete request/tag/player/camera/completion identities: 110 each.
// Original names and whole body restored; first-player call expansion and native
// detail/offset transport still differ.
// M353: Shared admission/traversal remaining count, long/short with while/for,
// native audible output 110/110/113/113; temporary/copy 130/130/141/141.
// No gain; original separate count/skip, output and complete body restored.
// DH332: Typed source/offset/velocity copies, seven subsets then complete backward ranges:
// 172/181/202/114/165/175/196/182. NOT kept: all regress; query expansion and detail/offset transport remain.
// Original complete body and contracts restored.
// DH336: Declared byte/char/word/long completion with original bool storage,
// request output then native temporary/copy: 110/110/129/128/127/127/153/152.
// Original Boolean contract and complete body restored; first-player expansion remains.
// Y581: Serial attached-completion then fallback dispatch, bool/byte/short/long,
// original request offset 110/131/135/134; native temporary/copy 134/151/188/187.
// NOT kept: tested completion requires equality; first-player query still expands.
// Original whole body restored; native detail/offset transport remains.
// B448: Complete fallback selection/placement/publication provider, detail and source pointer/reference, forced/ordinary inline:
// 159/159/159/159/434/434/434/434. NOT kept: no byte match; complete original body restored.
// M390: Success-owned common request-flags publication, dword/long/word/byte,
// original output then native temporary/copy: 167/167/171/157/196/196/200/191. NOT kept: tested
// completion needs equality; original body restored, query/offset transport remains.
// Round 53 (m3 lane 2, fast with 0x21b0e0): shapes meant to cool the query's call site: the player arm with its own
// finalization and `return true` 190 (535 B); both arms returning 180 (533); an early `return false` with its own
// finalization when no player 180 (524); the audible arm jumping past the else 110; the query in a `for` initializer
// 110; the mode through a named long 110 (same code). The query stays inlined in all six; `return` shapes do not cool it.
// B448: Complete fallback selection/placement/publication provider, detail and source pointer/reference, forced/ordinary inline:
// 159/159/159/159/434/434/434/434. NOT kept: no byte match; complete original body restored.
// AC559: Whole signed player-count admission/rejection, bool/byte/short/long:
// eight at 110, 508/508. NOT kept: no equality or query-call recovery; original
// result, live count, request transport, queries and complete body restored.
// MiniMax C (11-05): no new form, no lower score: the first-player query is still expanded here, and
// the audible arm still stores the offset in the request instead of retail's temporary and copy.
// Round 152 (m3 lane 6, fast with 0x21b0e0): `while (skip--)` 110; the offset declared at the top of the player block 110;
// `result = true` before the player flags 110, at the end of the audible arm 110 (same code each); the player count read
// before the audible test (plain else) 127. Diagnostic: a plain out-of-line next-player helper in this /Ob1 file stays a call
// and the query stays inlined (143, 473 bytes). Lead: retail inlines 0x14de10 here through LTCG, ours through the header twin;
// if LTCG spends its inline budget on the hotter skip-loop site first, the query would stay out of line. Testing it needs
// 0x14de10 inlinable by LTCG (its file, src/unknown_14b560.cpp, was held by another lane this round).
// Round 154 (m3 lane 5; plain unless marked fast): that lead tested: the skip step through the real 0x14de10 with its noinline
// dropped 110 (same code; LTCG inlines the step but still inlines the query, and 0x219ed0 0 -> 110 inlines 0x14de10 as well);
// with the draw through the existing 0x20b100 too 110 (same code); 0x14dde0 as `return function_14de10(NONE);` (no noinline)
// 110 (0x219ed0 110, 0x13c250 2); the player arm as a separate `if (!result)` block 110 fast; the mode as an if/else 110 fast
// (same code each). Diagnostic, not keepable: `#pragma optimize("s", on)` 254 at 405 bytes (frame pointer, and the query, the
// step and the camera lookup all called), so retail is speed code; but retail does not align the skip loop where ours pads it
// with `lea esp, [esp]`, which also says retail's player block has a lower static frequency. Every retail site that inlines
// 0x14dde0 (0x11b350, 0x13c250, 0x15c150, 0x225730) has the call at conditional depth 0-1; every one that calls it (0x125b40
// 4, 0x1df3e0 3, 0x219ed0 3) at 3 or more; ours is at 2 (else, count test).
// P384: Complete detached-source admission in bool/byte/char/signed-char/short/word/int/long:
// 110/110/110/110/110/110/110/110. NOT kept: no equality or first-player call recovery.
// Original source observation, direct attached test, both complete request arms and body restored; detail/offset transport remains.
// Round 222 (m3 lane 3, fast with 0x21b0e0): a 32-form screen of five forms alone and together: the skip loop as
// `for (; skip > 0; --skip)` 110 (same code); the query before the draw 112; the audible offset through a temporary copied
// after the 0x21bfb0 call 134; `result = true` first in each arm 151; a short count 110 (same code); best combination 110.
// The query stays inlined in every form.
// Round 61 (m3 lane 2, fast with 0x21b0e0; baseline 110): `do { } while (false)` around the player block 251 (589 B), around
// the whole else arm 251 (589 B); the skip loop as `while (--skip >= 0)` 112; the player declared ahead of the draw and
// assigned after it 110 (same code); the count test as an empty `<= 0` arm with the block in its else 110 (same code); the
// skip loop as a guarded do-while with a pre-decrement test 114 (510 B). The query stays inlined in all six. The audible
// field is a 4-bit value and retail's else arm starts at the count read, so no test on it is hidden there.
// Round 98 (m3 lane 16, fast with 0x21b0e0; aligned count in brackets, control 110 [25]): one offset vector at function
// scope, filled by 0x21ce60, passed to 0x21bfb0 and assigned to the request's offset: the assignment first 134 [34]
// (534 bytes), after the callbacks with the result first 127 [26], after the size 135 [34], result last with the
// assignment after the callbacks 132 [34] or first 134 [34]; the assignment through the existing vector3f_assign after
// the callbacks, first or after the size 151/149/151 (550 bytes, float moves); the arms swapped under `!= 1` 119
// [40] (510 bytes), with the offset vector 151 [48]; the query stays inlined in all ten. Diagnostic (a repeated
// count test, always true, reverted): the query becomes retail's call and the audible arm is then retail's exactly
// with the order flags, index, callbacks, offset assignment, size, `result = true` (15 [7], 509 bytes; memcpy for the
// assignment is the same code; the assignment first, second or third 19/18/17, after the size 31, with the result
// first 24/23/22/20/35); the 7 left are the player arm's flag byte in DL for CL and the listener base loaded before
// the index is scaled. Without the query's call that form reads 132, so nothing is kept.
// Round 108 (m3 lane 9, fast with 0x21b0e0, control 110): the definition read in place (no `definition` local) 154; the
// player arm's `source->audible = 1;` before the draw 112; the camera read at each use 122; `request->type = 0x10;` before the
// mode 114; the player arm's `request->flags = 7; result = true;` before the camera lookup 139; `definition[4] == 0 ? 2 : 0`
// 110 (same code). The query stays inlined in all six.
// M3 lane 10 r89 (fast with 0x21b0e0, 0x14dde0, 0x219ed0): the definition moved after its caller 0x21b0e0 (with a
// declaration) 110; `--skip` before the step in the skip loop 110; `0 < player_count` 110; a const sound pointer 110;
// `inline` on this definition 110 (0x21b0e0 still calls it). The query stays inlined in all five. Sites seen: 0x11b350
// (depth 0) and 0x13c250 (depth 1) inline it, 0x1df3e0 (`a && b && !c`) and 0x219ed0 (`a && b`, then the audible test)
// call it; retail's else arm has only the count test above the call (no hidden test in its code), so what differs
// is the call site's static frequency as LTCG estimates it.
// MiniMax D (11-10): no new form, no lower score: the first-player query is still expanded here where retail
// calls it, and every way to make the call is outside this file or a forbidden form.
// R149 (m3 lane 7, fast with 0x21b0e0): new helper shapes for the random-player pick, all leaving the query inlined or
// the helper out of line: count test, draw, query and skip loop in a helper returning whether a player was picked (the
// caller's test then threads away) as `inline` or `static` 268 (390 B: the helper stays a call), as `__forceinline` 110
// (same code); the same helper returning the player or NONE, the caller testing `!= NONE`: forced 159 (518 B, the NONE
// test is emitted, query still inlined), `inline` 276 (382 B); draw, query and skip loop in a helper taking the count
// (the count test stays in the caller): `inline` or `static` 219 (397 B), forced 110 (same code).
// R151 (m3 lane 7, fast with 0x21b0e0, 0x14dde0, 0x14de10 and the query's ten matched callers): callee-side spellings of
// 0x14dde0 to change its inline cost: the scan without the globals local 110, as a while loop 110, through a const
// globals pointer 110, with `i` declared before the loop 110 (each the same bytes there, the query still inlined here);
// an early `return i` in the loop 108 but
// 0x14dde0 then differs (34 bytes) and 0x219ed0, 0x13c250, 0x15c150, 0x225730 lose; the scan tested on `result == NONE`
// 129 with the same losses (37 bytes). The site-frequency lever left is the ruled-out always-true test above the call.
// Round 113 (m3 lane 9, fast with 0x21b0e0, 0x14dde0 and 0x219ed0; 0x14dde0's file is held by another lane this
// round, so only caller forms): the offset generator called before the random draw 141 (514 B), between the query and
// the skip loop 146 (537 B); in the player arm, `source->audible = 1` after the offset call 113, last 110; the velocity
// before the compressed forward 103 (masked 30 -> 36, away from retail's forward-first order); the location call after
// the forward and velocity 112, before the position add 113; velocity before the location call 112; flags and result
// before the forward and velocity 130 (511 B); the forward before the position add 111. The query stays inlined in all ten.
// Round 173 (m3 lane 6, plain with 0x219ed0/0x14dde0, both stay MATCH): the skip step through the real 0x14de10 instead of
// the inline copy (diagnostic) 143 at 473 bytes, the query still inlined; the count tested `!= 0` 110 (same code); the skip
// loop as `while (skip != 0)` 110 (same code); the count read at each use with no local 110 (same code); the skip loop as a
// counted for 110 (same code); the count test as `>= 1` 110 (same code); the skip loop as `while (skip >= 1)` 110 (same
// code); skip and player declared at the top of the else arm 110 (same code). The query stays inlined in every one; the
// known match needs the ruled-out implied test.
// M3 lane 3 r238 (fast with 0x21b0e0, 0x14dde0, 0x219ed0): the flag7 store before the requested-audible copy at the end
// 110 (other code, aligned 33 -> 35); the query stays inlined. I found no other caller-side form these notes do not list.
// P459: Raw source-mode char/short/long/byte payloads at the original attached guard, original/native temporary output:
// 110/110/110/110/127/127/127/127. NOT kept: native first-player call and detail/offset transport not recovered; original complete body restored.
// M3 lane 7 r161: no unlisted form found (each candidate, from the query's position to the skip-loop and temp-offset
// shapes, is listed above); the first-player query's call boundary is still the whole difference.
// M3 lane 6 r182 (fast with the query's callers and its four inlining sites, control = full 110): 0x14dde0's scan
// through a walking element pointer 110 (the query still inlined; 0x14dde0 3 and its four inlining sites 2-4); 0x14dde0
// as a `while (i < 4 && ... == NONE) i++` search with a ternary return 129 (486 B; 0x14dde0 20, 0x13c250 268); the
// audible arm's `source->audible = sound->source.audible` 110 (same code); the player arm's four spatial stores
// through one `s_sound_position *spatial` 110 (same code); a true `__assume(sound->source.audible != 1)` at the top
// of the player block 110 (same code: an assumption is no conditional level for the call site). The query stays inlined.
// MiniMax S (11-14): no new form, no lower score (110): the acquisition schedule and the first-player query (expanded
// here, called in retail) are unchanged; the earlier rounds' result, workspace, copy and payload forms land at 110 or
// worse, and the call boundary of that query is the whole difference.
// P525: Actual request flags/mode/type full-width signed field storage, seven
// graphs then complete int units: eight 110 at 508/508 bytes. NOT kept: no native
// offset transport or first-player call recovery; original request record and complete body restored.
// Round 248 (m3 lane 3, fast with 0x21b0e0, control 110): the query stays inlined in all five. `if (!result)` in place of
// `else` 110 (same code: the flag test is folded before the inliner weighs the site, unlike round 166's memory re-test);
// the arms as two tests of a named `bool audible` 138 (518 bytes); the player-picking arm first with its own return and the
// tail written in both arms 159 (537 bytes); retail's audible arm (offset in a temporary copied into the request after the
// 0x21bfb0 call, result set last) 134 (534 bytes); that with `player` declared at function scope 134. The query's ten other
// call sites are all matched (six call it, four inline it), so its own body cannot move.
// P562: Actual count/remainder/selected-player declarations at function entry,
// six orders and two full lexical graphs: 110/110/110/110/110/110/110/110. NOT kept:
// every form ties; original declarations, producers and whole body restored.
// Frame 0xc agrees; native detail transport and first-player call remain.
// @retail 0x21cc60
bool looping_sound_prepare_detail(s_type_a82d9f const *detail, long looping_sound_index, s_looping_detail_request *request)
{
	bool result = false;
	s_type_5ef569 *sound = (s_type_5ef569 *)LOOPING_SOUNDS->data + (looping_sound_index & 0xffff);
	byte const *definition = g_4e3b44[detail->sound_definition_index & 0xffff].bytes;
	s_type_99c531 *source = &request->source;
	*source = sound->source;
	source->unknown02 = 0;
	request->mode = definition[4] ? 0 : 2;
	request->type = 0x10;
	if (sound->source.audible == 1)
	{
		source->audible = 1;
		vector3f offset;
		function_21ce60(detail, &offset);
		function_21bfb0(looping_sound_index, detail->sound_definition_index, (s_sound_marker const *)&offset, source);
		request->flags = 0x2f;
		request->looping_sound_index = looping_sound_index;
		request->callbacks = &g_44a130;
		request->offset = offset;
		request->tracking_data_size = sizeof(request->offset);
		result = true;
	}
	else if (sound->source.audible != 1)
	{
		long player_count = *(short *)&g_4e8c20->unknown00[8];
		if (player_count > 0)
		{
			long skip = random_index(&g_4e7408->seed, (short)player_count);
			long player = players_first_active_local_player();
			while (skip > 0)
			{
				player = local_player_next_inline(player);
				--skip;
			}
			s_local_camera *camera = local_camera_get(player);
			source->audible = 1;
			vector3f offset;
			function_21ce60(detail, &offset);
			vector3f_add(&offset, (vector3f const *)&camera->position, (vector3f *)&source->spatial.position);
			function_11bed0(&source->spatial.location, &camera->position);
			source->spatial.compressed_forward = vector3d_compress(g_4687a8);
			source->spatial.velocity = *g_4687a4;
			request->flags = 7;
			result = true;
		}
	}
	source->requested_audible = source->audible;
	((s_looping_source_flags *)source)->flag7 = true;
	return result;
}

bool g_4e636d;
real sound_get_minimum_distance(s_sound const *sound, long definition_index);

/* reads the distances of the definition's first track that has a loop sound
   (the maximum is read and dropped) and then scans the detail sounds; retail
   tests the first track on every pass and keeps both distance reads out of line */
// @retail 0x21d060
void function_21d060(long definition_index, s_type_99c531 const *source)
{
	if (g_4e636d && source->audible == 1)
	{
		looping_sound_definition *definition = (looping_sound_definition *)g_4e3b44[definition_index & 0xffff].bytes;
		short i = 0;
		while (i < definition->track_count)
		{
			looping_sound_track_definition *track = definition->tracks; /* never advanced */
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
extern s_sound_voice *g_4e6378;

struct s_looping_voice_view
{
	long sound_index;
	byte unknown04[8];
	short channel_index;
	byte unknown0e[0x24 - 0xe];
};

void function_126960(s_sound_playback *sound);
__declspec(noinline) void __stdcall function_127320(long datum, long count);
void function_128500(long sound_index, s_looping_voice_counts *counts);
short function_128a60(long sound_index, short count, short const *voice_indices);

/* retail expands the permutation getter in function_21c190 and calls it elsewhere; these inline
   redeclarations give the compiler that freedom. clang rejects an inline declaration after a
   non-inline definition, so the port build leaves them out. */
#ifndef __clang__
inline dword looping_sound_get_permutations(s_looping_playback_definition *playback, s_type_5ef569 *sound, looping_sound_definition *definition, long track_index, short arg_58ecd0, bool clear);
inline void looping_sound_set_permutations(s_type_5ef569 *sound, looping_sound_definition *definition, s_looping_playback_definition *playback, long track_index, short arg_58ecd0, dword permutations, short permutation);
inline long looping_sound_get_previous_permutation(looping_sound_definition *definition, s_looping_playback_definition *playback, long arg_58ecd0);
#endif

// MiniMax C (11-10): no new form, no lower score (35); a permuter run over the body (35 tries) stayed at 35, `int previous` for retail's movsx measures 101 (618 bytes) and the set path's store written through a pointer local 35 (0x21cbe0 still matched); all restored.
// score 35 (was 35): the get path is retail's since 0x21cb90's shared-state test is two bit tests; left:
// the set path reads the track index inside its arm (`add eax, 7`) where retail reads it before the
// flag test (`lea [x + x*4 + 0x23]`), retail extends the previous permutation (`movsx eax, ax`), retail
// spills the definition before the result byte, and the 0x2194c0 arm's `push ebx`/`lea edx` order
// (BLOCKED-BY 0x2194c0's parameter order). Earlier: both permutation paths read the track index inside
// their arms and retail loads the flags into EAX for the take test.
// Round 36: the take twin indexing the track entry twice 146 (confirmed); the previous value through
// the existing 0x21cc30 with an `inline` declaration 129 (retail's `movsx`, confirmed); the helper
// without `inline` 172 (called out of line); `long previous` 129 (the same `movsx`). All restored.
// Round 106: the transition flag set through the existing word_flags_set 75 (kept: the flag store
// through a pointer stops the track-index read being reused across the pitch-range call, so the
// definition takes ESI); the playing record before the definition 50 (kept); on that, `result`
// declared before the pitch-range call 48 (two points, not kept); the previous value through the
// existing 0x21cc30 with an `inline` declaration 127 (retail's `movsx`, one instruction more);
// the set through the existing 0x21cbe0 with an `inline` declaration (same code as written);
// 0x21cb90 indexing the track entry twice 146 (its own 10 unchanged; the take path then reads
// the index before the test with retail's `lea`); with `result` late and 0x21cc30 65; `long
// previous` 65 (same code).
// Earlier: result first 176; tag per use 236; tag/range/mask names 176; outputs declared first 176;
// counts at entry 176; reasons before span selection 176; native selected voice group 188; short
// previous 166. Round 180: existing get/previous/set helper calls, seven subsets 215/199/245/224/282/
// 269/315 (called out of line); short previous in if/else arms 166. Round 189: direct offset/track/both
// 166/166/166; update receiver at each use 187; char/short/long result 172/159/160; short result with
// offset/track/both 159; separate success return 137 (frame 0x5c, no result byte); on it long
// previous/range/permutation/all 166/152/177/165; direct false default 137. Round 191: admission
// result in bool/byte/short/long 146/147/160/156, with tag/mask/range names the same.
// Round 82: one `result` set by the stop path 166 (retail frame and both tails); existing set-chunk
// call (same code); the take twin written single-exit 97; reason before indices 93; the existing get
// helper with an `inline` declaration in place of the twin 93 (same code, the big callers unchanged);
// existing set-permutations call 224 (out of line); existing previous call 192 (out of line), with an
// `inline` declaration 163 (inlined, adds retail's `movsx eax, ax`, which shifts the listing; all
// three helpers so 161); `long previous` 163 (the same `movsx`); take twin `__forceinline` 166; flag
// store through a second record lookup 156 (88 on 97); the set-path index read into a local before
// the flag test 163 (still read inside the arm); the record before the definition 94; the track
// definition before the state offset 93.
// Round 307: Complete stable track/policy/range input subsets 109/174/179/194/195/188/199;
// all with widened previous result 201. Original field observations and native scalars restored;
// track-index retention, definition/mask/range homes and flag/index schedule remain.
// Lane 13 round 24 (previous note 50, was 93): 0x21cb90 indexing the entry twice with a long previous 67; the
// pitch-range result as long 79; previous preset to NONE and set under the flag test (long) 136; 0x21cb90 with the
// fallback arm first 50 (same code); 0x21cb90's track index as char 50 (0x21cb90 24, 0x21b940 23, 0x21c400 378).
// Lane 5 round 113 (fast, agrees with plain): the set path through the existing 0x21cbe0 with an `inline` declaration
// in place of its body written by hand 50 (same code, kept); 0x21cb90's track index short 50 (0x21cb90 24, 0x21c400
// 370); a flags local with the twice-indexed take 146; 0x21cc30 with an `inline` declaration on this body 129 (619
// bytes, retail's `movsx eax, ax`), with the twice-indexed take 67 (aligned 25 of 180 against 26: round 106's and lane
// 13's forms, confirmed); the twice-indexed take alone 146 (confirmed). Diagnostic: 0x2194c0's parameters swapped
// everywhere 49 (0x21cb90 matches); the 0x2194c0 arm's argument schedule here mirrors the 0x219370 site's, not that
// cause.
// Round 442: native byte selected range/full count/full voice-result domains, seven subsets
// 92/110/125/61/101/109/126; complete graph with result initialized before pitch selection 125.
// Original scalar domains, shared helpers and body restored; early index/flag scheduling remains.
// Round 142 (fast; aligned count in brackets, control 50 [43]): `bool result = false` after or just before the flag store 48 [41]
// (retail's `mov [esp+0x1c], esi` first; under the keep bar, restored); 0x21cb90 with a flags local 50, with that and the twice-indexed
// take 146 [43]; the twice-indexed take with 0x21cc30 inline 67 [40]. Diagnostics, the take written out here (not keepable): 53 [20],
// with an entry pointer and flags local 138 [22], with 0x21cc30 inline 122 [19] and 150 [21], the set path written out as well 53 [20],
// 138 [22] and 150 [21], with the result moved 51 [18]. Diagnostics, 0x2194c0's parameters swapped everywhere (0x21cb90 0): 49 [30], with
// the result moved 47 [28], with the twice-indexed take 144 [28], with 0x21cc30 inline 65 [25]. BLOCKED-BY 0x2194c0 for that arm's registers.
// F361: Entry-declared result, false initialization after playing/tag/offset/track/
// handle/playback/pitch/take producers: 50/48/48/48/48/48/50/56, all at 616 bytes.
// NOT kept: two-point gain below threshold; original initializer and complete body restored.
// Round 110: two-use long/short track-index locals 142/162 (619/628 bytes); force-inline get/set
// declarations 50 each (same code); long or nested previous 129 each; force-inline previous helper 129;
// implicit previous conversions 50 (same code). NOT kept: every gain-free form; original body restored.
// MiniMax C (11-05): no new form, no lower score: the take path still tests the flags in memory where retail
// loads them into EAX, and the previous value still comes back without retail's movsx.
// Lane 13 round 66 (fast, plain for the kept form; aligned count in brackets, control 50 [43]): 0x21cb90's test as
// `(flags & 0x10) || (flags & 0x20)` 35 [11] (kept: retail's flags load into EAX, track index read before the test
// and `lea`; 0x21cb90 still merges it into one memory test, 10); with the twice-indexed take 35 (same code); the
// twice-indexed take alone 146 [43]; on 35: the previous value through 0x21cc30 with an `inline` declaration 101
// [9] (618 bytes), with `bool result = false` after the flag store 99 [7]; that result move alone 33 [9] (two points,
// restored). Diagnostics (contributor bodies, not kept): 0x21cbe0's test spelled the same way 114 [8] (retail's set
// path exactly, 0x21cbe0 still a match); with it, the inline 0x21cc30 previous (as a direct argument) and the moved
// result 2 (only the 0x2194c0 arm left); 0x2194c0's parameters as (ref, value) everywhere on top: a byte match here
// and in 0x21cb90. A named set pointer in 0x21cb90's fallback arm 2 (same code).
// Round 222 (m3 lane 3, fast, re-measured on 35): `bool result = false` right after or just before the flag store 33/33
// (two points, restored); `long previous` 101 (618 bytes: retail's movsx, the inlined set path still 2 bytes long), with the
// moved result 99/99; the result declared just before the channel test or after the set-chunk call 177/177 (574 bytes).
// Round 98 (m3 lane 16, plain; APPLIED 11-10 by the m3 coordinator, full check 0 lost, owners still matched), build/r98/held-21c190.patch: lane 13 round 66's recipe
// measured whole in a plain check: 0x21cbe0's test as `(flags & 0x10) || (flags & 0x20)`, 0x2194c0's parameters as
// (ref, value) at its definition and both calls (0x21cb90, 0x219070), the previous value through the existing 0x21cc30
// with an `inline` declaration as the direct argument, and `bool result = false` after the flag store: a byte match
// here and in 0x21cb90 (35 -> 0, 10 -> 0); 0x21cbe0, 0x21cc30, 0x2194c0, 0x219110, 0x21b940 and the other matched
// functions of the two contributor files stay matched, and 0x219070, 0x2192b0 and 0x219310 stay at 3. 0x21cbe0 and
// 0x2194c0 are contributor bodies, so the code is back as it was. Subsets of it (fast, which gives the whole recipe as a
// match too): without 0x21cbe0's two bit tests 97 (618 bytes); without the result move 2; without the inline
// 0x21cc30 previous 110; 0x2194c0's parameter swap alone 33 (0x21cb90 a match in all four).
// @retail 0x21c190
bool function_21c190(s_type_5ef569 *sound, s_type_06b94f *track, long sound_index, dword *seed)
{
	s_looping_track_sound *playing = track_sound_get(g_4e637c, sound_index);
	looping_sound_definition *definition = (looping_sound_definition *)g_4e3b44[sound->definition_index & 0xffff].bytes;
	long offset = g_44a188[track->next_state];
	looping_sound_track_definition *track_definition = &definition->tracks[playing->loop.track_index];
	long definition_index = *(long *)((byte *)track_definition + offset + 4);
	s_looping_playback_definition *playback = (s_looping_playback_definition *)g_4e3b44[definition_index & 0xffff].bytes;
	word_flags_set(&playing->flags, 3, true);
	bool result = false;
	short arg_58ecd0 = function_218f50(playback, playing->pitch_range_index, playing->pitch);

	/* Retail expands the permutation helpers here, but calls them from
	   function_21b940. Keep the same shared/local mask rules. */
	dword permutations = looping_sound_get_permutations(playback, sound, definition, playing->loop.track_index, arg_58ecd0, true);

	short permutation = function_219110((s_set_ref *)playback, arg_58ecd0, &permutations,
		(short)looping_sound_get_previous_permutation(definition, playback, playing->pitch_range_index), seed, NULL, false);
	looping_sound_set_permutations(sound, definition, playback, playing->loop.track_index, arg_58ecd0, permutations, permutation);

	sound_playback_set_chunk(sound_index, definition_index, arg_58ecd0, permutation, 0);
	if (playing->channel_index != NONE)
	{
		s_looping_voice_counts counts;
		function_128500(sound_index, &counts);
		short count;
		short const *indices;
		long reason;
		if (counts.source.count >= counts.source.limit)
		{
			count = counts.source.count;
			reason = 5;
			indices = counts.source.voice_indices;
		}
		else if (counts.definition.count >= counts.definition.limit)
		{
			count = counts.definition.count;
			reason = 6;
			indices = counts.definition.voice_indices;
		}
		else
			count = 0;
		if (count > 0)
		{
			short voice_index = function_128a60(sound_index, count, indices);
			long stopped_sound = voice_index == NONE ? sound_index : ((s_looping_voice_view *)g_4e6378)[voice_index].sound_index;
			if (stopped_sound != NONE)
			{
				function_127320(stopped_sound, reason);
				result = stopped_sound == sound_index;
			}
		}
	}
	track->field_c_4 = track->next_state;
	return result;
}

long function_125f70(long definition_index, s_looping_detail_request *request, long *reason);
// Matches (m3 lane 14 r154, from lane 14 r139's lead) with: the sounds cleared by memset and the mask cleared ahead
// of the gains; a count local in each pitch-range loop; the pitch through a bounds pointer and `lower`, with the
// range-times-gain and playing pitch grouped ahead of `lower` (retail adds the playing pitch first; without the
// grouping pair the full build adds `lower` first, 2); the first loop's range pair read through a pointer at its
// minimum (bounds->minimum / maximum: 4); the active bit tested at each use; the range sound's index named, with the
// entry looked up from the name and the level stored through a second lookup of sounds[i] (retail's two index
// products; through `entry`: 236 at 1907 B); the range's level copied into a long ahead of the sum (retail's stack
// copy; gains[i] read directly: 119); the links' last byte typed char and set to NONE; the detail request's view at
// 0xa0 bytes; the track definition declared ahead of the track; and the ring step stored and then tested. The
// reduced image shows the full build's pitch order only with 0x127e20 on its address list.
// @retail 0x21b0e0
void function_21b0e0(bool update)
{
	long index = next_sound_datum(LOOPING_SOUNDS, NONE);
	while (index != NONE)
	{
		s_type_5ef569 *sound = (s_type_5ef569 *)LOOPING_SOUNDS->data + (index & 0xffff);
		if (update && sound->update_phase != *((byte *)g_4e6380 + 0x7f) &&
			(!(sound->flags & 2) || sound->playing_sound_count == 0))
		{
			function_21b070(index);
		}
		else
		{
			looping_sound_definition *definition = (looping_sound_definition *)g_4e3b44[sound->definition_index & 0xffff].bytes;
			for (long track_index = 0; track_index < definition->track_count; ++track_index)
			{
				looping_sound_track_definition *track_definition = &definition->tracks[track_index];
				s_type_06b94f *track = (s_type_06b94f *)sound->track_storage + track_index;
				track->completed_count = 0;
				if (sound->state == 2)
					continue;
				if (track->sound_index != NONE)
				{
					s_looping_track_sound *playing = track_sound_get(g_4e637c, track->sound_index);
					s_looping_playback_definition *playback = (s_looping_playback_definition *)g_4e3b44[playing->definition_index & 0xffff].bytes;
					s_looping_sound_class *sound_class = &((s_looping_sound_tables *)g_51ebd4)->classes[playback->sound_class];
					if (!(fabs(sound_class->gain_change_rate) < 0.0001f))
					{
						real step = ((s_looping_sound_system *)g_4e6380)->elapsed_time * sound_class->gain_change_rate;
						approach_126660(&track->gain, sound->source.scale - track->gain, step);
					}
					else
						track->gain = sound->source.scale;
				}
				if (update && track->sound_index != NONE)
				{
					s_looping_track_sound *playing = track_sound_get(g_4e637c, track->sound_index);
					long definition_index = playing->definition_index;
					s_looping_playback_definition *playback = (s_looping_playback_definition *)g_4e3b44[definition_index & 0xffff].bytes;
					s_short_bounds *pitch_bounds = &((s_looping_sound_tables *)g_51ebd4)->pitch_modifiers[playback->playback_index].pitch_bounds;
					real lower = (real)pitch_bounds->lower;
					real pitch = (((real)pitch_bounds->upper - lower) * track->gain + playing->pitch) + lower;
					c_class_219e90 *controller = controller_get(sound->controller_index);
					if (controller->definition_index == NONE)
						random_next(&controller->field_8_4);
					dword seed = controller->field_8_4;
					short previous_pitch_range = playing->pitch_range_index;
					short selected = function_218f50(playback, previous_pitch_range, pitch);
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
							s_looping_track_sound *entry = track_sound_get(g_4e637c, current);
							if (entry->definition_index == definition_index && entry->state == 2)
								sounds[entry->pitch_range_index] = current;
						}
						for (long i = 0, count = playback->pitch_range_count; i < count; ++i)
						{
							s_permutation_set *set = &g_51ebd4->sets[playback->pitch_range_base + i];
							short const *range = &((s_looping_pitch_tables *)g_51ebd4)->bounds[*(short *)((byte *)set + 2)].minimum;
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
								function_127320(sounds[i], 8);
								sounds[i] = NONE;
							}
							if ((active_mask & (1 << i)) && sounds[i] == NONE)
							{
								long created = function_21b940(index, definition_index, i, (short)track_index, 2, &seed);
								if (created != NONE)
								{
									if (selected == i)
										track->sound_index = created;
									track_sound_get(g_4e637c, created)->track_value = 0xc2800000;
									sounds[i] = created;
								}
							}
							long sound_index = sounds[i];
							if (sound_index != NONE)
							{
								s_looping_track_sound *entry = track_sound_get(g_4e637c, sound_index);
								long gain_bits = gains[i];
								real gain = *(real *)&track_definition->value08 + *(real *)&gain_bits;
								track_sound_get(g_4e637c, sounds[i])->track_value = *(dword *)&gain;
								entry->loop.unknown07 = NONE;
							}
						}
					}
					else if (selected != previous_pitch_range)
					{
						long replacement = looping_sound_find_sound(playing->looping_sound_index, playing->definition_index, selected, (short)track_index);
						if (replacement == NONE)
							replacement = function_21b940(playing->looping_sound_index, playing->definition_index, selected, (short)track_index, 2, &seed);
						if (replacement != NONE)
						{
							track_sound_get(g_4e637c, replacement)->pitch = playing->pitch;
							function_126df0(1, replacement, track->sound_index, 0.75f);
							track->sound_index = replacement;
						}
					}
				}
			}
			if (sound->state != 2 && !(sound->flags & 4))
			{
				for (long i = 0; i < definition->detail_sound_count; ++i)
				{
					s_type_a82d9f *detail = &definition->detail_sounds[i];
					if (detail->sound_definition_index != NONE && sound->detail_sound_times[i] < ((s_looping_sound_system *)g_4e6380)->time &&
						(!(detail->flags & 1) || !(sound->flags & 1)) && (!(detail->flags & 2) || (sound->flags & 1)))
					{
						s_looping_detail_request request;
						*(word *)&request.source = 0;
						if (looping_sound_prepare_detail(detail, index, &request))
						{
							long reason;
							if (function_125f70(detail->sound_definition_index, &request, &reason) != NONE || reason == 1)
							{
								real delay = function_259d0(&g_4e7408->seed, __FILE__, __LINE__, detail->period_lower, detail->period_upper);
								sound->detail_sound_times[i] = (long)((double)(delay * 1000.f) + ((s_looping_sound_system *)g_4e6380)->time);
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

/* Channel properties consist of a 0x30-byte base and 0x448 bytes of
   effect/impulse state. Retail clears those two parts separately. */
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
void function_222770(long tag_index, long handle, s_effect_inputs const *inputs, s_sound_playback_effects *effects);
void function_222930(long tag_index, long handle, s_looping_impulse_parameters *parameters);

struct s_channel_class_flags
{
	byte unknown00[0xa];
	word bit0 : 1;
	word bit1 : 1;
	word bit2 : 1;
	word bit3 : 1;
	word unknown_bits : 5;
	word bit9 : 1;
	word remaining : 6;
	byte unknown0c[0x40];
	char mode;
};

static inline void flag_set_12a1b0(dword *flags, dword mask, bool value)
{
	if (value) *flags |= mask;
	else *flags &= ~mask;
}

// @retail 0x12a1b0
void function_12a1b0(short voice_index, s_looping_track_sound *sound, s_looping_channel_spatialization const *spatialization, s_looping_channel_properties *properties)
{
	long definition_index = sound->definition_index;
	s_looping_voice_view *voice = &((s_looping_voice_view *)g_4e6378)[voice_index];
	s_sound_definition *definition = sound_definition_get(definition_index);
	s_channel_class_flags *sound_class = (s_channel_class_flags *)sound_class_definition_get(definition->promotion_index);
	byte *output = (byte *)properties;
	byte const *spatial = (byte const *)spatialization;
	properties->format = (char)definition->unknown03;
	*(short *)(output + 0x10) = definition->promotion_index;
	*(short *)(output + 0x12) = sound->unknowna4;
	*(short *)(output + 0x24) = *(short *)((byte *)voice + 0xe);
	*(long *)(output + 0x14) = *(long *)((byte *)sound_class_definition_get(definition->promotion_index) + 0x10);
	*(long *)(output + 0x18) = *(long const *)(spatial + 8);
	*(long *)(output + 0x28) = *(long const *)(spatial + 4);
	*(long *)(output + 0x1c) = *(long const *)(spatial + 0xc);
	*(long *)(output + 0x20) = *(long const *)(spatial + 0x10);
	bool flag = (bool)(((byte)sound->sound_class >> 3) & 1);
	if (TEST_FIELD_BIT(sound_class->bit3)) properties->effects.flags |= 2;
	else properties->effects.flags &= ~2;
	if (TEST_FIELD_BIT(sound_class->bit1)) properties->effects.flags |= 8;
	else properties->effects.flags &= ~8;
	if (sound_class->mode == 1) properties->effects.flags |= 0x10;
	else properties->effects.flags &= ~0x10;
	flag_set_12a1b0(&properties->effects.flags, 4, TEST_FIELD_BIT(sound_class->bit1) || flag);
	if (TEST_FIELD_BIT(sound_class->bit9)) properties->effects.flags |= 0x40;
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
	inputs.values[1] = (real)((((s_looping_sound_system *)g_4e6380)->time - sound->time) / 1000);
	inputs.values[2] = *(real *)((byte *)sound + 0x1c);
	inputs.values[3] = *(real const *)(spatial + 0x18);
	inputs.direction = *(vector3f const *)(spatial + 0x1c);
	function_222770(definition_index, *(long *)sound->unknown08, &inputs, (s_sound_playback_effects *)&properties->effects.playback);
	function_222930(definition_index, *(long *)sound->unknown08, &properties->effects.impulse);
	*(dword *)(output + 0x48) = sound->field_8_4;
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

/* the pitch range and the permutation a playing track sound is on */
static __forceinline s_permutation_set *track_sound_pitch_range(s_looping_track_sound const *playing)
{
	s_looping_playback_definition *playback = (s_looping_playback_definition *)g_4e3b44[playing->definition_index & 0xffff].bytes;

	return &g_51ebd4->sets[playback->pitch_range_base + playing->pitch_range_index];
}

static __forceinline s_looping_permutation *track_sound_permutation(s_looping_track_sound const *playing)
{
	return &((s_looping_permutation *)g_51ebd4->chances)[track_sound_pitch_range(playing)->first_index + playing->permutation_index];
}

struct s_unknown_5c;
struct s_sound_permutation;
struct s_permutation_group;
struct s_bink_sound_settings;
extern s_bink_sound_settings *g_51ebe4;

s_unknown_5c *function_221810(short index);
long function_219290(s_permutation_group *group, short index);
void function_12a420(short voice_index);
void sound_voice_queue_chunk(short voice_index, s_sound_permutation const *permutation, short chunk_index);
void function_12a1b0(short voice_index, s_looping_track_sound *sound, s_looping_channel_spatialization const *spatialization, s_looping_channel_properties *properties);
void function_21f8a0(long channel_index, s_looping_channel_properties const *properties, s_looping_effect_playback const *effects);
void __stdcall function_21f720(s_looping_impulse_parameters const *parameters);
void function_21fa80(long channel_index, s_looping_channel_properties const *properties, s_looping_effect_playback const *effects, bool force);
/* The entry locals are read before the two-part clear of the properties (retail copies the
   source scale and the track value into the frame first). The permutation a sound is on is looked
   up at each use in the chunk logic, and the stop arm is reached by clearing the permutation index. */
// @retail 0x21c400
void function_21c400(short voice_index, real gain, s_looping_channel_spatialization const *spatialization)
{
	s_looping_voice_view *voice = &((s_looping_voice_view *)g_4e6378)[voice_index];
	long sound_index = voice->sound_index;
	s_looping_track_sound *playing = track_sound_get(g_4e637c, sound_index);
	s_looping_playback_definition *playback = (s_looping_playback_definition *)g_4e3b44[playing->definition_index & 0xffff].bytes;
	s_permutation_set *arg_58ecd0 = track_sound_pitch_range(playing);
	s_type_5ef569 *sound = (s_type_5ef569 *)LOOPING_SOUNDS->data + (playing->looping_sound_index & 0xffff);
	s_type_06b94f *track = (s_type_06b94f *)sound->track_storage + playing->loop.track_index;
	looping_sound_definition *definition = (looping_sound_definition *)g_4e3b44[sound->definition_index & 0xffff].bytes;
	looping_sound_track_definition *track_definition = &definition->tracks[playing->loop.track_index];
	c_class_219e90 *controller = controller_get(sound->controller_index);
	real scale = playing->source.scale;
	s_short_bounds *pitch_bounds = &((s_looping_sound_tables *)g_51ebd4)->pitch_modifiers[playback->playback_index].pitch_bounds;
	real lower = (real)pitch_bounds->lower;
	real pitch = ((real)pitch_bounds->upper - lower) * track->gain + playing->pitch + lower;
	s_decibels track_value = *(s_decibels *)&playing->track_value;
	bool primary = track->sound_index == sound_index;
	s_looping_channel_properties properties = {{0}, {0}};
	s_decibels gain_sum = *(s_decibels *)&playing->source.unknown08 + (track_value + *(s_decibels *)&gain);
	properties.gain_bits = function_1251e0(playback, *(long *)&gain_sum, scale);
	properties.effects.effect = *(short *)((byte *)track_definition + 0x3c);
	if (properties.effects.effect)
		properties.effects.flags |= 1;
	properties.controller_index = definition->flags & 0x20 ? sound->controller_index : NONE;
	s_looping_pitch_bounds *bounds = &((s_looping_pitch_tables *)g_51ebd4)->bounds[*(short *)((byte *)arg_58ecd0 + 2)];
	properties.pitch = pitch - (real)bounds->unknown00;
	if (playing->sound_class & 2)
	{
		byte const *promotion = (byte const *)function_221810((char)playback->unknown02[0]);
		real doppler;
		if (sound->controller_index != NONE)
		{
			c_class_219e90 *source_controller = controller_get(sound->controller_index);
			doppler = source_controller->definition_index != NONE ? source_controller->listener_values[playing->listener_index] : 0.f;
		}
		else
			doppler = function_12a9d0(playing->listener_index, &playing->source.spatial);
		properties.pitch += *(real const *)(promotion + 0x48) * spatialization->doppler_scale * doppler;
	}
	function_12a1b0(voice_index, playing, spatialization, &properties);
	if (!TEST_FIELD_BIT(playing->channel_initialized))
	{
		s_looping_permutation *permutation = &((s_looping_permutation *)g_51ebd4->chances)[arg_58ecd0->first_index + playing->permutation_index];
		*(real *)&properties.gain_bits += (real)permutation->gain;
		function_21f8a0(((s_looping_voice_view *)g_4e6378)[voice_index].channel_index, &properties, &properties.effects.playback);
		function_21f720(&properties.effects.impulse);
		sound_voice_queue_chunk(voice_index, (s_sound_permutation const *)permutation, playing->current_chunk_index);
		if (definition->flags & 0x20)
		{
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
			short channel = ((s_looping_voice_view *)g_4e6378)[playing->channel_index].channel_index;
			short channel_state = ((s_looping_driver_channel *)g_51ebe4)[channel].state;
			if (!TEST_FIELD_BIT(playing->transition_pending) &&
				(channel_state != 3 || (byte)looping_sound_track_has_next_sound(track, track_definition)))
			{
				dword *seed = &g_4e7408->seed;
				if (definition->flags & 0x30)
					seed = primary ? &track->field_8_4 : &playing->loop.field_8_4;
				short permutation_index = playing->permutation_index;
				long next_chunk;
				if (track_sound_permutation(playing) && playing->current_chunk_index < track_sound_permutation(playing)->chunk_count - 1)
					next_chunk = playing->current_chunk_index + 1;
				else
					next_chunk = NONE;
				bool last_chunk = (short)next_chunk == NONE;
				if (!(playing->loop.flags & 1) && primary && (byte)looping_sound_track_has_next_sound(track, track_definition))
				{
					if (last_chunk || (looping_sound_track_transition_requires_stop(track) &&
						TEST_FIELD_BIT(((s_looping_chunk_tables *)g_51ebd4)->chunks[track_sound_permutation(playing)->first_chunk + playing->current_chunk_index].transition_boundary)))
					{
						if (function_21c190(sound, track, voice->sound_index, seed))
							return;
						arg_58ecd0 = track_sound_pitch_range(playing);
						playing->transition_pending = true;
						goto prepare_chunk;
					}
				}
				else if (last_chunk)
				{
					if (!(definition->flags & 2))
					{
						dword permutations = primary ? looping_sound_get_permutations(playback, sound, definition, playing->loop.track_index, playing->pitch_range_index, false) : playing->loop.permutations;
						permutation_index = function_219110((s_set_ref *)playback, playing->pitch_range_index, &permutations, playing->permutation_index, seed, NULL, false);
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
					word_flags_set(&playing->flags, 6, true); /* stop requested */
					function_12a420(voice_index);
				}
			}
prepare_chunk:
			if (TEST_FIELD_BIT(playing->transition_pending))
			{
				s_looping_permutation *permutation = &((s_looping_permutation *)g_51ebd4->chances)[arg_58ecd0->first_index + playing->permutation_index];
				s_looping_track_sound *voice_sound = track_sound_get(g_4e637c, voice->sound_index);
				if ((byte)function_125e60(voice_sound) && channel_state != 3)
				{
					sound_voice_queue_chunk(voice_index, (s_sound_permutation const *)permutation, playing->current_chunk_index);
					playing->transition_pending = false;
					if (primary && !(byte)looping_sound_track_has_next_sound(track, track_definition) &&
						(short)function_219290((s_permutation_group *)permutation, playing->current_chunk_index) == NONE)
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
			word_flags_set(&playing->flags, 6, true); /* stop requested */
			function_12a420(voice_index);
		}
		s_looping_permutation *permutation = &((s_looping_permutation *)g_51ebd4->chances)[arg_58ecd0->first_index + playing->permutation_index];
		*(real *)&properties.gain_bits += (real)permutation->gain;
		function_21fa80(((s_looping_voice_view *)g_4e6378)[voice_index].channel_index, &properties, &properties.effects.playback, false);
	}
	if (primary)
	{
		playing->loop.field_8_4 = track->field_8_4;
		playing->loop.permutations = track->permutations;
	}
}

struct s_sound_location_source;
void sound_source_get_position(s_sound_location_source const *source, long listener_index, point3f *position);
real function_192d70(real minimum, real maximum, real distance);
point3f *function_142700(transform4x3f const *matrix, point3f const *point, point3f *out);
real function_30bf0(vector3f *vector);
void function_192ce0(point3f const *direction, real *gains, bool linear);

struct s_looping_tag_reference
{
	long group;
	long index;
};

/* the alternate states of a track: start, loop and end (3, 4 and 6) */
static inline bool looping_track_state_is_alternate(long state)
{
	return ((1 << state) & 0x58) != 0;
}

// @retail 0x21a250
bool function_21a250(long definition_index, dword sound_flags, long identifier, long controller_definition_index,
	s_type_99c531 *source, long state, dword flags, real fade_duration)
{
	bool result = state == 2;
	if (definition_index != NONE)
	{
		bool alternate = (flags & 1) != 0;
		if (looping_sound_system_available())
		{
			looping_sound_definition *definition = (looping_sound_definition *)g_4e3b44[definition_index & 0xffff].bytes;
			bool shared = source->audible && (definition->flags & 0x80);
			long sound_identifier = shared ? definition_index | 0x6000 : identifier;
			long looping_sound_index = function_21cf80(definition_index, sound_identifier);
			bool created = false;
			result = true;
			if (looping_sound_index != NONE)
			{
				if ((flags & 0x10) && state == 0)
					state = 1;
			}
			else if ((1 << state) & 3)
			{
				looping_sound_index = function_21aeb0(definition_index, (short)sound_flags, sound_identifier, controller_definition_index);
				created = true;
				/* only for the match: retail tests the new sound here already */
				if (looping_sound_index == NONE)
					result = false;
			}
			else
				goto done;
			if (looping_sound_index != NONE)
			{
				s_type_5ef569 *sound = (s_type_5ef569 *)LOOPING_SOUNDS->data + (looping_sound_index & 0xffff);
				sound->sound_class = (short)sound_flags;
				if (!TEST_FIELD_BIT(source->flag1))
					sound->source = *source;
				function_21d060(definition_index, &sound->source);
				if (shared)
				{
					if (sound->update_phase != *((byte *)g_4e6380 + 0x7f))
					{
						for (short i = 0; i < 4; i++)
							sound->listener_gains[i] = 0.0f;
					}
					real maximum = TEST_FIELD_BIT(sound->source.flag3) ? ((s_looping_source_tail *)sound->source.unknown30)->value38 :
						definition->maximum_distance;
					real distance;
					long listener_index = function_127d00(&sound->source, maximum, &distance);
					if (listener_index != NONE)
					{
						real minimum = TEST_FIELD_BIT(sound->source.flag2) ? ((s_looping_source_tail *)sound->source.unknown30)->value34 :
							definition->minimum_distance;
						if (!(minimum > 0.001f))
							minimum = 0.001f;
						real gain = function_192d70(minimum, maximum, distance);
						point3f position;
						real gains[4];
						sound_source_get_position((s_sound_location_source const *)&sound->source, listener_index, &position);
						if (sound->source.audible == 1)
							function_142700((transform4x3f const *)((byte *)g_4e6380 + 0x90 + listener_index * 0x48), &position, &position);
						if (distance > minimum)
							function_30bf0((vector3f *)&position);
						function_192ce0(&position, gains, true);
						real scale = 1.0f;
						real sum = 0.0f;
						for (long i = 0; 4 > i; i++) /* i < 4 would be unrolled */
						{
							real value = gains[i] * gain;
							sum += value * value;
						}
						if (sum > 1.0f)
							scale = 1.0f / sum;
						for (long i = 0; 4 > i; i++)
							sound->listener_gains[i] += gains[i] * scale * gain;
					}
					sound->sound_class &= ~2;
				}
				sound->update_phase = *((byte *)g_4e6380 + 0x7f);
				if ((state == 2 || (sound->flags & 8)) && sound->playing_sound_count == 0)
					function_21b070(looping_sound_index);
				else
				{
					result = false;
					for (long track_index = 0; track_index < definition->track_count; track_index++)
					{
						looping_sound_track_definition *track_definition = &definition->tracks[track_index];
						s_type_06b94f *track = (s_type_06b94f *)sound->track_storage + track_index;
						/* only for the match: both state changes store through this pointer and read the
						   byte back through the track */
						char *current_state = &track->field_c_4;
						dword *seed = &g_4e7408->seed;
						if (definition->flags & 0x30)
							seed = &track->field_8_4;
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
							track->next_state = track->field_c_4 = use_alternate ? 3 : 0;
						}
						if (state == 0 && track_definition->start_sound_index != NONE)
						{
							long start_sound_index = track_definition->start_sound_index;
							long previous = looping_sound_find_sound(looping_sound_index, track_definition->end_sound_index, NONE, (short)track_index);
							if (!(track_definition->flags & 1))
								track->sound_index = function_21b940(looping_sound_index, start_sound_index, NONE, (short)track_index, 1, seed);
							else
							{
								function_21b940(looping_sound_index, start_sound_index, NONE, (short)track_index, 0, seed);
								if (previous != NONE)
									function_126df0(1, NONE, previous, track_definition->fade_in_duration);
								looping_sound_fade_in(track->sound_index, 1, track_definition->fade_in_duration);
							}
							*current_state = 0;
							track->next_state = track->field_c_4;
						}
						if (state != 2 && !(sound->flags & 8))
						{
							long next_sound_index = NONE;
							long transition_sound_index = NONE;
							dword interrupt_mask = 0;
							flag_set_12a1b0(&interrupt_mask, 1, TEST_FIELD_BIT((track_definition->flags >> 0) & 1));
							flag_set_12a1b0(&interrupt_mask, 4, TEST_FIELD_BIT((track_definition->flags >> 1) & 1));
							flag_set_12a1b0(&interrupt_mask, 0x40, TEST_FIELD_BIT((track_definition->flags >> 1) & 1));
							flag_set_12a1b0(&interrupt_mask, 8, TEST_FIELD_BIT((track_definition->flags >> 2) & 1));
							flag_set_12a1b0(&interrupt_mask, 0x20, TEST_FIELD_BIT((track_definition->flags >> 2) & 1));
							if (!(byte)looping_sound_track_has_next_sound(track, track_definition) ||
								use_alternate != looping_track_state_is_alternate(track->field_c_4))
							{
								long current = track->field_c_4;
								long next = use_alternate ? g_44a16c[current] : g_44a150[current];
								while (next != current)
								{
									long offset = g_44a188[next];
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
									next = use_alternate ? g_44a16c[current] : g_44a150[current];
								}
								track->next_state = (char)next;
								if (transition_sound_index != NONE)
									function_21b940(looping_sound_index, transition_sound_index, NONE, (short)track_index, 0, seed);
							}
							if (next_sound_index != NONE || use_alternate != looping_track_state_is_alternate(track->field_c_4))
							{
								bool overlap = state == 0 && (track_definition->flags & 1);
								if (track->sound_index != NONE && !overlap)
								{
									if (track_sound_get(g_4e637c, track->sound_index)->definition_index != next_sound_index &&
										use_alternate != looping_track_state_is_alternate(track->field_c_4) && (track_definition->flags & 4))
									{
										long new_sound_index = next_sound_index != NONE ?
											function_21b910(looping_sound_index, next_sound_index, NONE, (short)track_index, 2, seed) : NONE;
										if (next_sound_index == NONE || new_sound_index != NONE)
										{
											function_126df0(1, new_sound_index, track->sound_index, track_definition->crossfade_duration);
											track->sound_index = new_sound_index;
											*current_state = use_alternate ? 4 : 1;
											track->next_state = track->field_c_4;
										}
									}
								}
								else if (next_sound_index != NONE)
								{
									s_looping_sound_tables *tables = (s_looping_sound_tables *)g_51ebd4;
									s_looping_playback_definition *playback = (s_looping_playback_definition *)g_4e3b44[next_sound_index & 0xffff].bytes;
									s_looping_sound_class *sound_class = &tables->classes[playback->sound_class];
									s_short_bounds *bounds = &tables->pitch_modifiers[playback->playback_index].pitch_bounds;
									real lower = (real)bounds->lower;
									real pitch = ((real)bounds->upper - lower) * track->gain + (real)sound_class->pitch + lower;
									short pitch_range_index = function_218f50(playback, NONE, pitch);
									long new_sound_index = function_21b910(looping_sound_index, next_sound_index, pitch_range_index, (short)track_index, 2, seed);
									if (new_sound_index != NONE)
									{
										if (state == 0)
										{
											if (track_definition->flags & 1)
												function_126df0(1, new_sound_index, NONE, track_definition->fade_in_duration);
										}
										else
											function_126df0(1, new_sound_index, NONE, 0.5f);
										track->sound_index = new_sound_index;
										track->field_c_4 = track->next_state;
									}
								}
							}
						}
						else if (sound->state != 2)
						{
							if (fade_duration != 0.0f)
							{
								if (track->sound_index != NONE)
									looping_sound_fade_out(fade_duration, track->sound_index);
							}
							else
							{
								bool alternate_end = looping_track_state_is_alternate(track->field_c_4) &&
									((track_definition->flags & 0x10) || track_definition->alternate_end_sound_index != NONE);
								bool interrupt = alternate_end ? TEST_FIELD_BIT((track_definition->flags >> 4) & 1) :
									TEST_FIELD_BIT((track_definition->flags >> 1) & 1);
								long end_sound_index = alternate_end ? track_definition->alternate_end_sound_index :
									track_definition->end_sound_index;
								if (track->sound_index != NONE && (interrupt || (end_sound_index == NONE && !(definition->flags & 2))))
									looping_sound_fade_out(looping_track_state_is_alternate(track->field_c_4) && (track_definition->flags & 0x10) ?
										track_definition->alternate_fade_out_duration : track_definition->fade_out_duration, track->sound_index);
								if (end_sound_index != NONE)
								{
									if (interrupt)
										function_21b940(looping_sound_index, end_sound_index, NONE, (short)track_index, 0, seed);
									else if (track->sound_index != NONE)
									{
										s_looping_track_sound *playing = track_sound_get(g_4e637c, track->sound_index);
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
					s_type_99c531 *sound_source = &sound->source;
					if (sound->playing_sound_count == 0 && function_127d00(sound_source, TEST_FIELD_BIT(sound_source->flag3) ?
							((s_looping_source_tail *)sound_source->unknown30)->value38 :
							((looping_sound_definition *)g_4e3b44[sound->definition_index & 0xffff].bytes)->maximum_distance, NULL) == NONE)
						function_21b070(looping_sound_index);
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
