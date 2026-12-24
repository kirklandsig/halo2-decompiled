// @flags /O2 /Ob1 /Gr
#include "base_definitions.h"
#include "bitstream.h"
#include "session_searches.h"
#include <string.h>

struct s_session_browser_summary;
bool __stdcall network_session_build_browser_summary(s_session_browser_summary *arg_0);
void __stdcall session_description_encode(s_bitstream *arg_0, void *arg_1);

// @retail 0x738f0
long c_helper_update::v5(long arg_0, void *arg_1)
{
	long local_0 = 0;
	s_bitstream local_1;
	byte local_2[0x714];
	if (network_session_build_browser_summary((s_session_browser_summary *)local_2))
	{
		local_1.size_in_bytes = arg_0;
		local_1.byte_alignment = 1;
		local_1.mode = 1;
		local_1.data = (byte *)arg_1;
		memset(local_1.data, 0, local_1.size_in_bytes);
		local_1.bit_position = 0;
		local_1.checkpoint_count = 0;
		local_1.error = false;
		local_1.discarded_bit_count = 0;
		local_1.rollback_count = 0;
		session_description_encode(&local_1, local_2);
		if (local_1.bit_position <= local_1.size_in_bytes * 8)
			local_0 = (local_1.bit_position + 7) / 8;
	}
	return local_0;
}
