// @flags /O2 /Ob1 /arch:SSE /Gr

// Turns a chosen line into a timed record in the queue shared by the speaker's side.

#include "vocalization_records.h"
#include "base_definitions.h"
#include "ai_team_sides.h"
#include "unit_record.h"
#include "x87_round.h"
#include "object_datum.h"
#include "globals.h"
#include "vocalization_record_creation.h"
#include "vocalization_queue.h"
#include "sound_permutations.h"
#include "sound_cooldown.h"
#include "unit_animation_control.h"
#include "unit_spoken_lines.h"
#include "vocalization_selection.h"
#include "record_pool.h"

enum { k_priority_to_keep_repeated_line = 10 };

#define k_cooldown_seconds_per_minute 60.0f
#define k_other_side_reply_delay_limit_seconds 0.25f

// Creates a vocalization record, chooses a recording (permutation) of the supplied sound, and inserts
// it into the queue for the speaker's side. Returns the queued record index, or NONE on failure.
// Releasing a rejected record does not undo a sound cooldown already started.
// @retail 0x20f2d0
long vocalization_create_queued_record(short type, long sound_tag_index, long speaker_index,
	long start_time, long parent_index, s_vocalization_context const *context)
{
	// Taking these addresses keeps the arguments on the stack.
	(void)&speaker_index;
	(void)&start_time;
	(void)&parent_index;
	(void)&context;
	long record_index = record_pool_allocate(g_vocalization_records);
	if (record_index != NONE)
	{
		// A reply on the same side must immediately follow its parent in that side's queue.
		s_vocalization_table *dialogue = vocalization_get_definitions();
		s_vocalization_record *record = vocalization_record_get(record_index);
		// The definition lookup uses a signed byte offset into the tag block to match the original's code.
		s_vocalization_definition *definition =
			(s_vocalization_definition *)((byte *)dialogue->entries + type * (int)sizeof(s_vocalization_definition));
		s_unit_record *speaker = (s_unit_record *)OBJECT_DATUM_AT(speaker_index);
		record->next = NONE;
		record->object_index = speaker_index;
		record->line_type = type;
		record->sound_tag_index = sound_tag_index;
		record->reply_to_same_side = false;
		bool all_permutations_used = false;
		short side = (short)ai_team_get_side(speaker->team);
		record->side = side;
		if (parent_index != NONE)
			record->reply_to_same_side = vocalization_record_get(parent_index)->side == side;
		record->has_started = false;
		record->listeners_notified = false;
		record->parent = parent_index;
		record->marked_for_release = false;
		record->priority = definition->priority;

		// Choose a recording and request a sound cooldown when a pick exhausts the choices.
		s_sound_permutation_choice *permutation = &record->permutation;
		sound_choose_permutation(sound_tag_index, permutation, &all_permutations_used);
		if (all_permutations_used)
		{
			dword used_mask = 0;
			sound_set_cooldown(sound_tag_index, definition->cooldown_minutes * k_cooldown_seconds_per_minute);
			short permutation_count = sound_permutation_history_get_mask(sound_tag_index, &used_mask);
			// used_mask has a bit for each of the first 32 recordings. It can show free ones although the
			// choice used them all up.
			// A sound with a single recording never sets its bit. With several, a pick that the skip chance rejects
			// still counts as used, so it can fill the mask and a later pick reset it during the same choice.
			// If any bits are now free, discard a low-priority line and clear the used bits.
			if (((~used_mask) & ((1 << permutation_count) - 1)) && definition->priority < k_priority_to_keep_repeated_line)
			{
				sound_permutation_history_set_mask(sound_tag_index, 0);
				goto drop_record;
			}
		}

		// The queue can move the start time. The pause after playback counts toward the duration.
		record->requested_time = start_time + real_to_long(g_game_time_globals->ticks_per_second * definition->start_delay);
		record->scheduled_time = record->requested_time;
		record->notification_delay_ticks =
			(short)real_to_long(g_game_time_globals->ticks_per_second * definition->notification_delay);
		record->post_playback_delay_ticks =
			(short)real_to_long(g_game_time_globals->ticks_per_second * definition->post_playback_delay);
		record->allowed_delay_ticks =
			(short)real_to_long(g_game_time_globals->ticks_per_second * definition->allowed_delay);
		record->duration = dialogue_sound_get_duration_ticks(record->sound_tag_index, permutation, record->priority) +
			record->post_playback_delay_ticks;
		record->context = *context;

		// A reply across sides has its own limit on how far the queue may delay it.
		if (parent_index != NONE && !record->reply_to_same_side)
			record->allowed_delay_ticks =
				(short)real_to_long(g_game_time_globals->ticks_per_second * k_other_side_reply_delay_limit_seconds);

		// Save the voice so a reply cannot use the same voice, even on a different unit.
		record->dialogue_name = unit_dialogue_get_name(speaker_index);
		short team = speaker->team;
		s_vocalization_queue *queue = &g_vocalization_queues[(short)ai_team_get_side(team)];
		if (vocalization_queue_insert(queue, record_index))
		{
			goto done;
		}
drop_record:
		record_pool_release(g_vocalization_records, record_index);
		record_index = NONE;
	}
done:
	return record_index;
}
