// @flags /O2 /arch:SSE /Gr
/* SCENARIO_UNIT_PLAYBACK.CPP: the recorded animations of objects (entries 55.. of the
   subsystem table at 0x441594) */

#include "base_definitions.h"
#include "globals.h"
#include "slot_handler.h"
#include "data_array.h"
#include "data_slot_walk.h"
#include "data_iterator.h"
#include "unit_recording_playback.h"

s_record_pool *g_unit_recording_playbacks;

// Allocates the pool for recorded animation playback.
// @retail 0x1fb2f0
void recorded_animation_allocate_pool(void)
{
	g_unit_recording_playbacks = data_new_inlined("recorded animations", 1, sizeof(s_recorded_animation), 0, g_game_state_allocator);
}

// Enables the recorded animation pool and clears its entries at map start.
// @retail 0x1fb330
void recorded_animation_map_begin(void)
{
	g_unit_recording_playbacks->valid = true;
	record_pool_release_all(g_unit_recording_playbacks);
}

// Marks the recorded animation pool invalid when the map ends.
// @retail 0x1fb350
void recorded_animation_map_end(void)
{
	g_unit_recording_playbacks->valid = false;
}

/* whether a recorded animation that has not finished plays on the object */
PRIVATE __forceinline byte *recorded_animation_iterator_next(s_record_pool_iterator *arg_0, s_record_pool *pool);

// @retail 0x1fb6f0
bool recorded_animation_playing(long object_index)
{
	s_record_pool_iterator iterator;
	s_recorded_animation *animation;
	bool result = false;

	iterator.data = g_unit_recording_playbacks;
	iterator.index = NONE;
	iterator.datum_index = NONE;
	while ((animation = (s_recorded_animation *)recorded_animation_iterator_next(&iterator, g_unit_recording_playbacks)) != 0)
	{
		if (animation->object_index == object_index && !(animation->flags & 1))
		{
			result = true;
			break;
		}
	}

	return result;
}

/* the next datum: the scan reads the iterator's pool and the element reads `pool`, as retail's two
   pool homes in recorded_animation_update show */
PRIVATE __forceinline byte *recorded_animation_iterator_next(s_record_pool_iterator *arg_0, s_record_pool *pool)
{
	long local_1 = slot_walk_find_used(arg_0->data, arg_0->index + 1);
	byte *local_2;
	if (local_1 != NONE)
	{
		local_2 = pool->data + pool->size * local_1;
		arg_0->index = local_1;
		arg_0->datum_index = (*(short *)local_2 << 16) | local_1;
	}
	else
	{
		arg_0->index = pool->maximum_count;
		arg_0->datum_index = NONE;
		local_2 = 0;
	}
	return local_2;
}

// @retail 0x1fb760
s_recorded_animation *recorded_animation_find(long *datum_index, long object_index)
{
	s_record_pool_iterator iterator;
	s_recorded_animation *animation;
	s_recorded_animation *result = 0;
	long found_index = NONE;

	iterator.data = g_unit_recording_playbacks;
	iterator.index = NONE;
	iterator.datum_index = NONE;
	while ((animation = (s_recorded_animation *)recorded_animation_iterator_next(&iterator, iterator.data)) != 0)
	{
		if (animation->object_index == object_index)
		{
			result = animation;
			found_index = iterator.datum_index;
			break;
		}
	}

	if (datum_index)
		*datum_index = found_index;

	return result;
}

/* the frames (at 30 a second) the object's recorded animation has played */
// @retail 0x1fb4c0
long recorded_animation_get_frames(long object_index)
{
	real frames;
	s_recorded_animation *animation = recorded_animation_find(0, object_index);
	long result = 0;

	if (animation && animation->object_index == object_index)
	{
		frames = (real)animation->ticks * g_game_time_globals->rate * 30.0f;
		result = real_to_long(frames);
	}

	return result;
}

/* the codecs of each recording version (1..4) */
extern s_recorded_animation_version const *const g_recorded_animation_versions_table[4] =
{
	&g_recorded_animation_legacy_version,
	&g_recorded_animation_legacy_version,
	&g_recorded_animation_legacy_version,
	&g_recorded_animation_current_version
};

/* a cutscene recording of the scenario (0x34 bytes) */
struct s_scenario_recorded_animation
{
	byte unknown00[0x20];
	byte version;
	byte unknown21;
	byte control_version;
	byte unknown23;
	short length_ticks;
	byte unknown26[0x30 - 0x26];
	byte const *control_stream;
};

struct s_scenario_recorded_animations_view
{
	byte unknown000[0x110];
	long recorded_animation_count;
	s_scenario_recorded_animation *unit_recordings;
};

struct s_recorded_animation_object
{
	byte unknown000[0x134];
	dword flags;
};

struct s_recorded_animation_object_header
{
	byte unknown00[8];
	s_recorded_animation_object *object;
};

#define RECORDED_ANIMATION_OBJECT(index) (((s_recorded_animation_object_header *)g_object_headers->data)[(index) & 0xffff].object)
#define FLAG(bit) (1 << (bit))
#define SET_FLAG(flags, bit, value) ((value) ? ((flags) |= FLAG(bit)) : ((flags) &= ~FLAG(bit)))

bool unit_is_active(long unit_index);
void __stdcall unit_set_active(long unit_index, bool active);

inline void recorded_animation_object_set_flag(long object_index, long bit, bool value)
{
	dword *flags = &RECORDED_ANIMATION_OBJECT(object_index)->flags;

	if (value)
		*flags |= FLAG(bit);
	else
		*flags &= ~FLAG(bit);
}

// Starts a scenario recording on a unit without active playback and initializes the appropriate decoder.
// @retail 0x1fb360
bool recorded_animation_start(long unit_index, short recording_index, long flags)
{
	bool result = false;

	if (unit_index != NONE && recording_index != NONE)
	{
		s_scenario_recorded_animations_view *scenario = (s_scenario_recorded_animations_view *)g_scenario;

		if (recording_index < scenario->recorded_animation_count)
		{
			long datum_index;
			s_recorded_animation *animation = recorded_animation_find(&datum_index, unit_index);
			s_scenario_recorded_animation *recording = &scenario->unit_recordings[recording_index];

			if (!recorded_animation_playing(unit_index))
			{
				if (!animation)
				{
					long index = record_pool_allocate(g_unit_recording_playbacks);

					if (index != NONE)
						animation = &((s_recorded_animation *)g_unit_recording_playbacks->data)[index & 0xffff];
				}

				if (animation)
				{
					animation->object_index = unit_index;
					animation->remaining_ticks = 0;
					animation->ticks = recording->length_ticks;
					animation->cursor = recording->control_stream;
					animation->version = recording->version - 1;
					animation->flags &= ~1;
					g_recorded_animation_versions_table[animation->version]->initialize((s_recorded_animation_directions *)animation->controller,
						(playback_unit_control_view *)animation->control, &animation->cursor, recording->control_version);
					unit_set_active(unit_index, true);
					SET_FLAG(animation->flags, 2, unit_is_active(unit_index));
					long object_offset = (unit_index & 0xffff) * sizeof(s_recorded_animation_object_header);
					dword *object_flags = &((s_recorded_animation_object_header *)(g_object_headers->data + object_offset))->object->flags;
					*object_flags &= ~1;
					object_flags = &((s_recorded_animation_object_header *)(g_object_headers->data + object_offset))->object->flags;
					*object_flags |= 1 << 22;
					animation->flags |= (word)flags;
					result = true;
				}
			}
			goto done;
		}
	}

done:
	return result;
}

struct s_recorded_animation_object_datum
{
	short salt;
	byte unknown02;
	byte type;
	byte unknown04[4];
	s_recorded_animation_object *object;
};

/* the object's datum, if the object is a unit (types 0 and 1) */
static inline s_recorded_animation_object_datum *recorded_animation_unit_datum_try_and_get(long object_index)
{
	s_recorded_animation_object_datum *datum = (s_recorded_animation_object_datum *)datum_get_inlined(g_object_headers, object_index);
	s_recorded_animation_object_datum *result = 0;

	if (datum && ((1 << datum->type) & 3))
		result = datum;

	return result;
}

bool __stdcall object_is_tied_to_player(long object_index);
void __stdcall object_request_deletion(long a);
void unit_apply_control_state(long object_index, void *control);
void vehicle_set_fixed_motion(long vehicle_index, bool set);

/* advances every recorded animation by a tick; finished ones restore the
   unit's flags and are deleted, and so is one whose unit is gone */
// @retail 0x1fb510
void recorded_animation_update(void)
{
	s_data_datum_iterator iterator;
	iterator.data = g_unit_recording_playbacks;
	iterator.index = NONE;
	s_record_pool *pool = g_unit_recording_playbacks;
	long index;

	while ((index = data_find_index(iterator.data, iterator.index + 1)) != NONE)
	{
		data_datum_iterator_set_current(&iterator, pool, index);
		s_recorded_animation *animation = (s_recorded_animation *)iterator.datum;
		s_recorded_animation_object_datum *unit = recorded_animation_unit_datum_try_and_get(animation->object_index);

		if (unit && unit->object)
		{
			if (!(animation->flags & 1))
			{
				bool finished;

				animation->ticks--;
				finished = !g_recorded_animation_versions_table[animation->version]->apply((s_recorded_animation_directions *)animation->controller,
					(playback_unit_control_view *)animation->control, &animation->remaining_ticks, &animation->cursor);
				animation->remaining_ticks++;
				unit_apply_control_state(animation->object_index, animation->control);
				SET_FLAG(animation->flags, 0, finished);
			}
			else
			{
				recorded_animation_object_set_flag(animation->object_index, 0, (animation->flags & 4) != 0);
				recorded_animation_object_set_flag(animation->object_index, 22, false);
				unit_set_active(animation->object_index, false);
				if (animation->flags & 8)
				{
					long object_index = animation->object_index;

					if (object_index != NONE && !object_is_tied_to_player(object_index))
						object_request_deletion(object_index);
				}
				if (animation->flags & 0x10)
					vehicle_set_fixed_motion(animation->object_index, true);
				record_pool_release(g_unit_recording_playbacks, iterator.datum_index);
			}
		}
		else
		{
			record_pool_release(g_unit_recording_playbacks, iterator.datum_index);
		}
	}
}
