// @flags /O2 /arch:SSE /Gr
/* PUSH_BUFFER_RESERVE.CPP: reserving room in the D3D push buffer (built with SSE,
   apart from its neighbours in texture_creation.cpp) */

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

/* retail calls it out of line */
__declspec(noinline) bool push_buffer_reserve(dword **out, long count);

// Gets room for a number of dwords in the push buffer, or returns false when 2048 or more are asked for.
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
