// @flags /O2 /Ob1 /arch:SSE /Gr
// Scripts can delete objects by type. The search skips children and objects tied to players.

#include "object_kinds.h"
#include "unit_request_dispatch.h"
#include "base_definitions.h"
#include "globals.h"
#include "data_array.h"
#include "slot_handler.h"
#include "object_iterator.h"
#include "unit_requests.h"
#include <string.h>
#include "object_memory_and_update.h"
#include "object_deletion.h"

struct s_hs_deletion_player { byte field_0[0x2c]; long unit_index; };
struct s_hs_object_deletion_iterator { s_slot_object_view *current_candidate; s_object_table_cursor iterator; };

PRIVATE __forceinline void object_iterator_start_by_type(s_object_table_cursor *cursor, dword mask)
{
    cursor->signature = k_object_iterator_signature;
    if (!mask) mask = NONE;
    cursor->type_mask = mask;
    cursor->flags = 0;
    cursor->index = 0;
    cursor->object_index = NONE;
}

// The vehicle bit (0x2) triggers an immediate exit request (0x1e) for each player unit with a parent.
// A zero mask skips the exit requests but still selects all types for the object search.
// @retail 0x29fe10
void __stdcall hs_objects_delete_by_type(long type_mask)
{
    if (type_mask & k_object_vehicle_flag)
    {
        s_record_pool_iterator players;
        players.data = g_player_records;
        players.index = NONE;
        s_hs_deletion_player *player;
        while ((player = (s_hs_deletion_player *)data_iterator_next_inlined(&players)) != NULL)
        {
            long player_unit = player->unit_index;
            if (player_unit != NONE)
            {
                long current_index = player_unit;
                long root_index;
                do
                {
                    root_index = current_index;
                    current_index = object_get(current_index)->parent_index;
                } while (current_index != NONE);
                if (root_index != player_unit)
                {
                    s_unit_request exit_request;
                    memset(&exit_request, 0, sizeof(exit_request));
                    exit_request.type = _unit_request_vehicle_exit_immediate;
                    unit_request_dispatch(player_unit, &exit_request);
                }
            }
        }
    }
    s_hs_object_deletion_iterator it;
    object_iterator_start_by_type(&it.iterator, type_mask);
    while ((it.current_candidate = (s_slot_object_view *)object_advance_walk(&it.iterator)) != NULL)
        if (it.current_candidate->parent_index == NONE && !object_is_tied_to_player(it.iterator.object_index))
            object_request_deletion(it.iterator.object_index);
}
