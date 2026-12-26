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

/* Writes the low bits even when the value is too large. The diagnostic is discarded. */
void __fastcall bitstream_write_number_checked(s_bitstream *stream, dword value, long bits);

/* Writes a unit vector as the 17 bit index that direction_pack_unit_vector gives it. */
void __fastcall bitstream_write_direction(s_bitstream *stream, vector3f const *direction);

/* The forward directions must pass quantized_equal. Both up angles are measured around the first forward
   direction and must differ by less than 1/254 of a turn, allowing for wraparound. */
bool __fastcall forward_and_up_match(
	vector3f const *up_a, vector3f const *forward_a, vector3f const *up_b, vector3f const *forward_b);

/* Writes up to 32 low bits into a cleared buffer. The position advances by count even on overflow. */
void __fastcall bitstream_write_number(s_bitstream *stream, dword value, long count);

/* Reads up to 32 bits and advances by count. Missing high bits read as zero. */
dword __fastcall bitstream_read_number(s_bitstream *stream, long count);

#endif
