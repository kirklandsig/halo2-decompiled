/* Write the default collision filter settings into the caller's memory. Allow 0x84 bytes for
   s_havok_mask_filter_settings in havok_mask_filter_callbacks.h.
   Each group's mask has one bit per group it can collide with. The leading word is zero.
   Group zero's mask has all bits set and the other 31 masks are empty.
   The live filter's default constructor sets every bit in all 32 masks. */

#ifndef HAVOK_MASK_FILTER_DEFAULTS_H
#define HAVOK_MASK_FILTER_DEFAULTS_H

void __cdecl havok_mask_filter_init_settings(void *memory);

#endif
