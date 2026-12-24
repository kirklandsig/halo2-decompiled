// @flags /O2 /arch:SSE /Gr
/* Reserves room in the graphics device's command buffer, so that drawing code can write its commands there
   directly. */

#include "base_definitions.h"
#include <xtl.h>
#include "globals.h"

namespace D3D
{
	struct CDevice
	{
		void LazySetStateVB(dword value);
		static dword m_PushSegmentSize;
	};

	dword volatile *WINAPI MakeRequestedSpace(dword fallback_size, dword requested_size);
}

/* Never inlined, to match the original's code. */
__declspec(noinline) bool push_buffer_reserve(dword **out, long count);

// Sets out to a place in the command buffer with room for count dwords, first having the device write its
// pending state. When the current segment is nearly full, the device is asked for more space first. Returns
// false and a null place when 2048 dwords or more are asked for.
// @retail 0x15d00
bool push_buffer_reserve(dword **out, long count)
{
	bool result = true;
	if (count < 0x800)
	{
		((D3D::CDevice *)D3D__pDevice)->LazySetStateVB(0);
		dword *const *fields = (dword *const *)D3D__pDevice;
		dword *push;
		if (fields[0] + count + 1 < fields[1] + 0x80)
			push = fields[0];
		else
		{
			dword fallback_size = D3D::CDevice::m_PushSegmentSize;
			dword full_size = fallback_size;
			dword requested_size = count * 4 + 0x208;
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
