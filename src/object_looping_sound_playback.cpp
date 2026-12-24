// @flags /O2 /arch:SSE /Gr
/* OBJECT_LOOPING_SOUND_PLAYBACK.CPP: object looping sound queries: the time left on a
   slot of g_object_looping_sound_globals, and the flags of the looping sound data (g_object_looping_sounds) */

#include "base_definitions.h"
#include "x87_round.h"
#include "globals.h"
#include "bit_vector.h"


struct s_looping_sound
{
	short salt;
	byte value2;
	char type;
	union
	{
		word flags;
		struct
		{
			word bit0 : 1;
			word bit1 : 1;
			word bit2 : 1;
			word bit3 : 1;
			word bit4 : 1;
			word bit5 : 1;
			word bit6 : 1;
			word bit7 : 1;
			word bit8 : 1;
		} flag_bits;
	};
	short value6;
	real value8;
	long tag_index;
	long value10;
	union
	{
		long value14;
		struct
		{
			char byte14;
			char byte15;
			short short16;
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

real sound_permutation_reference_duration(long definition_index, s_sound_permutation_reference const *reference); /* sound_permutations.cpp */

void sound_playback_fade_out(long sound_index); /* sound_playback.cpp */
void sound_choose_permutation(long definition_index, s_sound_permutation_reference *reference, bool *all_used); /* sound_permutations.cpp */

/* takes the slot of g_object_looping_sound_globals that plays a sound (stopping what it plays), or
   a free one, and chooses the permutation it plays next */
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
				long ticks = real_to_long((real)g_game_time_globals->field_2_3 * duration);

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

/* the time left on the slot playing a sound, in thirtieths of a second */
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
			long ticks = real_to_long((real)game_time->field_2_3 * duration);

			result = (real)(slot->end_time - game_time->game_time + ticks) * game_time->rate;
			result = result > 0.0f ? result : 0.0f;
		}
	}
	return real_to_long(result * 30.0f);
}

// Returns the game ticks left in a given interval of thirtieths since the sound started.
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
			long ticks = real_to_long(scaled * (real)game_time->field_2_3);
			long remaining = g_object_looping_sound_globals->slots[index].end_time - game_time->game_time + ticks;
			result = remaining > 0 ? remaining : 0;
		}
	}
	return result;
}

void sound_playback_fade_out(long sound_index); /* sound_playback.cpp */

/* stops the sound a slot plays for a looping sound and frees the slot */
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

// Marks a looping sound to stop on its next update and returns its flags.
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

// Returns whether the first path has a greater distance than the second.
// @retail 0x18ae50
long __stdcall sound_path_is_farther(long a, long b, real const *values)
{
	if (values[a] > values[b])
	{
		return 1;
	}
	return 0;
}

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
			sound->value2 = 3;
			sound->flags = 0;
			word_flags_set(&sound->flags, 8, true);
			if (object_index != NONE)
			{
				sound->type = 1;
				sound->value14 = value;
				sound->value10 = object_index;
				sound->value6 = marker_index;
			}
			else
			{
				sound->value6 = NONE;
				sound->type = 0;
				sound->value10 = 0;
				sound->byte14 = NONE;
				sound->short16 = NONE;
			}
		}
	}
	return datum_index;
}

#pragma auto_inline(off)
// Creates a looping sound with a supplied scale and an optional object to follow.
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
			sound->flag_bits.bit0 = true;
			sound->value8 = value;
		}
	}
	return datum_index;
}

#pragma auto_inline(on)

// Creates a detached looping sound and sets an end tick if its definition specifies a duration.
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
			sound->value2 = 3;
			sound->flags = 0;
			word_flags_set(&sound->flags, 8, true);
			sound->value8 = value;
			sound->tag_index = tag_index;
			sound->value6 = NONE;
			word_flags_set(&sound->flags, 0, true);
			if (definition->duration > 0.0f)
			{
				s_game_time_globals *local_0 = g_game_time_globals;
				long local_1 = local_0->game_time;
				sound->value10 = local_1 + real_to_long((real)g_game_time_globals->field_2_3 * definition->duration);
			}
			else
			{
				sound->value10 = NONE;
			}
		}
	}
	return datum_index;
}

// Creates a looping sound that takes its source from an impact.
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
			sound->value2 = 3;
			sound->value10 = value;
			sound->flags = 0;
			word_flags_set(&sound->flags, 8, true);
			sound->value8 = 0.0f;
			sound->tag_index = tag_index;
			sound->value6 = NONE;
			word_flags_set(&sound->flags, 0, true);
		}
	}
	return datum_index;
}

// Creates a looping sound that takes its source from an effect.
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
			sound->value2 = 3;
			sound->value10 = value;
			sound->flags = 0;
			word_flags_set(&sound->flags, 8, true);
			sound->value8 = 0.0f;
			sound->tag_index = tag_index;
			sound->value6 = NONE;
			word_flags_set(&sound->flags, 0, true);
		}
	}
	return datum_index;
}
long __stdcall looping_sound_find_by_tag(long tag_index);

/* a copy of looping_sound_stop_with_mode (looping_sound_tag_control.cpp, built /Ob1), which retail
   inlines here */
static inline void looping_sounds_stop_tag(long tag_index, long mode)
{
	if (tag_index != NONE)
	{
		long index = looping_sound_find_by_tag(tag_index);
		if (index != NONE)
		{
			s_looping_sound *sound = looping_sound_get(index);
			sound->flag_bits.bit5 = false;
			looping_sound_get(index)->flag_bits.bit1 = true;

			long other_index = looping_sound_find_by_tag(tag_index);
			if (other_index != NONE)
			{
				s_looping_sound *other = looping_sound_get(other_index);
				if (other->tag_index == tag_index)
				{
					other->flag_bits.bit5 = false;
				}
			}

			switch (mode)
			{
			case 1:
				sound->flag_bits.bit2 = true;
				break;
			case 2:
				sound->flag_bits.bit3 = true;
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

// Returns time left in thirtieths of a second using the duration stored in the sound tag.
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

// Stops the previous loop with this tag and registers a new detached or object sound at the given scale.
// @retail 0x18a430
void __stdcall looping_sound_start_by_tag(long tag_index, long object_index, real scale)
{
	// Retail passes all three arguments on the stack.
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
	return sound->type == 1 ? sound->value10 : NONE;
}

// Updates the source and playback state of a loop and releases its record when it finishes.
// @retail 0x18a7b0
void __stdcall object_looping_sound_update(long datum_index)
{
	s_looping_sound *sound = looping_sound_get(datum_index);
	byte *local_0 = (byte *)sound;
	s_loop_update_definition *definition = (s_loop_update_definition *)g_tag_instances[sound->tag_index & 0xffff].bytes;
	bool active;
	real scale = sound->value8;
	bool previous = TEST_FIELD_BIT(sound->flag_bits.bit8);
	if (!TEST_FIELD_BIT(sound->flag_bits.bit0))
		active = object_find_named_value(loop_update_owner(sound), sound->value14, &scale);
	else active = !TEST_FIELD_BIT(sound->flag_bits.bit1);
	long identifier = datum_index;
	s_looping_sound *current = looping_sound_get(datum_index);
	if (current->type == 0)
	{
		long const &local_1 = (long)current->byte14;
		if (local_1 != NONE)
			identifier = current->tag_index | 0x8000;
	}
	long controller = NONE;
	if (((definition->flags & 0x10) && sound->type == 1) || (definition->flags & 0x20))
	{
		long owner = loop_update_owner(sound);
		controller = owner != NONE ? owner : datum_index | 0x2000;
	}
	if (!active && (sound->value2 == 3 || !previous))
	{
		if (sound->value2 != 3) sound->value2 = 3;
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
		real radius = TEST_FIELD_BIT(location.flag3) ? *(real *)(location.unknown30 + 8) : definition->radius;
		dword flags;
		if (sound->flags & 0x10) flags = 1;
		else flags = 0;
		if (TEST_FIELD_BIT(sound->flag_bits.bit7)) flags |= 4;
		else flags &= ~4;
		if (sound->type == 4) flags |= 0x10;
		else flags &= ~0x10;
		if ((play_flags & 2) && !TEST_FIELD_BIT(location.flag1) && !sound_has_listener_in_range(&location.spatial.position, radius))
			local_0[5] &= 0xfe;
		else
		{
			if (active)
			{
				bool resume = g_cutscene_globals && ((s_looping_sound_cutscene_view *)g_cutscene_globals)->enabled && sound->type == 1 &&
					((1 << ((s_loop_update_object_header *)g_object_headers->data)[sound->value10 & 0xffff].type) & 2);
				long state;
				if (resume || ((1 << sound->value2) & 3))
				{
					state = 1;
					sound->value2 = 1;
				}
				else
				{
					state = 0;
					sound->value2 = 0;
				}
				if (looping_sound_start_or_continue(sound->tag_index, play_flags, identifier, controller, &location, state, flags, 0.0f))
				{
					sound->flags |= 2;
					sound->value2 = 3;
				}
				else if (controller != NONE)
				{
					s_sound_source_location fallback = location;
					if (sound->type == 1)
					{
						long owner = sound->value10;
						vector3f forward;
						object_get_world_position(owner, &fallback.spatial.position);
						object_get_facing_in_world(owner, &forward, NULL);
						location.spatial.compressed_forward = vector3d_compress(&forward);
						object_root_read_velocities(loop_update_owner(sound), &fallback.spatial.velocity, NULL);
					}
					looping_sound_controller_update_source(controller, &fallback);
				}
			}
			else
			{
				real fade = TEST_FIELD_BIT(sound->flag_bits.bit2) ? looping_sound_get_fade_duration() :
					(TEST_FIELD_BIT(sound->flag_bits.bit3) ? 0.01f : 0.0f);
				if (!previous || looping_sound_start_or_continue(sound->tag_index, play_flags, identifier, controller, &location, 2, flags, fade))
					sound->value2 = 3;
				else sound->value2 = 2;
			}
			sound->flag_bits.bit8 = true;
		}
	}
	if (sound->value2 == 3 && (sound->flags & 0xe) && TEST_FIELD_BIT(sound->flag_bits.bit0))
	{
		if (looping_sound_find_by_tag(sound->tag_index) == datum_index)
		{
			long tag = sound->tag_index;
			long index = looping_sound_find_by_tag(tag);
			if (index != NONE)
			{
				s_looping_sound *other = looping_sound_get(index);
				if (other->tag_index == tag) other->flag_bits.bit5 = false;
			}
		}
		record_pool_release(g_object_looping_sounds, datum_index);
	}
}
