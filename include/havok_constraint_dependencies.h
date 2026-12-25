#ifndef HAVOK_CONSTRAINT_DEPENDENCIES_H
#define HAVOK_CONSTRAINT_DEPENDENCIES_H
// Havok (third-party physics library): writing the solver's rows for a contact constraint.
#include "havok_contact_constraint_sizes.h"

// Writes one normal row per point and any friction rows for the pair. It updates each point's stored
// distance and can change the friction directions and radius in solver_data.
void __cdecl havok_contact_build(const void *points, long count,
	void *properties, void *solver_data, const void *input, void *output);
#endif
