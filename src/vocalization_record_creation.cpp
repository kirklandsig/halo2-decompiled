// @flags /O2 /Ob1 /arch:SSE /Gr
/* Makes the record of a line that a unit is to say and puts it in the queue of the unit's side. */
#include "vocalization_records.h"
#include "base_definitions.h"
#include "ai_globals_definition.h"
#include "object_datum.h"
#include "globals.h"
#include "ai_dialogue_requests.h"
#include <string.h>
#include "vocalization_record_creation.h"
#include "vocalization_queue.h"
#include "sound_permutations.h"
#include "sound_cooldown.h"
#include "unit_animation_control.h"
#include "unit_spoken_lines.h"
#include "vocalization_selection.h"
#include "record_pool.h"

struct s_vocalization_queue;
long __declspec(noinline) ai_team_get_side(short team);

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
        s_vocalization_table *dialogue = NULL;
        s_tag_header_globals *globals = g_globals_tag;
        if (globals && globals->ai_globals_count > 0)
        {
            long dialogue_tag_index = globals->ai_globals->dialogue_tag_index;
            if (dialogue_tag_index != NONE)
                dialogue = (s_vocalization_table *)g_tag_instances[dialogue_tag_index & 0xffff].bytes;
        }
        s_vocalization_record *record = (s_vocalization_record *)(g_vocalization_records->data + (record_index & 0xffff) * 0x54);
        s_vocalization_definition *definition = (s_vocalization_definition *)(*(byte **)((byte *)dialogue + 4) + type * 0x60);
        byte *speaker = (byte *)OBJECT_DATUM_AT(speaker_index);
        record->next = NONE;
        record->object_index = speaker_index;
        record->type = type;
        record->sound_tag_index = sound_tag_index;
        record->reply_to_same_side = false;
        bool all_used = false;
        short side = (short)ai_team_get_side(*(short *)(speaker + 0x138));
        record->side = side;
        if (parent_index != NONE)
            record->reply_to_same_side = ((s_vocalization_record *)g_vocalization_records->data)[parent_index & 0xffff].side == side;
        record->has_started = false;
        record->listeners_notified = false;
        record->parent = parent_index;
        record->marked_for_release = false;
        record->priority = definition->priority;
        s_sound_permutation_reference *permutation = &record->permutation;
        sound_choose_permutation(sound_tag_index, permutation, &all_used);
        // After the last permutation, convert the cooldown from minutes to seconds. If the history shows
        // unused permutations, a priority below 10 clears the history and drops the line.
        if (all_used)
        {
            dword used_mask = 0;
            sound_set_cooldown(sound_tag_index, definition->cooldown_minutes * 60.0f);
            short permutation_count = sound_permutation_history_get_mask(sound_tag_index, &used_mask);
            if (((~used_mask) & ((1 << permutation_count) - 1)) && definition->priority < 10)
            {
                sound_permutation_history_set_mask(sound_tag_index, 0);
                goto drop_record;
            }
        }
        record->requested_time = start_time + vocalization_round_ticks(g_game_time_globals->ticks_per_second * definition->start_delay);
        record->scheduled_time = record->requested_time;
        record->notification_delay_ticks = (short)vocalization_round_ticks(g_game_time_globals->ticks_per_second * definition->notification_delay);
        record->post_playback_delay_ticks = (short)vocalization_round_ticks(g_game_time_globals->ticks_per_second * definition->post_playback_delay);
        record->allowed_delay_ticks = (short)vocalization_round_ticks(g_game_time_globals->ticks_per_second * definition->allowed_delay);
        record->duration = dialogue_sound_get_duration_ticks(record->sound_tag_index, permutation, record->priority) + record->post_playback_delay_ticks;
        record->context = *context;
        if (parent_index != NONE && !record->reply_to_same_side)
            record->allowed_delay_ticks = (short)vocalization_round_ticks(g_game_time_globals->ticks_per_second * 0.25f);
        record->dialogue_name = unit_dialogue_get_name(speaker_index);
        short team = *(short *)(speaker + 0x138);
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
