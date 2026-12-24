/* Writes a block of optional fields to a bitstream (src/flags_writer.cpp). A bit before each field tells
   whether the field follows. One that no longer fits is taken back and only its bit, 0, is left. */

#ifndef FLAGS_WRITER_H
#define FLAGS_WRITER_H

#include "base_definitions.h"
#include "bitstream.h"

/* requested to truncated have a bit for each field: requested by the caller, started, written, given up by
   the caller, and left out for lack of space. space tells whether there was room for the block at all.
   reserve_bits are the bits that must stay free after the block, and reserve adds one for the bit of each
   field that is still to come. index and name are those of the current field. */
struct s_flags_writer
{
	s_bitstream *stream;
	long first_index;
	long flag_count;
	dword requested;
	dword started;
	dword written;
	dword discarded;
	dword truncated;
	bool space;
	byte unknown21[3];
	long index;
	char const *name;
	long reserve_bits;
	long reserve;
};

/* Prepares a block of flag_count fields. requested has the bits of those that the caller wants to write. */
inline void flags_writer_initialize(s_flags_writer *writer, s_bitstream *stream, long first_index, long flag_count,
	dword requested, long reserve_bits)
{
	writer->stream = stream;
	writer->first_index = first_index;
	writer->flag_count = flag_count;
	writer->requested = requested;
	writer->reserve_bits = reserve_bits;
	writer->reserve = reserve_bits + flag_count;
	writer->started = 0;
	writer->written = 0;
	writer->discarded = 0;
	writer->truncated = 0;
	writer->index = NONE;
	writer->name = 0;
	writer->space = (stream->size_in_bytes << 3) - stream->bit_position >= writer->reserve;
}

bool flags_writer_begin(s_flags_writer *writer, long index, char const *name);
void flags_writer_end(s_flags_writer *writer);

#endif
