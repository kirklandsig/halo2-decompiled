#ifndef HAVOK_CONSTRAINT_INFO_H
#define HAVOK_CONSTRAINT_INFO_H

// The solver uses these sizes to reserve space for the constraint.
struct s_havok_constraint_info
{
	long maximum_term_bytes;
	long term_bytes;
	long operation_bytes;
	long result_count;
};

#endif
