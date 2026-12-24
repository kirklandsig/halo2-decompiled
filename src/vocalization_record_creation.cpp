// @flags /O2 /Ob1 /arch:SSE /Gr
/* Makes the record of a line that a unit is to say and puts it in the queue of the unit's side. */
#include "base_definitions.h"
#include "globals.h"
#include "ai_dialogue_requests.h"
#include <string.h>

/* What is kept with a line: field_0 is the event type that led to it, or NONE, field_4 the target of the line
   and field_8 the message for the actors that hear it. */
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
long __declspec(noinline) ai_team_get_side(short team);
void sound_choose_permutation(long definition_index, s_sound_permutation_reference *reference, bool *all_used);
bool sound_set_cooldown(long definition_index, real ticks);
short sound_permutation_history_get_mask(long definition_index, dword *mask);
bool sound_permutation_history_set_mask(long definition_index, dword mask);
short dialogue_sound_get_duration_ticks(long definition_index, s_sound_permutation_reference const *reference, short type);
long unit_dialogue_get_name(long unit_index);
bool vocalization_queue_insert(s_node_owner *owner, long node_index);

/* Converts to whole ticks using the current floating-point rounding mode. */
PRIVATE __forceinline long vocalization_round_ticks(real value)
{
    long result;
    __asm
    {
        fld value
        fistp result
    }
    return result;
}

/* The record of a line (0x54 bytes), by offset: 0x2 the line type, 0x4 the speaker, 0x8 the sound tag, 0xc
   the side, 0xe the line replies to one of its own side, 0x10 the start time that was asked for and 0x14 the
   one that the queue gives it, 0x18 the ticks until the listeners are told, 0x1a the ticks after the sound,
   0x1c the sound length plus the delay at 0x1a, 0x1e the allowed delay, 0x20 the permutation, 0x22 the
   priority, 0x24 the context, 0x40 it has started, 0x41 the listeners were told, 0x44 the line it replies to,
   0x48 marked for release, 0x4c the name of the speaker's dialogue tag and 0x50 the next record of the
   queue. */

// Chooses a sound permutation and returns the queued record index or NONE. The requested start includes
// the line's delay. A reply to the other side may start up to a quarter of a second after that time.
// @retail 0x20f2d0
long vocalization_create_queued_record(short type, long sound_tag_index, long speaker_index, long start_time, long parent_index, s_vocalization_context const *context)
{
    // These statements do nothing but match the original's code.
    (void)&speaker_index;
    (void)&start_time;
    (void)&parent_index;
    (void)&context;
    long record_index = record_pool_allocate(g_vocalization_records);
    if (record_index != NONE)
    {
        byte *dialogue = NULL;
        byte *globals = (byte *)g_globals_tag;
        if (globals && *(long *)(globals + 0xc8) > 0)
        {
            long dialogue_tag_index = *(long *)(*(byte **)(globals + 0xcc) + 0x64);
            if (dialogue_tag_index != NONE)
                dialogue = g_tag_instances[dialogue_tag_index & 0xffff].bytes;
        }
        byte *record = g_vocalization_records->data + (record_index & 0xffff) * 0x54;
        byte *definition = *(byte **)(dialogue + 4) + type * 0x60;
        byte *speaker = *(byte **)(g_object_headers->data + (speaker_index & 0xffff) * 12 + 8);
        *(long *)(record + 0x50) = NONE;
        *(long *)(record + 4) = speaker_index;
        *(short *)(record + 2) = type;
        *(long *)(record + 8) = sound_tag_index;
        record[0xe] = false;
        bool all_used = false;
        short side = (short)ai_team_get_side(*(short *)(speaker + 0x138));
        *(short *)(record + 0xc) = side;
        if (parent_index != NONE)
            record[0xe] = *(short *)(g_vocalization_records->data + (parent_index & 0xffff) * 0x54 + 0xc) == side;
        record[0x40] = false;
        record[0x41] = false;
        *(long *)(record + 0x44) = parent_index;
        record[0x48] = false;
        *(short *)(record + 0x22) = *(short *)(definition + 0xa);
        s_sound_permutation_reference *permutation = (s_sound_permutation_reference *)(record + 0x20);
        sound_choose_permutation(sound_tag_index, permutation, &all_used);
        // After the last permutation, convert the cooldown from minutes to seconds. If the history shows
        // unused permutations, a priority below 10 clears the history and drops the line.
        if (all_used)
        {
            dword used_mask = 0;
            sound_set_cooldown(sound_tag_index, *(real *)(definition + 0x1c) * 60.0f);
            short permutation_count = sound_permutation_history_get_mask(sound_tag_index, &used_mask);
            if (((~used_mask) & ((1 << permutation_count) - 1)) && *(short *)(definition + 0xa) < 10)
            {
                sound_permutation_history_set_mask(sound_tag_index, 0);
                goto drop_record;
            }
        }
        *(long *)(record + 0x10) = start_time + vocalization_round_ticks(g_game_time_globals->ticks_per_second * *(real *)(definition + 0x24));
        *(long *)(record + 0x14) = *(long *)(record + 0x10);
        *(short *)(record + 0x18) = (short)vocalization_round_ticks(g_game_time_globals->ticks_per_second * *(real *)(definition + 0x28));
        *(short *)(record + 0x1a) = (short)vocalization_round_ticks(g_game_time_globals->ticks_per_second * *(real *)(definition + 0x2c));
        *(short *)(record + 0x1e) = (short)vocalization_round_ticks(g_game_time_globals->ticks_per_second * *(real *)(definition + 0x20));
        *(short *)(record + 0x1c) = dialogue_sound_get_duration_ticks(*(long *)(record + 8), permutation, *(short *)(record + 0x22)) + *(short *)(record + 0x1a);
        *(s_vocalization_context *)(record + 0x24) = *context;
        if (parent_index != NONE && !record[0xe])
            *(short *)(record + 0x1e) = (short)vocalization_round_ticks(g_game_time_globals->ticks_per_second * 0.25f);
        *(long *)(record + 0x4c) = unit_dialogue_get_name(speaker_index);
        short team = *(short *)(speaker + 0x138);
        s_node_owner *queue = (s_node_owner *)((byte *)g_vocalization_queues + (short)ai_team_get_side(team) * 0x7dc);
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
