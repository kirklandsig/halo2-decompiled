/* The label of the loading screen in the console's language, and a line of text that grows piece by piece. */

#ifndef LOADING_TEXT_H
#define LOADING_TEXT_H

#include <stddef.h>

/* Maximum line length in wide characters, excluding the terminator. */
enum { k_loading_line_length = 62 };

/* Returns the loading screen label in the current game language. Unlisted languages use the English label. */
wchar_t const *__fastcall loading_text_get(void);

/* Appends formatted text and returns buffer. The existing and appended text share k_loading_line_length
   wide characters. The caller must supply one more for the terminator, which is always written at that limit. */
wchar_t *__cdecl ustrnzcatf(wchar_t *buffer, wchar_t const *format, ...);

#endif
