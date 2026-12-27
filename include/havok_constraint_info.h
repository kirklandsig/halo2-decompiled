/* Space the physics solver reserves for the rows, operations and results of a joint or contact. */

#ifndef HAVOK_CONSTRAINT_INFO_H
#define HAVOK_CONSTRAINT_INFO_H

/* A simulation island groups bodies that the solver handles together. It tracks the space
   for their constraints. term_bytes counts the bytes occupied by solver rows.
   On insertion the island keeps the largest maximum_term_bytes or term_bytes it has seen.
   The other three fields are amounts to add to or subtract from its running totals. */
struct s_havok_constraint_info
{
	long maximum_term_bytes;
	long term_bytes;
	long operation_bytes;
	long result_count; // Number of results, independent of their stride in bytes
};

#endif
