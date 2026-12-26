// @flags /O2 /Gr
/* Each network message in a packet starts with its type and its size.
   The gateway checks how many bytes the decoded message needs before it reads the body. */

#include "base_definitions.h"
#include "bitstream.h"
#include "network_message_types.h"
#include "message_type_and_size.h"
#include "bitstream_reading_and_writing.h"

enum
{
	k_message_type_bits = 8,
	k_message_size_bits = 16
};

// @retail 0x937e0
void network_message_write_header(s_bitstream *stream, long type, long size)
{
	stream_write_checked(stream, type, k_message_type_bits);
	stream_write_checked(stream, size, k_message_size_bits);
}

// Reads the message type and decoded byte count. Returns true only if the stream is valid,
// the type is registered and the size is within that type's limits. Both outputs are filled
// before validation. Callers can use them only if the header passes all checks.
// @retail 0x93860
bool network_message_read_header(s_bitstream *stream, long *type, c_network_message_type_table const *collection, long *size)
{
	bool result = false;
	*type = bitstream_read_number(stream, k_message_type_bits);
	*size = bitstream_read_number(stream, k_message_size_bits);
	if (!stream_overflowed(stream) && *type >= 0 && *type < k_network_message_type_count)
	{
		s_message_type const *definition = &collection->m_types[*type];
		if (definition->initialized && *size >= definition->minimum_size && *size <= definition->maximum_size)
			result = !bitstream_has_failed(stream);
	}
	return result;
}
