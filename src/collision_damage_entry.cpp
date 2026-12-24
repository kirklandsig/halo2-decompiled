// @flags /O2 /arch:SSE /Gr /GL-
/* The constructor of a collision damage entry, called for each element of an array of them. */

#include "collision_damage_entry.h"

// Leaves the entry as it is, except for the hit material, which becomes NONE.
// @retail 0x1da540
void *__fastcall collision_damage_entry_initialize(void *entry)
{
	((s_collision_damage_entry *)entry)->material = NONE;
	return entry;
}
