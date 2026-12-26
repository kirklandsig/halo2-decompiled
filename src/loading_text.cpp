// @flags /O2 /arch:SSE /Gr
/* The label of the loading screen in the console's language, and a line of text that grows piece by piece. */

#include "base_definitions.h"
#include "language.h"
#include <stdio.h>
#include <stdarg.h>
#include "loading_text.h"

// Returns the loading screen label in the current game language. Unlisted languages use the English label.
// @retail 0x223320
wchar_t const *loading_text_get(void)
{
	switch (get_current_language())
	{
	case _language_japanese:
		return L"\x8aad\x307f\x8fbc\x3093\x3067\x3044\x307e\x3059";
	case _language_german:
		return L"LADEN";
	case _language_french:
		return L"CHARGEMENT EN COURS";
	case _language_spanish:
		return L"CARGANDO";
	case _language_italian:
		return L"CARICAMENTO";
	case _language_korean:
		return L"\xbd88\xb7ec\xc624\xb294 \xc911";
	case _language_chinese:
		return L"\x8f09\x5165\x4e2d";
	default:
		return L"LOADING";
	}
}

// Appends formatted text to the loading line. The label and percentage share the line limit,
// and the line stays terminated even when the formatted text fills the remaining space.
// @retail 0x223720
wchar_t *ustrnzcatf(
	wchar_t *buffer,
	wchar_t const *format,
	...)
{
	wchar_t *line_start = buffer;
	unsigned long length = 0;
	while (length < k_loading_line_length)
	{
		if (!buffer[length])
			break;
		if (!buffer[length + 1])
		{
			++length;
			break;
		}
		length += 2;
	}
	long remaining = k_loading_line_length + 1 - length;
	wchar_t *append_at = buffer + length;
	va_list arguments;

	va_start(arguments, format);
	_vsnwprintf(append_at, remaining - 1, format, arguments);
	append_at[remaining - 1] = 0;
	va_end(arguments);
	return line_start;
}
