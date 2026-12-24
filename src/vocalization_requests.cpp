// @flags /O2 /Ob1 /arch:SSE /Gr
/* Requests for spoken lines: choosing a line and a speaker for an event, handing the choice to the queue of
   the speaker's side, and finding a reply to a line that has been spoken. */

#include "base_definitions.h"
#include "globals.h"
#include "ai_dialogue_requests.h"
#include "slot_handler.h"
static __forceinline long real_to_long(real value);

/* a spoken line of the dialogue tag (0x60 bytes) */
struct s_audio_priority_definition
{
    byte unknown00[0x1a];
    short priority;
    byte unknown1c[0x60 - 0x1c];
};

struct s_audio_priority_table
{
    long count;
    s_audio_priority_definition *entries;
};

/* a line that may be spoken: its type, the speaker, whom it is about, the sound and the weight in the random
   choice */
struct s_audio_selection
{
    short type;
    short unknown02;
    long object_index;
    long target_index;
    long tag_index;
    real weight;
};

struct s_audio_weighted_entry
{
    byte unknown00[0x10];
    real weight;
};

/* why a line is spoken: the event it was chosen for, its target, and the message that listeners get */
struct s_vocalization_context
{
    short rule_group_index;
    short field_2;
    long target_index;
    s_ai_event_payload listener_event;
};

struct s_audio_queue;
extern s_audio_queue *g_vocalization_queues;

long __declspec(noinline) ai_team_get_side(short team);
bool unit_submit_entry_request(short fallback_index, short entry_index, long unit_index, long priority, void const *extra);
long vocalization_create_queued_record(short type, long sound_tag_index, long speaker_index, long start_time, long parent_index, s_vocalization_context const *context);
void vocalization_collect_event_candidates(short group_index, s_audio_priority_table *table, long target_index,
    long source_index, long previous_index, long ai_index, short category,
    s_audio_selection *results, short maximum_count, short *count);
short vocalization_choose_weighted_candidate(s_audio_weighted_entry *entries, short count);
struct s_object;
s_object *object_try_get(long object_index, dword type_mask);
void vocalization_evaluate_rule(s_audio_priority_table *table, byte const *request, long target_index,
    long source, long previous_index, long ai_index, short category, short first_state,
    short second_state, short other_category, s_audio_selection *results, short *count);

// Gets the lines of the dialogue tag that the globals tag names, or NULL when there is none.
PRIVATE __forceinline s_audio_priority_table *vocalization_get_definitions(void)
{
    s_audio_priority_table *result = NULL;
    byte *globals = (byte *)g_globals_tag;
    if (globals && *(long *)(globals + 0xc8) > 0)
    {
        long tag_index = *(long *)(*(byte **)(globals + 0xcc) + 0x64);
        if (tag_index != NONE)
            result = (s_audio_priority_table *)g_tag_instances[tag_index & 0xffff].bytes;
    }
    return result;
}

// Submits a chosen line. A line of priority 13 or more goes straight to the unit; any other goes into the
// queue of the speaker's side to start at start_time. On success the line type may not be used again by that
// side until its cooldown is over; the queue begins with the end times of these cooldowns, one for each type.
// record_index_out gets the queued record, or NONE for a line that went straight to the unit.
// @retail 0x20d0c0
bool __stdcall vocalization_submit_selection(s_audio_priority_table *table, long start_time, short group_index,
    s_audio_selection const *selection, s_ai_event_payload const *event, long parent_index, long *record_index_out)
{
    bool is_submitted = false;
    long current_time = g_game_time_globals->game_time;
    s_audio_selection const *chosen_line = selection;
    long speaker_index = chosen_line->object_index;
    byte *speaker = *(byte **)(g_object_headers->data + (speaker_index & 0xffff) * 12 + 8);
    short team = *(short *)(speaker + 0x138);
    short side = (short)ai_team_get_side(team);
    byte *queue = (byte *)g_vocalization_queues + side * 0x7dc;
    s_audio_priority_definition *definition = &table->entries[chosen_line->type];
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
    if (*(short *)((byte *)definition + 0xa) >= 13)
    {
        short line_type = chosen_line->type;
        is_submitted = unit_submit_entry_request(NONE, line_type, speaker_index, 13, &context);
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
        real cooldown = g_game_time_globals->ticks_per_second * *(real *)((byte *)&table->entries[chosen_line->type] + 0x30);
        long cooldown_ticks = real_to_long(cooldown);
        *(long *)(queue + chosen_line->type * 4) = current_time + cooldown_ticks;
    }
    return is_submitted;
}

// Collects the lines that fit the event type, chooses one at random by weight and submits it for its speaker.
// unknown is the squad or group that may speak when no unit is given, and unknown2 a detail that the rules
// can ask for, such as the damage type of a death. Nothing is said while dialogue is off or silenced.
// The copy of type and the volatile result are written this way to match the original's code.
// @retail 0x20ba60
bool __stdcall vocalization_request(short type, long unit_index, long target_index, long unknown, short unknown2, s_ai_event_payload const *data)
{
    volatile bool result = false;
    if (g_ai_shared_state->vocalizations_enabled && g_ai_shared_state->vocalization_silence_ticks <= 0)
    {
        long count = 0;
        s_audio_selection selections[100];
        s_audio_priority_table *table = vocalization_get_definitions();
        if (table)
        {
            short const volatile *type_address = &type;
            short selection_type = *type_address;
            vocalization_collect_event_candidates(selection_type, table, unit_index, target_index, NONE, unknown, unknown2,
                selections, 100, (short *)&count);
            short selected = vocalization_choose_weighted_candidate((s_audio_weighted_entry *)selections, (short)count);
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

// Looks for a reply to a line and queues it to start 0.2 seconds after the line ends. When the line has no
// reply that fits, its parent line types are tried in turn. A reply entry (12 bytes) names either a line
// type, for which a rule is made up here, or an event type whose rules are used. The latter needs a listener
// that is a unit.
// @retail 0x20cdc0
bool __stdcall vocalization_schedule_reply(long speaker_index, long listener_index, long record_index, s_audio_selection *selection_out, long *reply_record_index_out)
{
    long count = 0;
    bool is_scheduled = false;
    s_audio_priority_table *table = vocalization_get_definitions();
    byte *record = g_vocalization_records->data + (record_index & 0xffff) * 0x54;
    long line_type = *(short *)(record + 2);
    byte *listener = (byte *)object_try_get(listener_index, NONE);
    s_audio_selection candidates[100];
    byte rule[0x40];
    while (line_type != NONE)
    {
        byte *definition = (byte *)&table->entries[line_type];
        if (*(long *)(definition + 0x50) > 0)
        {
            for (short reply_index = 0; reply_index < *(long *)(definition + 0x50); reply_index++)
            {
                if ((short)count >= 100)
                    break;
                byte *reply = *(byte **)(definition + 0x54) + reply_index * 12;
                short reply_type = *(short *)(reply + 6);
                if (reply_type != NONE)
                {
                    *(short *)(rule + 0) = NONE;
                    *(long *)(rule + 4) = *(long *)reply;
                    *(short *)(rule + 2) = reply_type;
                    *(short *)(rule + 0xa) = 0;
                    *(short *)(rule + 0x14) = 0;
                    *(short *)(rule + 0x16) = NONE;
                    *(short *)(rule + 0x18) = NONE;
                    *(short *)(rule + 0x20) = 0;
                    *(short *)(rule + 0x22) = 0;
                    *(short *)(rule + 0x24) = 0;
                    *(long *)(rule + 0x3c) = NONE;
                    *(short *)(rule + 0x26) = 0;
                    *(long *)(rule + 0x30) = 0;
                    *(long *)(rule + 0x28) = 0;
                    *(short *)(rule + 0x2c) = 0;
                    *(short *)(rule + 0x1a) = 0;
                    // Who replies: a nearby ally of the speaker, a nearby enemy, the listener, a partner in a
                    // joint behavior, or a nearby ally of the speaker's own type.
                    switch (*(short *)(reply + 8))
                    {
                    case 0: *(short *)(rule + 8) = 2; break;
                    case 1: *(short *)(rule + 8) = 4; break;
                    case 2: *(short *)(rule + 8) = 1; break;
                    case 3: *(short *)(rule + 8) = 6; break;
                    case 4: *(short *)(rule + 8) = 11; break;
                    }
                    *(short *)(rule + 0xc) = 0;
                    vocalization_evaluate_rule(table, rule, speaker_index, listener ? listener_index : NONE,
                        record_index, NONE, 0, NONE, NONE, NONE, candidates, (short *)&count);
                }
                else if ((reply[4] & 2) && *(short *)(reply + 0xa) != NONE &&
                    listener && ((1 << listener[0xaa]) & 3))
                {
                    vocalization_collect_event_candidates(*(short *)(reply + 0xa), table, listener_index, speaker_index,
                        record_index, NONE, NONE, candidates, 100, (short *)&count);
                }
            }
        }
        if ((short)count > 0)
            break;
        line_type = *(short *)(definition + 8);
    }
    short selected_index = vocalization_choose_weighted_candidate((s_audio_weighted_entry *)candidates, (short)count);
    if (selected_index != NONE)
    {
        long reply_record_index;
        long start_time = *(long *)(record + 0x14) + *(short *)(record + 0x1c) + real_to_long(g_game_time_globals->ticks_per_second * 0.2f);
        s_audio_selection *selection = &candidates[selected_index];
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
