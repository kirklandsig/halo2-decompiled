/* These names identify collision shape types in diagnostic text. */

#ifndef HAVOK_SHAPE_TYPE_NAMES_H
#define HAVOK_SHAPE_TYPE_NAMES_H

/* Type -1 matches all shapes. Unlisted values return "unknown". */
char const *__cdecl havok_shape_type_get_name(long type);

#endif
