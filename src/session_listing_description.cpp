// @flags /O2 /Ob1 /Gr
// The host packs the session browser summary into the reply to a quality of service probe.

#include "network_session_description.h"
#include "bitstream.h"
#include "session_listings.h"
#include <string.h>
#include "network_session_browser_summary.h"
#include "network_message_types.h"

// The reply size includes a partial final byte. Zero tells session_listing_update_probe_reply
// to omit the description when the summary is unavailable or does not fit in the buffer.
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
			bytes_written = (stream.bit_position + 7) / k_stream_bits_per_byte;
	}
	return bytes_written;
}
