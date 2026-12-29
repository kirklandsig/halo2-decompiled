// @flags /O2 /Ob1 /arch:SSE /Gr
// Chooses who speaks which line of dialogue. vocalization_request answers an AI event,
// vocalization_schedule_reply a line that is being spoken. Both hand their choice to
// vocalization_submit_selection, which gives it to the unit or puts it in the queue of the speaker's side.
// A line type indexes the dialogue table. A record index identifies one queued use of that line.

#include "object_kinds.h"
#include "vocalization_records.h"
#include "base_definitions.h"
#include "ai_team_sides.h"
#include "unit_record.h"
#include "object_datum.h"
#include "globals.h"
#include "ai_dialogue_requests.h"
#include "vocalization_requests.h"
#include "x87_round.h"
#include "vocalization_queue.h"
#include "unit_animation_control.h"
#include "vocalization_record_creation.h"
#include "vocalization_selection.h"
#include "object_queries.h"

enum
{
	k_vocalization_candidate_limit = 100,
	_vocalization_any = 0 /* A rule accepts any value here. */
};

#define k_vocalization_reply_gap_seconds 0.2f // added to the parent's scheduled end before a queued reply's own delay

// Submits a chosen line and returns true if the unit or its side's queue accepts it.
// Immediate lines go straight to the unit. Other lines go to the queue.
// On success the side's cooldown for this line type starts at submission time, even for later playback.
// record_index_out receives the queued record index or NONE for an immediate line or a failed submission.
// @retail 0x20d0c0
bool __stdcall vocalization_submit_selection(s_vocalization_table *table, long start_time, short group_index,
	s_vocalization_selection const *selection, s_ai_event_payload const *event, long parent_index, long *record_index_out)
{
	bool is_submitted = false;
	long current_time = g_game_time_globals->game_time;
	s_vocalization_selection const *chosen_line = selection;
	long speaker_index = chosen_line->speaker_index;
	s_unit_record *speaker = UNIT_RECORD_AT(speaker_index);
	short team = speaker->team;
	short side = (short)ai_team_get_side(team);
	s_vocalization_queue *queue = &g_vocalization_queues[side];
	s_vocalization_definition *definition = &table->entries[chosen_line->line_type];
	long *record_index_result = record_index_out;
	if (record_index_result)
		*record_index_result = NONE;

	// Both paths pass the subject and any event for the listener along with the line.
	s_vocalization_context context;
	context.rule_group_index = group_index;
	context.target_index = chosen_line->target_index;
	if (event)
		context.listener_event = *event;
	else
		context.listener_event.message_type = _ai_message_none;

	if (definition->priority >= k_immediate_dialogue_priority)
	{
		short line_type = chosen_line->line_type;
		is_submitted = unit_dialogue_submit_fallback_then_entry(NONE, line_type, speaker_index,
			k_immediate_dialogue_priority, &context);
	}
	else
	{
		long record_index = vocalization_create_queued_record(chosen_line->line_type, chosen_line->sound_tag_index,
			speaker_index, start_time, parent_index, &context);
		if (record_index != NONE)
		{
			if (record_index_result)
				*record_index_result = record_index;
			is_submitted = true;
		}
	}

	if (is_submitted)
	{
		real cooldown = g_game_time_globals->ticks_per_second * table->entries[chosen_line->line_type].cooldown_seconds;
		long cooldown_ticks = real_to_long(cooldown);
		queue->cooldown_end_times[chosen_line->line_type] = current_time + cooldown_ticks;
	}
	return is_submitted;
}

// Chooses a line for the event and returns true if the unit or the queue accepts it.
// The choice is random, weighted among the lines that fit the event.
// The event target is the unit that asks for the line or that the event happens to, such as a unit that dies.
// The event source is the other object, such as the killer, or NONE.
// A squad or group may supply the speaker when no unit is given. Immediate lines can succeed without queuing.
// The copy of event_type and the volatile result are written this way to match the original's code.
// @retail 0x20ba60
bool __stdcall vocalization_request(short event_type, long event_target_index, long event_source_index, long ai_index,
	short event_detail, s_ai_event_payload const *listener_event)
{
	// Keep the result in its stack slot across the selection calls.
	volatile bool submitted = false;
	if (g_ai_shared_state->vocalizations_enabled && g_ai_shared_state->vocalization_silence_ticks <= 0)
	{
		// Selection writes the low short. Submission overwrites the whole long.
		long candidate_count_or_record_index = 0;
		s_vocalization_selection selections[k_vocalization_candidate_limit];
		s_vocalization_table *table = vocalization_get_definitions();
		if (table)
		{
			// The event type selects a group of dialogue rules. The compiler reloads it from the argument slot.
			short const volatile *event_type_address = &event_type;
			short group_index = *event_type_address;
			vocalization_collect_event_candidates(group_index, table, event_target_index, event_source_index, NONE, ai_index,
				event_detail, selections, k_vocalization_candidate_limit, (short *)&candidate_count_or_record_index);
			short selected_index = vocalization_choose_weighted_candidate(selections,
				(short)candidate_count_or_record_index);
			if (selected_index != NONE)
			{
				long game_time = g_game_time_globals->game_time;
				// Reuse the count slot for the queued record index.
				if (vocalization_submit_selection(table, game_time, group_index, &selections[selected_index],
					listener_event, NONE, &candidate_count_or_record_index))
					submitted = true;
			}
		}
	}
	return submitted;
}

// Chooses a reply to a spoken line and returns true if the unit or the queue accepts the reply.
// Searches the line's type and then its parent types. Draws from the first type that yields candidates.
// A failed submission does not resume the search.
// @retail 0x20cdc0
bool __stdcall vocalization_schedule_reply(long speaker_index, long listener_index, long record_index,
	s_vocalization_selection *selection_out, long *reply_record_index_out)
{
	// Both searches update the low short of the count.
	long candidate_count = 0;
	bool is_scheduled = false;
	s_vocalization_table *table = vocalization_get_definitions();
	s_vocalization_record *record = vocalization_record_get(record_index);
	long line_type = record->line_type;
	s_object_common_datum *listener = (s_object_common_datum *)object_try_get(listener_index, NONE);
	s_vocalization_selection candidates[k_vocalization_candidate_limit];
	s_vocalization_rule rule;

	// Collect replies at one level of the line hierarchy.
	while (line_type != NONE)
	{
		s_vocalization_definition *definition = &table->entries[line_type];
		// Byte addressing in this loop matches the original's code.
		if (VOCALIZATION_FIELD(definition, long, reply_count) > 0)
		{
			for (short reply_index = 0; reply_index < definition->reply_count; reply_index++)
			{
				if ((short)candidate_count >= k_vocalization_candidate_limit)
					break;
				// This is &definition->replies[reply_index].
				s_vocalization_reply *reply = (s_vocalization_reply *)
					(VOCALIZATION_FIELD(definition, byte *, replies) + reply_index * (int)sizeof(s_vocalization_reply));
				short reply_type = reply->line_type;

				// A direct reply supplies a line type and a way to choose the speaker. Build a rule
				// for it so the usual speaker, voice and sound checks still apply.
				// The event passed below has the detail NONE, which the rule has to match. NONE as a mask sets every
				// bit, so any behavior state will do. A style_default_index of zero allows speakers with other
				// styles at reduced weight.
				if (reply_type != NONE)
				{
					rule.unknown00 = NONE;
					rule.reply_value = reply->reply_value;
					rule.line_type = reply_type;
					rule.signed_flags = 0;
					rule.relation = _vocalization_any;
					rule.detail = NONE;
					rule.minimum_threat = NONE;
					rule.target_actor_type = _vocalization_any;
					rule.source_actor_type = _vocalization_any;
					rule.source_test = _vocalization_any;
					rule.signed_behavior_mask = NONE;
					rule.target_test = _vocalization_any;
					rule.target_object_type = _vocalization_any;
					rule.source_object_type = _vocalization_any;
					rule.distance_test = _vocalization_any;
					rule.style_default_index = 0;

					// The original speaker becomes the subject. The listener is the source.
					switch (reply->speaker)
					{
					case _reply_nearby_nonenemy:
						rule.speaker = _speaker_nearby_nonenemy;
						break;
					case _reply_nearby_enemy:
						rule.speaker = _speaker_nearby_enemy;
						break;
					case _reply_listener:
						rule.speaker = _speaker_source;
						break;
					case _reply_joint_partner:
						rule.speaker = _speaker_joint_partner;
						break;
					case _reply_nearby_nonenemy_of_same_type:
						rule.speaker = _speaker_nearby_nonenemy_of_same_type;
						break;
					}
					rule.subject = _vocalization_subject_target;
					vocalization_evaluate_rule(table, &rule, speaker_index, listener ? listener_index : NONE,
						record_index, NONE, _vocalization_no_teams, NONE, NONE, NONE, candidates,
						(short *)&candidate_count);
				}
				else if ((reply->flags & k_reply_from_event_rules_flag) && reply->event_type != NONE &&
					listener && ((1 << listener->object_type) & k_object_unit_mask))
				{
					// An event reply reverses the roles above. The listener is the event target
					// and the original speaker is its source.
					vocalization_collect_event_candidates(reply->event_type, table, listener_index, speaker_index,
						record_index, NONE, NONE, candidates, k_vocalization_candidate_limit, (short *)&candidate_count);
				}
			}
		}
		if ((short)candidate_count > 0)
			break;
		line_type = VOCALIZATION_FIELD(definition, short, parent_type);
	}

	// A queued reply requests the parent's scheduled end, including its playback pause, plus
	// a gap and the reply's own delay. Immediate replies ignore this start time.
	short selected_index = vocalization_choose_weighted_candidate(candidates, (short)candidate_count);
	if (selected_index != NONE)
	{
		long reply_record_index;
		long start_time = record->scheduled_time + record->duration +
			real_to_long(g_game_time_globals->ticks_per_second * k_vocalization_reply_gap_seconds);
		s_vocalization_selection *selection = &candidates[selected_index];
		if (vocalization_submit_selection(table, start_time, NONE, selection, NULL, record_index, &reply_record_index))
		{
			if (selection_out)
				*selection_out = *selection;
			if (reply_record_index_out)
				*reply_record_index_out = reply_record_index;
			is_scheduled = true;
		}
	}
	return is_scheduled;
}
