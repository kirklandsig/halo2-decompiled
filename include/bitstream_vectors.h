/* Network messages encode a direction as a point on an icosahedron. A roll angle completes an orientation,
   and a logarithmic length turns a direction into a velocity. */

#ifndef BITSTREAM_VECTORS_H
#define BITSTREAM_VECTORS_H

#include "base_definitions.h"
#include "real_math_types.h"
#include "bitstream.h"
#include "globals.h"

#define k_real_epsilon 0.0001f
#define k_pi 3.14159265358979323846f
#define k_two_pi 6.28318530717958647692f
#define k_debug_marker 0x64656267 /* 'debg': a stream that starts with it is refused */
#define k_direction_bits 17
#define k_direction_limit 0x20000

#define k_roll_angle_bits 8

enum { k_direction_face_count = 20, k_direction_axis_count = 3 };

/* One face of the icosahedron that directions are projected onto. axes[0] and axes[1] lie in the face,
   axes[2] is its normal, and origin is one of its corners. */
struct s_direction_face
{
	real scale; /* Multiplies face coordinates before adding origin. */
	vector3f axes[k_direction_axis_count];
	vector3f origin;
};

extern s_direction_face g_icosahedron_face_frames_table[k_direction_face_count];

/* Returns the index of a direction: the face in the highest 5 of the 17 bits, then 6 bits for each of the two
   coordinates on it. */
long __fastcall direction_pack_unit_vector(vector3f const *direction);

/* Requires a face index from 0 to 19. Writes the unit direction and returns its length before normalization. */
real __fastcall direction_unpack_unit_vector(dword index, vector3f *direction);

/* Builds two unit axes perpendicular to direction. Returns the second axis length before normalization. */
real vector3f_build_perpendicular_axes(vector3f const *direction, vector3f *first_axis, vector3f *second_axis);

/* Returns the angle of up around forward in radians, from -pi to pi. */
real direction_get_roll_angle(vector3f const *forward, vector3f const *up);

/* Rotates the first perpendicular axis by angle radians. Returns its length before normalization. */
real direction_roll_to_up_vector(vector3f const *axis, real angle, vector3f *out);

/* Quantizes a value between positive bounds lo and hi in equal steps of its logarithm. Does not clamp. */
void bitstream_write_logarithmic_real(s_bitstream *stream, real value, real lo, real hi, long bits);

/* Supply count words and use count > 0. The terminator counts toward the limit.
   With no terminator, replaces the last word with zero and sets the stream error. */
void bitstream_read_wide_string(s_bitstream *stream, word *buffer, long count);

/* Decodes with the same positive bounds and bit count. The extreme codes give lo and hi exactly. */
real bitstream_read_logarithmic_real(s_bitstream *stream, real lo, real hi, long bits);

/* For both reading and writing, simulation passes the object's forward first and its up second.
   The second argument after stream supplies the encoded axis. The first is reconstructed from
   the roll about that axis. */
void bitstream_read_forward_and_up(s_bitstream *stream, vector3f *up, vector3f *forward);

/* Tests whether the logarithms differ by less than one step. Negative inputs fail. */
bool logarithmic_reals_match(real value_a, real value_b, real lo, real hi, long bits);

/* Sets the bit for true if there is room. False leaves the bit alone, so start with a cleared
   buffer. Advances one bit in either case, even on overflow. */
void __fastcall bitstream_write_flag(s_bitstream *stream, bool value);

/* Writes a vector as its direction and its length, on a logarithmic scale from lo to hi. A vector shorter
   than lo is written as a single set bit, and one longer than hi gets the length hi. */
void __fastcall bitstream_write_direction_and_length(
	s_bitstream *stream, vector3f const *vector, real lo, real hi, long length_bits);

/* A set bit replaces the forward index when all components are within 0.0001 of world up.
   The eight bits of roll about the decoded forward direction follow in either case. */
void __fastcall bitstream_write_forward_and_up(
	s_bitstream *stream, vector3f const *up, vector3f const *forward);

/* Reads a vector that bitstream_write_direction_and_length wrote with the same bounds and number of bits.
   One that was too short comes back as zero. */
void __fastcall bitstream_read_direction_and_length(
	s_bitstream *stream, vector3f *out, real lo, real hi, long length_bits);

/* Two lengths below lo always match. Otherwise directions must pass quantized_equal and the lengths
   before clamping to hi must differ by less than one logarithmic step. A length just below lo can
   match one just above it. */
bool __fastcall vectors_match_when_encoded(
	vector3f const *first, vector3f const *second, real lo, real hi, long length_bits);

#endif
