/* Turns the contact points between two bodies into rows for the physics solver. A row is one direction in which the two
   bodies act on each other (physlib_solver_rows.h). */

#ifndef PHYSLIB_CONTACT_ROW_BUILDER_H
#define PHYSLIB_CONTACT_ROW_BUILDER_H

#include "physlib_contact_constraint_sizes.h"

/* Writes the solver's rows and operations for all contact points of two bodies.
   points_ is an array of count s_physlib_solver_contact_point, at least one, and properties_ an array of
   s_physlib_contact_property in the same order. A property with nonzero flags means that its point is solved together
   with the one before it, whose flags must be zero.
   solver_data_ is the friction that the points share, an s_physlib_contact_solver_data. The two sliding directions and
   the turning radius stay there from step to step.
   input_ has the two bodies and the times of the step (s_physlib_contact_solver_input in physlib_solver_rows.cpp).
   output_ is an s_physlib_solver_output_cursors, which tells where the next row and the next operation go. It is moved
   past what this writes.
   Each point gets a row along its normal, and the distance in its property is brought up to date. Two rows against
   sliding follow if the mean friction coefficient times the sum of the points' last impulses is above zero. Then two
   or more points also get a row against turning about the normal, unless their turning radius is close to zero. */
void __cdecl physlib_contact_build(const void *points_, long count,
	void *properties_, void *solver_data_, const void *input_, void *output_);

#endif
