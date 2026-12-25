/* Deciding whether a contact is hard enough to count as an impact on a moving body, by its speed. */

#ifndef HAVOK_CONTACT_IMPACT_H
#define HAVOK_CONTACT_IMPACT_H

#include "base_definitions.h"

struct s_component_contact_pair;
class hkEntity;

/* The speed must exceed limit. */
bool __cdecl havok_contact_try_record_impact(
	s_component_contact_pair const *pair, hkEntity *moving, hkEntity *opposing, real limit, real reduction,
	real approach);

#endif
