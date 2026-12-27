/* Turning the contact points between two bodies into rows for the physics solver. */

#ifndef HAVOK_CONSTRAINT_DEPENDENCIES_H
#define HAVOK_CONSTRAINT_DEPENDENCIES_H

#include "havok_contact_constraint_sizes.h"

/* Builds the solver rows for a pair of touching bodies. Requires at least one point.
   points_ and properties_ hold the geometry and material data in the same order.
   solver_data_ holds the pair's shared friction state. input_ supplies the bodies and solver
   settings. output_ tracks where to write the rows and operations.
   Writes a row along each point's normal and updates its stored distance.
   Two shared friction rows follow if the mean friction coefficient times the total impulse is positive.
   With two or more points, a usable turning radius adds a row for friction about the normal. */
void __cdecl havok_contact_build(const void *points_, long count,
	void *properties_, void *solver_data_, const void *input_, void *output_);

#endif
