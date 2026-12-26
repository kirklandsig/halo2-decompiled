/* Space the physics solver reserves for the rows, operations and results of a joint or contact. */

#ifndef HAVOK_CONSTRAINT_INFO_H
#define HAVOK_CONSTRAINT_INFO_H

/* Constraints report these counts to their owning island as rows are added or removed. */
struct s_havok_constraint_info
{
	long maximum_term_bytes;
	long term_bytes;
	long operation_bytes;
	long result_count; // Number of results, independent of their stride in bytes
};

#endif
