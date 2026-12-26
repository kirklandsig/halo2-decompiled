/* Damage can shatter an intact surface, scatter fragments and wake bodies resting on it. */

#ifndef BREAKABLE_SURFACE_DESTRUCTION_H
#define BREAKABLE_SURFACE_DESTRUCTION_H

struct s_damage_event;

/* Pass the instance or NONE for the structure, its intact bit and the collision face that was hit.
   Requires breaking enabled, a damage tag and positive resistance. A collision breaks resistance up to
   10. Otherwise the chance is scaled damage times the armor multiplier divided by resistance. */
void __fastcall breakable_surface_try_shatter(
	long geometry_instance_index, long intact_bit, s_damage_event *damage_event, long surface_index);

#endif
