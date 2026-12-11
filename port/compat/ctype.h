/* port/compat/ctype.h: one game file includes this header for the wide
   character tests (iswspace, iswalnum), which the console's <ctype.h> also
   declares. They are declared once, in wchar.h. */

#ifndef PORT_CTYPE_H
#define PORT_CTYPE_H

#include "wchar.h"

#endif /* PORT_CTYPE_H */
