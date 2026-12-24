// @flags /O2 /Gr
/* Passes the death and the removal of a creature on to the group that controls it. The long at +0x134 of a
   creature is its controller type: 0 for a swarm, 1 for a flock, -1 for none. */

#include "base_definitions.h"
#include "globals.h"

void flock_on_member_death(long object_index);
void swarm_on_creature_death(long object_index, word damage_type, long attacker_index);
void swarm_creature_dispose(long object_index);
void flock_on_object_deleted(long object_index);

// Tells the swarm or the flock of a creature that it died. Only a swarm uses the damage type and the
// attacker. The damage type is read through a pointer to match the original's code.
// @retail 0x211600
void creature_controller_on_death(long object_index, word damage_type, long attacker_index)
{
    long const *damage_type_reference = (long const *)&damage_type;
    byte *creature = *(byte **)(g_object_headers->data + (object_index & 0xffff) * 12 + 8);
    switch (*(long *)(creature + 0x134))
    {
    case 0:
        swarm_on_creature_death(object_index, (word)*damage_type_reference, attacker_index);
        break;
    case 1:
        flock_on_member_death(object_index);
        break;
    }
}

// Takes a deleted creature out of its swarm or flock.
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
