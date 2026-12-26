// @flags /O2 /arch:SSE /Gr /GL-
/* Initializes the entries in which the physics code collects damage to breakable surfaces. */

#include "collision_damage_entry.h"

// Leaves the entry as it is, except for the hit material, which becomes NONE.
// @retail 0x1da540
void *__fastcall collision_damage_entry_initialize(void *entry)
{
	((s_collision_damage_entry *)entry)->material_index = NONE;
	return entry;
}
