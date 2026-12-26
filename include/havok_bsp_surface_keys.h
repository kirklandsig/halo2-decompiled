/* Surface keys identify the active children of the level shape. */

#ifndef HAVOK_BSP_SURFACE_KEYS_H
#define HAVOK_BSP_SURFACE_KEYS_H

#include "base_definitions.h"

struct c_havok_object_base;
struct s_surface_key_array;

/* Whole instances always count. A breakable surface must still be intact. Scenery needs a mapped
   object with the selected permutation and no pending deletion. The owner is unused. */
bool __fastcall havok_surface_key_is_active(void const *owner, dword key);

/* Removes inactive keys in place, preserving the order of the rest. */
void __fastcall havok_bsp_filter_surface_keys(s_surface_key_array *array, void *owner);

/* Returns an empty shape built in storage. It has zero reach and no ray hits. */
c_havok_object_base *__fastcall surface_empty_shape(void *storage);

#endif
