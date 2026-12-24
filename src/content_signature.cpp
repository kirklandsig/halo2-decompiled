// @flags /O2 /arch:SSE /Gr
/* CONTENT_SIGNATURE.CPP: the end of a content signature calculation. Decompiled
   by lane L: the preferences file (saved_preferences.cpp) begins the
   calculation inline and calls this with a register argument. */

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
