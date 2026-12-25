// @flags /O2 /Ob1 /arch:SSE /Gr
/* Requests for spoken lines: choosing a line and a speaker for an event, handing the choice to the queue of
   the speaker's side, and finding a reply to a line that has been spoken. */

#include "object_kinds.h"
#include "vocalization_records.h"
#include "base_definitions.h"
#include "ai_globals_definition.h"
#include "object_datum.h"
#include "globals.h"
#include "ai_dialogue_requests.h"
#include "slot_handler.h"
#include "vocalization_requests.h"
#include "x87_round.h"
#include "vocalization_queue.h"
#include "unit_animation_control.h"
#include "vocalization_record_creation.h"
#include "vocalization_selection.h"
#include "object_queries.h"

/* a line that may be spoken: its type, the speaker, whom it is about, the sound and the weight in the random
   choice */
struct s_vocalization_selection
{
    short type;
    short unknown02;
    long object_index;
    long target_index;
    long tag_index;
    real weight;
};

struct s_vocalization_weighted_entry
{
    byte unknown00[0x10];
    real weight;
};

long __declspec(noinline) ai_team_get_side(short team);

// Gets the lines of the dialogue tag that the globals tag names, or NULL when there is none.
PRIVATE __forceinline s_vocalization_table *vocalization_get_definitions(void)
{
    s_vocalization_table *result = NULL;
    s_tag_header_globals *globals = g_globals_tag;
    if (globals && globals->ai_globals_count > 0)
    {
        long tag_index = globals->ai_globals->dialogue_tag_index;
        if (tag_index != NONE)
            result = (s_vocalization_table *)g_tag_instances[tag_index & 0xffff].bytes;
    }
    return result;
}

// Sends priority 13 or higher straight to the unit. Other lines use start_time as the base for scheduling.
// On success the speaker's side starts the line type's cooldown. record_index_out receives the queued
// record index or NONE if the line went straight to the unit or submission failed.
// @retail 0x20d0c0
bool __stdcall vocalization_submit_selection(s_vocalization_table *table, long start_time, short group_index,
    s_vocalization_selection const *selection, s_ai_event_payload const *event, long parent_index, long *record_index_out)
{
    bool is_submitted = false;
    long current_time = g_game_time_globals->game_time;
    s_vocalization_selection const *chosen_line = selection;
    long speaker_index = chosen_line->object_index;
    byte *speaker = (byte *)OBJECT_DATUM_AT(speaker_index);
    short team = *(short *)(speaker + 0x138);
    short side = (short)ai_team_get_side(team);
    s_vocalization_queue *queue = &g_vocalization_queues[side];
    s_vocalization_definition *definition = &table->entries[chosen_line->type];
    long *record_index_result = record_index_out;
    if (record_index_result)
        *record_index_result = NONE;
    s_vocalization_context context;
    context.rule_group_index = group_index;
    context.target_index = chosen_line->target_index;
    if (event)
        context.listener_event = *event;
    else
        context.listener_event.message_type = 0;
    if (definition->priority >= 13)
    {
        short line_type = chosen_line->type;
        is_submitted = unit_dialogue_submit_fallback_then_entry(NONE, line_type, speaker_index, 13, &context);
    }
    else
    {
        long record_index = vocalization_create_queued_record(chosen_line->type, chosen_line->tag_index, speaker_index, start_time, parent_index, &context);
        if (record_index != NONE)
        {
            if (record_index_result)
                *record_index_result = record_index;
            is_submitted = true;
        }
    }
    if (is_submitted)
    {
        real cooldown = g_game_time_globals->ticks_per_second * table->entries[chosen_line->type].cooldown_seconds;
        long cooldown_ticks = real_to_long(cooldown);
        queue->cooldown_end_times[chosen_line->type] = current_time + cooldown_ticks;
    }
    return is_submitted;
}

// Collects the lines that fit the event type, chooses one at random by weight and submits it for its speaker.
// A squad or group may supply the speaker when no unit is given. Event rules may test details such as damage type.
// The copy of type and the volatile result are written this way to match the original's code.
// @retail 0x20ba60
bool __stdcall vocalization_request(short type, long unit_index, long target_index, long ai_index, short event_detail, s_ai_event_payload const *data)
{
    volatile bool result = false;
    if (g_ai_shared_state->vocalizations_enabled && g_ai_shared_state->vocalization_silence_ticks <= 0)
    {
        long count = 0;
        s_vocalization_selection selections[100];
        s_vocalization_table *table = vocalization_get_definitions();
        if (table)
        {
            short const volatile *type_address = &type;
            short selection_type = *type_address;
            vocalization_collect_event_candidates(selection_type, table, unit_index, target_index, NONE, ai_index, event_detail,
                selections, 100, (short *)&count);
            short selected = vocalization_choose_weighted_candidate((s_vocalization_weighted_entry *)selections, (short)count);
            if (selected != NONE)
            {
                long game_time = g_game_time_globals->game_time;
                if (vocalization_submit_selection(table, game_time, selection_type,
                        &selections[selected], data, NONE, &count))
                    result = true;
            }
        }
    }
    return result;
}

// Tries parent line types until a reply fits. A 12-byte reply entry supplies a line type for a new rule
// or, for a unit listener, an event whose rules select the reply. Queued replies use the scheduled end
// of the original line plus 0.2 seconds as the base time, before the reply's own delay.
// @retail 0x20cdc0
bool __stdcall vocalization_schedule_reply(long speaker_index, long listener_index, long record_index, s_vocalization_selection *selection_out, long *reply_record_index_out)
{
    long count = 0;
    bool is_scheduled = false;
    s_vocalization_table *table = vocalization_get_definitions();
    s_vocalization_record *record = (s_vocalization_record *)(g_vocalization_records->data + (record_index & 0xffff) * 0x54);
    long line_type = record->type;
    byte *listener = (byte *)object_try_get(listener_index, NONE);
    s_vocalization_selection candidates[100];
    s_vocalization_rule rule;
    while (line_type != NONE)
    {
        s_vocalization_definition *definition = &table->entries[line_type];
        if (*(long *)((byte *)definition + 0x50) > 0)
        {
            for (short reply_index = 0; reply_index < definition->reply_count; reply_index++)
            {
                if ((short)count >= 100)
                    break;
                s_vocalization_reply *reply = (s_vocalization_reply *)(*(byte **)((byte *)definition + 0x54) + reply_index * 12);
                short reply_type = reply->type;
                if (reply_type != NONE)
                {
                    rule.unknown00 = NONE;
                    rule.unknown04 = reply->unknown00;
                    rule.type = reply_type;
                    rule.signed_flags = 0;
                    rule.relation = 0;
                    rule.detail = NONE;
                    rule.minimum_threat = NONE;
                    rule.target_actor_type = 0;
                    rule.source_actor_type = 0;
                    rule.source_test = 0;
                    rule.signed_behavior_mask = NONE;
                    rule.target_test = 0;
                    rule.target_object_type = 0;
                    rule.source_object_type = 0;
                    rule.distance_test = 0;
                    rule.variant = 0;
                    // Who replies: a nearby ally of the speaker, a nearby enemy, the listener, a partner in a
                    // joint behavior, or a nearby ally of the speaker's own type.
                    switch (reply->speaker)
                    {
                    case 0: rule.speaker = 2; break;
                    case 1: rule.speaker = 4; break;
                    case 2: rule.speaker = 1; break;
                    case 3: rule.speaker = 6; break;
                    case 4: rule.speaker = 11; break;
                    }
                    rule.subject = 0;
                    vocalization_evaluate_rule(table, (byte const *)&rule, speaker_index, listener ? listener_index : NONE,
                        record_index, NONE, 0, NONE, NONE, NONE, candidates, (short *)&count);
                }
                else if ((reply->flags & 2) && reply->event_type != NONE &&
                    listener && ((1 << listener[0xaa]) & k_object_unit_mask))
                {
                    vocalization_collect_event_candidates(*(short *)((byte *)reply + 0xa), table, listener_index, speaker_index,
                        record_index, NONE, NONE, candidates, 100, (short *)&count);
                }
            }
        }
        if ((short)count > 0)
            break;
        line_type = *(short *)((byte *)definition + 8);
    }
    short selected_index = vocalization_choose_weighted_candidate((s_vocalization_weighted_entry *)candidates, (short)count);
    if (selected_index != NONE)
    {
        long reply_record_index;
        long start_time = record->scheduled_time + record->duration + real_to_long(g_game_time_globals->ticks_per_second * 0.2f);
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
