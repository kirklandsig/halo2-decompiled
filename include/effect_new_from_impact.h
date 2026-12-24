#ifndef EFFECT_NEW_FROM_IMPACT_H
#define EFFECT_NEW_FROM_IMPACT_H

#include "real_math_types.h"

/* starts the effect tag_index at point (src/effect_instances.cpp): its markers
   face along direction, against it, along the normal and along the
   direction reflected about the normal; mode 1 adds a marker along the
   direction itself. Retail takes point, direction and normal in esi, ebx
   and eax. */
long effect_new_from_impact(point3f const *point, vector3f const *direction, vector3f const *normal, long tag_index, long mode, long deterministic);

#endif
