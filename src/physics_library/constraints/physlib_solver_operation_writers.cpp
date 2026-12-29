// @flags /O2 /GL-
// Writes entries into the stream of operations that tells the physics solver how to use its rows. The rows describe
// the joints and contacts, one direction each. The writers here append the header of a joint or of a contact modifier
// and the call of a function. One more changes the error of a row that is already written, for a spring.
// The two offset functions belong to the solver, which goes from row to row with them.
// An opcode is the first word of an operation. It packs the rows that the operation uses above bit 15, the
// size in bytes in bits 8 through 15 and the kind in the low byte. physlib_solver_rows.h has the values.
#include "physlib_solver_operation_writers.h"
#include "physlib_solver_dispatch.h"
#include "layout_checks.h"

#define k_physlib_operation_size_shift 8

// Each writer views the operation cursor as the record it is about to append.
// This view of s_physlib_constraint_operation_header holds the result and body addresses as words.
struct s_physlib_joint_operation_header
{
	unsigned long opcode;
	__m128 *term;
	long results;
	long body_a;
	long body_b;
	long result_stride;
};
CHECK_SIZE(s_physlib_joint_operation_header, k_physlib_operation_header_size);

// Returns the angular row that lies index rows after this one.
// @retail 0x31c520
s_physlib_angular_row_cursor *s_physlib_angular_row_cursor::offset(long index)
{
	return this + index;
}

// Returns the linear row that lies index rows after this one.
// @retail 0x31c530
s_physlib_linear_row_cursor *s_physlib_linear_row_cursor::offset(long index)
{
	return this + index;
}

// Starts a contact modifier, such as one that changes the masses of the bodies for their contacts. It writes a
// joint header with both bodies and the next row and moves the operation cursor past it. A modifier has no results, so
// their address and stride are zero.
// @retail 0x31f5e0
void __cdecl physlib_solver_begin_contact_modifier(s_physlib_contact_modifier_pair const *pair, s_physlib_contact_operation_cursors *output)
{
	s_physlib_contact_modifier_pair bodies = *pair;
	s_physlib_joint_operation_header *header = (s_physlib_joint_operation_header *)output->ops;
	void *next_row = output->term;
	header->body_a = bodies.a;
	header->body_b = bodies.b;
	header->term = (__m128 *)next_row;
	header->opcode = k_physlib_solver_header_opcode;
	header->results = 0;
	header->result_stride = 0;
	output->ops = (unsigned long *)(header + 1);
}

// Appends the call of a function to the operations and returns the payload_bytes of space for the function's data,
// which the caller fills in. The solver calls the function when it comes to this operation (s_physlib_callback_operation).
// The entire record, including the eight-byte header, must fit in 255 bytes.
// @retail 0x320290
void *__cdecl physlib_solver_append_callback(t_physlib_solver_callback callback, long payload_bytes,
	void const *unused_input, s_physlib_contact_operation_cursors *output)
{
	s_physlib_callback_operation *operation = (s_physlib_callback_operation *)output->ops;
	operation->opcode = ((payload_bytes + (long)offsetof(s_physlib_callback_operation, data))
		<< k_physlib_operation_size_shift) | k_physlib_callback_opcode;
	operation->function = (void *)callback;
	unsigned char *payload = (unsigned char *)operation->data;
	output->ops = (unsigned long *)(payload + payload_bytes);
	return payload;
}

// Writes the error of a spring into a linear row that is already there, rows_back rows before the next free one.
// missing_length is the rest length minus the measured distance. solver_input is an s_physlib_constraint_row_input, which the
// spring passes as a pointer to vectors. Its inverse_substep_time turns the error into the speed that covers it in one
// iteration.
// @retail 0x31e740
void __cdecl physlib_solver_set_spring_error(float missing_length, __m128 const *solver_input, s_physlib_joint_operation_cursors const *output, long rows_back)
{
	(output->term - rows_back * k_physlib_linear_row_vectors)->m128_f32[k_physlib_row_error_lane] =
		missing_length * ((s_physlib_constraint_row_input const *)solver_input)->inverse_substep_time;
}

// Writes the header that starts a joint and moves the operation cursor past it. The header names the two
// bodies, the joint's first row and the place for its first result. Its last word is the distance in bytes
// from one result to the next. The row cursor stays in place.
// @retail 0x31e770
void __cdecl physlib_solver_begin_joint(s_physlib_joint_solver_pair const *input, s_physlib_joint_operation_cursors *output, long results, long result_stride)
{
	s_physlib_joint_operation_header *header = (s_physlib_joint_operation_header *)output->ops;
	__m128 *first_row = output->term;
	long body_a = input->body_a;
	long body_b = input->body_b;
	header->body_a = body_a;
	header->results = results;
	header->body_b = body_b;
	header->result_stride = result_stride;
	header->opcode = k_physlib_solver_header_opcode;
	header->term = first_row;
	output->ops = (unsigned char *)(header + 1);
}
