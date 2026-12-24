// @flags /O2 /Ob1 /Gr
// The host packs the session browser summary into the reply to a quality of service probe.

#include "base_definitions.h"
#include "bitstream.h"
#include "session_searches.h"
#include <string.h>

struct s_session_browser_summary;
bool __stdcall network_session_build_browser_summary(s_session_browser_summary *output);
void __stdcall session_description_encode(s_bitstream *stream, void *session);

// The reply size includes a partial final byte. Zero tells session_listing_update_probe_reply
// to omit the description when the summary is unavailable or does not fit in the buffer.
// @retail 0x738f0
long c_helper_update::v5(long buffer_size, void *buffer)
{
	long bytes_written = 0;
	s_bitstream stream;
	byte summary[0x714];
	if (network_session_build_browser_summary((s_session_browser_summary *)summary))
	{
		stream.size_in_bytes = buffer_size;
		stream.byte_alignment = 1;
		stream.mode = 1;
		stream.data = (byte *)buffer;
		memset(stream.data, 0, stream.size_in_bytes);
		stream.bit_position = 0;
		stream.checkpoint_count = 0;
		stream.error = false;
		stream.discarded_bit_count = 0;
		stream.rollback_count = 0;
		session_description_encode(&stream, summary);
		if (stream.bit_position <= stream.size_in_bytes * 8)
			bytes_written = (stream.bit_position + 7) / 8;
	}
	return bytes_written;
}
