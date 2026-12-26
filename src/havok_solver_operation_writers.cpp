// @flags /O2 /GL-
// The solver writers append joint headers, contact modifiers and callbacks to the operation stream.
// The term cursors let the solver revisit rows independently of the operation stream.
// An opcode packs the class above bit 15, the byte size in bits 8 through 15 and the kind in the low byte.
#include "havok_solver_operation_writers.h"
#include "havok_solver_dispatch.h"

struct s_havok_joint_operation_header
{
	unsigned long opcode;
	__m128 *term;
	long results;
	long body_a;
	long body_b;
	long result_stride;
};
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

// Starts a contact modifier with both bodies and the current solver terms.
// It uses the joint header with no result destination or stride.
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

// Appends a callback to the solver's operation stream and returns space for the caller to fill in its arguments.
// The entire record, including the eight-byte header, must fit in 255 bytes.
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

// Scales the spring length error and writes it into an earlier linear constraint row.
// The row count runs backward from the next free row. The error is the rest length minus the measured distance.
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
