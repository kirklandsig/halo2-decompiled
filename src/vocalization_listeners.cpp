// @flags /O2 /Gr /arch:SSE
/* What a spoken line does to those who hear it: its message goes out to the actors near the speaker, a reply
   is looked for, and the unit that the line is meant for looks at the speaker. The structs call a line a
   cue. */
#include "object_kinds.h"
#include "base_definitions.h"
#include "globals.h"
#include "data_array.h"
#include "slot_handler.h"
#include "ai_dialogue_requests.h"
#include "vocalization_listeners.h"
#include "object_queries.h"
#include "game_time_conversion.h"
#include "game_allegiances.h"
#include "vocalization_requests.h"
#include "squad_management.h"
#include "ai_event_dispatch.h"

/* the game globals (g_globals_tag), whose first block names the dialogue tag */
struct s_vocalization_globals_view
{
	byte unknown00[0xc8];
	long count;
	struct s_vocalization_globals_block
	{
		byte unknown00[0x64];
		long tag_index;
	} *block;
};

/* A line of the dialogue tag (0x60 bytes). type tells what the line reports to those who hear it: 1 the
   speaker, 2 the target of the line. A positive channel is one more than the response animation channel. */
struct s_vocalization_listener_entry
{
	byte unknown00[0x14];
	short type;
	byte unknown16[0x42 - 0x16];
	short channel;
	byte unknown44[0x60 - 0x44];
};

struct s_vocalization_listener_table
{
	long count;
	s_vocalization_listener_entry *entries;
};

/* The listener reads the duration and target of a queued line. */
struct s_vocalization_listener_record_view
{
	byte unknown00[0x1c];
	short duration;
	byte unknown1e[0x28 - 0x1e];
	long target_index;
	byte unknown2c[0x41 - 0x2c];
	bool listeners_notified;
	byte unknown42[0x54 - 0x42];
};

/* what the caller hands over (source_data): the target of the line and its message */
struct s_vocalization_source
{
	byte unknown00[4];
	long target_index;
	s_ai_event_payload data;
};

/* where an actor looks for the next override_ticks ticks; direction type 6 is an object */
struct s_vocalization_listener_actor
{
	byte unknown000[0x684];
	short override_priority;
	short override_ticks;
	short override_direction_type;
	byte unknown68a[2];
	long override_object_index;
};

struct s_object;

PRIVATE __forceinline s_vocalization_listener_record_view *vocalization_listener_record_get(long index)
{
	return (s_vocalization_listener_record_view *)(g_vocalization_records->data + (index & 0xffff) * sizeof(s_vocalization_listener_record_view));
}

// While AI is active, looks for a reply if the line has a record and sends its message to listeners.
// A line cut off or dropped can still send a message with both line_type and record_index set to NONE.
// @retail 0x20d570
void __stdcall vocalization_notify_listeners(short line_type, long record_index, long speaker_index, void *source_data)
{
	if (g_ai_shared_state->active)
	{
		s_slot_object_view *object = object_get(speaker_index);
		s_vocalization_source *source = (s_vocalization_source *)source_data;
		s_vocalization_globals_view *globals = (s_vocalization_globals_view *)g_globals_tag;
		s_vocalization_listener_table *tag = NULL;
		long mode = 2;
		s_vocalization_listener_entry *entry;
		s_vocalization_listener_record_view *record;
		s_ai_event_payload data;

		if (globals && globals->count > 0 && globals->block->tag_index != NONE)
			tag = (s_vocalization_listener_table *)g_tag_instances[globals->block->tag_index & 0xffff].bytes;
		entry = NULL;
		if (line_type != NONE && tag)
			entry = &tag->entries[line_type];
		if (record_index != NONE)
		{
			record = vocalization_listener_record_get(record_index);
			vocalization_listener_record_get(record_index)->listeners_notified = true;
			vocalization_schedule_reply(speaker_index, record->target_index, record_index, NULL, NULL);
		}
		data.message_type = 0;
		// Without an explicit message, type 3 reports the speaker or target. A target controlled by
		// an actor is reported only if the speaker's team is hostile to its team.
		if (source->data.message_type == 0)
		{
			if (entry)
			{
				switch (entry->type)
				{
				case 1:
					data.message_type = 3;
					data.target_index = speaker_index;
					mode = 3;
					break;
				case 2:
					if (source->target_index != NONE)
					{
						s_slot_object_view *target = (s_slot_object_view *)object_try_get(source->target_index, NONE);

						if (target)
						{
							if (!((1 << target->type) & k_object_unit_mask) || target->actor_index == NONE ||
								game_is_team_hostile(object->team, target->team))
							{
								data.message_type = 3;
								data.target_index = source->target_index;
							}
						}
					}
					break;
				}
			}
		}
		else
		{
			data = source->data;
		}
		if (data.message_type != 0)
		{
			s_ai_unit_event event;

			event.stimulus_kind = 0;
			event.sound_type = 1;
			event.data = data;
			ai_event_dispatch(object->actor_index, speaker_index,
				mode, 1, &event);
		}
		if (source->target_index != NONE && source->target_index != speaker_index)
		{
			s_slot_object_view *target = (s_slot_object_view *)object_try_get(source->target_index, NONE);

			if (target && ((1 << target->type) & k_object_unit_mask) && target->actor_index != NONE)
			{
				s_vocalization_listener_actor *actor = (s_vocalization_listener_actor *)actor_get(target->actor_index);
				real seconds = 1.5f;

				record = NULL;
				if (record_index != NONE)
					record = vocalization_listener_record_get(record_index);
				if (record)
					seconds = (real)record->duration * g_game_time_globals->seconds_per_tick + 1.0f;
				// Unless a higher priority wins, the target looks at the speaker for the recorded
				// duration plus one second, or for 1.5 seconds without a record.
				if (actor->override_priority <= 0)
				{
					actor->override_ticks = (short)game_time_seconds_to_ticks(seconds);
					actor->override_direction_type = 6;
					actor->override_object_index = speaker_index;
					actor->override_priority = 0;
				}
				if (entry && record && entry->channel > 0)
					actor_blend_dialogue_animation(target->actor_index, entry->channel - 1, g_game_time_globals->ticks_per_second + record->duration);
			}
		}
	}
}
