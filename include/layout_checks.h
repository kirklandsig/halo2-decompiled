#ifndef LAYOUT_CHECKS_H
#define LAYOUT_CHECKS_H

#include <stddef.h>

/* Checks of a record's layout, made while compiling: its size, the place of a field, or any other condition. A record
   has to lie in memory as it does in the console's program, since the map files and the matched code count on it. A
   check that fails stops the compiler at its line. (Each one declares the same type again, which is allowed as long as
   it is an array of one.) */
#define CHECK_LAYOUT(condition) typedef char layout_check[(condition) ? 1 : -1]
#define CHECK_SIZE(type, size) CHECK_LAYOUT(sizeof(type) == (size))
#define CHECK_OFFSET(type, field, offset) CHECK_LAYOUT(offsetof(type, field) == (offset))

#endif
