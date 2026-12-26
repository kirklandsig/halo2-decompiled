/* Turning the contact points between two bodies into rows for the physics solver. */

#ifndef HAVOK_CONSTRAINT_DEPENDENCIES_H
#define HAVOK_CONSTRAINT_DEPENDENCIES_H

#include "havok_contact_constraint_sizes.h"

/* Requires at least one point. Writes a normal row per point and updates its stored distance.
   Two shared friction rows follow if the mean friction coefficient times the total impulse is positive.
   With several points, a usable turning radius adds a row for friction about the normal. */
void __cdecl havok_contact_build(const void *points_, long count,
	void *properties_, void *solver_data_, const void *input_, void *output_);

#endif
