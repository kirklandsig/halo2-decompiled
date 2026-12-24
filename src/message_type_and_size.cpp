// @flags /O2 /Gr
/* MESSAGE_TYPE_AND_SIZE.CPP: the message gateway: the header in front of
   every message in a packet (its type in 8 bits, its size in 16) */

#include "base_definitions.h"
#include "bitstream.h"
#include "network_message_types.h"

bool bitstream_has_failed(s_bitstream *stream);

// @retail 0x937e0
void network_message_write_header(s_bitstream *stream, long type, long size)
{
	stream_write_checked(stream, type, 8);
	stream_write_checked(stream, size, 16);
}

// @retail 0x93860
bool network_message_read_header(s_bitstream *stream, long *type, c_network_message_type_table const *collection, long *size)
{
	bool result = false;
	*type = bitstream_read_number(stream, 8);
	*size = bitstream_read_number(stream, 16);
	if (!stream_overflowed(stream) && *type >= 0 && *type < k_network_message_type_count)
	{
		s_message_type const *definition = &collection->m_types[*type];
		if (definition->initialized && *size >= definition->minimum_size && *size <= definition->maximum_size)
			result = !bitstream_has_failed(stream);
	}
	return result;
}
