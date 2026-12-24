/* BITSTREAM_VECTORS.H: the bit stream module's vector and real codecs, and the
   quantized-direction helpers (direction_pack_unit_vector, direction_unpack_unit_vector, 0x24f7b0) they call.
   src/bitstream_reading_and_writing.cpp holds the stream primitives and src/bitstream_vectors.cpp
   the codecs that inline the small helpers */

#ifndef BITSTREAM_VECTORS_H
#define BITSTREAM_VECTORS_H

#include "base_definitions.h"
#include "real_math_types.h"
#include "bitstream.h"
#include "globals.h"

#define k_real_epsilon 0.0001f
#define k_pi 3.14159265358979323846f
#define k_two_pi 6.28318530717958647692f
#define k_debug_marker 0x64656267
#define k_direction_bits 17
#define k_direction_limit 0x20000

/* one face of the cube a quantized direction lives on (the table at g_icosahedron_face_frames_table) */
struct s_direction_face
{
	real scale;
	vector3f axes[3];
	vector3f origin;
};

extern s_direction_face g_icosahedron_face_frames_table[20];

/* direction_pack_unit_vector: the quantized index of a direction */
long __fastcall direction_pack_unit_vector(vector3f const *direction);

/* direction_unpack_unit_vector: the direction a quantized index stands for */
real __fastcall direction_unpack_unit_vector(dword index, vector3f *direction);

real vector3f_normalize_get_length(vector3f *v);

/* the stream primitives, src/bitstream_reading_and_writing.cpp */
bool bitstream_has_failed(s_bitstream *stream);
void bitstream_begin_reading(s_bitstream *stream);
void bitstream_write_number_checked(s_bitstream *stream, dword value, long bits);
real vector3f_build_perpendicular_axes(vector3f const *v, vector3f *a, vector3f *b);
real direction_get_roll_angle(vector3f const *v, vector3f const *w);
real direction_roll_to_up_vector(vector3f const *axis, real angle, vector3f *out);
void bitstream_write_logarithmic_real(s_bitstream *stream, real value, real lo, real hi, long bits);
void bitstream_write_direction(s_bitstream *stream, vector3f const *direction);
void bitstream_read_wide_string(s_bitstream *stream, word *buffer, long count);
real bitstream_read_logarithmic_real(s_bitstream *stream, real lo, real hi, long bits);
void bitstream_read_forward_and_up(s_bitstream *stream, vector3f *up, vector3f *forward);
bool logarithmic_reals_match(real a1, real a2, real a3, real a4, long bits);
bool forward_and_up_match(vector3f const *up_a, vector3f const *a, vector3f const *up_b, vector3f const *b);

#endif
