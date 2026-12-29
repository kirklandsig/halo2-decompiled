/* Write the default collision filter settings into the caller's memory. Allow 0x84 bytes for
   s_physlib_mask_filter_settings in physlib_mask_filter_callbacks.h.
   Each group's mask has one bit per group it can collide with. The leading word is zero.
   Group zero's mask has all bits set and the other 31 masks are empty.
   The live filter's default constructor sets every bit in all 32 masks. */

#ifndef PHYSLIB_MASK_FILTER_DEFAULTS_H
#define PHYSLIB_MASK_FILTER_DEFAULTS_H

void __cdecl physlib_mask_filter_init_settings(void *memory);

#endif
