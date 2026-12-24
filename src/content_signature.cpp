// @flags /O2 /arch:SSE /Gr
/* The end of the calculation of the signature that protects saved data. saved_preferences.cpp begins the
   calculation itself and ends it here. */

#include "base_definitions.h"
#include <xtl.h>

/* the calculation in progress, or INVALID_HANDLE_VALUE */
HANDLE g_content_signature_handle = INVALID_HANDLE_VALUE;

/* Writes the signature and closes the calculation. False if it fails. */
// @retail 0x213380
bool signature_calculate_end(XCALCSIG_SIGNATURE *signature)
{
	DWORD error = XCalculateSignatureEnd(g_content_signature_handle, signature);

	g_content_signature_handle = INVALID_HANDLE_VALUE;
	return error == ERROR_SUCCESS;
}
