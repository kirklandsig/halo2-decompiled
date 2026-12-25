/* A new shape list description starts with empty arrays for child shapes and collision filters. */

#ifndef HAVOK_SHAPE_LIST_DEFAULTS_H
#define HAVOK_SHAPE_LIST_DEFAULTS_H

/* The caller supplies the memory for the description. */
void __cdecl havok_shape_list_init_description(void *memory);

#endif
