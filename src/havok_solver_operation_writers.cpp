// @flags /O2 /GL-
// The solver writers append joint headers, contact modifiers and callbacks to the operation stream.
// The term cursors let the solver revisit rows independently of the operation stream.
#include <xmmintrin.h>
struct s_havok_solver_linear_term
{
	__m128 linear, angular_a, angular_b;
	s_havok_solver_linear_term *offset(long index);
};
struct s_havok_solver_angular_term
{
	__m128 a, b;
};
struct s_havok_angular_term_cursor : s_havok_solver_angular_term
{
	s_havok_angular_term_cursor *offset(long index);
};
struct s_havok_contact_operation_cursors
{
	void *term;
	unsigned long *ops;
};
struct s_havok_contact_modifier_pair { unsigned long a, b; };
typedef void (__cdecl *t_havok_solver_callback)();
struct s_havok_joint_operation_cursors
{
	__m128 *term;
	unsigned char *ops;
};
struct s_havok_joint_operation_header
{
	unsigned long opcode;
	__m128 *term;
	long result_offset;
	long body_a;
	long body_b;
	long body_b_offset;
};
struct s_havok_joint_solver_pair { long body_a, body_b; };
typedef char angular_term_size[sizeof(s_havok_solver_angular_term) == 32 ? 1 : -1];
typedef char linear_term_size[sizeof(s_havok_solver_linear_term) == 48 ? 1 : -1];
typedef char joint_header_size[sizeof(s_havok_joint_operation_header) == 24 ? 1 : -1];

// @retail 0x31c520
s_havok_angular_term_cursor *s_havok_angular_term_cursor::offset(long index)
{
	return this + index;
}

// @retail 0x31c530
s_havok_solver_linear_term *s_havok_solver_linear_term::offset(long index)
{
	return this + index;
}

// Starts a contact modifier with both bodies and the current terms but no result destination.
// @retail 0x31f5e0
void __cdecl havok_solver_begin_contact_modifier(s_havok_contact_modifier_pair const *pair, s_havok_contact_operation_cursors *output)
{
	s_havok_contact_modifier_pair values = *pair;
	unsigned long *ops = output->ops;
	void *term = output->term;
	ops[3] = values.a;
	ops[4] = values.b;
	ops[1] = (unsigned long)term;
	ops[0] = 0x11801;
	ops[2] = 0;
	ops[5] = 0;
	output->ops = ops + 6;
}

// The callback record includes an eight-byte header. The caller fills in the returned argument space.
// @retail 0x320290
void *__cdecl havok_solver_append_callback(t_havok_solver_callback callback, long bytes,
	void const *input, s_havok_contact_operation_cursors *output)
{
	unsigned long *ops = output->ops;
	ops[0] = ((bytes + 8) << 8) | 0x2000e;
	ops[1] = (unsigned long)callback;
	unsigned char *payload = (unsigned char *)(ops + 2);
	output->ops = (unsigned long *)(payload + bytes);
	return payload;
}

// Scales the spring length error and writes it into an earlier linear constraint row.
// @retail 0x31e740
void __cdecl havok_solver_set_spring_error(float factor, __m128 const *value, s_havok_joint_operation_cursors const *output, long index)
{
	(output->term - index * 3)->m128_f32[3] = factor * value->m128_f32[3];
}

// The last word of the joint header gives the solver the result stride in bytes.
// @retail 0x31e770
void __cdecl havok_solver_begin_joint(s_havok_joint_solver_pair const *input, s_havok_joint_operation_cursors *output, long result_offset, long body_b_offset)
{
	s_havok_joint_operation_header *ops = (s_havok_joint_operation_header *)output->ops;
	__m128 *term = output->term;
	long a = input->body_a;
	long b = input->body_b;
	ops->body_a = a;
	ops->result_offset = result_offset;
	ops->body_b = b;
	ops->body_b_offset = body_b_offset;
	ops->opcode = 0x11801;
	ops->term = term;
	output->ops = (unsigned char *)(ops + 1);
}
