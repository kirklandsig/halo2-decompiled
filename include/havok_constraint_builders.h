#ifndef HAVOK_CONSTRAINT_BUILDERS_H
#define HAVOK_CONSTRAINT_BUILDERS_H
// Havok (third-party physics library): what the joints and contacts share to write their rows and operations
// for the solver: the functions that write single operations, and small transform helpers.
#include "havok_joint_types.h"
#include "havok_solver_rows.h"
#include "havok_components.h"

struct s_havok_joint_operation_cursors { __m128 *term; unsigned char *ops; };
struct s_havok_joint_solver_pair { long body_a, body_b; };
struct s_havok_contact_operation_cursors { void *term; unsigned long *ops; };
struct s_havok_contact_modifier_pair { unsigned long a, b; };
typedef void (__cdecl *t_havok_solver_callback)();
void __cdecl havok_solver_begin_joint(s_havok_joint_solver_pair const *, s_havok_joint_operation_cursors *, long, long);
void __cdecl havok_solver_set_spring_error(float, __m128 const *, s_havok_joint_operation_cursors const *, long);
void __cdecl havok_solver_begin_contact_modifier(s_havok_contact_modifier_pair const *, s_havok_contact_operation_cursors *);
void *__cdecl havok_solver_append_callback(t_havok_solver_callback, long, void const *, s_havok_contact_operation_cursors *);

struct c_query_transform { __m128 axes[3], position; };
struct c_transformed_point
{
	__m128 value;
	void transform(void const *matrix, __m128 const *point);
};
struct s_havok_turned_direction
{
	__m128 value;
	void rotate(c_query_transform const *matrix, __m128 const *direction);
};
struct s_havok_rotation_matrix
{
	hkRotation columns;
	void havok_rotation_multiply(hkRotation const *, hkRotation const *);
};

// a body with a pointer to its motion, which has the body's transform in the world at +0x80
struct s_havok_constraint_body_view
{
	unsigned char unknown00[0x3c];
	unsigned char *motion;
	__forceinline c_query_transform const *transform() const
	{
		return (c_query_transform const *)(motion + 0x80);
	}
};
static __forceinline c_query_transform const *havok_constraint_get_body_transform(void const *body)
{
	return ((s_havok_constraint_body_view const *)body)->transform();
}
#endif
