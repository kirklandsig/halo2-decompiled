// @flags /O2 /arch:SSE /Gr
/* The writer of optional fields (include/flags_writer.h). The network updates of objects, units, players and
   the game engines use it to fill a packet with as many of their changed fields as fit. */

#include "base_definitions.h"
#include "bitstream.h"
#include "flags_writer.h"

// Save the position before the presence bit. Even a skipped field needs flags_writer_end.
// @retail 0xb56e0
bool flags_writer_begin(s_flags_writer *writer, long index, char const *name)
{
	bool flag_slot_requested = false;
	writer->name = name;
	writer->index = index;
	writer->started |= 1 << index;
	s_bitstream *stream = writer->stream;
	stream->checkpoints[stream->checkpoint_count] = stream->bit_position;
	stream->checkpoint_count++;
	if (writer->requested & (1 << writer->index))
	{
		stream_write_bit(writer->stream, true);
		writer->written |= 1 << writer->index;
		flag_slot_requested = true;
	}
	return flag_slot_requested;
}

// Rewind a discarded field or one that leaves too little room for the remaining presence bits.
// A skipped field consumes just its zero bit in the cleared buffer.
// @retail 0xb5760
void flags_writer_end(s_flags_writer *writer)
{
	dword bit = 1 << writer->index;
	dword written = writer->written;
	bool rewind = false;
	if (written & bit)
	{
		if (writer->discarded & bit)
		{
			rewind = true;
		}
		else if ((writer->stream->size_in_bytes << k_bits_per_byte_shift) - writer->stream->bit_position < writer->reserve)
		{
			writer->truncated |= bit;
			rewind = true;
		}
	}
	if (rewind)
	{
		writer->written = ~bit & written;
		writer->stream->bitstream_pop_saved_position(true);
	}
	else
	{
		writer->stream->checkpoint_count--;
	}
	if (!(writer->written & (1 << writer->index)))
		writer->stream->bit_position++;
	writer->reserve--;
	writer->index = NONE;
	writer->name = NULL;
}
