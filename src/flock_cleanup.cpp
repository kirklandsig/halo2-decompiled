#include "base_definitions.h"
#include "real_math_types.h"
#include "globals.h"
#include "data_array.h"
// @flags /O2 /Ob1 /arch:SSE /Gr

extern s_record_pool *g_ai_flock_pool;
void __stdcall object_request_deletion(long);

struct s_flock_cleanup_record { short field_0; short field_2; long field_4; byte field_8[0x20]; };
struct s_flock_cleanup_object { byte field_0[0x134]; long field_134; byte field_138[2]; short field_13a; };
struct s_flock_cleanup_object_header { byte field_0[8]; s_flock_cleanup_object *field_8; };
struct s_flock_membership_links { long field_0; long field_4; long field_8; };
struct s_flock_cleanup_iterator { s_flock_cleanup_record *field_0; s_record_pool_iterator field_4; long field_10; };

PRIVATE __forceinline s_flock_membership_links *flock_get_object_membership(s_flock_cleanup_object *arg_0)
{
    return arg_0->field_134 == 1 ? (s_flock_membership_links *)((byte *)arg_0 + arg_0->field_13a) : NULL;
}
PRIVATE __forceinline void flock_cleanup_iterator_begin(s_flock_cleanup_iterator *arg_0)
{
    if (g_ai_shared_state->active)
    {
        arg_0->field_4.data = g_ai_flock_pool;
        arg_0->field_4.index = NONE;
    }
}
PRIVATE __forceinline s_flock_cleanup_record *flock_cleanup_iterator_next(s_flock_cleanup_iterator *arg_0)
{
    arg_0->field_0 = NULL;
    if (g_ai_shared_state->active)
    {
        arg_0->field_0 = (s_flock_cleanup_record *)data_iterator_next_inlined(&arg_0->field_4);
        arg_0->field_10 = arg_0->field_4.datum_index;
    }
    return arg_0->field_0;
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
            s_flock_cleanup_object *local_1 = ((s_flock_cleanup_object_header *)g_object_headers->data)[arg_0 & 0xffff].field_8;
            s_flock_membership_links *local_2 = flock_get_object_membership(local_1);
            arg_0 = local_2 ? local_2->field_8 : NONE;
            local_2 = flock_get_object_membership(local_1);
            if (local_2) local_2->field_0 = NONE;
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
        flock_delete_member_chain(((s_flock_cleanup_record *)g_ai_flock_pool->data)[local_0.field_10 & 0xffff].field_4);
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
        flock_delete_member_chain(((s_flock_cleanup_record *)g_ai_flock_pool->data)[local_0.field_10 & 0xffff].field_4);
        record_pool_release(g_ai_flock_pool, local_0.field_10);
    }
}
