/* Turning the contact points between two bodies into rows for the physics solver. */

#ifndef HAVOK_CONSTRAINT_DEPENDENCIES_H
#define HAVOK_CONSTRAINT_DEPENDENCIES_H

#include "havok_contact_constraint_sizes.h"

/* For a nonempty list, writes one row per point and updates its stored distance. Positive friction
   adds two shared axes. The solver can update both directions and the radius for turning friction. */
void __cdecl havok_contact_build(const void *points_, long count,
	void *properties_, void *solver_data_, const void *input_, void *output_);

#endif
