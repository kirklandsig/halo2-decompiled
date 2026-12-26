/* Packs network messages into a bit stream and reads them back. */

#ifndef BITSTREAM_READING_AND_WRITING_H
#define BITSTREAM_READING_AND_WRITING_H

#include "base_definitions.h"

struct s_bitstream;
union vector3f;

/* Tells whether the stream went past the end of its data or met an error. */
bool __fastcall bitstream_has_failed(s_bitstream *stream);

/* Sets the stream to read from its start, and fails it if the data starts with k_debug_marker. */
void __fastcall bitstream_begin_reading(s_bitstream *stream);

/* Writes a number in the given number of bits. One that does not fit loses its high bits; the message
   about it is made but goes nowhere. */
void __fastcall bitstream_write_number_checked(s_bitstream *stream, dword value, long bits);

/* Writes a unit vector as the 17 bit index that direction_pack_unit_vector gives it. */
void __fastcall bitstream_write_direction(s_bitstream *stream, vector3f const *direction);

/* The forward directions must pass quantized_equal. Both up angles are measured around the first forward
   direction and must differ by less than 1/254 of a turn, allowing for wraparound. */
bool __fastcall forward_and_up_match(
	vector3f const *up_a, vector3f const *forward_a, vector3f const *up_b, vector3f const *forward_b);

/* Writes a number in the given number of bits, as far as there is room. */
void __fastcall bitstream_write_number(s_bitstream *stream, dword value, long count);

/* Reads a number of the given number of bits. Bits past the end of the data read as 0. */
dword __fastcall bitstream_read_number(s_bitstream *stream, long count);

#endif
