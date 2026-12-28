/* Packs and unpacks directions, orientations and velocities in network messages. A direction selects
   a face of an icosahedron and a grid point in its plane. A roll angle completes an orientation,
   and a logarithmic length turns a direction into a velocity.
   This file also declares routines for writing a flag and reading a string of 16-bit characters. */

#ifndef BITSTREAM_VECTORS_H
#define BITSTREAM_VECTORS_H

#include "base_definitions.h"
#include "real_math_types.h"
#include "bitstream.h"
#include "icosahedron_faces.h"
#include "globals.h"

#define k_real_epsilon 0.0001f
#define k_pi 3.14159265358979323846f
#define k_two_pi 6.28318530717958647692f
#define k_debug_marker 0x64656267 /* 'debg': a stream that starts with it is refused */
#define k_direction_bits 17
#define k_direction_limit 0x20000 /* one more than the highest index that fits into k_direction_bits */

#define k_roll_angle_bits 8

enum { k_direction_axis_count = 3 };

/* One face of the icosahedron that directions are projected onto. axes[0] and axes[1] lie in the face,
   axes[2] is its normal, and origin is one of its corners. */
struct s_direction_face
{
	real scale; /* Multiplies face coordinates before adding origin. */
	vector3f axes[k_direction_axis_count];
	vector3f origin;
};

extern s_direction_face g_icosahedron_face_frames_table[k_direction_face_count];

/* Returns a 17-bit direction index. The highest 5 bits select a face of the icosahedron.
   Each of the two grid coordinates in its plane takes 6 bits. Rounding down can put the grid point
   outside the triangle. */
long __fastcall direction_pack_unit_vector(vector3f const *direction);

/* Unpacks a direction index into a unit vector and returns its length before normalization.
   The highest 5 of the 17 bits select the face. The console's code requires a face from 0 to 19.
   In the PC version the index of any other face becomes the last valid index. */
real __fastcall direction_unpack_unit_vector(dword index, vector3f *direction);

/* Builds two unit axes perpendicular to direction. Returns the second axis length before normalization. */
real vector3f_build_perpendicular_axes(vector3f const *direction, vector3f *first_axis, vector3f *second_axis);

/* Returns the angle of the forward direction around the up axis in radians, from -pi to pi. Zero is the first
   axis that vector3f_build_perpendicular_axes gives for the up axis. */
real direction_get_roll_angle(vector3f const *up_axis, vector3f const *forward_direction);

/* Turns an angle from direction_get_roll_angle back into a unit direction perpendicular to the axis.
   Supply a unit axis. The function returns the length of the result before normalization. */
real direction_roll_to_forward_vector(vector3f const *axis, real angle, vector3f *out);

/* Writes a value between positive bounds lo and hi in equal steps of its logarithm. Does not clamp. */
void bitstream_write_logarithmic_real(s_bitstream *stream, real value, real lo, real hi, long bits);

/* Reads a string of 16-bit characters up to its terminating zero. The buffer must hold count words, at least
   one, and the terminator counts toward the limit. With no terminator, replaces the last word with zero and
   sets the stream error. */
void bitstream_read_wide_string(s_bitstream *stream, word *buffer, long count);

/* Reads a value that bitstream_write_logarithmic_real wrote with the same bounds and number of bits.
   The lowest and highest codes give lo and hi exactly. */
real bitstream_read_logarithmic_real(s_bitstream *stream, real lo, real hi, long bits);

/* Reads an orientation that bitstream_write_forward_and_up wrote. The stream holds the up axis and the roll
   about it, from which forward is reconstructed. */
void bitstream_read_forward_and_up(s_bitstream *stream, vector3f *forward, vector3f *up);

/* Tests whether two values are less than one step of bitstream_write_logarithmic_real apart. Negative
   inputs fail. */
bool logarithmic_reals_match(real value_a, real value_b, real lo, real hi, long bits);

/* Writes a flag as one bit. Sets the bit for true if there is room. False leaves the bit alone, so start with a
   cleared buffer. Advances one bit in either case, even on overflow. */
void __fastcall bitstream_write_flag(s_bitstream *stream, bool value);

/* Writes a vector as its direction and its length, on a logarithmic scale from lo to hi. A vector shorter
   than lo is written as a single set bit, and one longer than hi gets the length hi. */
void __fastcall bitstream_write_direction_and_length(
	s_bitstream *stream, vector3f const *vector, real lo, real hi, long length_bits);

/* Writes an orientation as its up axis and eight bits for the roll of forward about that axis.
   A single set bit stands for world up when all components are within 0.0001 of world up.
   Otherwise a clear bit precedes the direction index. */
void __fastcall bitstream_write_forward_and_up(
	s_bitstream *stream, vector3f const *forward, vector3f const *up);

/* Reads a vector that bitstream_write_direction_and_length wrote with the same bounds and number of bits.
   One that was too short comes back as zero. */
void __fastcall bitstream_read_direction_and_length(
	s_bitstream *stream, vector3f *out, real lo, real hi, long length_bits);

/* Tells whether two vectors are close enough for the simulation to take them as the same. The bounds
   and the number of bits are those of bitstream_write_direction_and_length.
   Two lengths below lo always match. Otherwise the directions must pass quantized_equal, which accepts
   identical direction indices or unpacked directions less than about 13 degrees apart. That is much
   wider than one step of the direction grid. The lengths before clamping to hi must
   also differ by less than one logarithmic step. A length just below lo can match one just above it. */
bool __fastcall direction_and_length_match(
	vector3f const *first, vector3f const *second, real lo, real hi, long length_bits);

#endif
