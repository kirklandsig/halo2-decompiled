// @flags /O2 /GL-
// The solver writers append joint headers, contact modifiers and callbacks to the operation stream.
// The term cursors let the solver revisit rows independently of the operation stream.
// An opcode packs the class above bit 15, the byte size in bits 8 through 15 and the kind in the low byte.
#include "havok_solver_operation_writers.h"
#include "layout_checks.h"
#include "havok_solver_rows.h"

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
struct s_havok_joint_operation_header
{
	unsigned long opcode;
	__m128 *term;
	long results;
	long body_a;
	long body_b;
	long result_stride;
};
CHECK_SIZE(s_havok_solver_angular_term, 32);
CHECK_SIZE(s_havok_solver_linear_term, 48);
CHECK_SIZE(s_havok_joint_operation_header, 24);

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

// A contact modifier uses the same six-word header as a joint.
// Its result address and result stride are both zero.
// @retail 0x31f5e0
void __cdecl havok_solver_begin_contact_modifier(s_havok_contact_modifier_pair const *pair, s_havok_contact_operation_cursors *output)
{
	s_havok_contact_modifier_pair values = *pair;
	unsigned long *ops = output->ops;
	void *term = output->term;
	ops[3] = values.a;
	ops[4] = values.b;
	ops[1] = (unsigned long)term;
	ops[0] = k_havok_solver_header_opcode;
	ops[2] = 0;
	ops[5] = 0;
	output->ops = ops + 6;
}

// The callback record includes an eight-byte header and must fit in 255 bytes.
// The caller fills in the returned argument space.
// @retail 0x320290
void *__cdecl havok_solver_append_callback(t_havok_solver_callback callback, long payload_bytes,
	void const *input, s_havok_contact_operation_cursors *output)
{
	unsigned long *ops = output->ops;
	ops[0] = ((payload_bytes + 8) << 8) | k_havok_callback_opcode;
	ops[1] = (unsigned long)callback;
	unsigned char *payload = (unsigned char *)(ops + 2);
	output->ops = (unsigned long *)(payload + payload_bytes);
	return payload;
}

// Each linear row occupies three vectors. Count back from the next free row and replace
// its correction with (target length - measured distance) times the solver's error scale.
// @retail 0x31e740
void __cdecl havok_solver_set_spring_error(float length_error, __m128 const *solver_input, s_havok_joint_operation_cursors const *output, long rows_back)
{
	(output->term - rows_back * 3)->m128_f32[3] = length_error * solver_input->m128_f32[3];
}

// The last word of the joint header gives the solver the result stride in bytes.
// @retail 0x31e770
void __cdecl havok_solver_begin_joint(s_havok_joint_solver_pair const *input, s_havok_joint_operation_cursors *output, long results, long result_stride)
{
	s_havok_joint_operation_header *ops = (s_havok_joint_operation_header *)output->ops;
	__m128 *term = output->term;
	long a = input->body_a;
	long b = input->body_b;
	ops->body_a = a;
	ops->results = results;
	ops->body_b = b;
	ops->result_stride = result_stride;
	ops->opcode = k_havok_solver_header_opcode;
	ops->term = term;
	output->ops = (unsigned char *)(ops + 1);
}
