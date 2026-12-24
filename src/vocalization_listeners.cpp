// @flags /O2 /Gr /arch:SSE
/* VOCALIZATION_LISTENERS.CPP: an object's audio cue reaching the ai: the cue's
   event goes out to the actors that hear it, and the actor of the unit it
   names pauses to react */
#include "base_definitions.h"
#include "globals.h"
#include "data_array.h"
#include "slot_handler.h"
#include "ai_dialogue_requests.h"

/* the tag header globals (g_globals_tag) as the cue reads them */
struct s_cue_globals_view
{
	byte unknown00[0xc8];
	long count;
	struct s_cue_globals_block
	{
		byte unknown00[0x64];
		long tag_index;
	} *block;
};

/* an entry (0x60 bytes) of the tag's cue block */
struct s_cue_entry
{
	byte unknown00[0x14];
	short type;
	byte unknown16[0x42 - 0x16];
	short channel;
	byte unknown44[0x60 - 0x44];
};

struct s_cue_tag
{
	long count;
	s_cue_entry *entries;
};

/* a playing cue (g_vocalization_records, 0x54 bytes) */
struct s_cue_record
{
	byte unknown00[0x1c];
	short ticks;
	byte unknown1e[0x28 - 0x1e];
	long target_index;
	byte unknown2c[0x41 - 0x2c];
	bool has_notified_listeners;
	byte unknown42[0x54 - 0x42];
};

/* what the caller hands over: the cue's target and its event */
struct s_cue_source
{
	byte unknown00[4];
	long target_index;
	s_ai_event_payload data;
};

/* the actor's reaction timer */
struct s_cue_actor_view
{
	byte unknown000[0x684];
	short override_priority;
	short override_ticks;
	short override_direction_type;
	byte unknown68a[2];
	long override_object_index;
};

struct s_object;
struct s_audio_selection;
s_object *object_try_get(long object_index, dword type_mask);
long game_time_seconds_to_ticks(real seconds);
bool game_is_team_hostile(short team_a, short team_b);
bool __stdcall vocalization_schedule_reply(long arg_0, long arg_1, long arg_2, s_audio_selection *arg_3, long *arg_4);
void actor_blend_dialogue_animation(long actor_index, short channel, short value);
void __stdcall ai_event_dispatch(long actor_index, long unit_index, short mode, bool filter, s_ai_unit_event *event);

/* the playing cue at a pool index */
PRIVATE __forceinline s_cue_record *cue_record_get(long index)
{
	return (s_cue_record *)(g_vocalization_records->data + (index & 0xffff) * sizeof(s_cue_record));
}

// Sends the event to listening actors, requests a reply and directs the target to react to the speaker.
// @retail 0x20d570
void __stdcall vocalization_notify_listeners(short arg_1, long arg_0, long arg_2, void *arg_3)
{
	if (g_ai_shared_state->active)
	{
		s_slot_object_view *object = object_get(arg_2);
		s_cue_source *source = (s_cue_source *)arg_3;
		s_cue_globals_view *globals = (s_cue_globals_view *)g_globals_tag;
		s_cue_tag *tag = NULL;
		long mode = 2;
		s_cue_entry *entry;
		s_cue_record *record;
		s_ai_event_payload data;

		if (globals && globals->count > 0 && globals->block->tag_index != NONE)
			tag = (s_cue_tag *)g_tag_instances[globals->block->tag_index & 0xffff].bytes;
		entry = NULL;
		if (arg_1 != NONE && tag)
			entry = &tag->entries[arg_1];
		if (arg_0 != NONE)
		{
			record = cue_record_get(arg_0);
			cue_record_get(arg_0)->has_notified_listeners = true;
			vocalization_schedule_reply(arg_2, record->target_index, arg_0, NULL, NULL);
		}
		data.message_type = 0;
		if (source->data.message_type == 0)
		{
			if (entry)
			{
				switch (entry->type)
				{
				case 1:
					data.message_type = 3;
					data.target_index = arg_2;
					mode = 3;
					break;
				case 2:
					if (source->target_index != NONE)
					{
						s_slot_object_view *target = (s_slot_object_view *)object_try_get(source->target_index, NONE);

						if (target)
						{
							if (!((1 << target->type) & 3) || target->actor_index == NONE ||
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
			ai_event_dispatch(object->actor_index, arg_2,
				mode, 1, &event);
		}
		if (source->target_index != NONE && source->target_index != arg_2)
		{
			s_slot_object_view *target = (s_slot_object_view *)object_try_get(source->target_index, NONE);

			if (target && ((1 << target->type) & 3) && target->actor_index != NONE)
			{
				s_cue_actor_view *actor = (s_cue_actor_view *)actor_get(target->actor_index);
				real seconds = 1.5f;

				record = NULL;
				if (arg_0 != NONE)
					record = cue_record_get(arg_0);
				if (record)
					seconds = (real)record->ticks * g_game_time_globals->rate + 1.0f;
				if (actor->override_priority <= 0)
				{
					actor->override_ticks = (short)game_time_seconds_to_ticks(seconds);
					actor->override_direction_type = 6;
					actor->override_object_index = arg_2;
					actor->override_priority = 0;
				}
				if (entry && record && entry->channel > 0)
					actor_blend_dialogue_animation(target->actor_index, entry->channel - 1, g_game_time_globals->ticks_per_second + record->ticks);
			}
		}
	}
}
