// @flags /O2 /arch:SSE /Gr
/* CONTENT_SIGNATURE.CPP: the end of a content signature calculation. The
   preferences file (saved_preferences.cpp) begins the calculation inline and ends it here. */

#include "base_definitions.h"
#include <xtl.h>

/* the signature calculation in progress */
HANDLE g_content_signature_handle = INVALID_HANDLE_VALUE;

// @retail 0x213380
bool signature_calculate_end(XCALCSIG_SIGNATURE *signature)
{
	DWORD error = XCalculateSignatureEnd(g_content_signature_handle, signature);

	g_content_signature_handle = INVALID_HANDLE_VALUE;
	return error == ERROR_SUCCESS;
}
