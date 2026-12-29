// @flags /O2 /GL-
// The builders of joints and contacts give the physics solver rows, which describe the constraints, and a
// stream of operations, which tells how to use the rows. The writers here append joint headers, contact
// modifiers and callbacks to the stream. The row cursors let the solver walk over the rows apart from it.
// The spring error writer counts backward from the next free vector to update an earlier linear row.
// An opcode is the first word of an operation. It packs the rows that the operation uses above bit 15, the
// size in bytes in bits 8 through 15 and the kind in the low byte. havok_solver_rows.h has the values.
#include "havok_solver_operation_writers.h"
#include "havok_solver_dispatch.h"
#include "layout_checks.h"

#define k_havok_operation_size_shift 8

// Each writer views the operation cursor as the record it is about to append.
// This view of s_havok_constraint_operation_header holds the result and body addresses as words.
struct s_havok_joint_operation_header
{
	unsigned long opcode;
	__m128 *term;
	long results;
	long body_a;
	long body_b;
	long result_stride;
};
CHECK_SIZE(s_havok_joint_operation_header, k_havok_operation_header_size);

// Returns the angular row that lies index rows after this one.
// @retail 0x31c520
s_havok_angular_row_cursor *s_havok_angular_row_cursor::offset(long index)
{
	return this + index;
}

// Returns the linear row that lies index rows after this one.
// @retail 0x31c530
s_havok_linear_row_cursor *s_havok_linear_row_cursor::offset(long index)
{
	return this + index;
}

// Starts a contact modifier, such as one that changes the masses of the bodies for their contacts. It writes a
// joint header with both bodies and the next row, but with no result destination or stride, and moves the
// operation cursor past it.
// @retail 0x31f5e0
void __cdecl havok_solver_begin_contact_modifier(s_havok_contact_modifier_pair const *pair, s_havok_contact_operation_cursors *output)
{
	s_havok_contact_modifier_pair values = *pair;
	s_havok_joint_operation_header *ops = (s_havok_joint_operation_header *)output->ops;
	void *term = output->term;
	ops->body_a = values.a;
	ops->body_b = values.b;
	ops->term = (__m128 *)term;
	ops->opcode = k_havok_solver_header_opcode;
	ops->results = 0;
	ops->result_stride = 0;
	output->ops = (unsigned long *)(ops + 1);
}

// Appends a callback to the solver's operation stream and returns space for the caller to fill in its arguments.
// The solver calls the function when it comes to this operation (s_havok_callback_operation).
// The entire record, including the eight-byte header, must fit in 255 bytes.
// @retail 0x320290
void *__cdecl havok_solver_append_callback(t_havok_solver_callback callback, long payload_bytes,
	void const *unused_input, s_havok_contact_operation_cursors *output)
{
	s_havok_callback_operation *ops = (s_havok_callback_operation *)output->ops;
	ops->opcode = ((payload_bytes + (long)offsetof(s_havok_callback_operation, data)) << k_havok_operation_size_shift) | k_havok_callback_opcode;
	ops->function = (void *)callback;
	unsigned char *payload = (unsigned char *)ops->data;
	output->ops = (unsigned long *)(payload + payload_bytes);
	return payload;
}

// Scales the spring length error and writes it into an earlier linear constraint row.
// The row count runs backward from the next free row. The error is the rest length minus the measured distance.
// The fourth component of a linear row's first vector is its error. The spring passes the row input
// as a vector pointer. Its fourth word is inverse_substep_time, which turns distance into speed.
// @retail 0x31e740
void __cdecl havok_solver_set_spring_error(float length_error, __m128 const *solver_input, s_havok_joint_operation_cursors const *output, long rows_back)
{
	(output->term - rows_back * k_havok_linear_row_vectors)->m128_f32[k_havok_row_error_lane] =
		length_error * ((s_havok_constraint_row_input const *)solver_input)->inverse_substep_time;
}

// Writes the header that starts a joint and moves the operation cursor past it. The header names the two
// bodies, the joint's first row and the place for its first result. Its last word is the distance in bytes
// from one result to the next. The row cursor stays in place.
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
