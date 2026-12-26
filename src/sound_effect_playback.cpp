// @flags /O2 /arch:SSE /Gr
/* Sound effects: further sounds and looping sounds that play along with a sound, up to 16 effects at once.
   While an effect is attached to a sound, the callbacks of the effect take the place of the sound's source
   and pass its requests on, so that the effect knows where the sound is and when it stops. */

#include "tag_groups.h"
#include "base_definitions.h"
#include "data_array.h"
#include "sound_sources.h"
#include "sound_records.h"
#include <string.h>
#include <stddef.h>
#include "sound_effect_playback.h"
#include "looping_sounds.h"
#include "record_pool.h"
#include "local_cameras.h"
#include "sound_playback.h"
#include "sound_playback_lookup.h"
#include "sound_default_platform_playback.h"
#include "static_memory_pool.h"
#include "sound_source_updates.h"
#include "layout_checks.h"
#include "object_looping_sound_playback.h"

/* What an effect belongs to. */
enum e_sound_effect_type
{
	_sound_effect_standalone,	/* nothing; it has a scale and no position */
	_sound_effect_of_sound,	/* the sound sound_index */
	_sound_effect_of_looping_sound	/* the looping sound of an object; no code here starts one */
};

/* What to do with a looping sound (e_looping_sound_request), by the mode of the effect and by the playback state
   of the looping sound that the effect belongs to (e_object_looping_sound_state). */
extern long const g_sound_effect_mode_state_table[] = { _looping_sound_request_begin, _looping_sound_request_go_on, _looping_sound_request_end };
extern long const g_sound_effect_repeat_state_table[] =
	{ _looping_sound_request_begin, _looping_sound_request_go_on, _looping_sound_request_end, _looping_sound_request_end };

struct s_sound_companion_event_group
{
	byte unknown00[8];
	long count;
	struct s_sound_effect_entry *entries;
};

/* The flags of an entry. The first two are for a sound, the others for a looping sound. */
enum e_sound_effect_entry_flag
{
	_sound_effect_entry_not_at_start_flag = 0x1,
	_sound_effect_entry_at_end_flag = 0x2,
	_sound_effect_entry_alternate_flag = 0x8,	/* the alternate version of its tracks */
	_sound_effect_entry_alternate_if_interrupted_flag = 0x10,
	_sound_effect_entry_follows_loop_flag = 0x20	/* does what the looping sound of the effect does */
};

/* A sound or a looping sound that an effect plays; the gain is in decibels. */
struct s_sound_effect_entry
{
	dword group;
	long tag_index;
	real gain;
	dword flags;
};

/* Only the first group in the platform playback is used. */
struct s_sound_companion_event_block
{
	byte unknown00[0x2c];
	long count;
	s_sound_companion_event_group *definitions;
};

enum
{
	_platform_playback_forces_audibility_flag = 0x1	/* bypasses the distance and loudness tests in sound_can_be_heard */
};

/* The flags of the platform playback whose companion groups start at offset 0x2c. */
struct s_sound_effect_playback_flags
{
	byte unknown00[8];
	byte flags;
};

#define FLAG(bit) (1 << (bit))
#define TEST_BIT(flags, bit) (((flags) >> (bit)) & 1)
#define SET_BIT(flags, bit, value) ((value) ? ((flags) |= FLAG(bit)) : ((flags) &= ~FLAG(bit)))

enum
{
	k_maximum_sound_effects = 16,
	/* e_looping_sound_request_flag */
	k_alternate_request_bit = 0,
	k_finishes_alone_request_bit = 1
};

/* the flags of s_sound_effect */
enum
{
	_sound_effect_pending_deletion_bit,
	_sound_effect_interrupted_bit,
	_sound_effect_flag2_bit,
	_sound_effect_unmanaged_bit,
	_sound_effect_stopped_bit
};

/* An effect that plays.
   was_interrupted: its sound stopped before its end. is_unmanaged: its sound has no source to ask any more.
   is_stopped: its entries were told to end.
   record_index is the controller that keeps the sounds of the effect in step. */
struct s_sound_effect
{
	short salt;
	byte unknown02;
	char type;	/* e_sound_effect_type */
	union
	{
		struct { byte flags; byte unknown05; };
		struct
		{
			word is_pending_deletion : 1;
			word was_interrupted : 1;
			word flag2 : 1;
			word is_unmanaged : 1;
			word is_stopped : 1;
			word unknown_flags : 11;
		};
	};
	short sound_flags;
	long record_index;
	union
	{
		long sound_index;
		real scale;
	};
	s_sound_companion_event_group *definition;
};

/* a sound's location, the same bytes as s_sound_source_location, with its distance limits */
struct s_sound_location_overrides
{
	word is_ambient : 1;
	word has_no_position : 1;
	word override_minimum_distance : 1;
	word override_maximum_distance : 1;
	word unknown00_4 : 4;
	word forces_effect_audibility : 1;
	word inverts_gain : 1;
	word unknown00 : 6;
	byte unknown02[0x34 - 2];
	real minimum_distance;
	real maximum_distance;
	byte unknown3c[8];
};

/* a playing sound in g_sound_sources, whose marker is the one of the effect */
struct s_playing_sound
{
	byte unknown00[0xc];
	long definition_index;
	byte unknown10[4];
	s_sound_source_callbacks const *source;
	s_sound_source_location location;
	s_sound_effect_marker marker;
	byte unknown8c[0xbc - 0x8c];
};

/* the sound system's state, as these functions read it */
struct s_sound_system_effect_view
{
	byte unknown00[0x78];
	bool initialized;
	bool hardware_available;
	bool enabled;
};

struct s_sound_system_clock_view;

extern s_sound_source_callbacks const g_sound_effect_source_callback_table;

static inline bool sound_system_available(void)
{
	s_sound_system_effect_view *sound_system = (s_sound_system_effect_view *)g_sound_system_globals;
	return sound_system->initialized && sound_system->hardware_available && sound_system->enabled;
}

static inline s_record_pool *sound_effect_get_pool(void)
{
	return (s_record_pool *)g_sound_effects;
}

static inline s_sound_effect *sound_effect_get(long effect_index)
{
	return &((s_sound_effect *)sound_effect_get_pool()->data)[effect_index & 0xffff];
}

static inline s_playing_sound *playing_sound_get(long sound_index)
{
	return &((s_playing_sound *)g_sound_sources->data)[sound_index & 0xffff];
}

static inline long sound_effect_get_sound_index(long effect_index, s_sound_effect *effect)
{
	return effect->type == _sound_effect_standalone ? (effect_index | _sound_owner_effect_mark) : effect->sound_index;
}

static inline long sound_effect_new(s_sound_companion_event_group *definition)
{
	long effect_index = NONE;

	if (definition->count)
	{
		effect_index = record_pool_allocate(sound_effect_get_pool());
		if (effect_index == NONE)
		{
			return effect_index;
		}

		s_sound_effect *effect = sound_effect_get(effect_index);
		effect->definition = definition;
		effect->record_index = NONE;
	}
	return effect_index;
}

/* Starts a sound without an effect only if it passes the audibility and rate checks. */
static inline long sound_start(s_sound_play_state *state, long tag_index)
{
	long result = NONE;
	long listener_index;
	long rate_limit_stage;

	if (sound_system_available() && sound_can_be_heard(state, tag_index, &listener_index, NULL))
	{
		if (sound_definition_rate_limited(tag_index, &rate_limit_stage))
		{
			result = NONE;
		}
		else
		{
			result = sound_playback_new(tag_index, listener_index, state, rate_limit_stage);
		}
	}
	return result;
}

// Reads the first companion group from the selected playback. For NONE both lookups use the sound
// tag's settings. The block pointer only gates the test below, which still reads playback.
// @retail 0x21dd30
bool sound_effect_get_definition(long tag_index, long platform_playback, s_sound_companion_event_group **definition)
{
	bool result = false;
	long const *playback_handle = &platform_playback;
	s_sound_companion_event_block *playback =
		(s_sound_companion_event_block *)sound_get_platform_playback(tag_index, *playback_handle);
	s_sound_companion_event_block *default_playback =
		(s_sound_companion_event_block *)sound_get_default_platform_playback(tag_index);
	s_sound_companion_event_block *block = NULL;
	if (playback && playback->count)
	{
		block = playback;
	}
	else if (*playback_handle == NONE && default_playback && default_playback->count)
	{
		block = default_playback;
	}
	if (block && playback->count > 0)
	{
		s_sound_companion_event_group *definitions = playback->definitions;
		if (definitions)
		{
			result = definitions->count > 0;
			*definition = definitions;
		}
	}
	return result;
}

// Saves the original source in the marker when present and installs g_sound_effect_source_callback_table.
// The effect references the existing controller or looks up the one of its own, creating it if necessary.
// @retail 0x21dc60
void sound_effect_attach(long effect_index, s_sound_play_state *state)
{
	s_sound_effect *effect = sound_effect_get(effect_index);
	volatile long *marker_effect_index = &state->effect_marker.link.effect_index;
	state->source_data_size = sizeof(s_sound_effect_marker);
	if (state->flags & _sound_play_state_has_source_flag)
	{
		state->effect_marker.link.source = state->source;
	}
	else
	{
		effect->flags |= FLAG(_sound_effect_unmanaged_bit);
		state->effect_marker.link.source = NULL;
	}
	*marker_effect_index = effect_index;
	state->source = &g_sound_effect_source_callback_table;
	state->flags |= _sound_play_state_has_source_flag;
	if (state->flags & _sound_play_state_has_controller_flag)
	{
		effect->record_index = looping_sound_controller_find_and_reference(state->controller_owner_key);
	}
	else
	{
		long key = effect_index | _sound_owner_effect_mark;
		effect->record_index = looping_sound_controller_find_or_new(key);
		if (effect->record_index != NONE)
		{
			state->controller_owner_key = key;
			state->flags |= _sound_play_state_has_controller_flag;
		}
	}
}

/* The inline_depth lines and the two copies of the release below match the original's code. The pool walks farther
   down expand the release in place. */
#pragma inline_depth(0)
PRIVATE __forceinline void sound_effect_release_from_pool(long effect_index, s_record_pool *effects)
{
	s_sound_effect *effect = &((s_sound_effect *)effects->data)[effect_index & 0xffff];
	if (effect->record_index != NONE)
	{
		looping_sound_controller_release(effect->record_index);
		effect->record_index = NONE;
	}
	record_pool_release(effects, effect_index);
}
#pragma inline_depth(255)

#pragma inline_depth(1)
// Frees an effect and gives back its controller.
// @retail 0x21dcf0
void __cdecl sound_effect_delete(long effect_index)
{
	sound_effect_release_from_pool(effect_index, (s_record_pool *)g_sound_effects);
}
#pragma inline_depth(255)

// Starts a sound, with an effect if its settings have one. The effect is freed again if the sound does not
// start. The result is the index of the sound or NONE.
// @retail 0x21d110
long sound_play_with_effect(s_sound_play_state *state, long tag_index)
{
	long platform_playback = (state->flags & _sound_play_state_has_platform_playback_flag) ? state->platform_playback : NONE;
	s_sound_companion_event_group *definition = NULL;
	long effect_index = NONE;

	if (sound_effect_get_definition(tag_index, platform_playback, &definition))
	{
		effect_index = sound_effect_new(definition);
	}

	long sound_index;
	if (effect_index != NONE)
	{
		s_sound_effect_playback_flags *platform_settings =
			(s_sound_effect_playback_flags *)sound_get_platform_playback(tag_index, platform_playback);
		if (platform_settings && (platform_settings->flags & _platform_playback_forces_audibility_flag))
		{
			state->location.forces_effect_audibility = true;
		}
		sound_effect_attach(effect_index, state);

		sound_index = sound_playback_start(tag_index, (s_looping_detail_request *)state, NULL);
		if (sound_index != NONE)
		{
			s_sound_effect *effect = sound_effect_get(effect_index);
			effect->type = _sound_effect_of_sound;
			effect->sound_index = sound_index;
			effect->sound_flags = (short)state->sound_flags;
			sound_effect_play_entries(effect_index, _sound_effect_starts);
		}
		else
		{
			sound_effect_delete(effect_index);
		}
	}
	else
	{
		sound_index = sound_playback_start(tag_index, (s_looping_detail_request *)state, NULL);
	}
	return sound_index;
}

PRIVATE __forceinline void sound_effect_release(long effect_index)
{
	s_record_pool *effects = sound_effect_get_pool();
	s_sound_effect *effect = &((s_sound_effect *)effects->data)[effect_index & 0xffff];

	if (effect->record_index != NONE)
	{
		looping_sound_controller_release(effect->record_index);
		effect->record_index = NONE;
	}
	record_pool_release(effects, effect_index);
}

/* From here on the pool walks use the inline release. */
#define sound_effect_delete sound_effect_release

/* the same as sound_effect_new, with one exit */
PRIVATE __forceinline long sound_effect_allocate(s_sound_companion_event_group *effect_definition)
{
	long effect_index = NONE;
	if (effect_definition->count)
	{
		effect_index = record_pool_allocate(sound_effect_get_pool());
		if (effect_index != NONE)
		{
			s_sound_effect *effect = sound_effect_get(effect_index);
			effect->definition = effect_definition;
			effect->record_index = NONE;
		}
	}
	return effect_index;
}

// Starts the effect of a platform playback on its own, without a sound and without a position. The result is
// NONE if the playback has no effect or no effect is free.
// @retail 0x21d2c0
long sound_effect_start_standalone(long platform_playback, real scale, short sound_flags)
{
	long effect_index = NONE;
	s_sound_companion_event_group *definition = NULL;

	if (sound_effect_get_definition(NONE, platform_playback, &definition))
	{
		effect_index = sound_effect_allocate(definition);
		if (effect_index != NONE)
		{
			s_sound_effect *effect = sound_effect_get(effect_index);
			effect->type = _sound_effect_standalone;
			sound_effect_get(effect_index)->scale = scale;
			effect->sound_flags = sound_flags;
			sound_effect_play_entries(effect_index, _sound_effect_starts);
		}
	}
	return effect_index;
}

// Tells the entries of an effect to end. The next sound_effects_update deletes the effect.
// @retail 0x21d360
void sound_effect_stop(long effect_index)
{
	s_sound_effect *effect = sound_effect_get(effect_index);

	effect->is_unmanaged = true;
	effect->is_stopped = true;
	sound_effect_play_entries(effect_index, _sound_effect_ends);
	effect->is_pending_deletion = true;
}

// Standalone effects update until stopped. The effect of a looping sound never updates here. For an attached sound, the
// original source can refuse an update. Once it lets go, later updates skip the source.
// @retail 0x21d5a0
bool sound_effect_can_update(long effect_index)
{
	bool result = false;
	s_sound_effect *effect = sound_effect_get(effect_index);

	switch (effect->type)
	{
	case _sound_effect_standalone:
		result = !TEST_BIT(effect->flags, _sound_effect_stopped_bit);
		break;
	case _sound_effect_of_looping_sound:
		return result;
	case _sound_effect_of_sound:
		if (!(effect->flags & (FLAG(_sound_effect_unmanaged_bit) | FLAG(_sound_effect_stopped_bit))))
		{
			long playing_sound_index = effect->sound_index;
			s_sound_effect_link const &effect_link = playing_sound_get(playing_sound_index)->marker.link;
			s_sound_playback_flags flags;
			memset(&flags, 0, sizeof(flags));
			result = sound_playback_update_source(playing_sound_index, effect_link.source, &flags);
			if (TEST_FIELD_BIT(flags.source_lost))
				effect->flags |= FLAG(_sound_effect_unmanaged_bit);
		}
		else
		{
			result = true;
		}
		break;
	}
	return result;
}

// Deletes effects marked for removal and continues the others if sound_effect_can_update allows it.
// @retail 0x21d390
void sound_effects_update(void)
{
	struct { s_sound_effect *effect; s_record_pool_iterator pool_iterator; } iteration;

	iteration.pool_iterator.data = sound_effect_get_pool();
	iteration.pool_iterator.index = NONE;
	iteration.pool_iterator.datum_index = NONE;
	while ((iteration.effect = (s_sound_effect *)data_iterator_next_inlined(&iteration.pool_iterator)) != NULL)
	{
		if (TEST_BIT(iteration.effect->flags, _sound_effect_pending_deletion_bit))
		{
			sound_effect_delete(iteration.pool_iterator.datum_index);
		}
		else if (sound_effect_can_update(iteration.pool_iterator.datum_index))
		{
			sound_effect_play_entries(iteration.pool_iterator.datum_index, _sound_effect_goes_on);
		}
	}
}

// Makes the pool of the effects in the static memory pool.
// @retail 0x21d490
bool sound_effects_initialize(void)
{
	g_sound_effects = record_pool_new_in_static_memory(k_maximum_sound_effects, "sounds effects", sizeof(s_sound_effect));
	if (g_sound_effects)
	{
		s_record_pool *effects = sound_effect_get_pool();
		effects->valid = true;
		record_pool_release_all(effects);
	}
	return g_sound_effects != NULL;
}

// Deletes all effects at once, without telling their entries to end.
// @retail 0x21d4d0
void sound_effects_delete_all(void)
{
	struct { byte *effect; s_record_pool_iterator pool_iterator; } iteration;

	iteration.pool_iterator.data = sound_effect_get_pool();
	iteration.pool_iterator.index = NONE;
	iteration.pool_iterator.datum_index = NONE;
	while ((iteration.effect = data_iterator_next_inlined(&iteration.pool_iterator)) != NULL)
	{
		sound_effect_delete(iteration.pool_iterator.datum_index);
	}
}

// Standalone effects have no position. Attached effects follow their sound or looping sound.
// With forces_effect_audibility, a copy of the sound's location gives the entries its distance
// limits and inverts their position gain. The original location keeps its own gain.
// @retail 0x21db80
void sound_effect_update_location(long effect_index, s_sound_source_location *location)
{
	s_sound_effect *effect = sound_effect_get(effect_index);

	switch (effect->type)
	{
	case _sound_effect_standalone:
		location->spatialization = _sound_spatialization_none;
		location->requested_spatialization = _sound_spatialization_none;
		location->scale = effect->scale;
		location->gain = 0;
		break;
	case _sound_effect_of_sound:
		{
			s_playing_sound *sound = playing_sound_get(sound_effect_get_sound_index(effect_index, effect));
			s_sound_source_location *source_location = &sound->location;

			if (location != source_location)
			{
				*location = *source_location;
				if (location->flags & (1 << _sound_location_forces_audibility_bit))
				{
					s_sound_location_overrides *distances = (s_sound_location_overrides *)location;

					distances->minimum_distance = sound_get_minimum_distance(
						(s_sound_location_overrides *)source_location, sound->definition_index);
					location->flags |= _sound_location_overrides_minimum_distance_flag;
					distances->maximum_distance = sound_get_maximum_distance(
						(s_sound_location_overrides *)source_location, sound->definition_index);
					location->flags |= _sound_location_overrides_maximum_distance_flag | (1 << _sound_location_inverts_gain_bit);
				}
			}
		}
		break;
	case _sound_effect_of_looping_sound:
		object_looping_sound_get_location(sound_effect_get_sound_index(effect_index, effect), location);
		break;
	}
}

static inline s_sound_effect_marker const *sound_effect_marker(void const *marker)
{
	return (s_sound_effect_marker const *)marker;
}

// Sounds started with the effect follow its location until it stops. The callback returns false
// as soon as the effect is missing or marked for deletion.
// @retail 0x21d970
bool __stdcall sound_effect_only_update(long object_index, long tag_index, s_sound_marker const *marker, s_sound_source_location *location)
{
	long effect_index = sound_effect_marker(marker)->link.effect_index;
	s_sound_effect *effect = (s_sound_effect *)datum_get_inlined(sound_effect_get_pool(), effect_index);
	bool result = effect && !TEST_FIELD_BIT(effect->is_pending_deletion);
	if (result && !TEST_FIELD_BIT(effect->is_stopped))
		sound_effect_update_location(effect_index, location);
	return result;
}

// This and the next five functions supply callbacks for g_sound_effect_source_callback_table.
// The effect supplies the location and forwards most other requests to the original source.
// @retail 0x21d9f0
bool __stdcall sound_effect_source_update(long object_index, long tag_index, s_sound_marker const *marker, s_sound_source_location *location)
{
	long const volatile *marker_effect_index = &sound_effect_marker(marker)->link.effect_index;
	long effect_index = *marker_effect_index;
	bool result = !TEST_BIT(sound_effect_get(effect_index)->flags, _sound_effect_stopped_bit);

	if (result)
	{
		sound_effect_update_location(effect_index, location);
	}
	return result;
}

// @retail 0x21da30
void __stdcall sound_effect_source_on_voice_start(long object_index, long tag_index, long sound_index, long marker)
{
	s_sound_source_callbacks const *source = sound_effect_marker((void const *)marker)->link.source;

	if (source && source->on_voice_start)
	{
		source->on_voice_start(object_index, tag_index, sound_index, marker);
	}
}

// @retail 0x21da50
void __stdcall sound_effect_source_on_voice_update(long object_index, long marker, long tag_index, long pitch_range_index, long permutation_address, long playback_time_bits)
{
	s_sound_source_callbacks const *source = sound_effect_marker((void const *)marker)->link.source;

	if (source && source->on_voice_update)
	{
		source->on_voice_update(object_index, marker, tag_index, pitch_range_index, permutation_address, playback_time_bits);
	}
}

// @retail 0x21da70
bool __stdcall sound_effect_source_spatialize(long object_index, long tag_index, s_sound_source_view const *source, s_sound_spatialization_view *spatialization)
{
	s_sound_source_callbacks const *previous = sound_effect_marker(source)->link.source;
	bool result = false;

	if (previous && previous->spatialize)
	{
		result = previous->spatialize(object_index, tag_index, source, spatialization);
	}
	return result;
}

// Stops the effect with its sound and remembers whether the sound was interrupted.
// For _sound_stop_group_dropped, sound_playbacks_stop_one_shots has already deleted the effects.
// @retail 0x21da90
void __stdcall sound_effect_source_stop(long object_index, long sound_index, long reason)
{
	if (reason != _sound_stop_group_dropped)
	{
		s_sound_effect_link *link = &playing_sound_get(sound_index)->marker.link;
		s_sound_effect *effect = sound_effect_get(link->effect_index);

		if (link->source && link->source->stop)
		{
			link->source->stop(object_index, sound_index, reason);
		}
		if (reason != _sound_stop_finished)
			effect->was_interrupted = true;
		else
			effect->was_interrupted = false;
		sound_effect_stop(link->effect_index);
	}
}

#pragma inline_depth(0)
// Stops the effect of a sound that goes on and gives the sound its former source back.
// @retail 0x21db30
void __stdcall sound_effect_source_detach(long object_index, long sound_index)
{
	sound_effect_source_stop(object_index, sound_index, _sound_stop_detached);
	s_playing_sound *sound = &((s_playing_sound *)g_sound_sources->data)[sound_index & 0xffff];
	s_sound_effect_link *link = &sound->marker.link;
	sound->source = link->source;
	memset(link, 0, sizeof(*link));
}
#pragma inline_depth(255)

extern s_sound_source_callbacks const g_sound_effect_source_callback_table = { sound_effect_source_update, sound_effect_source_on_voice_start, sound_effect_source_on_voice_update, sound_effect_source_spatialize, sound_effect_source_stop, sound_effect_source_detach, NULL, NULL };
extern s_sound_source_callbacks const g_sound_effect_entry_callback_table = { sound_effect_only_update, NULL, NULL, NULL, NULL, NULL, NULL, NULL };

/* A looping sound controller. definition_index holds its owner_handle (looping_sounds.cpp). */
struct s_effect_controller_view
{
	long unknown00;
	long definition_index;
	byte unknown08[0x1c - 8];
};

/* an object's looping sound (s_looping_sound in object_looping_sound_playback.cpp) */
struct s_effect_looping_view
{
	short salt;
	char state;	/* e_object_looping_sound_state */
	byte unknown03;
	byte flags;	/* e_object_looping_sound_bit */
	byte unknown05[0x18 - 5];
};

CHECK_SIZE(s_sound_effect, 0x14);
CHECK_SIZE(s_effect_controller_view, 0x1c);
CHECK_SIZE(s_effect_looping_view, 0x18);
CHECK_OFFSET(s_sound_play_state, gain, 0x94);

/* what the effect of a looping sound reads from it */
struct s_effect_loop_snapshot
{
	long repeat_state;
	bool alternate;
};

/* Plays the entries of an effect where it is now. mode is an e_sound_effect_mode. Sounds
   start at the start or the end; those of the end get no source, because the effect is about to be deleted.
   Looping sounds are started, continued or stopped. */
// @retail 0x21d630
void __stdcall sound_effect_play_entries(long effect_index, long mode)
{
	s_sound_effect *effect = sound_effect_get(effect_index);
	s_effect_controller_view *controller = (s_effect_controller_view *)g_sound_playback_fallback_controller;
	if (effect->record_index != NONE)
		controller = &((s_effect_controller_view *)((s_record_pool *)g_looping_sound_controllers)->data)[effect->record_index & 0xffff];
	long controller_definition_index = controller->definition_index;
	s_sound_source_location location;
	location.flags = 0;
	sound_effect_update_location(effect_index, &location);
	s_effect_loop_snapshot loop_snapshot;
	/* what the looping sound of the effect does */
	if (effect->type == _sound_effect_of_looping_sound)
	{
		s_effect_looping_view *looping = &((s_effect_looping_view *)g_object_looping_sounds->data)[effect->sound_index & 0xffff];
		loop_snapshot.alternate = (bool)((looping->flags >> _object_looping_sound_alternate_bit) & 1);
		loop_snapshot.repeat_state = looping->state;
	}
	s_sound_companion_event_group *definition = effect->definition;
	for (long i = 0; i < definition->count; i++)
	{
		s_sound_effect_entry *entry = &definition->entries[i];
		long tag_index = entry->tag_index;
		if (tag_index == NONE)
			continue;
		switch (entry->group)
		{
		case _tag_code_sound: /* 'snd!' */
			if ((mode == _sound_effect_starts && !(entry->flags & _sound_effect_entry_not_at_start_flag)) ||
				(mode == _sound_effect_ends && (entry->flags & _sound_effect_entry_at_end_flag)))
			{
				s_sound_play_state state;
				/* End entries leave controller_owner_key unset even though the flag tells
				   sound_playback_new to read it. */
				state.flags = k_sound_play_state_common_flags | _sound_play_state_has_controller_flag;
				*(dword *)&state.sound_flags = (word)effect->sound_flags;
				state.location = location;
				if (mode != _sound_effect_ends)
				{
					state.flags |= _sound_play_state_has_source_flag;
					state.controller_owner_key = controller_definition_index;
					state.source = &g_sound_effect_entry_callback_table;
					memset(state.source_data, 0, sizeof(state.source_data));
					state.source_data_size = sizeof(state.source_data);
					state.effect_marker.link.effect_index = effect_index;
				}
				*(long *)&state.gain = *(long *)&entry->gain;
				state.flags |= _sound_play_state_has_gain_flag;
				s_sound_system_effect_view *sound_system = (s_sound_system_effect_view *)g_sound_system_globals;
				if (sound_system->initialized && sound_system->hardware_available && sound_system->enabled)
				{
					long listener_index;
					long rate_limit_stage;
					if (sound_can_be_heard(&state, tag_index, &listener_index, NULL) &&
						!sound_definition_rate_limited(tag_index, &rate_limit_stage))
						sound_playback_new(tag_index, listener_index, &state, rate_limit_stage);
				}
			}
			break;
		case _tag_code_looping_sound: /* 'lsnd' */
			{
				/* A following entry takes both the request and the track choice from its parent loop.
				   Other entries take the request from the effect and the track choice from their flags. */
				dword entry_flags = entry->flags;
				dword *tag_flags = (dword *)g_tag_instances[tag_index & 0xffff].bytes;
				bool use_loop_state = (entry_flags & _sound_effect_entry_follows_loop_flag) &&
					effect->type == _sound_effect_of_looping_sound;
				long state = use_loop_state ? g_sound_effect_repeat_state_table[loop_snapshot.repeat_state] :
					g_sound_effect_mode_state_table[mode];
				bool alternate = use_loop_state ? loop_snapshot.alternate :
					(entry_flags & _sound_effect_entry_alternate_flag) ||
					((bool)effect->is_stopped && (bool)effect->was_interrupted &&
						(entry_flags & _sound_effect_entry_alternate_if_interrupted_flag));

				/* The loop's own positioning flags can override the flags inherited from the effect. */
				dword sound_flags = (word)effect->sound_flags;
				if (*tag_flags & _looping_sound_stays_positioned_flag)
					sound_flags &= ~_sound_flag_common;
				if (*tag_flags & _looping_sound_not_positional_flag)
					sound_flags &= ~_sound_flag_positional;
				dword flags = 0;
				SET_BIT(flags, k_alternate_request_bit, alternate);
				SET_BIT(flags, k_finishes_alone_request_bit, mode == _sound_effect_ends);
				s_sound_source_location source = location;
				*(real *)&source.gain += entry->gain;
				looping_sound_start_or_continue(tag_index, sound_flags, sound_effect_get_sound_index(effect_index, effect),
					controller_definition_index, &source, state, flags, 0.0f);
			}
			break;
		}
	}
}

#undef sound_effect_delete
