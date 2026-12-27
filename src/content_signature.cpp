// @flags /O2 /arch:SSE /Gr
/* Finishes the signature that saved_preferences.cpp calculates both to sign a file before writing
   it and to check the signature of a file it has read. */

#include "base_definitions.h"
#include <xtl.h>

/* the calculation in progress, or INVALID_HANDLE_VALUE */
HANDLE g_content_signature_handle = INVALID_HANDLE_VALUE;

/* Finishes the calculation and returns true if it writes the signature successfully.
   Returns false on failure. Clears the saved handle either way. */
// @retail 0x213380
bool signature_calculate_end(XCALCSIG_SIGNATURE *signature)
{
	DWORD error = XCalculateSignatureEnd(g_content_signature_handle, signature);

	g_content_signature_handle = INVALID_HANDLE_VALUE;
	return error == ERROR_SUCCESS;
}
