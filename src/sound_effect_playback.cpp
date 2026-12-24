// @flags /O2 /arch:SSE /Gr
/* Sound effects: further sounds and looping sounds that play along with a sound, up to 16 effects at once.
   While an effect is attached to a sound, the callbacks of the effect take the place of the sound's source
   and pass its requests on, so that the effect knows where the sound is and when it stops. */

#include "base_definitions.h"
#include "data_array.h"
#include "sound_sources.h"
#include "sound_records.h"
#include <string.h>
#include <stddef.h>

/* What to do with a looping sound, 0 start, 1 continue or 2 stop, by the mode of sound_effect_play_entries
   and by the playback state of the looping sound that the effect belongs to. */
extern long const g_sound_effect_mode_state_table[] = { 0, 1, 2 };
extern long const g_sound_effect_repeat_state_table[] = { 0, 1, 2, 2 };

/* what a sound effect plays */
struct s_sound_effect_definition
{
	byte unknown00[8];
	long count;
	struct s_sound_effect_entry *entries;
};

/* A sound (group 'snd!') or a looping sound ('lsnd') with its gain in decibels.
   Flags of a sound: 1 not at the start, 2 at the end.
   Flags of a looping sound: 8 always the alternate version, 0x10 the alternate version if the effect's sound
   was interrupted, 0x20 follow the looping sound that the effect belongs to. */
struct s_sound_effect_entry
{
	dword group;
	long tag_index;
	real gain;
	dword flags;
};

/* the settings of a sound class or a platform playback; only the first definition is used */
struct s_sound_effect_definition_block
{
	byte unknown00[0x2c];
	long count;
	s_sound_effect_definition *definitions;
};

/* the same settings; flag 1 lets the sound start even where it is too quiet to be heard */
struct s_sound_effect_class_flags
{
	byte unknown00[8];
	byte flags;
};

#define FLAG(bit) (1 << (bit))
#define TEST_BIT(flags, bit) (((flags) >> (bit)) & 1)
#define SET_BIT(flags, bit, value) ((value) ? ((flags) |= FLAG(bit)) : ((flags) &= ~FLAG(bit)))

enum
{
	pending_delete_bit = 0,
	_sound_effect_flag1_bit,
	_sound_effect_flag2_bit,
	_sound_effect_unmanaged_bit,
	_sound_effect_stopped_bit
};

/* An effect that plays. type: 0 on its own, with a scale and no position; 1 with a sound, whose index is
   sound_index; 2 with an object's looping sound, which no code here starts.
   was_interrupted: its sound stopped before its end. is_unmanaged: its sound has no source to ask any more.
   is_stopped: its entries were told to end.
   record_index is the controller that keeps the sounds of the effect in step. */
struct s_sound_effect
{
	short salt;
	byte unknown02;
	char type;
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
	short priority;
	long record_index;
	union
	{
		long sound_index;
		real scale;
	};
	s_sound_effect_definition *definition;
};

/* a sound's location, the same bytes as s_sound_source_location, with its distance limits */
struct s_sound
{
	word flag0 : 1;
	word flag1 : 1;
	word override_minimum_distance : 1;
	word override_maximum_distance : 1;
	word unknown00_4 : 4;
	word flag8 : 1;
	word flag9 : 1;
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
extern s_sound_system_clock_view *g_sound_system_globals;
extern s_record_pool *g_sound_sources;
extern void *g_looping_sound_controllers;
extern void *g_sound_effects;

void *sound_get_platform_playback(long tag_index, long handle);
struct s_sound_class_definition;
s_sound_class_definition *sound_get_class(long tag_index);
real sound_get_minimum_distance(s_sound const *sound, long definition_index);
real sound_get_maximum_distance(s_sound const *sound, long definition_index);
s_record_pool *record_pool_new_in_static_memory(long maximum_count, const char *name, long size);

bool sound_can_be_heard(s_sound_play_state *state, long tag_index, long *listener_index, long *reason);
long sound_definition_rate_limited(long definition_index, long *stage_index);
long sound_playback_new(long tag_index, long listener_index, s_sound_play_state *state, long rate_limit_stage);
bool sound_playback_update_source(long sound_index, s_sound_source_callbacks const *source, s_sound_playback_flags *flags);
void __stdcall sound_effect_play_entries(long effect_index, long mode);
void object_looping_sound_get_location(long looping_sound_index, s_sound_source_location *location);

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
	return effect->type == 0 ? (effect_index | 0x4000) : effect->sound_index;
}

static inline long sound_effect_new(s_sound_effect_definition *definition)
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

/* starts a sound without an effect */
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

// Finds what plays along with a sound: the entries of its platform playback or, without one, of its class.
// playback is read in both cases, because sound_get_platform_playback gives the class for the handle NONE.
// @retail 0x21dd30
bool sound_effect_get_definition(long tag_index, long platform_playback, s_sound_effect_definition **definition)
{
	bool result = false;
	long const *playback_handle = &platform_playback;
	s_sound_effect_definition_block *playback = (s_sound_effect_definition_block *)sound_get_platform_playback(tag_index, *playback_handle);
	s_sound_effect_definition_block *sound_class = (s_sound_effect_definition_block *)sound_get_class(tag_index);
	s_sound_effect_definition_block *block = NULL;
	if (playback && playback->count)
	{
		block = playback;
	}
	else if (*playback_handle == NONE && sound_class && sound_class->count)
	{
		block = sound_class;
	}
	if (block && playback->count > 0)
	{
		s_sound_effect_definition *definitions = playback->definitions;
		if (definitions)
		{
			result = definitions->count > 0;
			*definition = definitions;
		}
	}
	return result;
}

// Puts an effect between a sound that is about to start and its source. The source goes into the marker and
// g_sound_effect_source_callback_table takes its place. The effect uses the controller of the sound; a sound
// without one gets a new controller, whose owner is the index of the effect with bit 0x4000.
// @retail 0x21dc60
void sound_effect_attach(long effect_index, s_sound_play_state *state)
{
	s_sound_effect *effect = sound_effect_get(effect_index);
	volatile long *marker_effect_index = &state->effect_marker.link.effect_index;
	state->source_data_size = sizeof(s_sound_effect_marker);
	if (state->flags & 0x20)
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
	state->flags |= 0x20;
	if (state->flags & 0x10)
	{
		effect->record_index = looping_sound_controller_find_and_reference(state->effect_index);
	}
	else
	{
		long key = effect_index | 0x4000;
		effect->record_index = looping_sound_controller_find_or_new(key);
		if (effect->record_index != NONE)
		{
			state->effect_index = key;
			state->flags |= 0x10;
		}
	}
}

/* The inline_depth lines and the two copies of the release below match the original's code. */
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

struct s_looping_detail_request;
long sound_playback_start(long definition_index, s_looping_detail_request *request, long *reason);

// Starts a sound, with an effect if its settings have one. The effect is freed again if the sound does not
// start. The result is the index of the sound or NONE.
// @retail 0x21d110
long sound_play_with_effect(s_sound_play_state *state, long tag_index)
{
	long platform_playback = (state->flags & 0x100) ? state->platform_playback : NONE;
	s_sound_effect_definition *definition = NULL;
	long effect_index = NONE;

	if (sound_effect_get_definition(tag_index, platform_playback, &definition))
	{
		effect_index = sound_effect_new(definition);
	}

	long sound_index;
	if (effect_index != NONE)
	{
		s_sound_effect_class_flags *sound_class = (s_sound_effect_class_flags *)sound_get_platform_playback(tag_index, platform_playback);
		if (sound_class && (sound_class->flags & 1))
		{
			state->location.forces_effect_audibility = true;
		}
		sound_effect_attach(effect_index, state);

		sound_index = sound_playback_start(tag_index, (s_looping_detail_request *)state, NULL);
		if (sound_index != NONE)
		{
			s_sound_effect *effect = sound_effect_get(effect_index);
			effect->type = 1;
			effect->sound_index = sound_index;
			effect->priority = (short)state->priority;
			sound_effect_play_entries(effect_index, 0);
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

/* from here on sound_effect_delete is expanded in place, to match the original's code */
#define sound_effect_delete sound_effect_release

/* the same as sound_effect_new, with one exit */
PRIVATE __forceinline long sound_effect_allocate(s_sound_effect_definition *effect_definition)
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
long sound_effect_start_standalone(long platform_playback, real scale, short priority)
{
	long effect_index = NONE;
	s_sound_effect_definition *definition = NULL;

	if (sound_effect_get_definition(NONE, platform_playback, &definition))
	{
		effect_index = sound_effect_allocate(definition);
		if (effect_index != NONE)
		{
			s_sound_effect *effect = sound_effect_get(effect_index);
			effect->type = 0;
			sound_effect_get(effect_index)->scale = scale;
			effect->priority = priority;
			sound_effect_play_entries(effect_index, 0);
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
	sound_effect_play_entries(effect_index, 2);
	effect->is_pending_deletion = true;
}

// Asks the source of the effect's sound for its location, as long as it has one, and tells whether the
// entries should go on. When the source lets go of the sound, the effect goes on without it.
// @retail 0x21d5a0
bool sound_effect_can_update(long effect_index)
{
	bool result = false;
	s_sound_effect *effect = sound_effect_get(effect_index);

	switch (effect->type)
	{
	case 0:
		result = !TEST_BIT(effect->flags, _sound_effect_stopped_bit);
		break;
	case 2:
		return result;
	case 1:
		if (!(effect->flags & (FLAG(_sound_effect_unmanaged_bit) | FLAG(_sound_effect_stopped_bit))))
		{
			long playing_sound_index = effect->sound_index;
			s_sound_effect_link const &effect_link = playing_sound_get(playing_sound_index)->marker.link;
			s_sound_playback_flags flags;
			memset(&flags, 0, sizeof(flags));
			result = sound_playback_update_source(playing_sound_index, effect_link.source, &flags);
			if (TEST_FIELD_BIT(flags.source_updated))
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

// Runs once in a frame: deletes the effects that were stopped and continues the others.
// @retail 0x21d390
void sound_effects_update(void)
{
	struct { s_sound_effect *motion_sample; s_record_pool_iterator pool_iterator; } iteration;

	iteration.pool_iterator.data = sound_effect_get_pool();
	iteration.pool_iterator.index = NONE;
	iteration.pool_iterator.datum_index = NONE;
	while ((iteration.motion_sample = (s_sound_effect *)data_iterator_next_inlined(&iteration.pool_iterator)) != NULL)
	{
		if (TEST_BIT(iteration.motion_sample->flags, pending_delete_bit))
		{
			sound_effect_delete(iteration.pool_iterator.datum_index);
		}
		else if (sound_effect_can_update(iteration.pool_iterator.datum_index))
		{
			sound_effect_play_entries(iteration.pool_iterator.datum_index, 1);
		}
	}
}

// Makes the pool of 16 effects in the static memory pool.
// @retail 0x21d490
bool sound_effects_initialize(void)
{
	g_sound_effects = record_pool_new_in_static_memory(0x10, "sounds effects", sizeof(s_sound_effect));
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
	struct { byte *motion_sample; s_record_pool_iterator pool_iterator; } iteration;

	iteration.pool_iterator.data = sound_effect_get_pool();
	iteration.pool_iterator.index = NONE;
	iteration.pool_iterator.datum_index = NONE;
	while ((iteration.motion_sample = data_iterator_next_inlined(&iteration.pool_iterator)) != NULL)
	{
		sound_effect_delete(iteration.pool_iterator.datum_index);
	}
}

// Fills in where the sounds of an effect play: without a position for an effect on its own, else where the
// sound or looping sound is that it belongs to. With forces_effect_audibility, flag 0x100, the entries use
// the distance limits of the sound in place of their own.
// @retail 0x21db80
void sound_effect_update_location(long effect_index, s_sound_source_location *location)
{
	s_sound_effect *effect = sound_effect_get(effect_index);

	switch (effect->type)
	{
	case 0:
		location->audible = 0;
		location->requested_audible = 0;
		location->scale = effect->scale;
		location->gain = 0;
		break;
	case 1:
		{
			s_playing_sound *sound = playing_sound_get(sound_effect_get_sound_index(effect_index, effect));
			s_sound_source_location *source_location = &sound->location;

			if (location != source_location)
			{
				*location = *source_location;
				if (location->flags & 0x100)
				{
					s_sound *distances = (s_sound *)location;

					distances->minimum_distance = sound_get_minimum_distance((s_sound *)source_location, sound->definition_index);
					location->flags |= 4;
					distances->maximum_distance = sound_get_maximum_distance((s_sound *)source_location, sound->definition_index);
					location->flags |= 0x208;
				}
			}
		}
		break;
	case 2:
		object_looping_sound_get_location(sound_effect_get_sound_index(effect_index, effect), location);
		break;
	}
}

static inline s_sound_effect_marker const *sound_effect_marker(void const *marker)
{
	return (s_sound_effect_marker const *)marker;
}

// The source of the sounds that an effect plays at its start: they stay with the effect, keep their last
// place once it is stopped, and lose their source when it is deleted.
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

// The source of a sound with an effect. This and the next five functions are the entries of
// g_sound_effect_source_callback_table; most of them pass the call on to the source the sound had before.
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
void __stdcall sound_effect_source_proc1(long object_index, long tag_index, long a, long marker)
{
	s_sound_source_callbacks const *source = sound_effect_marker((void const *)marker)->link.source;

	if (source && source->proc1)
	{
		source->proc1(object_index, tag_index, a, marker);
	}
}

// @retail 0x21da50
void __stdcall sound_effect_source_proc2(long object_index, long marker, long tag_index, long set_index, long permutation, long scale)
{
	s_sound_source_callbacks const *source = sound_effect_marker((void const *)marker)->link.source;

	if (source && source->proc2)
	{
		source->proc2(object_index, marker, tag_index, set_index, permutation, scale);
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

// Stops the effect with its sound. Reason 2 means that the sound has finished, any other that it was
// interrupted. Reason 10 is given when all sounds are dropped; the effect is left alone then.
// @retail 0x21da90
void __stdcall sound_effect_source_stop(long object_index, long sound_index, long reason)
{
	if (reason != 10)
	{
		s_sound_effect_link *link = &playing_sound_get(sound_index)->marker.link;
		s_sound_effect *effect = sound_effect_get(link->effect_index);

		if (link->source && link->source->stop)
		{
			link->source->stop(object_index, sound_index, reason);
		}
		if (reason != 2)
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
	sound_effect_source_stop(object_index, sound_index, 1);
	s_playing_sound *sound = &((s_playing_sound *)g_sound_sources->data)[sound_index & 0xffff];
	s_sound_effect_link *link = &sound->marker.link;
	sound->source = link->source;
	memset(link, 0, sizeof(*link));
}
#pragma inline_depth(255)

extern s_sound_source_callbacks const g_sound_effect_source_callback_table = { sound_effect_source_update, sound_effect_source_proc1, sound_effect_source_proc2, sound_effect_source_spatialize, sound_effect_source_stop, sound_effect_source_detach, NULL, NULL };
extern s_sound_source_callbacks const g_sound_effect_entry_callback_table = { sound_effect_only_update, NULL, NULL, NULL, NULL, NULL, NULL, NULL };

/* the owner of a looping sound controller */
struct s_effect_controller_view
{
	long unknown00;
	long definition_index;
	byte unknown08[0x1c - 8];
};

/* an object's looping sound: its playback state (0 just started, 1 playing, 2 ending, 3 silent) and flags, of
   which 0x10 selects the alternate version */
struct s_effect_looping_view
{
	short salt;
	char state;
	byte unknown03;
	byte flags;
	byte unknown05[0x18 - 5];
};

typedef char check_sound_effect_size[sizeof(s_sound_effect) == 0x14 ? 1 : -1];
typedef char check_effect_controller_size[sizeof(s_effect_controller_view) == 0x1c ? 1 : -1];
typedef char check_effect_looping_size[sizeof(s_effect_looping_view) == 0x18 ? 1 : -1];
typedef char check_effect_request_gain_offset[offsetof(s_sound_play_state, gain) == 0x94 ? 1 : -1];

extern void *g_sound_playback_fallback_controller;
bool looping_sound_start_or_continue(long definition_index, dword sound_flags, long identifier, long controller_definition_index,
	s_sound_source_location *source, long state, dword flags, real fade_duration);

/* what an effect of type 2 reads from its looping sound */
struct s_effect_loop_snapshot
{
	long repeat_state;
	bool alternate;
};

/* Plays the entries of an effect where it is now. mode: 0 the effect starts, 1 it goes on, 2 it ends. Sounds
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
	if (effect->type == 2)
	{
		s_effect_looping_view *looping = &((s_effect_looping_view *)g_object_looping_sounds->data)[effect->sound_index & 0xffff];
		loop_snapshot.alternate = (bool)((looping->flags >> 4) & 1);
		loop_snapshot.repeat_state = looping->state;
	}
	s_sound_effect_definition *definition = effect->definition;
	for (long i = 0; i < definition->count; i++)
	{
		s_sound_effect_entry *entry = &definition->entries[i];
		long tag_index = entry->tag_index;
		if (tag_index == NONE)
			continue;
		switch (entry->group)
		{
		case 0x736e6421: /* 'snd!' */
			if ((mode == 0 && !(entry->flags & 1)) || (mode == 2 && (entry->flags & 2)))
			{
				s_sound_play_state state;
				/* Flag 0x10 says that effect_index is set, which is not so in mode 2; the original does the
				   same. */
				state.flags = 0x15;
				*(dword *)&state.priority = (word)effect->priority;
				state.location = location;
				if (mode != 2)
				{
					state.flags |= 0x20;
					state.effect_index = controller_definition_index;
					state.source = &g_sound_effect_entry_callback_table;
					memset(state.source_data, 0, sizeof(state.source_data));
					state.source_data_size = sizeof(state.source_data);
					state.effect_marker.link.effect_index = effect_index;
				}
				*(long *)&state.gain = *(long *)&entry->gain;
				state.flags |= 0x80;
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
		case 0x6c736e64: /* 'lsnd' */
			{
				dword entry_flags = entry->flags;
				dword *tag_flags = (dword *)g_tag_instances[tag_index & 0xffff].bytes;
				bool use_loop_state = (entry_flags & 0x20) && effect->type == 2;
				long state = use_loop_state ? g_sound_effect_repeat_state_table[loop_snapshot.repeat_state] : g_sound_effect_mode_state_table[mode];
				bool alternate = use_loop_state ? loop_snapshot.alternate : (entry_flags & 8) ||
					((bool)effect->is_stopped && (bool)effect->was_interrupted && (entry_flags & 0x10));
				dword sound_flags = (word)effect->priority;
				if (*tag_flags & 8)
					sound_flags &= ~1;
				if (*tag_flags & 0x40)
					sound_flags &= ~2;
				dword flags = 0;
				SET_BIT(flags, 0, alternate);
				SET_BIT(flags, 1, mode == 2);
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
