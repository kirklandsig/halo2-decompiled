/* Packs network messages into a bit stream and reads them back. Start at bitstream_write_number and
   bitstream_read_number, at the end. bitstream.h has the record s_bitstream and the functions for flags,
   buffers and strings. This file also tests whether two orientations
   are close enough for the simulation to treat them as the same. */

#ifndef BITSTREAM_READING_AND_WRITING_H
#define BITSTREAM_READING_AND_WRITING_H

#include "base_definitions.h"

struct s_bitstream;
union vector3f;

/* Tells whether the stream went past the end of its data or met an error. */
bool __fastcall bitstream_has_failed(s_bitstream *stream);

/* Sets the stream to read from its start and clears saved positions. If the first 32 bits are
   k_debug_marker, the stream fails and stays at bit 32. */
void __fastcall bitstream_begin_reading(s_bitstream *stream);

/* Writes a value in the given number of bits, and only its low bits if it is too large for them. The
   warning about that is formatted and then discarded. */
void __fastcall bitstream_write_number_checked(s_bitstream *stream, dword value, long bits);

/* Writes a unit vector as the 17 bit index that direction_pack_unit_vector gives it. */
void __fastcall bitstream_write_direction(s_bitstream *stream, vector3f const *direction);

/* Tells whether two orientations are close enough for the simulation to take them as the same. Pass the forward
   and up vectors of one object, then those of the other. The up axes must pass quantized_equal, which allows about 13
   degrees. The angles of the forward vectors about up_a must differ by less than 1/254 of a turn, allowing
   for wraparound. */
bool __fastcall forward_and_up_match(
	vector3f const *forward_a, vector3f const *up_a, vector3f const *forward_b, vector3f const *up_b);

/* Writes the low count bits of value, at most 32. The bits to write in the first dword must be zero because
   the function combines them with OR. If the write reaches a second dword, it replaces that dword.
   The position advances by count even on overflow. */
void __fastcall bitstream_write_number(s_bitstream *stream, dword value, long count);

/* Reads up to 32 bits and advances by count. Missing high bits read as zero. */
dword __fastcall bitstream_read_number(s_bitstream *stream, long count);

#endif
