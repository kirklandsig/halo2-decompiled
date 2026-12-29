// @flags /O2 /arch:SSE /Gr
/* Sound effects play companion sounds and loops on their own or with a sound or looping sound.
   A sound's source is a table of callbacks that keep its location up to date (s_sound_source_callbacks).
   An attached effect replaces the sound's source. The marker passed to the sound's callbacks
   holds the effect index and any original source, which still handles voice, mix and location requests.
   Start at sound_play_with_effect or sound_effect_start_standalone. Both call sound_effect_play_entries,
   as does sound_effects_update. The code also handles effects of looping sounds, but nothing starts one. */

#include "tag_groups.h"
#include "base_definitions.h"
#include "data_array.h"
#include "sound_sources.h"
#include "sound_records.h"
#include <string.h>
#include "sound_effect_playback.h"
#include "looping_sounds.h"
#include "looping_sound_tag_lookup.h"
#include "record_pool.h"
#include "local_cameras.h"
#include "sound_playback.h"
#include "sound_playback_lookup.h"
#include "sound_default_platform_playback.h"
#include "static_memory_pool.h"
#include "sound_source_updates.h"
#include "layout_checks.h"
#include "object_looping_sound_playback.h"

/* Maps the effect's mode (e_sound_effect_mode) to a request for a companion loop
   (e_looping_sound_request). A companion that follows its parent loop uses the next table instead. */
extern long const g_sound_effect_mode_state_table[] =
{
	_looping_sound_request_begin,
	_looping_sound_request_go_on,
	_looping_sound_request_end
};

// The parent loop's playback state (e_object_looping_sound_state) selects the request for a companion loop.
// An ending or silent parent asks the companion to end.
extern long const g_sound_effect_repeat_state_table[] =
{
	_looping_sound_request_begin,
	_looping_sound_request_go_on,
	_looping_sound_request_end,
	_looping_sound_request_end
};

/* The companions of an effect: the sounds and loops that it plays. */
struct s_sound_companion_event_group
{
	byte unknown00[8];
	long count;
	struct s_sound_companion_event_entry *entries;
};

/* The flags of an entry. The first two are for a sound, the others for a looping sound. */
enum e_sound_effect_entry_flag
{
	_sound_effect_entry_not_at_start_flag = 0x1,
	_sound_effect_entry_at_end_flag = 0x2,
	_sound_effect_entry_alternate_flag = 0x8,	/* the alternate version of its tracks */
	_sound_effect_entry_alternate_if_interrupted_flag = 0x10,
	_sound_effect_entry_follows_loop_flag = 0x20	/* follow the parent loop's state and alternate setting */
};

/* A sound or a looping sound that an effect plays; the gain is in decibels. */
struct s_sound_companion_event_entry
{
	dword group;	/* _tag_code_sound or _tag_code_looping_sound */
	long tag_index;
	real gain;
	dword flags;	/* e_sound_effect_entry_flag */
};

/* The companion groups come from the templates in s_sound_platform_playback_settings
   in sound_playback_lookup.h. Only the first template supplies companion sounds and loops. */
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

/* The start of the same settings, for their flags. */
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
	/* the bits of two flags of e_looping_sound_request_flag */
	k_alternate_request_bit = 0,
	k_finishes_alone_request_bit = 1
};
CHECK_LAYOUT((1 << k_alternate_request_bit) == _looping_sound_request_alternate_flag);
CHECK_LAYOUT((1 << k_finishes_alone_request_bit) == _looping_sound_request_finishes_alone_flag);

/* a sound in g_sound_sources (s_sound_playback) whose source data holds the marker of its effect */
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

extern s_sound_source_callbacks const g_sound_effect_source_callback_table;

// Returns the pool that owns the active effects.
static inline s_record_pool *sound_effect_get_pool(void)
{
	return (s_record_pool *)g_sound_effects;
}

// Returns the effect in the slot named by the low bits of its handle.
static inline s_sound_effect *sound_effect_get(long effect_index)
{
	return &((s_sound_effect *)sound_effect_get_pool()->data)[effect_index & k_record_pool_index_mask];
}

// Returns the playing sound whose source the effect replaced.
static inline s_playing_sound *playing_sound_get(long sound_index)
{
	return &((s_playing_sound *)g_sound_sources->data)[sound_index & k_record_pool_index_mask];
}

// Returns the index of the sound or looping sound that an effect belongs to. A standalone effect gives its own index
// with a mark. Companion loops use this identifier unless they share a spatial loop.
// Shared spatial loops use the marked definition index.
static inline long sound_effect_get_owner_index(long effect_index, s_sound_effect *effect)
{
	return effect->type == _sound_effect_standalone ? (effect_index | _sound_owner_effect_mark) : effect->sound_index;
}

// Takes an effect from the pool for a group of companions. Returns NONE for an empty group or a full pool.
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
		effect->controller_index = NONE;
	}
	return effect_index;
}

// Finds the first companion group in a sound's playback settings and returns true if it has entries. Stores even an
// empty group in *definition, leaving it alone if absent. platform_playback NONE selects the tag defaults.
// tag_index NONE has no defaults. A handle selecting the sound's own settings needs a valid tag.
// @retail 0x21dd30
bool sound_effect_get_definition(long tag_index, long platform_playback, s_sound_companion_event_group **definition)
{
	bool result = false;
	// The handle is read through a pointer to match the original's code.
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
	// The fallback only enables the test. The entries always come from playback.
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

// Makes the effect the sound's source and saves any original source in the marker.
// A controller starts its sounds together. The effect references the requested one, or finds or creates one under its
// own key and adds that key to the request on success. Uses the fallback controller on failure.
// @retail 0x21dc60
void sound_effect_attach(long effect_index, s_sound_play_state *state)
{
	s_sound_effect *effect = sound_effect_get(effect_index);
	// The marker index is stored after saving the source to match the original's code.
	volatile long *marker_effect_index = &state->effect_marker.link.effect_index;
	state->source_data_size = sizeof(s_sound_effect_marker);
	if (state->flags & _sound_play_state_has_source_flag)
	{
		state->effect_marker.link.source = state->source;
	}
	else
	{
		effect->flags |= (long)FLAG(_sound_effect_unmanaged_bit);
		state->effect_marker.link.source = NULL;
	}
	*marker_effect_index = effect_index;
	state->source = &g_sound_effect_source_callback_table;
	state->flags |= _sound_play_state_has_source_flag;
	if (state->flags & _sound_play_state_has_controller_flag)
	{
		effect->controller_index = looping_sound_controller_find_and_reference(state->controller_owner_key);
	}
	else
	{
		long key = effect_index | _sound_owner_effect_mark;
		effect->controller_index = looping_sound_controller_find_or_new(key);
		if (effect->controller_index != NONE)
		{
			state->controller_owner_key = key;
			state->flags |= _sound_play_state_has_controller_flag;
		}
	}
}

/* Returns an effect to the pool after giving back its reference to a controller, if it has one. The inline_depth
   lines and the two copies of this release match the original's code: sound_effect_delete calls its two helpers,
   and the pool walks farther down expand sound_effect_release in place. */
#pragma inline_depth(0)
PRIVATE __forceinline void sound_effect_release_from_pool(long effect_index, s_record_pool *effects)
{
	s_sound_effect *effect = &((s_sound_effect *)effects->data)[effect_index & k_record_pool_index_mask];
	if (effect->controller_index != NONE)
	{
		looping_sound_controller_release(effect->controller_index);
		effect->controller_index = NONE;
	}
	record_pool_release(effects, effect_index);
}
#pragma inline_depth(255)

#pragma inline_depth(1)
// Frees the effect and releases its controller reference, if any.
// @retail 0x21dcf0
void __cdecl sound_effect_delete(long effect_index)
{
	sound_effect_release_from_pool(effect_index, (s_record_pool *)g_sound_effects);
}
#pragma inline_depth(255)

// Starts a sound with an effect if the first group in the selected playback settings has companions
// and the effect pool has room.
// Otherwise the sound starts alone. Returns the sound index or NONE.
// Failure frees the effect but keeps its changes to the source, marker, controller key
// and audibility in state.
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

		sound_index = sound_playback_start(tag_index, state, NULL);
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
		sound_index = sound_playback_start(tag_index, state, NULL);
	}
	return sound_index;
}

// Releases the effect's controller reference, if any, and returns the effect to the pool.
// The pool walks use this second copy of the release.
PRIVATE __forceinline void sound_effect_release(long effect_index)
{
	s_record_pool *effects = sound_effect_get_pool();
	s_sound_effect *effect = &((s_sound_effect *)effects->data)[effect_index & k_record_pool_index_mask];

	if (effect->controller_index != NONE)
	{
		looping_sound_controller_release(effect->controller_index);
		effect->controller_index = NONE;
	}
	record_pool_release(effects, effect_index);
}

/* From here on the pool walks use the inline release under the name of the function. */
#define sound_effect_delete sound_effect_release

// Takes an effect from the pool as sound_effect_new does. Standalone effects use this version with a single
// return to match the original's code.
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
			effect->controller_index = NONE;
		}
	}
	return effect_index;
}

// Starts a group of companion sounds and loops without a parent sound or position. Returns the effect
// index or NONE if the group is missing or empty or no effect is free.
// The playback handle selects the sound device settings that supply the group. It must work without
// a sound tag because this function passes NONE for the tag index.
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
			// Setting the scale looks up the effect again to match the original's code.
			sound_effect_get(effect_index)->scale = scale;
			effect->sound_flags = sound_flags;
			sound_effect_play_entries(effect_index, _sound_effect_starts);
		}
	}
	return effect_index;
}

// Starts the end sounds and sends the final requests to companion loops.
// A loop that follows its parent takes its request from the parent's playback state.
// Other loops get an end request. The next sound_effects_update deletes the effect.
// @retail 0x21d360
void sound_effect_stop(long effect_index)
{
	s_sound_effect *effect = sound_effect_get(effect_index);

	effect->is_unmanaged = true;
	effect->is_stopped = true;
	sound_effect_play_entries(effect_index, _sound_effect_ends);
	effect->is_pending_deletion = true;
}

// Returns true if sound_effects_update should continue the effect this frame.
// Standalone effects continue until stopped. Effects of looping sounds never update here.
// If a sound's original source refuses an update, later updates skip the source.
// The effect can still continue this frame if the sound plays once and its class allows it.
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
				effect->flags |= (long)FLAG(_sound_effect_unmanaged_bit);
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
	struct
	{
		s_sound_effect *effect;
		s_record_pool_iterator pool_iterator;
	} iteration;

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

// Allocates and activates the effect pool. Returns true for a non-NULL pool.
// The caller must provide enough static memory. The allocator never checks.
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
	struct
	{
		byte *effect;
		s_record_pool_iterator pool_iterator;
	} iteration;

	iteration.pool_iterator.data = sound_effect_get_pool();
	iteration.pool_iterator.index = NONE;
	iteration.pool_iterator.datum_index = NONE;
	while ((iteration.effect = data_iterator_next_inlined(&iteration.pool_iterator)) != NULL)
	{
		sound_effect_delete(iteration.pool_iterator.datum_index);
	}
}

// Fills in the location at which the companions play, from the effect's sound or loop. Standalone effects have no
// position, only their scale.
// forces_effect_audibility gives a copy of the sound's location its distance limits and
// inverts the combined distance and cone gain. The sound's own location stays unchanged.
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
			s_playing_sound *sound = playing_sound_get(sound_effect_get_owner_index(effect_index, effect));
			s_sound_source_location *source_location = &sound->location;

			if (location != source_location)
			{
				*location = *source_location;
				if (location->flags & (1 << _sound_location_forces_audibility_bit))
				{
					// The second pointer to the location stands to match the original's code.
					s_sound_source_location *distances = location;

					distances->spatial_overrides.minimum_distance = sound_get_minimum_distance(
						(s_sound_location_overrides *)source_location, sound->definition_index);
					location->flags |= (long)_sound_location_overrides_minimum_distance_flag;
					distances->spatial_overrides.maximum_distance = sound_get_maximum_distance(
						(s_sound_location_overrides *)source_location, sound->definition_index);
					location->flags |= (long)_sound_location_overrides_maximum_distance_flag |
						(1 << _sound_location_inverts_gain_bit);
				}
			}
		}
		break;
	case _sound_effect_of_looping_sound:
		object_looping_sound_get_location(sound_effect_get_owner_index(effect_index, effect), location);
		break;
	}
}

// Returns the extended marker that holds the effect link for a source callback.
static inline s_sound_effect_marker const *sound_effect_marker(void const *marker)
{
	return (s_sound_effect_marker const *)marker;
}

// Returns true while the companion's effect exists and is not marked for deletion.
// Updates the companion's location only while the effect is also running.
// @retail 0x21d970
bool __stdcall sound_effect_entry_update(long object_index, long tag_index, s_sound_marker const *marker, s_sound_source_location *location)
{
	long effect_index = sound_effect_marker(marker)->link.effect_index;
	s_sound_effect *effect = (s_sound_effect *)datum_get_inlined(sound_effect_get_pool(), effect_index);
	bool result = effect && !TEST_FIELD_BIT(effect->is_pending_deletion);
	if (result && !TEST_FIELD_BIT(effect->is_stopped))
		sound_effect_update_location(effect_index, location);
	return result;
}

// Returns true while the effect runs and updates a separate copy of the location if supplied.
// Once the effect stops, it returns false without changing the location.
// Playback passes the sound's own location, which this callback leaves unchanged.
// sound_effect_can_update asks the original source to update it.
// @retail 0x21d9f0
bool __stdcall sound_effect_source_update(long object_index, long tag_index, s_sound_marker const *marker, s_sound_source_location *location)
{
	// The volatile read keeps the marker lookup separate from the flags test.
	long const volatile *marker_effect_index = &sound_effect_marker(marker)->link.effect_index;
	long effect_index = *marker_effect_index;
	bool result = !TEST_BIT(sound_effect_get(effect_index)->flags, _sound_effect_stopped_bit);

	if (result)
	{
		sound_effect_update_location(effect_index, location);
	}
	return result;
}

// Forwards the on_voice_start callback to the sound's original source if it has one, even when the sound
// keeps its existing voice.
// @retail 0x21da30
void __stdcall sound_effect_source_on_voice_start(long object_index, long tag_index, long sound_index, long marker_address)
{
	s_sound_source_callbacks const *source = sound_effect_marker((void const *)marker_address)->link.source;

	if (source && source->on_voice_start)
	{
		source->on_voice_start(object_index, tag_index, sound_index, marker_address);
	}
}

// Forwards the on_voice_update callback to the sound's original source if it has one.
// @retail 0x21da50
void __stdcall sound_effect_source_on_voice_update(long object_index, long marker_address, long tag_index,
	long pitch_range_index, long permutation_address, long playback_time_bits)
{
	s_sound_source_callbacks const *source = sound_effect_marker((void const *)marker_address)->link.source;

	if (source && source->on_voice_update)
	{
		source->on_voice_update(object_index, marker_address, tag_index, pitch_range_index, permutation_address, playback_time_bits);
	}
}

// Asks the original source to adjust the voice's mix and returns true if playback should keep the changes.
// Returns false if the original source has no such callback.
// @retail 0x21da70
bool __stdcall sound_effect_source_spatialize(long object_index, long tag_index,
	s_sound_marker_gains_view const *marker, s_sound_spatialization_view *spatialization)
{
	s_sound_source_callbacks const *original_source = sound_effect_marker(marker)->link.source;
	bool result = false;

	if (original_source && original_source->spatialize)
	{
		result = original_source->spatialize(object_index, tag_index, marker, spatialization);
	}
	return result;
}

// Stops the effect and forwards the stop to any original source. Only _sound_stop_finished
// counts as a normal finish. Detachment during a fade counts as an interruption.
// Ignore _sound_stop_group_dropped because the caller has already deleted the effects.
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

/* The inline_depth lines keep the call of sound_effect_source_stop, as in the original. The lookup of the sound is
   written out because playing_sound_get would not be expanded in place here. */
#pragma inline_depth(0)
// Stops the effect of a sound that goes on and gives the sound its former source back.
// @retail 0x21db30
void __stdcall sound_effect_source_detach(long object_index, long sound_index)
{
	sound_effect_source_stop(object_index, sound_index, _sound_stop_detached);
	s_playing_sound *sound = &((s_playing_sound *)g_sound_sources->data)[sound_index & k_record_pool_index_mask];
	s_sound_effect_link *link = &sound->marker.link;
	sound->source = link->source;
	memset(link, 0, sizeof(*link));
}
#pragma inline_depth(255)

/* for a sound that has an effect */
extern s_sound_source_callbacks const g_sound_effect_source_callback_table =
{
	sound_effect_source_update,
	sound_effect_source_on_voice_start,
	sound_effect_source_on_voice_update,
	sound_effect_source_spatialize,
	sound_effect_source_stop,
	sound_effect_source_detach,
	NULL,
	NULL
};
/* for companion sounds at effect start */
extern s_sound_source_callbacks const g_sound_effect_entry_callback_table =
{
	sound_effect_entry_update,
	NULL,
	NULL,
	NULL,
	NULL,
	NULL,
	NULL,
	NULL
};

CHECK_OFFSET(s_sound_play_state, gain, 0x94);

/* what the effect of a looping sound reads from it */
struct s_effect_loop_snapshot
{
	long playback_state;	/* e_object_looping_sound_state */
	bool alternate;	/* the alternate version of its tracks */
};

// Starts one-shot sounds at the beginning or end of the effect and advances companion loops at its current position.
// mode is an e_sound_effect_mode.
// @retail 0x21d630
void __stdcall sound_effect_play_entries(long effect_index, long mode)
{
	s_sound_effect *effect = sound_effect_get(effect_index);

	// Effects without a synchronization group use the fallback controller.
	c_looping_sound_control *controller = (c_looping_sound_control *)g_sound_playback_fallback_controller;
	if (effect->controller_index != NONE)
		controller = &((c_looping_sound_control *)((s_record_pool *)g_looping_sound_controllers)->data)
			[effect->controller_index & k_record_pool_index_mask];
	long controller_owner_key = controller->owner_handle;
	s_sound_source_location location;
	location.flags = 0;
	sound_effect_update_location(effect_index, &location);
	s_effect_loop_snapshot loop_snapshot;

	// A companion loop can follow the state and track selection of the parent loop.
	if (effect->type == _sound_effect_of_looping_sound)
	{
		s_looping_sound_datum *looping = &((s_looping_sound_datum *)g_object_looping_sounds->data)[effect->sound_index & k_record_pool_index_mask];
		loop_snapshot.alternate = (bool)((looping->loop_flags >> _object_looping_sound_alternate_bit) & 1);
		// The request table uses the state as a signed byte.
		loop_snapshot.playback_state = (char)looping->playback_state;
	}

	s_sound_companion_event_group *definition = effect->definition;
	for (long i = 0; i < definition->count; i++)
	{
		s_sound_companion_event_entry *entry = &definition->entries[i];
		long tag_index = entry->tag_index;
		if (tag_index == NONE)
			continue;
		switch (entry->group)
		{
		case _tag_code_sound:
			// End sounds can outlive the effect, so only start sounds get its source callback.
			if ((mode == _sound_effect_starts && !(entry->flags & _sound_effect_entry_not_at_start_flag)) ||
				(mode == _sound_effect_ends && (entry->flags & _sound_effect_entry_at_end_flag)))
			{
				s_sound_play_state state;
				/* End entries leave controller_owner_key unset even though the flag tells
				   sound_playback_new to read it; the original does the same. */
				state.flags = k_sound_play_state_common_flags | _sound_play_state_has_controller_flag;
				// The 32-bit store also clears the two bytes after sound_flags.
				*(dword *)&state.sound_flags = (word)effect->sound_flags;
				state.location = location;
				if (mode != _sound_effect_ends)
				{
					state.flags |= _sound_play_state_has_source_flag;
					state.controller_owner_key = controller_owner_key;
					state.source = &g_sound_effect_entry_callback_table;
					memset(state.source_data, 0, sizeof(state.source_data));
					state.source_data_size = sizeof(state.source_data);
					state.effect_marker.link.effect_index = effect_index;
				}
				// The gain is copied as bits.
				*(long *)&state.gain = *(long *)&entry->gain;
				state.flags |= _sound_play_state_has_gain_flag;
				// Starting the companion directly avoids starting another effect.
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
		case _tag_code_looping_sound:
			{
				// Follow the parent loop's request and alternate setting or use the effect's mode and entry flags.
				dword entry_flags = entry->flags;
				s_looping_sound_tag *looping_sound = (s_looping_sound_tag *)g_tag_instances[tag_index & k_tag_index_mask].bytes;
				bool use_loop_state = (entry_flags & _sound_effect_entry_follows_loop_flag) &&
					effect->type == _sound_effect_of_looping_sound;
				long request = use_loop_state ? g_sound_effect_repeat_state_table[loop_snapshot.playback_state] :
					g_sound_effect_mode_state_table[mode];
				bool alternate = use_loop_state ? loop_snapshot.alternate :
					(entry_flags & _sound_effect_entry_alternate_flag) ||
					((bool)effect->is_stopped && (bool)effect->was_interrupted &&
						(entry_flags & _sound_effect_entry_alternate_if_interrupted_flag));

				/* The loop's own positioning flags can clear output flags inherited from the effect. */
				dword sound_flags = (word)effect->sound_flags;
				if (looping_sound->flags & _looping_sound_stays_positioned_flag)
					sound_flags &= ~_sound_flag_common;
				if (looping_sound->flags & _looping_sound_no_positional_buffer_flag)
					sound_flags &= ~_sound_flag_positional;
				dword request_flags = 0;
				SET_BIT(request_flags, k_alternate_request_bit, alternate);
				SET_BIT(request_flags, k_finishes_alone_request_bit, mode == _sound_effect_ends);
				s_sound_source_location source = location;
				// The location holds its gain as the bits of a real.
				*(real *)&source.gain += entry->gain;
				looping_sound_start_or_continue(tag_index, sound_flags, sound_effect_get_owner_index(effect_index, effect),
					controller_owner_key, &source, request, request_flags, 0.0f);
			}
			break;
		}
	}
}

#undef sound_effect_delete
