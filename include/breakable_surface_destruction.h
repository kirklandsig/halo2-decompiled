#ifndef BREAKABLE_SURFACE_DESTRUCTION_H
#define BREAKABLE_SURFACE_DESTRUCTION_H

struct s_damage_event;

/* For positive resistance, the usual break chance is scaled damage times the armor multiplier divided by
   resistance. */
void __fastcall breakable_surface_try_shatter(
	long geometry_instance_index, long intact_bit, s_damage_event *damage_event, long surface_index);

#endif
