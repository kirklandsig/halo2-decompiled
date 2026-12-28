/* Network updates put a presence bit before each optional field. A field that runs out of space
   leaves only a zero bit in the packet. */

#ifndef FLAGS_WRITER_H
#define FLAGS_WRITER_H

#include "base_definitions.h"
#include "bitstream.h"

/* Writes one block, a run of flag_count optional fields, into an update. Bit n of requested, started,
   written, discarded and truncated stands for field n. An update can have several blocks that share
   one mask, so a block can start partway through the mask. The caller checks space before starting
   the block. Afterward written tells which fields are in the packet. */
struct s_flags_writer
{
	s_bitstream *stream;
	long first_index; /* First bit of the block. Pass absolute bit indices to flags_writer_begin. */
	long flag_count;
	dword requested;
	dword started; /* Every field begun, including unrequested fields. */
	dword written; /* Set at begin for requested fields and cleared at end if the field is taken back. */
	dword discarded; /* Fields the caller asked to take back. */
	dword truncated; /* Fields taken back for lack of room. */
	bool space; /* All presence bits and reserve_bits fit at the start. */
	byte unknown21[3];
	long index; /* Current field, or NONE between fields. */
	char const *name;
	long reserve_bits; /* Space to leave after this block. */
	long reserve; /* Includes one more bit per unfinished field, counting the current one. */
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
	writer->space = (stream->size_in_bytes << k_bits_per_byte_shift) - stream->bit_position >= writer->reserve;
}

/* Starts a field and returns true if its bit index (0 to 31) was requested.
   Saves the stream position and writes a one for a requested field.
   Pair every call with flags_writer_end, even when this returns false. */
bool flags_writer_begin(s_flags_writer *writer, long index, char const *name);

/* Rewinds discarded fields and fields that leave fewer than reserve bits free.
   Advances over the zero presence bit of each omitted field. The write buffer must start cleared. */
void flags_writer_end(s_flags_writer *writer);

#endif
