/* port/compat/wchar.h: the host's <wchar.h>, plus what the game reaches
   through Microsoft's <wchar.h>: the wide-character tests such as iswspace
   (the host keeps them in <wctype.h>), wide formatted print under
   Microsoft's name (_vsnwprintf) and the case-blind wide compare
   (_wcsicmp, which returns 0 for equal names). The port's runtime defines
   the two Microsoft names. */

#ifndef PORT_WCHAR_H
#define PORT_WCHAR_H

#include_next <wchar.h>
#include <wctype.h>
#include <stdarg.h>
#include <stddef.h>

#ifdef __cplusplus
extern "C" {
#endif
int _vsnwprintf(wchar_t *buffer, size_t count, const wchar_t *format, va_list arguments);
int _wcsicmp(const wchar_t *a, const wchar_t *b);
#ifdef __cplusplus
}
#endif

#endif /* PORT_WCHAR_H */
