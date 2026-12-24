#include "base_definitions.h"
#include "globals.h"
#include "data_array.h"
#include "slot_handler.h"
#include "object_iterator.h"
#include "unit_requests.h"
#include <string.h>
// @flags /O2 /Ob1 /arch:SSE /Gr

bool __stdcall object_is_tied_to_player(long arg_0);
void __stdcall object_request_deletion(long arg_0);

struct s_hs_deletion_player { byte field_0[0x2c]; long unit_index; };
struct s_hs_object_deletion_iterator { s_slot_object_view *current_candidate; s_object_table_cursor iterator; };

PRIVATE __forceinline void object_iterator_start_by_type(s_object_table_cursor *arg_0, dword arg_1)
{
    arg_0->signature = 0x86868686;
    if (!arg_1) arg_1 = NONE;
    arg_0->type_mask = arg_1;
    arg_0->flags = 0;
    arg_0->index = 0;
    arg_0->object_index = NONE;
}

// Requests player exits when the mask includes vehicles and deletes unprotected root objects by type.
// @retail 0x29fe10
void __stdcall hs_objects_delete_by_type(long arg_0)
{
    if (arg_0 & 2)
    {
        s_record_pool_iterator local_0;
        local_0.data = g_player_records;
        local_0.index = NONE;
        s_hs_deletion_player *local_1;
        while ((local_1 = (s_hs_deletion_player *)data_iterator_next_inlined(&local_0)) != NULL)
        {
            long local_2 = local_1->unit_index;
            if (local_2 != NONE)
            {
                long local_3 = local_2;
                long local_4;
                do
                {
                    local_4 = local_3;
                    local_3 = object_get(local_3)->parent_index;
                } while (local_3 != NONE);
                if (local_4 != local_2)
                {
                    s_unit_request local_5;
                    memset(&local_5, 0, sizeof(local_5));
                    local_5.type = 0x1e;
                    unit_request_dispatch(local_2, &local_5);
                }
            }
        }
    }
    s_hs_object_deletion_iterator local_6;
    object_iterator_start_by_type(&local_6.iterator, arg_0);
    while ((local_6.current_candidate = (s_slot_object_view *)object_advance_walk(&local_6.iterator)) != NULL)
        if (local_6.current_candidate->parent_index == NONE && !object_is_tied_to_player(local_6.iterator.object_index))
            object_request_deletion(local_6.iterator.object_index);
}
