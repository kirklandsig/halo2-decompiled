/* Packs network messages into a bit stream and reads them back. */

#ifndef BITSTREAM_READING_AND_WRITING_H
#define BITSTREAM_READING_AND_WRITING_H

#include "base_definitions.h"

struct s_bitstream;
union vector3f;

/* Tells whether the stream went past the end of its data or met an error. */
bool __fastcall bitstream_has_failed(s_bitstream *stream);

/* Clears saved positions and tests the first 32 bits. A k_debug_marker leaves the stream failed
   at bit 32. Otherwise reading starts at bit zero. */
void __fastcall bitstream_begin_reading(s_bitstream *stream);

/* Writes the low bits even when the value is too large. The diagnostic is discarded. */
void __fastcall bitstream_write_number_checked(s_bitstream *stream, dword value, long bits);

/* Writes a unit vector as the 17 bit index that direction_pack_unit_vector gives it. */
void __fastcall bitstream_write_direction(s_bitstream *stream, vector3f const *direction);

/* Simulation passes each object's forward and up in that order. The second vector of each pair
   must pass quantized_equal against the other. The angles of the first vectors about forward_a
   must differ by less than 1/254 of a turn, allowing for wraparound. */
bool __fastcall forward_and_up_match(
	vector3f const *up_a, vector3f const *forward_a, vector3f const *up_b, vector3f const *forward_b);

/* Writes up to 32 low bits into a cleared buffer. The position advances by count even on overflow. */
void __fastcall bitstream_write_number(s_bitstream *stream, dword value, long count);

/* Reads up to 32 bits and advances by count. Missing high bits read as zero. */
dword __fastcall bitstream_read_number(s_bitstream *stream, long count);

#endif
