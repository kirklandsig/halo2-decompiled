#ifndef HAVOK_CONSTRAINT_DEPENDENCIES_H
#define HAVOK_CONSTRAINT_DEPENDENCIES_H
// Havok (third-party physics library): writing the solver's rows for a contact constraint.
#include "havok_constraint_aggregate.h"

// Writes the rows for count contact points. The properties of the points and the solver's data change on the
// way.
void __cdecl havok_contact_build(const void *points, long count,
	void *properties, void *solver_data, const void *input, void *output);
#endif
