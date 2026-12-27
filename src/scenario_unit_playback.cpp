// @flags /O2 /arch:SSE /Gr
/* Recorded animations drive units with a stream of control inputs. All units share one playback
   slot, which holds the decoder state until cleanup or reuse by the same unit.
   Start at recorded_animation_start and recorded_animation_update. */

#include "object_kinds.h"
#include "recorded_animation_lookup.h"
#include "base_definitions.h"
#include "globals.h"
#include "unit_record.h"
#include "x87_round.h"
#include "data_array.h"
#include "data_slot_walk.h"
#include "data_iterator.h"
#include "unit_recording_playback.h"
#include "scenario_unit_playback.h"
#include "record_pool.h"
#include "units.h"
#include "object_memory_and_update.h"
#include "object_deletion.h"
#include "unit_object_type.h"
#include "vehicles.h"

enum
{
	k_recorded_animation_limit = 1,
	k_recorded_animation_version_count = 4,
	_unit_active_bit = 0
};

#define k_recorded_animation_frames_per_second 30.0f

/* Bit positions and masks in s_recorded_animation::flags. */
#define _recorded_animation_finished_bit 0
#define _recorded_animation_saved_active_bit 2
#define k_recorded_animation_finished_flag (1 << _recorded_animation_finished_bit)
#define k_recorded_animation_saved_active_flag (1 << _recorded_animation_saved_active_bit)
#define k_recorded_animation_delete_unit_flag 8
#define k_recorded_animation_fix_vehicle_motion_flag 0x10

/* Flag mask and bit position in s_unit_record::state_flags. */
#define k_unit_active_flag (1 << (long)_unit_active_bit)
#define _unit_ignore_crew_controls_bit 22

s_record_pool *g_unit_recording_playbacks;

// Reserves the pool of playback slots in the game state.
// @retail 0x1fb2f0
void recorded_animation_allocate_pool(void)
{
	g_unit_recording_playbacks = data_new_inlined("recorded animations", k_recorded_animation_limit,
		sizeof(s_recorded_animation), 0, g_game_state_allocator);
}

// Empties the pool as a map begins.
// @retail 0x1fb330
void recorded_animation_map_begin(void)
{
	g_unit_recording_playbacks->valid = true;
	record_pool_release_all(g_unit_recording_playbacks);
}

// Marks the pool invalid as the map ends.
// @retail 0x1fb350
void recorded_animation_map_end(void)
{
	g_unit_recording_playbacks->valid = false;
}

// Advances to the next occupied slot and returns its recording, or null at the end.
// The forward declaration lets the compiler inline the walk in recorded_animation_playing.
PRIVATE __forceinline byte *recorded_animation_iterator_next(s_record_pool_iterator *iterator, s_record_pool *pool);

/* Tells whether an object's recording is still playing. A finished one does not count, though it can occupy
   its slot until the next update. */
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
		if (animation->object_index == object_index && !(animation->flags & k_recorded_animation_finished_flag))
		{
			result = true;
			break;
		}
	}

	return result;
}

/* Moves the iterator to the next used slot and returns its recording, or null at the end.
   The two pool references are separate to match the original's code. The iterator supplies the
   occupancy bitmap and the pool argument supplies the record storage. */
PRIVATE __forceinline byte *recorded_animation_iterator_next(s_record_pool_iterator *iterator, s_record_pool *pool)
{
	long slot_index = slot_walk_find_used(iterator->data, iterator->index + 1);
	byte *record;
	if (slot_index != NONE)
	{
		record = pool->data + pool->size * slot_index;
		iterator->index = slot_index;
		// The high half of the index holds the salt, which distinguishes successive uses of the same slot.
// Read just the two-byte salt. A record pointer lets the compiler widen this load.
		iterator->datum_index = (*(short *)(record + (long)offsetof(s_recorded_animation, salt)) << k_record_pool_salt_shift) | slot_index;
	}
	else
	{
		iterator->index = pool->maximum_count;
		iterator->datum_index = NONE;
		record = 0;
	}
	return record;
}

/* Finds an object's recording and its pool index, or null and NONE. Finished recordings are included, so that
   a new playback can reuse the unit's slot before the next update. */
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

/* Returns the time an object's recording has left, in frames at 30 per second, or zero without a recording.
   Stopping playback leaves the count intact until cleanup. */
// @retail 0x1fb4c0
long recorded_animation_get_frames(long object_index)
{
	real frames;
	s_recorded_animation *animation = recorded_animation_find(0, object_index);
	long result = 0;

	if (animation && animation->object_index == object_index)
	{
		frames = (real)animation->remaining_ticks * g_game_time_globals->seconds_per_tick *
			k_recorded_animation_frames_per_second;
		result = real_to_long(frames);
	}

	return result;
}

/* The recording version selects the reader for the control stream. Versions 1 through 3 share
   the old reader. Version 4 has its own. Subtract one from the version to index this table. */
extern s_recorded_animation_version const *const g_recorded_animation_versions_table[k_recorded_animation_version_count] =
{
	&g_recorded_animation_legacy_version,
	&g_recorded_animation_legacy_version,
	&g_recorded_animation_legacy_version,
	&g_recorded_animation_current_version
};

// A unit by the byte offset of its slot in the object pool.
#define PLAYBACK_UNIT_AT_OFFSET(offset) \
	((s_unit_record *)((s_object_header_datum *)(g_object_headers->data + (offset)))->object)
#define FLAG(bit) (1 << (bit))
#define SET_FLAG(flags, bit, value) ((value) ? ((flags) |= FLAG(bit)) : ((flags) &= ~FLAG(bit)))

// Sets or clears one of the unit's state flags.
inline void recorded_animation_object_set_flag(long object_index, long bit, bool value)
{
	dword *flags = &UNIT_RECORD_AT(object_index)->state_flags;

	if (value)
		*flags |= FLAG(bit);
	else
		*flags &= ~FLAG(bit);
}

// Starts a scenario recording and returns true when the recording takes control of the unit.
// The unit must have no active playback. The recording's version selects the decoder to initialize.
// @retail 0x1fb360
bool recorded_animation_start(long unit_index, short recording_index, long flags)
{
	bool result = false;

	if (unit_index != NONE && recording_index != NONE)
	{
		s_scenario_recordings_view *scenario = (s_scenario_recordings_view *)g_scenario;

		if (recording_index < scenario->recorded_animation_count)
		{
			long datum_index;
			s_recorded_animation *animation = recorded_animation_find(&datum_index, unit_index);
			s_scenario_recorded_animation *recording = &scenario->unit_recordings[recording_index];

			if (!recorded_animation_playing(unit_index))
			{
				// Only the same unit can reuse a finished slot before cleanup. Its end action flags survive.
				if (!animation)
				{
					long index = record_pool_allocate(g_unit_recording_playbacks);

					if (index != NONE)
						animation = &((s_recorded_animation *)g_unit_recording_playbacks->data)[index & k_record_pool_index_mask];
				}

				if (animation)
				{
					// The one-based event_version selects the stream decoder. The separate control_version
					// tells that decoder how to read the initial unit controls.
					animation->object_index = unit_index;
					animation->unconsumed_ticks = 0;
					animation->remaining_ticks = recording->length_ticks;
					animation->cursor = recording->control_stream;
					animation->version = recording->event_version - 1;
					animation->flags &= ~k_recorded_animation_finished_flag;
					g_recorded_animation_versions_table[animation->version]->initialize(
						(s_recorded_animation_directions *)animation->directions,
						(s_playback_unit_control_view *)animation->control, &animation->cursor, recording->control_version);

					// Save the active state that unit_set_active grants, then give the recording control.
					unit_set_active(unit_index, true);
					SET_FLAG(animation->flags, _recorded_animation_saved_active_bit, unit_is_active(unit_index));

					// The unit header is read again between the two flag writes to match the original's code.
					long object_offset = (unit_index & k_record_pool_index_mask) * sizeof(s_object_header_datum);
					dword *object_flags = &PLAYBACK_UNIT_AT_OFFSET(object_offset)->state_flags;
					*object_flags &= ~k_unit_active_flag;
					object_flags = &PLAYBACK_UNIT_AT_OFFSET(object_offset)->state_flags;
					*object_flags |= 1 << _unit_ignore_crew_controls_bit;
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

/* Returns the header of a unit's slot, or null for a missing object or one that is no biped or vehicle. */
static inline s_object_header_datum *recorded_animation_unit_datum_try_and_get(long object_index)
{
	s_object_header_datum *datum = (s_object_header_datum *)datum_get_inlined(g_object_headers, object_index);
	s_object_header_datum *result = 0;

	if (datum && ((1 << datum->type) & k_object_unit_mask))
		result = datum;

	return result;
}

/* Plays each recording for one tick, until the decoder signals the end or a script stops playback. The next
   tick cleans up: it restores the unit's active flag, re-enables crew controls, asks unit_set_active to
   deactivate the unit and releases the record. The end flags can also request deletion of a unit not tied
   to a player or fix a vehicle in place. */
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
		s_object_header_datum *unit = recorded_animation_unit_datum_try_and_get(animation->object_index);

		if (unit && unit->object)
		{
			if (!(animation->flags & k_recorded_animation_finished_flag))
			{
				bool finished;

				// The last tick still applies controls. Cleanup waits until the next update.
				animation->remaining_ticks--;
				finished = !g_recorded_animation_versions_table[animation->version]->apply(
					(s_recorded_animation_directions *)animation->directions,
					(s_playback_unit_control_view *)animation->control, &animation->unconsumed_ticks, &animation->cursor);
				animation->unconsumed_ticks++;
				unit_apply_control_state(animation->object_index, animation->control);
				SET_FLAG(animation->flags, _recorded_animation_finished_bit, finished);
			}
			else
			{
				recorded_animation_object_set_flag(animation->object_index, _unit_active_bit,
					(animation->flags & k_recorded_animation_saved_active_flag) != 0);
				recorded_animation_object_set_flag(animation->object_index, _unit_ignore_crew_controls_bit, false);
				unit_set_active(animation->object_index, false);

				// Honor the script's requests for the unit after playback.
				if (animation->flags & k_recorded_animation_delete_unit_flag)
				{
					long object_index = animation->object_index;

					if (object_index != NONE && !object_is_tied_to_player(object_index))
						object_request_deletion(object_index);
				}
				if (animation->flags & k_recorded_animation_fix_vehicle_motion_flag)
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
