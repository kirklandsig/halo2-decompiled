// @flags /O2 /arch:SSE /Gr /GL-
#include "collision_damage_entry.h"

// Sets the hit material to none and returns the collision damage entry.
// @retail 0x1da540
void *__fastcall collision_damage_entry_initialize(void *entry)
{
	((s_collision_damage_entry *)entry)->unknown7c = NONE;
	return entry;
}
