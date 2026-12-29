/* Defines the cursors with which joint and contact builders write rows and operations for the physics solver.
   A row describes one direction in which two bodies act on each other. An operation tells the solver how to
   use the rows. physlib_solver_rows.h has the layouts of both.
   This file also declares the joint header writer and the type used to store solver callbacks. The other
   writers in physlib_solver_operation_writers.cpp are declared in physlib_constraint_builders.h. */

#ifndef PHYSLIB_SOLVER_OPERATION_WRITERS_H
#define PHYSLIB_SOLVER_OPERATION_WRITERS_H

#include <xmmintrin.h>

/* The joint builder advances these two pointers independently as it writes rows and operations.
   term points to the next free vector. A linear row uses three vectors and an angular row uses two.
   ops points to the first byte of the next operation. */
struct s_physlib_joint_operation_cursors
{
	__m128 *term;
	unsigned char *ops;
};

/* Addresses of the two solver bodies at the start of the joint input. */
struct s_physlib_joint_solver_pair
{
	long body_a;
	long body_b;
};

/* Contact modifiers use the same row and operation buffers. term points to the next row.
   ops points to the first word of the next operation. */
struct s_physlib_contact_operation_cursors
{
	void *term;
	unsigned long *ops;
};

/* The solver bodies supplied to a contact modifier. */
struct s_physlib_contact_modifier_pair
{
	unsigned long a;
	unsigned long b;
};

/* The writers use this type to store a callback address. When the solver calls the function,
   it passes the address of the next row and the address of the callback's data. */
typedef void (__cdecl *t_physlib_solver_callback)();

/* Writes a joint header at ops and advances past it. The term cursor stays in place.
   Each row saves its impulse and remaining error in an s_physlib_friction_axis_result.
   results is the address of the first result. result_stride is the distance in bytes between results. */
void __cdecl physlib_solver_begin_joint(s_physlib_joint_solver_pair const *input,
	s_physlib_joint_operation_cursors *output, long results, long result_stride);

#endif
