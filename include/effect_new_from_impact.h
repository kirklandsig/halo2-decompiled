/* Starting an effect where something hits a surface (src/effect_instances.cpp). */

#ifndef EFFECT_NEW_FROM_IMPACT_H
#define EFFECT_NEW_FROM_IMPACT_H

#include "real_math_types.h"

/* Starts the effect at point and always returns NONE. The six markers face along the surface normal,
   along and against the incoming direction, along the bounce off the surface, down and up. Mode 1 adds
   a fallback along the incoming direction for other names. Deterministic tags need deterministic set to 1. */
long effect_new_from_impact(point3f const *point, vector3f const *direction, vector3f const *normal, long tag_index, long mode, long deterministic);

#endif
