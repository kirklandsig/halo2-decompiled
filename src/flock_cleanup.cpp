// @flags /O2 /Ob1 /arch:SSE /Gr
/* Requests deletion of flock members when leaving a structure BSP or unloading the map.
   Leaving a BSP releases individual flocks. Unloading the map invalidates the whole pool. */

#include "base_definitions.h"
#include "real_math_types.h"
#include "globals.h"
#include "data_array.h"
#include "flock_cleanup.h"
#include "ai.h"
#include "object_deletion.h"
#include "record_pool.h"

struct s_flock_cleanup_record { short field_0; short field_2; long first_member_index; byte field_8[0x20]; };
struct s_flock_cleanup_object { byte field_0[0x134]; long controller_type; byte field_138[2]; short flock_member_offset; };
struct s_flock_cleanup_object_header { byte field_0[8]; s_flock_cleanup_object *creature; };
struct s_flock_membership_links { long flock_index; long field_4; long next_object_index; };
struct s_flock_cleanup_iterator { s_flock_cleanup_record *flock; s_record_pool_iterator iterator; long flock_index; };

// The flock data that a creature carries, or NULL if no flock controls it (controller type 1 is a flock).
PRIVATE __forceinline s_flock_membership_links *flock_get_object_membership(s_flock_cleanup_object *creature)
{
    return creature->controller_type == 1 ? (s_flock_membership_links *)((byte *)creature + creature->flock_member_offset) : NULL;
}

// Starts a walk over all flocks. The walk finds none while the ai is not active.
PRIVATE __forceinline void flock_cleanup_iterator_begin(s_flock_cleanup_iterator *walk)
{
    if (g_ai_shared_state->active)
    {
        walk->iterator.data = g_ai_flock_pool;
        walk->iterator.index = NONE;
    }
}

PRIVATE __forceinline s_flock_cleanup_record *flock_cleanup_iterator_next(s_flock_cleanup_iterator *walk)
{
    walk->flock = NULL;
    if (g_ai_shared_state->active)
    {
        walk->flock = (s_flock_cleanup_record *)data_iterator_next_inlined(&walk->iterator);
        walk->flock_index = walk->iterator.datum_index;
    }
    return walk->flock;
}

// Saves each member's next link and clears its flock index before requesting deletion.
// The walk can then continue without reading the deleted object again.
PRIVATE __forceinline void flock_delete_member_chain(long object_index)
{
    bool done = false;
    while (!done)
    {
        long deleted_object_index = object_index;
        if (deleted_object_index == NONE)
        {
            done = true;
        }
        else
        {
            s_flock_cleanup_object *creature_object = ((s_flock_cleanup_object_header *)g_object_headers->data)[object_index & 0xffff].creature;
            s_flock_membership_links *membership = flock_get_object_membership(creature_object);
            object_index = membership ? membership->next_object_index : NONE;
            membership = flock_get_object_membership(creature_object);
            if (membership) membership->flock_index = NONE;
            object_request_deletion(deleted_object_index);
        }
    }
}

// Requests the deletion of all flock members and marks the flock pool as invalid, when the map is unloaded.
// @retail 0x292e00
void flock_invalidate_map_storage()
{
    s_flock_cleanup_iterator walk;
    flock_cleanup_iterator_begin(&walk);
    while (flock_cleanup_iterator_next(&walk))
        flock_delete_member_chain(((s_flock_cleanup_record *)g_ai_flock_pool->data)[walk.flock_index & 0xffff].first_member_index);
    g_ai_flock_pool->valid = false;
}

// Requests the deletion of all flock members and releases the flocks, when a structure bsp is left.
// @retail 0x292f60
void flock_dispose_from_old_bsp()
{
    s_flock_cleanup_iterator walk;
    flock_cleanup_iterator_begin(&walk);
    while (flock_cleanup_iterator_next(&walk))
    {
        flock_delete_member_chain(((s_flock_cleanup_record *)g_ai_flock_pool->data)[walk.flock_index & 0xffff].first_member_index);
        record_pool_release(g_ai_flock_pool, walk.flock_index);
    }
}
