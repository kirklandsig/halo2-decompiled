#include "base_definitions.h"
#include "real_math_types.h"
#include "globals.h"
#include "data_array.h"
// @flags /O2 /Ob1 /arch:SSE /Gr

extern s_record_pool *g_ai_flock_pool;
void __stdcall object_request_deletion(long);

struct s_flock_cleanup_record { short field_0; short field_2; long first_member_index; byte field_8[0x20]; };
struct s_flock_cleanup_object { byte field_0[0x134]; long controller_type; byte field_138[2]; short flock_member_offset; };
struct s_flock_cleanup_object_header { byte field_0[8]; s_flock_cleanup_object *creature; };
struct s_flock_membership_links { long flock_index; long field_4; long next_object_index; };
struct s_flock_cleanup_iterator { s_flock_cleanup_record *flock; s_record_pool_iterator iterator; long flock_index; };

PRIVATE __forceinline s_flock_membership_links *flock_get_object_membership(s_flock_cleanup_object *arg_0)
{
    return arg_0->controller_type == 1 ? (s_flock_membership_links *)((byte *)arg_0 + arg_0->flock_member_offset) : NULL;
}
PRIVATE __forceinline void flock_cleanup_iterator_begin(s_flock_cleanup_iterator *arg_0)
{
    if (g_ai_shared_state->active)
    {
        arg_0->iterator.data = g_ai_flock_pool;
        arg_0->iterator.index = NONE;
    }
}
PRIVATE __forceinline s_flock_cleanup_record *flock_cleanup_iterator_next(s_flock_cleanup_iterator *arg_0)
{
    arg_0->flock = NULL;
    if (g_ai_shared_state->active)
    {
        arg_0->flock = (s_flock_cleanup_record *)data_iterator_next_inlined(&arg_0->iterator);
        arg_0->flock_index = arg_0->iterator.datum_index;
    }
    return arg_0->flock;
}
PRIVATE __forceinline void flock_delete_member_chain(long arg_0)
{
    bool done = false;
    while (!done)
    {
        long local_0 = arg_0;
        if (local_0 == NONE)
        {
            done = true;
        }
        else
        {
            s_flock_cleanup_object *local_1 = ((s_flock_cleanup_object_header *)g_object_headers->data)[arg_0 & 0xffff].creature;
            s_flock_membership_links *local_2 = flock_get_object_membership(local_1);
            arg_0 = local_2 ? local_2->next_object_index : NONE;
            local_2 = flock_get_object_membership(local_1);
            if (local_2) local_2->flock_index = NONE;
            object_request_deletion(local_0);
        }
    }
}

// Requests deletion of all flock members and invalidates the flock pool on map unload.
// @retail 0x292e00
void flock_invalidate_map_storage()
{
    s_flock_cleanup_iterator local_0;
    flock_cleanup_iterator_begin(&local_0);
    while (flock_cleanup_iterator_next(&local_0))
        flock_delete_member_chain(((s_flock_cleanup_record *)g_ai_flock_pool->data)[local_0.flock_index & 0xffff].first_member_index);
    g_ai_flock_pool->valid = false;
}

// Requests deletion of all member objects and releases each flock record when leaving a structure BSP.
// @retail 0x292f60
void flock_dispose_from_old_bsp()
{
    s_flock_cleanup_iterator local_0;
    flock_cleanup_iterator_begin(&local_0);
    while (flock_cleanup_iterator_next(&local_0))
    {
        flock_delete_member_chain(((s_flock_cleanup_record *)g_ai_flock_pool->data)[local_0.flock_index & 0xffff].first_member_index);
        record_pool_release(g_ai_flock_pool, local_0.flock_index);
    }
}
