// @flags /O2 /Ob1 /arch:SSE /Gr
#include "base_definitions.h"
#include "globals.h"
#include "ai_dialogue_requests.h"
#include "slot_handler.h"
static __forceinline long real_to_long(real value);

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

struct s_vocalization_context
{
    short rule_group_index;
    short field_2;
    long target_index;
    s_ai_event_payload listener_event;
};

struct s_audio_queue;
extern s_audio_queue *g_vocalization_queues;

long __declspec(noinline) ai_team_get_side(short arg_0);
bool unit_submit_entry_request(short fallback_index, short entry_index, long unit_index, long priority, void const *extra);
long vocalization_create_queued_record(short arg_1, long arg_0, long arg_2, long arg_3, long arg_4, s_vocalization_context const *arg_5);
void vocalization_collect_event_candidates(short arg_0, s_audio_priority_table *arg_1, long arg_2,
    long arg_3, long arg_4, long arg_5, short arg_6,
    s_audio_selection *arg_7, short arg_8, short *arg_9);
short vocalization_choose_weighted_candidate(s_audio_weighted_entry *arg_0, short arg_1);
struct s_object;
s_object *object_try_get(long arg_0, dword arg_1);
void vocalization_evaluate_rule(s_audio_priority_table *arg_1, byte const *arg_0, long arg_2,
    long arg_3, long arg_4, long arg_5, short arg_6, short arg_7,
    short arg_8, short arg_9, s_audio_selection *arg_10, short *arg_11);

PRIVATE __forceinline s_audio_priority_table *vocalization_get_definitions(void)
{
    s_audio_priority_table *local_0 = NULL;
    byte *local_1 = (byte *)g_globals_tag;
    if (local_1 && *(long *)(local_1 + 0xc8) > 0)
    {
        long local_2 = *(long *)(*(byte **)(local_1 + 0xcc) + 0x64);
        if (local_2 != NONE)
            local_0 = (s_audio_priority_table *)g_tag_instances[local_2 & 0xffff].bytes;
    }
    return local_0;
}

// Submits a selected line directly or through the team queue and sets its cooldown on success.
// @retail 0x20d0c0
bool __stdcall vocalization_submit_selection(s_audio_priority_table *arg_0, long arg_1, short arg_2,
    s_audio_selection const *arg_3, s_ai_event_payload const *arg_4, long arg_5, long *arg_6)
{
    bool local_7 = false;
    long local_0 = g_game_time_globals->game_time;
    s_audio_selection const *local_18 = arg_3;
    long local_1 = local_18->object_index;
    byte *local_2 = *(byte **)(g_object_headers->data + (local_1 & 0xffff) * 12 + 8);
    short local_11 = *(short *)(local_2 + 0x138);
    short local_3 = (short)ai_team_get_side(local_11);
    byte *local_4 = (byte *)g_vocalization_queues + local_3 * 0x7dc;
    s_audio_priority_definition *local_5 = &arg_0->entries[local_18->type];
    long *local_19 = arg_6;
    if (local_19)
        *local_19 = NONE;
    s_vocalization_context local_6;
    local_6.rule_group_index = arg_2;
    local_6.target_index = local_18->target_index;
    if (arg_4)
        local_6.listener_event = *arg_4;
    else
        local_6.listener_event.message_type = 0;
    if (*(short *)((byte *)local_5 + 0xa) >= 13)
    {
        short local_14 = local_18->type;
        local_7 = unit_submit_entry_request(NONE, local_14, local_1, 13, &local_6);
    }
    else
    {
        long local_8 = vocalization_create_queued_record(local_18->type, local_18->tag_index, local_1, arg_1, arg_5, &local_6);
        if (local_8 != NONE)
        {
            if (local_19)
                *local_19 = local_8;
            local_7 = true;
        }
    }
    if (local_7)
    {
        real local_9 = g_game_time_globals->ticks_per_second * *(real *)((byte *)&arg_0->entries[local_18->type] + 0x30);
        long local_10 = real_to_long(local_9);
        *(long *)(local_4 + local_18->type * 4) = local_0 + local_10;
    }
    return local_7;
}

// Collects eligible lines for an event, chooses one by weight and requests it for the selected speaker.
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

// Searches the line and its ancestors for a reply and schedules the selection after the original line.
// @retail 0x20cdc0
bool __stdcall vocalization_schedule_reply(long arg_0, long arg_1, long arg_2, s_audio_selection *arg_3, long *arg_4)
{
    long local_0 = 0;
    bool local_16 = false;
    s_audio_priority_table *local_2 = vocalization_get_definitions();
    byte *local_3 = g_vocalization_records->data + (arg_2 & 0xffff) * 0x54;
    long local_4 = *(short *)(local_3 + 2);
    byte *local_5 = (byte *)object_try_get(arg_1, NONE);
    s_audio_selection local_6[100];
    byte local_7[0x40];
    while (local_4 != NONE)
    {
        byte *local_8 = (byte *)&local_2->entries[local_4];
        if (*(long *)(local_8 + 0x50) > 0)
        {
            for (short local_9 = 0; local_9 < *(long *)(local_8 + 0x50); local_9++)
            {
                if ((short)local_0 >= 100)
                    break;
                byte *local_10 = *(byte **)(local_8 + 0x54) + local_9 * 12;
                short local_11 = *(short *)(local_10 + 6);
                if (local_11 != NONE)
                {
                    *(short *)(local_7 + 0) = NONE;
                    *(long *)(local_7 + 4) = *(long *)local_10;
                    *(short *)(local_7 + 2) = local_11;
                    *(short *)(local_7 + 0xa) = 0;
                    *(short *)(local_7 + 0x14) = 0;
                    *(short *)(local_7 + 0x16) = NONE;
                    *(short *)(local_7 + 0x18) = NONE;
                    *(short *)(local_7 + 0x20) = 0;
                    *(short *)(local_7 + 0x22) = 0;
                    *(short *)(local_7 + 0x24) = 0;
                    *(long *)(local_7 + 0x3c) = NONE;
                    *(short *)(local_7 + 0x26) = 0;
                    *(long *)(local_7 + 0x30) = 0;
                    *(long *)(local_7 + 0x28) = 0;
                    *(short *)(local_7 + 0x2c) = 0;
                    *(short *)(local_7 + 0x1a) = 0;
                    switch (*(short *)(local_10 + 8))
                    {
                    case 0: *(short *)(local_7 + 8) = 2; break;
                    case 1: *(short *)(local_7 + 8) = 4; break;
                    case 2: *(short *)(local_7 + 8) = 1; break;
                    case 3: *(short *)(local_7 + 8) = 6; break;
                    case 4: *(short *)(local_7 + 8) = 11; break;
                    }
                    *(short *)(local_7 + 0xc) = 0;
                    vocalization_evaluate_rule(local_2, local_7, arg_0, local_5 ? arg_1 : NONE,
                        arg_2, NONE, 0, NONE, NONE, NONE, local_6, (short *)&local_0);
                }
                else if ((local_10[4] & 2) && *(short *)(local_10 + 0xa) != NONE &&
                    local_5 && ((1 << local_5[0xaa]) & 3))
                {
                    vocalization_collect_event_candidates(*(short *)(local_10 + 0xa), local_2, arg_1, arg_0,
                        arg_2, NONE, NONE, local_6, 100, (short *)&local_0);
                }
            }
        }
        if ((short)local_0 > 0)
            break;
        local_4 = *(short *)(local_8 + 8);
    }
    short local_12 = vocalization_choose_weighted_candidate((s_audio_weighted_entry *)local_6, (short)local_0);
    if (local_12 != NONE)
    {
        long local_1;
        long local_14 = *(long *)(local_3 + 0x14) + *(short *)(local_3 + 0x1c) + real_to_long(g_game_time_globals->ticks_per_second * 0.2f);
        s_audio_selection *local_15 = &local_6[local_12];
        if (vocalization_submit_selection(local_2, local_14, NONE, local_15, NULL, arg_2, &local_1))
        {
            if (arg_3)
                *arg_3 = *local_15;
            if (arg_4)
                *arg_4 = local_1;
            local_16 = true;
        }
    }
    return local_16;
}
