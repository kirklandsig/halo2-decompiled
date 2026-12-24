// @flags /O2 /arch:SSE /Gr
/* Compatible sounds share a voice and its channel. A reference count keeps both in use until the
   last sound releases them. */

#include "base_definitions.h"
#include "globals.h"
#include "data_array.h"
#include "real_math_types.h"
#include "object_queries.h"
#include "sound_sources.h"
#include <math.h>
#include <string.h>

/* a playing sound in g_sound_sources, as the voices see it */
struct s_voice_playing_sound
{
	byte unknown00[0xc];
	long definition_index;
	long object_index;
	s_sound_source_callbacks const *source;
	s_sound_source_location location;
	byte marker[0x30];
	byte unknown8c[0xbc - 0x8c];
};

/* A voice, in g_sound_voice_pool. time is the system time at which it was last placed, or NONE before that.
   sound_index is the number of its channel. */
struct s_sound_voice
{
	short salt;
	short sound_index;
	long sound_class;
	bool ambient;
	byte unknown09;
	short reference_count;
	long object_index;
	s_sound_source_callbacks const *source;
	byte marker[0x30];
	long time;
	s_sound_position position;
};

/* the sound settings the voices are sized by */
struct s_sound_voice_settings
{
	byte unknown00[0xc];
	short maximum_voice_count;
};

struct s_sound_class_voice_limits
{
	byte unknown00[0x10];
	real gain_bounds;
	byte unknown14[0x50 - 0x14];
	real distance;
};

struct s_sound_tag_class_view
{
	byte unknown00[2];
	char sound_class;
};

/* the sound system's state, as the voices read it */
struct s_sound_system_voice_view
{
	byte unknown00[0x70];
	dword voice_bits[4];
	dword time;
};

struct s_sound_system_clock_view;
extern s_sound_system_clock_view *g_sound_system_globals;

/* Keeps every sound on a voice of its own. Nothing sets it. */
bool g_sound_voice_sharing_disabled;

/* defined in sound_playback.cpp */
extern s_record_pool *g_sound_voice_pool;

/* defined in structure_location.cpp */
void location_find_for_position(s_location *location, point3f const *point);

s_record_pool *record_pool_new_in_static_memory(long maximum_count, const char *name, long size);
struct s_unknown_5c;
s_unknown_5c *sound_class_by_index(short index);
short sound_channel_allocate(void);
void sound_channel_clear(short channel_index);

#define TEST_BIT(flags, bit) (((flags) >> (bit)) & 1)

static inline s_sound_voice *sound_voice_get(long voice_index)
{
	return &((s_sound_voice *)g_sound_voice_pool->data)[voice_index & 0xffff];
}

// @retail 0x21dda0
bool sound_voices_initialize(s_sound_voice_settings const *settings)
{
	bool result = false;

	g_sound_voice_pool = record_pool_new_in_static_memory(settings->maximum_voice_count, "sound voices", sizeof(s_sound_voice));
	if (g_sound_voice_pool)
	{
		g_sound_voice_pool->valid = true;
		record_pool_release_all(g_sound_voice_pool);
		result = true;
	}
	return result;
}

// Finds the place of every voice in the level again from its position.
// @retail 0x21dde0
void sound_voices_update_locations(void)
{
	s_record_pool_iterator iterator;
	s_sound_voice *voice;

	iterator.data = g_sound_voice_pool;
	iterator.index = NONE;
	iterator.datum_index = NONE;
	while ((voice = (s_sound_voice *)data_iterator_next_inlined(&iterator)) != NULL)
	{
		s_sound_position *voice_position = &voice->position;

		location_find_for_position(&voice_position->location, &voice_position->position);
	}
}

/* The pragma keeps the calls below out of line, to match the original's code. */
#pragma inline_depth(0)
/* Tells whether sounds of two classes can share a voice: the classes are the same, or have the same gain
   bound and distances that differ by less than 0.0001. */
// @retail 0x21e1d0
long sound_classes_match(long class_a, long class_b)
{
	if (class_a != class_b)
	{
		if (!(((s_sound_class_voice_limits *)sound_class_by_index((short)class_a))->gain_bounds == ((s_sound_class_voice_limits *)sound_class_by_index((short)class_b))->gain_bounds &&
			(real)fabs((double)(((s_sound_class_voice_limits *)sound_class_by_index((short)class_a))->distance - ((s_sound_class_voice_limits *)sound_class_by_index((short)class_b))->distance)) < 0.0001f))
			return false;
	}
	return true;
}
#pragma inline_depth(255)

/* Sharing requires matching source callbacks, ambient flags and compatible classes. With callbacks,
   the object must match and the marker comparison must succeed. Otherwise the cluster and leaf must
   match and each position and velocity component must differ by less than 0.0001. */
// @retail 0x21e0b0
long sound_voice_matches(s_voice_playing_sound const *sound, s_sound_voice const *voice)
{
	s_sound_source_callbacks const *source = voice->source;
	bool matched = false;

	if (source == sound->source &&
		voice->ambient == TEST_BIT(sound->location.flags, 0) &&
		(byte)sound_classes_match((char)voice->sound_class, ((s_sound_tag_class_view *)g_tag_instances[sound->definition_index & 0xffff].bytes)->sound_class))
	{
		if (source)
		{
			if (voice->object_index == sound->object_index)
			{
				bool (__stdcall *compare_markers)(void const *, void const *) = source->compare;
				matched = compare_markers && compare_markers(sound->marker, voice->marker);
			}
		}
		else
		{
			matched = sound->location.spatial.location.cluster_index == voice->position.location.cluster_index &&
				sound->location.spatial.location.leaf_index == voice->position.location.leaf_index &&
				fabs(sound->location.spatial.position.x - voice->position.position.x) < 0.0001f &&
				fabs(sound->location.spatial.position.y - voice->position.position.y) < 0.0001f &&
				fabs(sound->location.spatial.position.z - voice->position.position.z) < 0.0001f &&
				fabs(sound->location.spatial.velocity.i - voice->position.velocity.i) < 0.0001f &&
				fabs(sound->location.spatial.velocity.j - voice->position.velocity.j) < 0.0001f &&
				fabs(sound->location.spatial.velocity.k - voice->position.velocity.k) < 0.0001f;
		}
	}
	return matched && !g_sound_voice_sharing_disabled;
}

// Moves a voice to where its sound is, only for the first of its sounds at each system time. Returns whether
// it did. orphaned tells whether the voice had never been placed before.
// @retail 0x21dff0
bool sound_voice_update(s_voice_playing_sound const *sound, bool *orphaned, long voice_index)
{
	bool result = false;
	s_sound_voice *voice = sound_voice_get(voice_index);
	dword time = ((s_sound_system_voice_view *)g_sound_system_globals)->time;

	*orphaned = voice->time == NONE;
	if (voice->time != time)
	{
		voice->position = sound->location.spatial;
		voice->time = time;
		result = true;
	}
	return result;
}

// Takes a sound off a voice. The last sound frees the voice and its channel.
// @retail 0x21e050
void sound_voice_release(long voice_index)
{
	if (voice_index != NONE)
	{
		s_sound_voice *voice = sound_voice_get(voice_index);

		if (--voice->reference_count == 0)
		{
			if (voice->sound_index != NONE)
			{
				dword *bits = ((s_sound_system_voice_view *)g_sound_system_globals)->voice_bits;
				long bit = voice->sound_index;

				bits[bit >> 5] &= ~(1 << (bit & 31));
			}
			record_pool_release(g_sound_voice_pool, voice_index);
		}
	}
}

static inline s_sound_tag_class_view *sound_tag_get(long definition_index)
{
	return (s_sound_tag_class_view *)g_tag_instances[definition_index & 0xffff].bytes;
}

/* Finds the voice that a playing sound can share, or makes a new one, and counts the sound in it. Returns
   NONE when there is no free voice or channel. */
// @retail 0x21de90
long sound_voice_find_or_create(s_voice_playing_sound const *sound)
{
	long voice_index = NONE;
	s_record_pool_iterator iterator;
	s_sound_voice *voice;

	iterator.data = g_sound_voice_pool;
	iterator.index = NONE;
	iterator.datum_index = NONE;
	while ((voice = (s_sound_voice *)data_iterator_next_inlined(&iterator)) != NULL)
	{
		if ((byte)sound_voice_matches(sound, voice))
		{
			voice_index = iterator.datum_index;
			break;
		}
	}

	if (voice_index == NONE && g_sound_voice_pool->actual_count < g_sound_voice_pool->maximum_count)
	{
		short sound_index = sound_channel_allocate();

		if (sound_index != NONE)
		{
			voice_index = record_pool_allocate(g_sound_voice_pool);
			if (voice_index != NONE)
			{
				s_sound_tag_class_view *tag;

				voice = sound_voice_get(voice_index);
				tag = sound_tag_get(sound->definition_index);
				voice->reference_count = 0;
				voice->time = NONE;
				voice->sound_class = tag->sound_class;
				voice->ambient = TEST_BIT(sound->location.flags, 0);
				voice->position = sound->location.spatial;
				memcpy(voice->marker, sound->marker, sizeof(voice->marker));
				voice->object_index = sound->object_index;
				voice->sound_index = sound_index;
				voice->source = sound->source;
			}
			else
			{
				sound_channel_clear(sound_index);
			}
		}
	}

	if (voice_index != NONE)
	{
		s_sound_voice *shared = sound_voice_get(voice_index);
		shared->reference_count++;
	}
	return voice_index;
}
