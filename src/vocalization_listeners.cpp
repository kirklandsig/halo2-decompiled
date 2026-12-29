// @flags /O2 /Gr /arch:SSE

// A spoken line can prompt a reply, tell nearby actors about an object and make its target face the speaker.
// A queued line can also start a response animation on the target.

#include "object_kinds.h"
#include "base_definitions.h"
#include "globals.h"
#include "vocalization_records.h"
#include "slot_handler.h"
#include "ai_dialogue_requests.h"
#include "vocalization_listeners.h"
#include "object_queries.h"
#include "game_time_conversion.h"
#include "game_allegiances.h"
#include "vocalization_requests.h"
#include "squad_management.h"
#include "ai_event_dispatch.h"

enum
{
	_dialogue_report_speaker = 1,
	_dialogue_report_target = 2
};

// Sends the line's message to listeners, asks its target to look at the speaker and tries to arrange a reply.
// Does nothing while AI is inactive. Only a line with a queue record can prompt a reply.
// A stopped or dropped line can still deliver its supplied message with line_type and record_index set to NONE.
// @retail 0x20d570
void __stdcall vocalization_notify_listeners(short line_type, long record_index, long speaker_index, void *context_data)
{
	if (g_ai_shared_state->active)
	{
		// Playback can supply a message without a line. This lookup stays separate from
		// vocalization_get_definitions to preserve the original code.
		s_slot_object_view *speaker = object_get(speaker_index);
		s_vocalization_context *context = (s_vocalization_context *)context_data;
		s_tag_header_globals *globals = g_globals_tag;
		s_vocalization_table *dialogue = NULL;
		long dispatch_mode = _ai_dispatch_nearby_nonhostile;
		s_vocalization_definition *definition;
		s_vocalization_record *record;
		s_ai_event_payload message;

		if (globals && globals->ai_globals_count > 0 && globals->ai_globals->dialogue_tag_index != NONE)
			dialogue = (s_vocalization_table *)g_tag_instances[globals->ai_globals->dialogue_tag_index & k_tag_index_mask].bytes;
		definition = NULL;
		if (line_type != NONE && dialogue)
			definition = &dialogue->entries[line_type];

		// Mark the listeners as notified and try to arrange a reply. vocalization_on_dialogue_stop checks
		// listeners_notified before sending a pending message or discarding replies.
		if (record_index != NONE)
		{
			record = vocalization_record_get(record_index);
			// The flag store repeats the lookup before the reply uses the saved record.
			vocalization_record_get(record_index)->listeners_notified = true;
			vocalization_schedule_reply(speaker_index, record->context.target_index, record_index, NULL, NULL);
		}

		// A supplied message takes precedence over the tag's report. Reporting the speaker includes
		// hostile listeners. Reporting a target with an actor requires hostility to the speaker.
		message.message_type = _ai_message_none;
		if (context->listener_event.message_type == _ai_message_none)
		{
			if (definition)
			{
				switch (definition->listener_report)
				{
				case _dialogue_report_speaker:
					message.message_type = _ai_message_report_object;
					message.target_index = speaker_index;
					dispatch_mode = _ai_dispatch_nearby_all;
					break;
				case _dialogue_report_target:
					if (context->target_index != NONE)
					{
						s_slot_object_view *target = (s_slot_object_view *)object_try_get(context->target_index, NONE);

						if (target)
						{
							if (!((1 << target->type) & k_object_unit_mask) || target->actor_index == NONE ||
								game_is_team_hostile(speaker->team, target->team))
							{
								message.message_type = _ai_message_report_object;
								message.target_index = context->target_index;
							}
						}
					}
					break;
				}
			}
		}
		else
		{
			message = context->listener_event;
		}

		// Apply the hearing test even when the report can reach hostile actors.
		if (message.message_type != _ai_message_none)
		{
			s_ai_unit_event event;

			event.stimulus_kind = _ai_stimulus_message;
			event.sound_type = _ai_sound_dialogue;
			event.data = message;
			ai_event_dispatch(speaker->actor_index, speaker_index,
				dispatch_mode, k_apply_hearing_test, &event);
		}

		// Ask the target to look at the speaker for the queued duration plus one second, or for
		// 1.5 seconds without a record. A higher-priority gaze takes precedence.
		if (context->target_index != NONE && context->target_index != speaker_index)
		{
			s_slot_object_view *target = (s_slot_object_view *)object_try_get(context->target_index, NONE);

			if (target && ((1 << target->type) & k_object_unit_mask) && target->actor_index != NONE)
			{
				s_actor_view *actor = actor_get(target->actor_index);
				real look_seconds = k_dialogue_look_seconds;

				record = NULL;
				if (record_index != NONE)
					record = vocalization_record_get(record_index);
				if (record)
					look_seconds = (real)record->duration * g_game_time_globals->seconds_per_tick +
						k_dialogue_look_extra_seconds;
				if (actor->override_priority <= k_dialogue_look_priority)
				{
					actor->override_ticks = (short)game_time_seconds_to_ticks(look_seconds);
					actor->override_direction_type = _dialogue_look_at_object;
					actor->override_target_index = speaker_index;
					actor->override_priority = k_dialogue_look_priority;
				}

				// The tag stores animation channels starting at one. Zero skips the response.
				if (definition && record && definition->response_animation_channel > 0)
					actor_blend_dialogue_animation(target->actor_index, definition->response_animation_channel - 1,
						g_game_time_globals->ticks_per_second + record->duration);
			}
		}
	}
}
