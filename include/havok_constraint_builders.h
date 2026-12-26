/* Joints and contacts write rows for the physics solver. Each operation tells the solver which
   bodies and rows to use and where to leave the results. */

#ifndef HAVOK_CONSTRAINT_BUILDERS_H
#define HAVOK_CONSTRAINT_BUILDERS_H

#include "havok_joint_types.h"
#include "havok_solver_rows.h"
#include "havok_components.h"

#include "havok_query_transform.h"

/* The joint builder advances these pointers as it fills the row and operation buffers. */
struct s_havok_joint_operation_cursors
{
	__m128 *term;
	unsigned char *ops;
};

/* Addresses of the two solver bodies at the start of the joint input. */
struct s_havok_joint_solver_pair
{
	long body_a;
	long body_b;
};

/* Contact modifiers write into the same buffers one operation word at a time. */
struct s_havok_contact_operation_cursors
{
	void *term;
	unsigned long *ops;
};

/* The solver bodies supplied to a contact modifier. */
struct s_havok_contact_modifier_pair
{
	unsigned long a;
	unsigned long b;
};

typedef void (__cdecl *t_havok_solver_callback)();

/* A joint builder uses this point to move a local pivot into world space. */
struct c_transformed_point
{
	__m128 value;
	void transform(void const *matrix, __m128 const *point);
};

/* Stores the product of the two rotations, left times right. */
struct s_havok_rotation_matrix
{
	hkRotation columns;
	void havok_rotation_multiply(hkRotation const *left, hkRotation const *right);
};

/* The body's motion stores its world transform at offset 0x80. */
struct s_havok_constraint_body_view
{
	unsigned char unknown00[0x3c];
	unsigned char *motion;
	__forceinline c_query_transform const *transform() const
	{
		return (c_query_transform const *)(motion + (long)offsetof(c_havok_body_motion_state, m_transform));
	}
};

/* Writes a joint header. results is the address of the first result and result_stride is in bytes. */
void __cdecl havok_solver_begin_joint(s_havok_joint_solver_pair const *input,
	s_havok_joint_operation_cursors *output, long results, long result_stride);

/* Writes factor times the fourth lane of value into the linear row index rows back from the cursor. */
void __cdecl havok_solver_set_spring_error(float factor, __m128 const *value,
	s_havok_joint_operation_cursors const *output, long index);

/* Starts an operation for both bodies with no result destination. */
void __cdecl havok_solver_begin_contact_modifier(s_havok_contact_modifier_pair const *pair,
	s_havok_contact_operation_cursors *output);

/* Reserves bytes after the callback header and returns the space for the caller to fill. input is unused. */
void *__cdecl havok_solver_append_callback(t_havok_solver_callback callback, long bytes,
	void const *input, s_havok_contact_operation_cursors *output);

static __forceinline c_query_transform const *havok_constraint_get_body_transform(void const *body)
{
	return ((s_havok_constraint_body_view const *)body)->transform();
}

#endif
