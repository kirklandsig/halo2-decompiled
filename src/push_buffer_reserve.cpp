// @flags /O2 /arch:SSE /Gr
/* Reserves room in the graphics device's command buffer, so that drawing code can write its commands there
   directly. */

#include "base_definitions.h"
#include <xtl.h>
#include "globals.h"
#include "device_push_words.h"

/* The parts of the graphics library (Direct3D) that this file uses and the library's headers leave out */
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
	k_push_buffer_reserve_limit = 0x800 /* the first count of dwords that is refused */
};

#define k_push_buffer_word_bytes 4

/* A reservation may end past the device's refill threshold, by this many dwords less two: one for the extra dword
   that the test below adds and one for its strict comparison. So the most is 126. */
#define k_push_buffer_dwords_past_threshold 0x80

/* What a request for new room adds to the bytes of the reservation: those 0x80 dwords and two more. */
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
		// Take the room from the current position on if the reservation fits. The second pointer is the
		// device's refill threshold.
		if (push_pointers[_device_push_current] + count + 1 <
			push_pointers[_device_push_limit] + k_push_buffer_dwords_past_threshold)
			push = push_pointers[_device_push_current];
		else
		{
			// Ask for a whole segment of the buffer, with half a segment as the fallback.
			// Neither size is smaller than the request. fallback_size starts as the whole segment and is
			// halved below, to match the original's code.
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
