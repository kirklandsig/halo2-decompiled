/* Starting an effect where something hits a surface (src/effect_instances.cpp). */

#ifndef EFFECT_NEW_FROM_IMPACT_H
#define EFFECT_NEW_FROM_IMPACT_H

#include "real_math_types.h"

/* Starts the effect tag_index at point. Its markers face along the direction, against it, along the normal,
   along the direction reflected about the normal, down and up. Mode 1 adds one more along the direction,
   which also serves the marker names the others do not have. deterministic 1 allows an effect whose tag is
   marked deterministic, which is not started otherwise. Always returns NONE. */
long effect_new_from_impact(point3f const *point, vector3f const *direction, vector3f const *normal, long tag_index, long mode, long deterministic);

#endif
