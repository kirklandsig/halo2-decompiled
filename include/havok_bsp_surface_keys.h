/* Surface keys identify the active children of the level shape. */

#ifndef HAVOK_BSP_SURFACE_KEYS_H
#define HAVOK_BSP_SURFACE_KEYS_H

#include "base_definitions.h"

struct c_havok_object_base;
struct s_surface_key_array;

/* Whole instances always count. Breakable surfaces must be intact. Scenery needs a mapped object with the
   selected permutation and no pending deletion (header flag 0x10). The owner is unused. */
bool __fastcall havok_surface_key_is_active(void const *owner, dword key);

/* Takes the keys of things that are not there at the moment out of the list. The others keep their order. */
void __fastcall havok_bsp_filter_surface_keys(s_surface_key_array *array, void *owner);

/* Builds the empty shape in the caller's storage. */
c_havok_object_base *__fastcall surface_empty_shape(void *storage);

#endif
