// @flags /O2 /Gr
#include "base_definitions.h"
#include "globals.h"

void flock_on_member_death(long arg_0);
void swarm_on_creature_death(long arg_0, word arg_1, long arg_2);
void swarm_creature_dispose(long object_index);
void flock_on_object_deleted(long object_index);

// Reports lethal damage to the swarm or tells the flock where the creature died.
// @retail 0x211600
void creature_controller_on_death(long arg_0, word arg_1, long arg_2)
{
    long const *local_0 = (long const *)&arg_1;
    byte *local_1 = *(byte **)(g_object_headers->data + (arg_0 & 0xffff) * 12 + 8);
    switch (*(long *)(local_1 + 0x134))
    {
    case 0:
        swarm_on_creature_death(arg_0, (word)*local_0, arg_2);
        break;
    case 1:
        flock_on_member_death(arg_0);
        break;
    }
}

// Removes a deleted creature from its swarm or flock according to its controller type.
// @retail 0x211640
void creature_controller_on_object_deleted(long object_index)
{
    byte *object = *(byte **)(g_object_headers->data + (object_index & 0xffff) * 12 + 8);
    switch (*(long *)(object + 0x134))
    {
    case 0:
        swarm_creature_dispose(object_index);
        break;
    case 1:
        flock_on_object_deleted(object_index);
        break;
    }
}
