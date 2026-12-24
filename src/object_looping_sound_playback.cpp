// @flags /O2 /arch:SSE /Gr
/* Starting, updating and stopping the looping sounds of objects, effects, impacts and scripts, and the 16
   slots for sounds that play once, with the time each has left. */

#include "base_definitions.h"
#include "x87_round.h"
#include "globals.h"
#include "bit_vector.h"

/* A looping sound.
   playback_state: 0 just started, 1 playing, 2 ending, 3 silent.
   type: 0 ambient, 1 follows an object, 2 an impact, 3 an effect, 4 detached, with an end time if it has one.
   source_index: the object, impact or effect it follows; for type 0 its gain; for type 4 the game tick it
   ends at, or -1.
   function_name: the object's function that switches it on and sets its scale, without explicit control. */
struct s_looping_sound
{
	short salt;
	byte playback_state;
	char type;
	union
	{
		word flags;
		struct
		{
			word uses_explicit_control : 1;
			word is_stop_requested : 1;
			word uses_timed_fade : 1;
			word uses_fast_fade : 1;
			word bit4 : 1;
			word is_active_for_tag : 1;
			word bit6 : 1;
			word suppresses_detail_sounds : 1;
			word was_audible : 1;
		} flag_bits;
	};
	short attachment_index;
	real scale;
	long tag_index;
	long source_index;
	union
	{
		long function_name;
		struct
		{
			char ambient_source_index;
			char byte15;
			short cluster_index;
		};
	};
};

struct s_looping_sound_definition
{
	byte unknown00[4];
	real duration;
};

static inline s_looping_sound *looping_sound_get(long datum_index)
{
	return (s_looping_sound *)g_object_looping_sounds->data + (datum_index & 0xffff);
}

static inline long looping_sound_slot_find(long datum_index)
{
	long i = 0;
	s_looping_sound_slot *slot = g_object_looping_sound_globals->slots;

	for (; i < 16; i++, slot++)
	{
		if (slot->datum_index == datum_index)
		{
			return i;
		}
	}
	return NONE;
}

real sound_permutation_reference_duration(long definition_index, s_sound_permutation_reference const *reference);

void sound_playback_fade_out(long sound_index);
void sound_choose_permutation(long definition_index, s_sound_permutation_reference *reference, bool *all_used);

/* Takes the slot that plays a sound, stopping what it plays, or else one that is empty or whose sound is
   over, and chooses the permutation it plays next. Returns -1 when all slots are busy. A slot's datum_index
   holds the sound tag, and its end_time the game tick at which it was started. */
// @retail 0x189ee0
long sound_impulse_slot_acquire(long tag_index)
{
	long result = NONE;
	long free_index = NONE;

	for (long i = 0; i < 16; i++)
	{
		s_looping_sound_slot *slot = &g_object_looping_sound_globals->slots[i];

		if (slot->datum_index == tag_index)
		{
			if (!slot->active)
			{
				sound_playback_fade_out(slot->source_index);
			}
			result = i;
		}
		else if (free_index == NONE)
		{
			if (slot->datum_index == NONE)
			{
				free_index = i;
			}
			else
			{
				real duration = sound_permutation_reference_duration(slot->datum_index, &slot->permutation);
				long ticks = real_to_long((real)g_game_time_globals->ticks_per_second * duration);

				if (slot->end_time + ticks <= g_game_time_globals->game_time)
				{
					free_index = i;
				}
			}
		}
	}

	if (result == NONE)
	{
		if (free_index == NONE)
		{
			goto done;
		}
		result = free_index;
	}

	{
		s_looping_sound_slot *slot = &g_object_looping_sound_globals->slots[result];
		sound_choose_permutation(tag_index, &slot->permutation, NULL);
		slot->end_time = g_game_time_globals->game_time;
		slot->datum_index = tag_index;
		slot->active = false;
	}
done:
	return result;
}

/* Returns the time left of the permutation a slot plays for this sound, in thirtieths of a second. */
// @retail 0x18a240
long sound_impulse_permutation_time_left(long tag_index)
{
	real result = 0.0f;

	if (tag_index != NONE)
	{
		long index = looping_sound_slot_find(tag_index);
		if (index != NONE)
		{
			s_looping_sound_slot *slot = &g_object_looping_sound_globals->slots[index];
			real duration = sound_permutation_reference_duration(tag_index, &slot->permutation);
			s_game_time_globals *game_time = g_game_time_globals;
			long ticks = real_to_long((real)game_time->ticks_per_second * duration);

			result = (real)(slot->end_time - game_time->game_time + ticks) * game_time->rate;
			result = result > 0.0f ? result : 0.0f;
		}
	}
	return real_to_long(result * 30.0f);
}

// Returns the game ticks left of an interval that began when the sound was started, or 0 when it is over. The
// interval is given in thirtieths of a second, despite the parameter's name.
// @retail 0x18a2f0
long sound_impulse_get_remaining_ticks(long datum_index, long seconds)
{
	long result = 0;

	if (datum_index != NONE)
	{
		long index = looping_sound_slot_find(datum_index);
		if (index != NONE)
		{
			s_game_time_globals *game_time = g_game_time_globals;
			real scaled = (real)seconds * (1.0f / 30.0f);
			long ticks = real_to_long(scaled * (real)game_time->ticks_per_second);
			long remaining = g_object_looping_sound_globals->slots[index].end_time - game_time->game_time + ticks;
			result = remaining > 0 ? remaining : 0;
		}
	}
	return result;
}

void sound_playback_fade_out(long sound_index);

/* Fades out the sound with this tag that a slot plays, and frees the slot. */
// @retail 0x18a380
void sound_impulse_slot_fade_and_release(long datum_index)
{
	if (datum_index != NONE)
	{
		long index = looping_sound_slot_find(datum_index);
		if (index != NONE)
		{
			s_looping_sound_slot *slot = &g_object_looping_sound_globals->slots[index];
			sound_playback_fade_out(slot->source_index);
			slot->source_index = NONE;
			slot->end_time = NONE;
			slot->datum_index = NONE;
		}
	}
}

// Asks a looping sound to end at its next update and returns its flags.
// @retail 0x18a5e0
word *object_looping_sound_request_stop(long datum_index)
{
	word *flags = &looping_sound_get(datum_index)->flags;

	*flags |= 2;
	return flags;
}

// Selects normal or alternate playback for the tracks of a looping sound.
// @retail 0x18a720
void object_looping_sound_set_alternate(long datum_index, bool set)
{
	word *flags = &looping_sound_get(datum_index)->flags;

	if (set)
	{
		*flags |= 0x10;
	}
	else
	{
		*flags &= ~0x10;
	}
}

// Tells whether the first path is longer than the second, for sorting sound paths by distance.
// @retail 0x18ae50
long __stdcall sound_path_is_farther(long a, long b, real const *values)
{
	if (values[a] > values[b])
	{
		return 1;
	}
	return 0;
}

// Creates a silent looping sound that follows an object at one of its attachments, or an ambient one when no
// object is given. The value is the name of the object's function that controls it.
// @retail 0x188f90
long looping_sound_new_attached(long tag_index, long object_index, short marker_index, long value)
{
	long datum_index = NONE;

	if (tag_index != NONE)
	{
		datum_index = record_pool_allocate(g_object_looping_sounds);
		if (datum_index != NONE)
		{
			s_looping_sound *const &sound = looping_sound_get(datum_index);

			sound->tag_index = tag_index;
			sound->playback_state = 3;
			sound->flags = 0;
			word_flags_set(&sound->flags, 8, true);
			if (object_index != NONE)
			{
				sound->type = 1;
				sound->function_name = value;
				sound->source_index = object_index;
				sound->attachment_index = marker_index;
			}
			else
			{
				sound->attachment_index = NONE;
				sound->type = 0;
				sound->source_index = 0;
				sound->ambient_source_index = NONE;
				sound->cluster_index = NONE;
			}
		}
	}
	return datum_index;
}

#pragma auto_inline(off)
// Creates a looping sound that plays at a given scale until it is told to stop, on an object or on none.
// @retail 0x18a5a0
long looping_sound_create(long tag_index, long object_index, real value)
{
	long datum_index = NONE;

	if (tag_index != NONE)
	{
		datum_index = looping_sound_new_attached(tag_index, object_index, NONE, 0);
		if (datum_index != NONE)
		{
			s_looping_sound *sound = looping_sound_get(datum_index);
			sound->flag_bits.uses_explicit_control = true;
			sound->scale = value;
		}
	}
	return datum_index;
}

#pragma auto_inline(on)

// Creates a detached looping sound, which ends by itself if its definition gives a duration in seconds.
// @retail 0x18a600
long looping_sound_create_timed_source(long tag_index, real value)
{
	long datum_index = NONE;

	if (tag_index != NONE)
	{
		datum_index = record_pool_allocate(g_object_looping_sounds);
		if (datum_index != NONE)
		{
			s_looping_sound_definition *definition = (s_looping_sound_definition *)g_tag_instances[tag_index & 0xffff].bytes;
			s_looping_sound *sound = looping_sound_get(datum_index);

			sound->type = 4;
			sound->playback_state = 3;
			sound->flags = 0;
			word_flags_set(&sound->flags, 8, true);
			sound->scale = value;
			sound->tag_index = tag_index;
			sound->attachment_index = NONE;
			word_flags_set(&sound->flags, 0, true);
			if (definition->duration > 0.0f)
			{
				s_game_time_globals *time_globals = g_game_time_globals;
				long current_time = time_globals->game_time;
				sound->source_index = current_time + real_to_long((real)g_game_time_globals->ticks_per_second * definition->duration);
			}
			else
			{
				sound->source_index = NONE;
			}
		}
	}
	return datum_index;
}

// Creates a looping sound that follows an impact; value is the index of the impact.
// @retail 0x18a6c0
long looping_sound_attach_to_impact(long tag_index, long value)
{
	long datum_index = NONE;

	if (tag_index != NONE)
	{
		datum_index = record_pool_allocate(g_object_looping_sounds);
		if (datum_index != NONE)
		{
			s_looping_sound *sound = looping_sound_get(datum_index);

			sound->type = 2;
			sound->playback_state = 3;
			sound->source_index = value;
			sound->flags = 0;
			word_flags_set(&sound->flags, 8, true);
			sound->scale = 0.0f;
			sound->tag_index = tag_index;
			sound->attachment_index = NONE;
			word_flags_set(&sound->flags, 0, true);
		}
	}
	return datum_index;
}

// Creates a looping sound that follows an effect; value is the index of the effect.
// @retail 0x18a750
long looping_sound_attach_to_effect(long tag_index, long value)
{
	long datum_index = NONE;

	if (tag_index != NONE)
	{
		datum_index = record_pool_allocate(g_object_looping_sounds);
		if (datum_index != NONE)
		{
			s_looping_sound *sound = looping_sound_get(datum_index);

			sound->type = 3;
			sound->playback_state = 3;
			sound->source_index = value;
			sound->flags = 0;
			word_flags_set(&sound->flags, 8, true);
			sound->scale = 0.0f;
			sound->tag_index = tag_index;
			sound->attachment_index = NONE;
			word_flags_set(&sound->flags, 0, true);
		}
	}
	return datum_index;
}

long __stdcall looping_sound_find_by_tag(long tag_index);

/* Asks the active looping sound with a tag to end: mode 1 with a timed fade, 2 with a fast one, else
   normally. A copy of looping_sound_stop_with_mode, to match the original's code. */
static inline void looping_sounds_stop_tag(long tag_index, long mode)
{
	if (tag_index != NONE)
	{
		long index = looping_sound_find_by_tag(tag_index);
		if (index != NONE)
		{
			s_looping_sound *sound = looping_sound_get(index);
			sound->flag_bits.is_active_for_tag = false;
			looping_sound_get(index)->flag_bits.is_stop_requested = true;

			long other_index = looping_sound_find_by_tag(tag_index);
			if (other_index != NONE)
			{
				s_looping_sound *other = looping_sound_get(other_index);
				if (other->tag_index == tag_index)
				{
					other->flag_bits.is_active_for_tag = false;
				}
			}

			switch (mode)
			{
			case 1:
				sound->flag_bits.uses_timed_fade = true;
				break;
			case 2:
				sound->flag_bits.uses_fast_fade = true;
				break;
			}
		}
	}
}

// Requests the normal ending of the active looping sound with this tag.
// @retail 0x18a4d0
void looping_sound_stop_by_tag(long tag_index)
{
	looping_sounds_stop_tag(tag_index, 0);
}

// Requests a ten millisecond fade for the active looping sound with this tag.
// @retail 0x18a530
void looping_sound_stop_tag_quickly(long tag_index)
{
	looping_sounds_stop_tag(tag_index, 2);
}

struct s_sound_duration_view
{
	byte unknown00[0x10];
	long duration;
};

// Returns the time left of a sound in thirtieths of a second, by the duration in milliseconds that its tag
// holds.
// @retail 0x18a1c0
long sound_impulse_tag_time_left(long datum_index)
{
	s_sound_duration_view *sound = (s_sound_duration_view *)g_tag_instances[datum_index & 0xffff].bytes;
	real duration = (real)sound->duration * 0.001f;
	long seconds = real_to_long(duration * 30.0f);
	long ticks = sound_impulse_get_remaining_ticks(datum_index, seconds);

	return real_to_long((real)ticks * g_game_time_globals->rate * 30.0f);
}

struct s_cutscene_globals;
extern s_cutscene_globals *g_cutscene_globals;

struct s_looping_sound_cutscene_view
{
	byte unknown00[5];
	bool enabled;
};

void looping_sound_fade_detached_sources(void);
bool looping_sound_has_detached_track(long tag_index);
void looping_sound_set_active_instance(long tag_index, long looping_sound_index);

struct s_looping_sound_tag_flags
{
	byte flags;
};

// Ends the active loop with this tag and starts a new one at the given scale, detached if a track of the tag
// asks for it, else on the object. If the tag's flags have 4 set, the detached loops that play now fade out
// first.
// @retail 0x18a430
void __stdcall looping_sound_start_by_tag(long tag_index, long object_index, real scale)
{
	// The pointers to the arguments match the original's code.
	long const *tag_index_pointer = &tag_index;
	long const *object_reference = &object_index;
	real const *scale_reference = &scale;
	if (*tag_index_pointer != NONE)
	{
		s_looping_sound_tag_flags *sound = (s_looping_sound_tag_flags *)g_tag_instances[tag_index & 0xffff].bytes;
		bool detached;
		long datum_index;

		looping_sound_stop_by_tag(tag_index);
		if (sound->flags & 4)
		{
			looping_sound_fade_detached_sources();
		}
		detached = looping_sound_has_detached_track(tag_index);
		if (detached)
		{
			datum_index = looping_sound_create_timed_source(*tag_index_pointer, *scale_reference);
		}
		else
		{
			datum_index = looping_sound_create(*tag_index_pointer, *object_reference, *scale_reference);
		}
		if (datum_index != NONE)
		{
			looping_sound_set_active_instance(tag_index, datum_index);
			if (detached && g_cutscene_globals && ((s_looping_sound_cutscene_view *)g_cutscene_globals)->enabled)
			{
				looping_sound_get(datum_index)->flags |= 0x40;
			}
		}
	}
}

#include "sound_sources.h"
#include "object_queries.h"

bool __stdcall object_find_named_value(long object_index, long name, real *value);
void object_looping_sound_get_location(long looping_sound_index, s_sound_source_location *location);
bool sound_has_listener_in_range(point3f const *point, real radius);
real looping_sound_get_fade_duration();
bool looping_sound_start_or_continue(long definition_index, dword sound_flags, long identifier, long controller_definition_index,
	s_sound_source_location *source, long state, dword flags, real fade_duration);
void looping_sound_controller_update_source(long definition_index, s_sound_source_location const *source);
point3f *object_get_world_position(long object_index, point3f *result);
void object_get_facing_in_world(long object_index, vector3f *forward, vector3f *up);
dword vector3d_compress(vector3f const *vector);
long __stdcall looping_sound_find_by_tag(long value);

struct s_loop_update_definition
{
	dword flags;
	byte field_4[0xc];
	real radius;
};
struct s_loop_update_object_header
{
	byte field_0[3];
	byte type;
	byte field_4[8];
};

PRIVATE inline long loop_update_owner(s_looping_sound const *sound)
{
	return sound->type == 1 ? sound->source_index : NONE;
}

// Works out whether a loop should play now, passes its place and state on to the sound system, and keeps its
// playback state. A loop under explicit control that was told to stop is released once it is silent.
// @retail 0x18a7b0
void __stdcall object_looping_sound_update(long datum_index)
{
	s_looping_sound *sound = looping_sound_get(datum_index);
	byte *sound_bytes = (byte *)sound;
	s_loop_update_definition *definition = (s_loop_update_definition *)g_tag_instances[sound->tag_index & 0xffff].bytes;
	bool active;
	real scale = sound->scale;
	bool previous = TEST_FIELD_BIT(sound->flag_bits.was_audible);
	if (!TEST_FIELD_BIT(sound->flag_bits.uses_explicit_control))
		active = object_find_named_value(loop_update_owner(sound), sound->function_name, &scale);
	else active = !TEST_FIELD_BIT(sound->flag_bits.is_stop_requested);
	long identifier = datum_index;
	s_looping_sound *current = looping_sound_get(datum_index);
	if (current->type == 0)
	{
		long const &ambient_source = (long)current->ambient_source_index;
		if (ambient_source != NONE)
			identifier = current->tag_index | 0x8000;
	}
	long controller = NONE;
	if (((definition->flags & 0x10) && sound->type == 1) || (definition->flags & 0x20))
	{
		long owner = loop_update_owner(sound);
		controller = owner != NONE ? owner : datum_index | 0x2000;
	}
	if (!active && (sound->playback_state == 3 || !previous))
	{
		if (sound->playback_state != 3) sound->playback_state = 3;
	}
	else
	{
		dword play_flags;
		if (definition->flags & 8) play_flags = 0;
		else play_flags = 1;
		if (((1 << sound->type) & 0xe) && !(definition->flags & 0x40)) play_flags |= 2;
		else play_flags &= ~2;
		s_sound_source_location location;
		location.flags = 0;
		object_looping_sound_get_location(datum_index, &location);
		real radius = TEST_FIELD_BIT(location.override_maximum_distance) ? *(real *)(location.spatial_overrides + 8) : definition->radius;
		dword flags;
		if (sound->flags & 0x10) flags = 1;
		else flags = 0;
		if (TEST_FIELD_BIT(sound->flag_bits.suppresses_detail_sounds)) flags |= 4;
		else flags &= ~4;
		if (sound->type == 4) flags |= 0x10;
		else flags &= ~0x10;
		if ((play_flags & 2) && !TEST_FIELD_BIT(location.has_no_position) && !sound_has_listener_in_range(&location.spatial.position, radius))
			sound_bytes[5] &= 0xfe; // clears was_audible
		else
		{
			if (active)
			{
				bool resume = g_cutscene_globals && ((s_looping_sound_cutscene_view *)g_cutscene_globals)->enabled && sound->type == 1 &&
					((1 << ((s_loop_update_object_header *)g_object_headers->data)[sound->source_index & 0xffff].type) & 2);
				long state;
				if (resume || ((1 << sound->playback_state) & 3))
				{
					state = 1;
					sound->playback_state = 1;
				}
				else
				{
					state = 0;
					sound->playback_state = 0;
				}
				if (looping_sound_start_or_continue(sound->tag_index, play_flags, identifier, controller, &location, state, flags, 0.0f))
				{
					sound->flags |= 2;
					sound->playback_state = 3;
				}
				else if (controller != NONE)
				{
					s_sound_source_location fallback = location;
					if (sound->type == 1)
					{
						long owner = sound->source_index;
						vector3f forward;
						object_get_world_position(owner, &fallback.spatial.position);
						object_get_facing_in_world(owner, &forward, NULL);
						// The original stores the direction in location, not in fallback.
						location.spatial.compressed_forward = vector3d_compress(&forward);
						object_root_read_velocities(loop_update_owner(sound), &fallback.spatial.velocity, NULL);
					}
					looping_sound_controller_update_source(controller, &fallback);
				}
			}
			else
			{
				real fade = TEST_FIELD_BIT(sound->flag_bits.uses_timed_fade) ? looping_sound_get_fade_duration() :
					(TEST_FIELD_BIT(sound->flag_bits.uses_fast_fade) ? 0.01f : 0.0f);
				if (!previous || looping_sound_start_or_continue(sound->tag_index, play_flags, identifier, controller, &location, 2, flags, fade))
					sound->playback_state = 3;
				else sound->playback_state = 2;
			}
			sound->flag_bits.was_audible = true;
		}
	}
	if (sound->playback_state == 3 && (sound->flags & 0xe) && TEST_FIELD_BIT(sound->flag_bits.uses_explicit_control))
	{
		if (looping_sound_find_by_tag(sound->tag_index) == datum_index)
		{
			long tag = sound->tag_index;
			long index = looping_sound_find_by_tag(tag);
			if (index != NONE)
			{
				s_looping_sound *other = looping_sound_get(index);
				if (other->tag_index == tag) other->flag_bits.is_active_for_tag = false;
			}
		}
		record_pool_release(g_object_looping_sounds, datum_index);
	}
}
