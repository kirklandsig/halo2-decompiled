/* The part of the bit stream that packs reals, unit vectors and orientations, and the functions that turn a
   direction into a 17 bit index and back. The functions are in src/bitstream_reading_and_writing.cpp,
   src/bitstream_vectors.cpp, src/direction_quantization.cpp and src/direction_dequantization.cpp. */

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

/* One face of the icosahedron that directions are projected onto. axes[0] and axes[1] lie in the face,
   axes[2] is its normal, and origin is one of its corners. */
struct s_direction_face
{
	real scale;
	vector3f axes[3];
	vector3f origin;
};

extern s_direction_face g_icosahedron_face_frames_table[20];

/* Returns the index of a direction: the face in the highest 5 of the 17 bits, then 6 bits for each of the two
   coordinates on it. */
long __fastcall direction_pack_unit_vector(vector3f const *direction);

/* Writes the unit vector to direction and returns its length before normalization. */
real __fastcall direction_unpack_unit_vector(dword index, vector3f *direction);

/* in src/bitstream_reading_and_writing.cpp */
real vector3f_build_perpendicular_axes(vector3f const *direction, vector3f *first_axis, vector3f *second_axis);
real direction_get_roll_angle(vector3f const *forward, vector3f const *up);
real direction_roll_to_up_vector(vector3f const *axis, real angle, vector3f *out);
void bitstream_write_logarithmic_real(s_bitstream *stream, real value, real lo, real hi, long bits);
void bitstream_read_wide_string(s_bitstream *stream, word *buffer, long count);
real bitstream_read_logarithmic_real(s_bitstream *stream, real lo, real hi, long bits);
void bitstream_read_forward_and_up(s_bitstream *stream, vector3f *up, vector3f *forward);
bool logarithmic_reals_match(real value_a, real value_b, real lo, real hi, long bits);

/* Writes one bit if there is room, and moves the position on in any case. */
void __fastcall bitstream_write_flag(s_bitstream *stream, bool value);

/* Writes a vector as its direction and its length, on a logarithmic scale from lo to hi. A vector shorter
   than lo is written as a single set bit, and one longer than hi gets the length hi. */
void __fastcall bitstream_write_direction_and_length(
	s_bitstream *stream, vector3f const *vector, real lo, real hi, long bits);

/* A single set bit represents straight up if each forward component differs from world up by less than
   0.0001. */
void __fastcall bitstream_write_forward_and_up(
	s_bitstream *stream, vector3f const *up, vector3f const *forward);

/* Reads a vector that bitstream_write_direction_and_length wrote with the same bounds and number of bits.
   One that was too short comes back as zero. */
void __fastcall bitstream_read_direction_and_length(
	s_bitstream *stream, vector3f *out, real lo, real hi, long bits);

bool __fastcall vectors_match_when_encoded(vector3f const *first, vector3f const *second, real lo, real hi, long bits);

#endif
