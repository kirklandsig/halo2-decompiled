// @flags /O2 /arch:SSE /Gr
// Lets compatible sounds share a voice of the sound driver. A voice is one positioned output. It owns a buffer of the
// driver, which mixes everything that plays through it and puts it in one place around the listener. Each sound
// still has a channel of its own, through which its samples reach that buffer.
// Start at sound_voice_find_or_create, which gives a starting sound its voice. sound_voice_matches has the rules
// for sharing.

#include "base_definitions.h"
#include "globals.h"
#include "data_array.h"
#include "real_math_types.h"
#include "sound_sources.h"
#include <math.h>
#include <string.h>
#include "sound_voice_sharing.h"
#include "local_cameras.h"
#include "sound_playback.h"
#include "structure_location.h"
#include "static_memory_pool.h"
#include "sound_class_definitions.h"
#include "sound_driver.h"
#include "sound_permutation_timing.h"
#include "layout_checks.h"

enum
{
	_sound_location_ambient_bit = 0, // the bit of _sound_location_ambient_flag
	k_voice_buffer_word_shift = 5,
	k_voice_buffers_per_word = 1 << k_voice_buffer_word_shift,
	k_voice_buffer_bit_mask = k_voice_buffers_per_word - 1
};

#define k_voice_match_tolerance 0.0001f

/* A playing sound in g_sound_sources, as the voices see it (s_sound_playback). */
struct s_voice_playing_sound
{
	byte unknown00[0xc];
	long definition_index;
	long object_index;
	s_sound_source_callbacks const *source;
	s_sound_source_location location;
	byte marker[sizeof(s_sound_effect_marker)];
	byte unknown8c[0xbc - 0x8c];
};

CHECK_SIZE(s_voice_playing_sound, sizeof(s_sound_playback));
CHECK_OFFSET(s_voice_playing_sound, marker, 0x5c);

/* A voice in g_sound_voice_pool. The sound that created it gave it its class, object, callbacks and marker, which
   the later sounds are compared with. */
struct s_shared_driver_voice
{
	short salt;
	short buffer_index; /* sound_voice_buffer_allocate */
	long sound_class_index;
	bool ambient;
	byte unknown09;
	short reference_count; /* sounds that play through the voice */
	long object_index;
	s_sound_source_callbacks const *source;
	byte marker[sizeof(s_sound_effect_marker)];
	long last_update_ticks; /* when the voice was last placed, in milliseconds, or NONE */
	s_sound_position position;
};

CHECK_SIZE(s_shared_driver_voice, 0x6c);
CHECK_OFFSET(s_shared_driver_voice, position, 0x48);

/* The part of s_sound_driver_counts that sizes the pool of voices: its field voices. */
struct s_sound_voice_settings
{
	byte unknown00[0xc];
	short maximum_voice_count;
};

/* The state of the sound system, as the voices read it. Each bit of voice_buffer_bits marks a used buffer. */
struct s_sound_system_voice_view
{
	byte unknown00[0x70];
	dword voice_buffer_bits[k_sound_driver_voice_count / k_voice_buffers_per_word];
	byte unknown78[8];
	dword last_update_ticks;
};

CHECK_OFFSET(s_sound_system_voice_view, last_update_ticks, 0x80);

// Setting this would force each sound to use a separate voice.
bool g_sound_voice_sharing_disabled;

#define TEST_BIT(flags, bit) (((flags) >> (bit)) & 1)

// Returns the voice with the given index. It checks neither the index nor its salt.
static inline s_shared_driver_voice *sound_voice_get(long voice_index)
{
	return &((s_shared_driver_voice *)g_sound_voice_pool->data)[voice_index & k_record_pool_index_mask];
}

// Returns true when it creates an empty voice pool with room for the number of voices in the settings.
// @retail 0x21dda0
bool sound_voices_initialize(s_sound_voice_settings const *settings)
{
	bool result = false;

	g_sound_voice_pool = record_pool_new_in_static_memory(settings->maximum_voice_count, "sound voices",
		sizeof(s_shared_driver_voice));
	if (g_sound_voice_pool)
	{
		g_sound_voice_pool->valid = true;
		record_pool_release_all(g_sound_voice_pool);
		result = true;
	}
	return result;
}

// Finds the leaf and cluster of every voice in the level again from its position.
// @retail 0x21dde0
void sound_voices_update_locations(void)
{
	s_record_pool_iterator iterator;
	s_shared_driver_voice *voice;

	iterator.data = g_sound_voice_pool;
	iterator.index = NONE;
	iterator.datum_index = NONE;
	while ((voice = (s_shared_driver_voice *)data_iterator_next_inlined(&iterator)) != NULL)
	{
		s_sound_position *voice_position = &voice->position;

		location_find_for_position(&voice_position->location, &voice_position->position);
	}
}

/* The pragma keeps calls to sound_class_by_index out of line to match the original's code. */
#pragma inline_depth(0)
// Tests whether two sound classes can share a voice. Different classes need identical base reverb gains
// and can differ slightly in obstruction attenuation scale.
// @retail 0x21e1d0
long sound_classes_match(long class_a, long class_b)
{
	if (class_a != class_b)
	{
		if (!(sound_class_by_index((short)class_a)->base_reverb_gain ==
			sound_class_by_index((short)class_b)->base_reverb_gain &&
			(real)fabs((double)(sound_class_by_index((short)class_a)->obstruction_attenuation_scale -
				sound_class_by_index((short)class_b)->obstruction_attenuation_scale)) < k_voice_match_tolerance))
			return false;
	}
	return true;
}
#pragma inline_depth(255)

// Returns true if sharing is enabled and the sound can use this voice. Both need compatible classes,
// the same ambient flag and the same table of source callbacks. An ambient sound reaches a listener from any
// cluster, with no test for walls between (is_ambient in sound_sources.h).
// With callbacks, object_index must match and compare must accept the two markers. A looping sound
// uses its loop index in place of an object index.
// Without callbacks, the clusters and leaves must match and the positions and velocities must be nearly equal.
// @retail 0x21e0b0
long sound_voice_matches(s_voice_playing_sound const *sound, s_shared_driver_voice const *voice)
{
	s_sound_source_callbacks const *source = voice->source;
	bool matched = false;

	// Keep the direct tag lookup here to preserve the load order.
	if (source == sound->source &&
		voice->ambient == TEST_BIT(sound->location.flags, (long)_sound_location_ambient_bit) &&
		(byte)sound_classes_match((char)voice->sound_class_index,
			((s_sound_definition *)g_tag_instances[sound->definition_index & k_tag_index_mask].bytes)->sound_class_index))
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
				fabs(sound->location.spatial.position.x - voice->position.position.x) < k_voice_match_tolerance &&
				fabs(sound->location.spatial.position.y - voice->position.position.y) < k_voice_match_tolerance &&
				fabs(sound->location.spatial.position.z - voice->position.position.z) < k_voice_match_tolerance &&
				fabs(sound->location.spatial.velocity.i - voice->position.velocity.i) < k_voice_match_tolerance &&
				fabs(sound->location.spatial.velocity.j - voice->position.velocity.j) < k_voice_match_tolerance &&
				fabs(sound->location.spatial.velocity.k - voice->position.velocity.k) < k_voice_match_tolerance;
		}
	}
	return matched && !g_sound_voice_sharing_disabled;
}

// Places a shared voice at the sound's position, once at each time of the sound system. The first sound to call at a
// new time copies its position and gets true. The others get false and leave the voice where it is.
// Sets first_placement to true if the voice has never received an update, false otherwise.
// @retail 0x21dff0
bool sound_voice_update(s_voice_playing_sound const *sound, bool *first_placement, long voice_index)
{
	bool result = false;
	s_shared_driver_voice *voice = sound_voice_get(voice_index);
	dword update_ticks = ((s_sound_system_voice_view *)g_sound_system_globals)->last_update_ticks;

	*first_placement = voice->last_update_ticks == NONE;
	if (voice->last_update_ticks != update_ticks)
	{
		voice->position = sound->location.spatial;
		voice->last_update_ticks = update_ticks;
		result = true;
	}
	return result;
}

// Takes a sound off a shared voice. The last sound releases the positional buffer as well as the voice.
// @retail 0x21e050
void sound_voice_release(long voice_index)
{
	if (voice_index != NONE)
	{
		s_shared_driver_voice *voice = sound_voice_get(voice_index);

		if (--voice->reference_count == 0)
		{
			if (voice->buffer_index != NONE)
			{
				dword *bits = ((s_sound_system_voice_view *)g_sound_system_globals)->voice_buffer_bits;
				long bit = voice->buffer_index;

				bits[bit >> k_voice_buffer_word_shift] &= ~(1 << (bit & k_voice_buffer_bit_mask));
			}
			record_pool_release(g_sound_voice_pool, voice_index);
		}
	}
}

// Finds a voice the sound can share or creates one, and counts the sound in it.
// Returns NONE if a new voice is needed and either the pool or the driver has no room.
// @retail 0x21de90
long sound_voice_find_or_create(s_voice_playing_sound const *sound)
{
	long voice_index = NONE;
	s_record_pool_iterator iterator;
	s_shared_driver_voice *voice;

	iterator.data = g_sound_voice_pool;
	iterator.index = NONE;
	iterator.datum_index = NONE;
	while ((voice = (s_shared_driver_voice *)data_iterator_next_inlined(&iterator)) != NULL)
	{
		if ((byte)sound_voice_matches(sound, voice))
		{
			voice_index = iterator.datum_index;
			break;
		}
	}

	// Reserve the buffer first and return it if the voice allocation fails.
	if (voice_index == NONE && g_sound_voice_pool->actual_count < g_sound_voice_pool->maximum_count)
	{
		short buffer_index = sound_voice_buffer_allocate();

		if (buffer_index != NONE)
		{
			voice_index = record_pool_allocate(g_sound_voice_pool);
			if (voice_index != NONE)
			{
				s_sound_definition *definition;

				voice = sound_voice_get(voice_index);
				definition = sound_definition_get(sound->definition_index);
				voice->reference_count = 0;
				voice->last_update_ticks = NONE;
				voice->sound_class_index = definition->sound_class_index;
				voice->ambient = TEST_BIT(sound->location.flags, (long)_sound_location_ambient_bit);
				voice->position = sound->location.spatial;
				memcpy(voice->marker, sound->marker, sizeof(voice->marker));
				voice->object_index = sound->object_index;
				voice->buffer_index = buffer_index;
				voice->source = sound->source;
			}
			else
			{
				sound_voice_buffer_free(buffer_index);
			}
		}
	}

	// The first sound and later sounds acquire their references here.
	if (voice_index != NONE)
	{
		s_shared_driver_voice *shared = sound_voice_get(voice_index);
		shared->reference_count++;
	}
	return voice_index;
}
