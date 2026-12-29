/* Damage can shatter an intact surface, scatter fragments and wake objects in the surface's bounds. */

#ifndef BREAKABLE_SURFACE_DESTRUCTION_H
#define BREAKABLE_SURFACE_DESTRUCTION_H

struct s_damage_event;

/* Tries to shatter a surface. A successful hit clears the surface's intact bit and plays the effects.
   In a distributed game the host reports the break to the other machines.
   geometry_instance_index selects a placed copy of the geometry or NONE for the structure itself.
   intact_bit is the surface's bit number in that copy or structure. surface_index names the collision face hit.
   The bit must still be set, breaking enabled and both damage and breakable surface tags present.
   Collision damage breaks a surface with resistance above zero and at most 10. For other damage the
   chance is scaled damage times the armor multiplier divided by positive resistance. */
void __fastcall breakable_surface_try_shatter(
	long geometry_instance_index, long intact_bit, s_damage_event *damage_event, long surface_index);

#endif
