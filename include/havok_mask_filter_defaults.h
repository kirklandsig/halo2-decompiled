/* A saved filter description starts with a zero word, all bits set in group zero's mask and 31 empty masks.
   The live filter's default constructor sets every bit in all 32 masks. */

#ifndef HAVOK_MASK_FILTER_DEFAULTS_H
#define HAVOK_MASK_FILTER_DEFAULTS_H

void __cdecl havok_mask_filter_init_settings(void *memory);

#endif
