/* Space the physics solver reserves for the rows, operations and results of a joint or contact. */

#ifndef PHYSLIB_CONSTRAINT_INFO_H
#define PHYSLIB_CONSTRAINT_INFO_H

/* The space that one constraint needs, or the change when a contact gains or loses a point or gets a modifier.
   A simulation island groups bodies that the solver handles together. It tracks the space
   for their constraints. term_bytes counts the bytes occupied by solver rows.
   When a contact constraint reports its size or gains a point, maximum_term_bytes is the space for
   the rows of all its points and all its friction rows. Joints leave it at zero.
   On insertion the island keeps the largest maximum_term_bytes or term_bytes it has seen.
   The other three fields are amounts to add to or subtract from its running totals. */
struct s_physlib_constraint_info
{
	long maximum_term_bytes;
	long term_bytes;
	long operation_bytes;
	long result_count; // Number of results, independent of their stride in bytes
};

#endif
