/* Testing whether a moving body hit hard enough to record an impact. */

#ifndef HAVOK_CONTACT_IMPACT_H
#define HAVOK_CONTACT_IMPACT_H

#include "base_definitions.h"

struct s_component_contact_pair;
class hkEntity;

/* Speed must exceed limit in world units per second. Against a nonfixed body use the lower of absolute
   and relative speed. A biped outside ragdoll mode also needs closing_speed above limit for a face-on
   hit. A pair without a surface counts as face-on. While its lunge countdown runs, a biped skips hits
   with an opposing component index other than NONE. The second type check reads the moving object again.
   On success passes speed minus target_speed to the impact recorder and returns true. */
bool __cdecl havok_contact_try_record_impact(
	s_component_contact_pair const *pair, hkEntity *moving, hkEntity *opposing, real limit, real target_speed,
	real closing_speed);

#endif
