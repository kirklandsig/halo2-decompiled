/* Starting an effect where something hits a surface (src/effect_instances.cpp). */

#ifndef EFFECT_NEW_FROM_IMPACT_H
#define EFFECT_NEW_FROM_IMPACT_H

enum { _impact_effect_mode_with_fallback = 1 };

union point3f;
union vector3f;

/* Always returns NONE. Skips a null point or a tag of NONE. The six markers face along the surface normal,
   along and against the incoming direction, along the bounce off the surface, down and up. With impact_mode 1,
   unmatched names use an extra marker with the original incoming direction. A creation_mode of 1
   permits deterministic tags. This call supplies no collision source, so neither mode tests range. */
long effect_new_from_impact(
	point3f const *point, vector3f const *direction, vector3f const *normal, long tag_index,
	long impact_mode, long creation_mode);

#endif
