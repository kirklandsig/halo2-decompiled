#ifndef HAVOK_CONSTRAINT_DEPENDENCIES_H
#define HAVOK_CONSTRAINT_DEPENDENCIES_H
#include "havok_constraint_aggregate.h"
// Contact properties and solver state are updated while building the rows.
void __cdecl havok_contact_build(const void *points, long count,
	void *properties, void *solver_data, const void *input, void *output);
#endif
