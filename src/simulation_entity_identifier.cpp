// @flags /O2 /arch:SSE /Gr
/* Writes the identifier of a simulation entity to a bitstream. */

#include "base_definitions.h"
#include "bitstream.h"
#include "simulation_entity_identifier.h"

/* Writes the index of an entity, the low 10 bits of its identifier, and then its salt, the top 4 bits. The
   salt tells the entity from earlier ones with the same index. */
// @retail 0xb5650
void simulation_write_entity_identifier(long identifier, s_bitstream *stream)
{
	long index = identifier & 0x3ff;
	byte salt = (dword)identifier >> 28;
	stream_write_checked(stream, index, 10);
	stream_write_checked(stream, (byte)salt, 4);
}
