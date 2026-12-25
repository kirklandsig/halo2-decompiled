// @flags /O2 /Ob1 /arch:SSE /Gr
/* The start of a walk over the clusters of the map that an object is in. object_cluster_walk_advance
   (object_transforms.cpp) goes on with it. */

#include "base_definitions.h"
#include "globals.h"
#include "partition_colliding_storage.h"
#include "partition_noncolliding_storage.h"
#include <xmmintrin.h>
#include "object_cluster_walk.h"

/* The part of a cluster partition that the walk reads. */
struct s_object_link_owner
{
    long *cluster_first_data_references;
    s_record_pool *data_references;
    s_record_pool *cluster_references;
};

/* The state of a walk; index is the next link, NONE at the end. */
struct s_object_link_iterator
{
    s_object_link_owner const *owner;
    long index;
};

/* One cluster that an object is in, linked to the object's next one. */
struct s_object_cluster_link
{
    short salt;
    short unknown02;
    short cluster;
    short unknown06;
    long next;
};

struct s_object_cluster_view
{
    long definition_index;
    dword flag0_8 : 9;
    dword uses_colliding_partition : 1;
    dword flag10_31 : 22;
    byte unknown08[0x14 - 8];
    long parent_index;
    byte unknown18[0x60 - 0x18];
    long first_cluster_reference;
};

struct s_object_cluster_header
{
    short identifier;
    byte flags;
    byte type;
    short unknown04;
    byte unknown06[2];
    s_object_cluster_view *object;
};

#define OBJECT_GET(index) (((s_object_cluster_header *)g_object_headers->data)[(index) & 0xffff].object)

// Starts a walk over the clusters of an object's topmost parent and returns the first cluster, or NONE. Only
// the topmost parent is entered in the clusters, in one of two partitions: objects that collide and the
// others.
// @retail 0xb8a80
short object_cluster_walk_begin(long object_index, s_object_link_iterator *iterator)
{
    long root = NONE;
    while (object_index != NONE)
    {
        root = object_index;
        object_index = OBJECT_GET(object_index)->parent_index;
    }
    s_object_cluster_view *object = OBJECT_GET(root);
    iterator->owner = TEST_FIELD_BIT(object->uses_colliding_partition)
        ? (s_object_link_owner const *)&g_partition_colliding_storage
        : (s_object_link_owner const *)&g_partition_noncolliding_storage;
    iterator->index = object->first_cluster_reference;
    short result;
    s_record_pool *pool = iterator->owner->cluster_references;
    if (iterator->index != NONE)
    {
        s_object_cluster_link *reference = (s_object_cluster_link *)(pool->data + (iterator->index & 0xffff) * pool->size);
        long next = reference->next;
        if (next != NONE)
            _mm_prefetch((char *)(pool->data + (next & 0xffff) * pool->size), _MM_HINT_T0);
        iterator->index = next;
        result = reference->cluster;
    }
    else
    {
        result = NONE;
    }
    return result;
}
