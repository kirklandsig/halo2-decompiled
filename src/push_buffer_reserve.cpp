// @flags /O2 /arch:SSE /Gr
/* Reserves room in the graphics device's command buffer, so that drawing code can write its commands there
   directly. */

#include "base_definitions.h"
#include <xtl.h>
#include "globals.h"
#include "device_push_words.h"

namespace D3D
{
	struct CDevice
	{
		void LazySetStateVB(dword value);
		static dword m_PushSegmentSize;
	};

	dword volatile *WINAPI MakeRequestedSpace(dword fallback_size, dword requested_size);
}

enum
{
	k_push_buffer_reserve_limit = 0x800
};

#define k_push_buffer_word_bytes 4
#define k_push_buffer_request_overhead_bytes 0x208

/* Reserves count dwords in the command buffer and returns true with their address in *out.
   Never inlined, to match the original's code. */
__declspec(noinline) bool push_buffer_reserve(dword **out, long count);

// Reserves count dwords in the command buffer and returns true with their address in *out.
// The device writes its pending state before the reservation. The caller advances the pointer
// as it writes and passes the end to D3DDevice_EndPush.
// A request for 2048 dwords or more returns false and sets *out to NULL.
// @retail 0x15d00
bool push_buffer_reserve(dword **out, long count)
{
	bool result = true;
	if (count < k_push_buffer_reserve_limit)
	{
		((D3D::CDevice *)D3D__pDevice)->LazySetStateVB(0);
		dword *const *push_pointers = (dword *const *)D3D__pDevice;
		dword *push;
		// The second pointer is the device's usual refill threshold. This test allows another 126 dwords.
		if (push_pointers[_device_push_current] + count + 1 < push_pointers[_device_push_limit] + 0x80)
			push = push_pointers[_device_push_current];
		else
		{
			dword fallback_size = D3D::CDevice::m_PushSegmentSize;
			dword full_size = fallback_size;
			dword requested_size = count * k_push_buffer_word_bytes + k_push_buffer_request_overhead_bytes;
			fallback_size >>= 1;
			fallback_size = requested_size > fallback_size ? requested_size : fallback_size;
			full_size = requested_size > full_size ? requested_size : full_size;
			push = (dword *)D3D::MakeRequestedSpace(fallback_size, full_size);
		}
		*out = push;
	}
	else
	{
		*out = NULL;
		result = false;
	}
	return result;
}
