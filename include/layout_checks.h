/* Map files and game code rely on the console's record sizes and field offsets.
   A failed layout check stops compilation at the declaration. */

#ifndef LAYOUT_CHECKS_H
#define LAYOUT_CHECKS_H

#include <stddef.h>

/* Each successful check declares the same one-element array type. */
#define CHECK_LAYOUT(condition) typedef char layout_check[(condition) ? 1 : -1]
#define CHECK_SIZE(type, size) CHECK_LAYOUT(sizeof(type) == (size))
#define CHECK_OFFSET(type, field, offset) CHECK_LAYOUT(offsetof(type, field) == (offset))

#endif
