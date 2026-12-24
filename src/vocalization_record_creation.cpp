// @flags /O2 /Ob1 /arch:SSE /Gr
#include "base_definitions.h"
#include "globals.h"
#include "ai_dialogue_requests.h"
#include <string.h>

struct s_vocalization_context
{
    short field_0;
    short field_2;
    long field_4;
    s_ai_event_payload field_8;
};
struct s_node_owner;
struct s_audio_queue;
extern s_audio_queue *g_vocalization_queues;
long __declspec(noinline) ai_team_get_side(short arg_0);
void sound_choose_permutation(long arg_0, s_sound_permutation_reference *arg_1, bool *arg_2);
bool sound_set_cooldown(long arg_0, real arg_1);
short sound_permutation_history_get_mask(long arg_0, dword *arg_1);
bool sound_permutation_history_set_mask(long arg_0, dword arg_1);
short dialogue_sound_get_duration_ticks(long arg_0, s_sound_permutation_reference const *arg_1, short arg_2);
long unit_dialogue_get_name(long arg_0);
bool vocalization_queue_insert(s_node_owner *arg_0, long arg_1);

PRIVATE __forceinline long vocalization_round_ticks(real arg_0)
{
    long local_0;
    __asm
    {
        fld arg_0
        fistp local_0
    }
    return local_0;
}

// Chooses a sound permutation, computes the line timing and frees the new record if it cannot be queued.
// @retail 0x20f2d0
long vocalization_create_queued_record(short arg_1, long arg_0, long arg_2, long arg_3, long arg_4, s_vocalization_context const *arg_5)
{
    (void)&arg_2;
    (void)&arg_3;
    (void)&arg_4;
    (void)&arg_5;
    long local_0 = record_pool_allocate(g_vocalization_records);
    if (local_0 != NONE)
    {
        byte *local_1 = NULL;
        byte *local_2 = (byte *)g_globals_tag;
        if (local_2 && *(long *)(local_2 + 0xc8) > 0)
        {
            long local_3 = *(long *)(*(byte **)(local_2 + 0xcc) + 0x64);
            if (local_3 != NONE)
                local_1 = g_tag_instances[local_3 & 0xffff].bytes;
        }
        byte *local_4 = g_vocalization_records->data + (local_0 & 0xffff) * 0x54;
        byte *local_5 = *(byte **)(local_1 + 4) + arg_1 * 0x60;
        byte *local_6 = *(byte **)(g_object_headers->data + (arg_2 & 0xffff) * 12 + 8);
        *(long *)(local_4 + 0x50) = NONE;
        *(long *)(local_4 + 4) = arg_2;
        *(short *)(local_4 + 2) = arg_1;
        *(long *)(local_4 + 8) = arg_0;
        local_4[0xe] = false;
        bool local_7 = false;
        short local_8 = (short)ai_team_get_side(*(short *)(local_6 + 0x138));
        *(short *)(local_4 + 0xc) = local_8;
        if (arg_4 != NONE)
            local_4[0xe] = *(short *)(g_vocalization_records->data + (arg_4 & 0xffff) * 0x54 + 0xc) == local_8;
        local_4[0x40] = false;
        local_4[0x41] = false;
        *(long *)(local_4 + 0x44) = arg_4;
        local_4[0x48] = false;
        *(short *)(local_4 + 0x22) = *(short *)(local_5 + 0xa);
        s_sound_permutation_reference *local_9 = (s_sound_permutation_reference *)(local_4 + 0x20);
        sound_choose_permutation(arg_0, local_9, &local_7);
        if (local_7)
        {
            dword local_10 = 0;
            sound_set_cooldown(arg_0, *(real *)(local_5 + 0x1c) * 60.0f);
            short local_11 = sound_permutation_history_get_mask(arg_0, &local_10);
            if (((~local_10) & ((1 << local_11) - 1)) && *(short *)(local_5 + 0xa) < 10)
            {
                sound_permutation_history_set_mask(arg_0, 0);
                goto local_19;
            }
        }
        *(long *)(local_4 + 0x10) = arg_3 + vocalization_round_ticks(g_game_time_globals->ticks_per_second * *(real *)(local_5 + 0x24));
        *(long *)(local_4 + 0x14) = *(long *)(local_4 + 0x10);
        *(short *)(local_4 + 0x18) = (short)vocalization_round_ticks(g_game_time_globals->ticks_per_second * *(real *)(local_5 + 0x28));
        *(short *)(local_4 + 0x1a) = (short)vocalization_round_ticks(g_game_time_globals->ticks_per_second * *(real *)(local_5 + 0x2c));
        *(short *)(local_4 + 0x1e) = (short)vocalization_round_ticks(g_game_time_globals->ticks_per_second * *(real *)(local_5 + 0x20));
        *(short *)(local_4 + 0x1c) = dialogue_sound_get_duration_ticks(*(long *)(local_4 + 8), local_9, *(short *)(local_4 + 0x22)) + *(short *)(local_4 + 0x1a);
        *(s_vocalization_context *)(local_4 + 0x24) = *arg_5;
        if (arg_4 != NONE && !local_4[0xe])
            *(short *)(local_4 + 0x1e) = (short)vocalization_round_ticks(g_game_time_globals->ticks_per_second * 0.25f);
        *(long *)(local_4 + 0x4c) = unit_dialogue_get_name(arg_2);
        short local_14 = *(short *)(local_6 + 0x138);
        s_node_owner *local_13 = (s_node_owner *)((byte *)g_vocalization_queues + (short)ai_team_get_side(local_14) * 0x7dc);
        if (vocalization_queue_insert(local_13, local_0))
        {
            goto local_20;
        }
local_19:
        record_pool_release(g_vocalization_records, local_0);
        local_0 = NONE;
    }
local_20:
    return local_0;
}
