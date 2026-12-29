/* A new shape list description starts with empty arrays for child shapes and collision filters. */

#ifndef HAVOK_SHAPE_LIST_DEFAULTS_H
#define HAVOK_SHAPE_LIST_DEFAULTS_H

/* Construct the 28-byte shape list description in the caller's storage.
   Its layout is s_havok_shape_list_info in physics_shape_list.h. The user value starts at zero. */
void __cdecl havok_shape_list_init_description(void *memory);

#endif
