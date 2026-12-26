// @flags /O2 /Ob1 /Gr
// The host packs the session browser summary into the reply to a quality of service probe,
// with which another machine measures the connection.

#include "network_session_description.h"
#include "bitstream.h"
#include "session_listings.h"
#include <string.h>
#include "network_session_browser_summary.h"
#include "network_message_types.h"

// Writes the session browser summary into the probe reply and returns its size in bytes.
// A partial final byte counts as a whole one. If there is no summary or it does not fit in the buffer,
// the function returns zero and session_listing_update_probe_reply omits the description.
// @retail 0x738f0
long c_party_listing::write_probe_reply(long buffer_size, void *buffer)
{
	long bytes_written = 0;
	s_bitstream stream;
	byte summary[sizeof(s_session_description)];
	if (network_session_build_browser_summary((s_session_description *)summary))
	{
		stream.size_in_bytes = buffer_size;
		stream.byte_alignment = 1;
		stream.mode = _bitstream_mode_writing;
		stream.data = (byte *)buffer;
		memset(stream.data, 0, stream.size_in_bytes);
		stream.bit_position = 0;
		stream.checkpoint_count = 0;
		stream.error = false;
		stream.discarded_bit_count = 0;
		stream.rollback_count = 0;
		session_description_encode(&stream, summary);
		if (stream.bit_position <= stream.size_in_bytes * k_stream_bits_per_byte)
			bytes_written = (stream.bit_position + (k_stream_bits_per_byte - 1)) / k_stream_bits_per_byte;
	}
	return bytes_written;
}
