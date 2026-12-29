/* Starting an effect where something hits a surface (src/effects/effect_instances.cpp). */

#ifndef EFFECT_NEW_FROM_IMPACT_H
#define EFFECT_NEW_FROM_IMPACT_H

/* The impact modes of effect_new_from_impact */
enum
{
	_impact_effect_mode_default = 0,
	_impact_effect_mode_with_fallback = 1
};

/* The creation_mode of effect_new_from_impact that leaves out the effects of deterministic tags */
enum { _impact_effect_non_deterministic = 0 };

union point3f;
union vector3f;

/* Starts an effect at the point of an impact, unless the point is null or the tag is NONE. Returns NONE
   even when the effect starts.
   A marker is a named position and direction. The effect's tag refers to markers by name. This call makes six
   at the point. They face along the surface normal, along and against the incoming direction, along the bounce
   off the surface, down and up. With _impact_effect_mode_with_fallback, unmatched nonzero names use
   an extra marker with the original incoming direction. This call leaves _marker_effect_given_at_start
   without a name, so it gets no marker.
   A deterministic tag takes its event delays, durations and skipping from the random seed that the machines
   share. It starts only with a creation_mode of _effect_mode_force_creation (effect_instances.h).
   This call supplies no collision source, so no creation_mode tests range. */
long effect_new_from_impact(
	point3f const *point, vector3f const *direction, vector3f const *normal, long tag_index,
	long impact_mode, long creation_mode);

#endif
